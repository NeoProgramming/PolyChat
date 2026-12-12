#include "engineprocess.h"
#include <QDebug>

EngineProcess::EngineProcess(QObject *parent) : QObject(parent) {}

EngineProcess::~EngineProcess() {
    stopEngine();
}

bool EngineProcess::isRunning() const {
    return m_proc && m_proc->state() == QProcess::Running;
}

void EngineProcess::startEngine(const QString &exePath, const QString &modelPath) {
    if (isRunning()) return;
    if (m_proc) { m_proc->deleteLater(); m_proc = nullptr; }

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);

    connect(m_proc, &QProcess::readyReadStandardOutput,
            this, &EngineProcess::onStdoutReady);
    connect(m_proc, &QProcess::readyReadStandardError,
            this, &EngineProcess::onStderrReady);
    connect(m_proc, &QProcess::started,
            this, &EngineProcess::onProcessStarted);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &EngineProcess::onProcessFinished);
    connect(m_proc, &QProcess::errorOccurred,
            this, &EngineProcess::onProcessErrorOccurred);

    QStringList args;
    args << "--model" << modelPath
         << "--serve"
         << "--max-context" << "8192"
         << "--vram-pool";

    emit logLine("Запуск: " + exePath + " " + args.join(' '));
    m_proc->start(exePath, args);
}

void EngineProcess::stopEngine() {
    if (!m_proc) return;
    if (m_proc->state() == QProcess::Running) {
        m_proc->write("QUIT\n");
        if (!m_proc->waitForFinished(3000)) {
            m_proc->terminate();
            if (!m_proc->waitForFinished(2000)) {
                m_proc->kill();
                m_proc->waitForFinished(1000);
            }
        }
    }
    m_proc->deleteLater();
    m_proc = nullptr;
    emit engineStopped();
}

void EngineProcess::sendGenerate(const QVector<int32_t> &promptIds,
                                 int maxNew,
                                 const QMap<QString, QString> &params) {
    if (!isRunning()) {
        emit errorLine("Движок не запущен");
        return;
    }
    QString line = "GEN " + QString::number(maxNew);
    for (auto it = params.constBegin(); it != params.constEnd(); ++it)
        line += " " + it.key() + "=" + it.value();

    QStringList ids;
    ids.reserve(promptIds.size());
    for (int32_t id : promptIds) ids << QString::number(id);
    line += " " + ids.join(',') + "\n";

    m_proc->write(line.toUtf8());
}

void EngineProcess::onProcessStarted() {
    emit logLine("Процесс запущен, ждём загрузки модели...");
    emit engineStarted();
}

void EngineProcess::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    emit logLine(QString("Процесс завершён: code=%1 status=%2")
                 .arg(exitCode).arg(int(status)));
    emit engineStopped();
}

void EngineProcess::onProcessErrorOccurred(QProcess::ProcessError err) {
    emit errorLine(QString("QProcess error: %1").arg(int(err)));
}

void EngineProcess::onStderrReady() {
    const QByteArray data = m_proc->readAllStandardError();
    for (const QByteArray &raw : data.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (!line.isEmpty()) emit logLine("[stderr] " + line);
    }
}

void EngineProcess::onStdoutReady() {
    m_bufOut.append(m_proc->readAllStandardOutput());
    int idx;
    while ((idx = m_bufOut.indexOf('\n')) >= 0) {
        QByteArray line = m_bufOut.left(idx);
        m_bufOut.remove(0, idx + 1);
        if (line.endsWith('\r')) line.chop(1);
        handleLine(QString::fromUtf8(line));
    }
}

void EngineProcess::handleLine(const QString &line) {
    if (line.isEmpty()) return;

    if (line.startsWith("T ")) {
        bool ok = false;
        const int id = line.mid(2).trimmed().toInt(&ok);
        if (ok) emit tokenReceived(id);
        return;
    }
    if (line.startsWith("DONE")) {
        emit doneReceived(line);
        return;
    }
    if (line.startsWith("ERR") || line.startsWith("FATAL")) {
        emit errorLine(line);
        return;
    }
    emit logLine(line);
}
