#pragma once
#include <QObject>
#include <QProcess>
#include <QVector>
#include <QMap>

class EngineProcess : public QObject {
    Q_OBJECT
public:
    explicit EngineProcess(QObject *parent = nullptr);
    ~EngineProcess() override;

    void startEngine(const QString &exePath, const QString &modelPath);
    void stopEngine();
    bool isRunning() const;

    void sendGenerate(const QVector<int32_t> &promptIds,
                      int maxNew,
                      const QMap<QString, QString> &params = {});

signals:
    void engineStarted();
    void engineStopped();
    void tokenReceived(int32_t id);
    void doneReceived(const QString &statsLine);
    void errorLine(const QString &line);
    void logLine(const QString &line);

private slots:
    void onStdoutReady();
    void onStderrReady();
    void onProcessStarted();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessErrorOccurred(QProcess::ProcessError err);

private:
    void handleLine(const QString &line);

    QProcess *m_proc = nullptr;
    QByteArray m_bufOut;
};
