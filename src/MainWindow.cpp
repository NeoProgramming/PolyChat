#include "mainwindow.h"
#include "engineprocess.h"

#include <QAction>
#include <QEvent>
#include <QKeyEvent>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>
#include <QTextCursor>
#include <QMessageBox>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
	setWindowTitle("PolyChat");
	resize(1000, 700);

	// ћеню
	QMenu *fileMenu = menuBar()->addMenu("File");
	m_startAct = fileMenu->addAction("Start the engine", this, &MainWindow::onStartEngine);
	m_stopAct = fileMenu->addAction("Stop the engine", this, &MainWindow::onStopEngine);
	m_stopAct->setEnabled(false);
	fileMenu->addSeparator();
	fileMenu->addAction("Exit", this, &QWidget::close);

	// ÷ентральна€ область
	auto *central = new QWidget(this);
	auto *layout = new QVBoxLayout(central);

	m_history = new QPlainTextEdit(central);
	m_history->setReadOnly(true);
	m_history->setPlaceholderText("Chat history...");

	m_input = new QPlainTextEdit(central);
	m_input->setPlaceholderText("Enter your message (Enter to send, Shift+Enter for a new line)");
	m_input->setMaximumHeight(140);
	m_input->installEventFilter(this);

	m_sendBtn = new QPushButton("Send", central);
	m_sendBtn->setEnabled(false);

	auto *splitter = new QSplitter(Qt::Vertical, central);
	splitter->addWidget(m_history);
	splitter->addWidget(m_input);
	splitter->setStretchFactor(0, 4);
	splitter->setStretchFactor(1, 1);

	layout->addWidget(splitter);
	layout->addWidget(m_sendBtn);
	setCentralWidget(central);

	// ƒвижок
	m_engine = new EngineProcess(this);
	connect(m_engine, &EngineProcess::tokenReceived, this, &MainWindow::onTokenReceived);
	connect(m_engine, &EngineProcess::doneReceived, this, &MainWindow::onDoneReceived);
	connect(m_engine, &EngineProcess::errorLine, this, &MainWindow::onEngineError);
	connect(m_engine, &EngineProcess::logLine, this, &MainWindow::onEngineLog);
	connect(m_engine, &EngineProcess::engineStopped, this, &MainWindow::onEngineStopped);
	connect(m_sendBtn, &QPushButton::clicked, this, &MainWindow::onSendClicked);

	m_tokenizer.load(MODEL_PATH);
	appendToHistory("Ready. Start the engine via the File menu..\n\n");
}

MainWindow::~MainWindow() = default;

bool MainWindow::eventFilter(QObject *obj, QEvent *ev) {
	if (obj == m_input && ev->type() == QEvent::KeyPress) {
		auto *ke = static_cast<QKeyEvent *>(ev);
		if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
			&& !(ke->modifiers() & Qt::ShiftModifier)) {
			onSendClicked();
			return true;
		}
	}
	return QMainWindow::eventFilter(obj, ev);
}

void MainWindow::appendToHistory(const QString &text) {
	QTextCursor c = m_history->textCursor();
	c.movePosition(QTextCursor::End);
	c.insertText(text);
	m_history->setTextCursor(c);
	m_history->ensureCursorVisible();
}

void MainWindow::setStreaming(bool streaming) {
	m_streaming = streaming;
	m_sendBtn->setEnabled(!streaming && m_engine->isRunning());
}

void MainWindow::onStartEngine() {
	if (m_engine->isRunning()) return;
	m_engine->startEngine(ENGINE_EXE, MODEL_PATH);
	m_startAct->setEnabled(false);
	m_stopAct->setEnabled(true);
	appendToHistory("[engine] starting...\n");
}

void MainWindow::onStopEngine() {
	m_engine->stopEngine();
}

void MainWindow::onEngineStopped() {
	m_startAct->setEnabled(true);
	m_stopAct->setEnabled(false);
	setStreaming(false);
	appendToHistory("[engine] stopped\n\n");
}

void MainWindow::onEngineLog(const QString &line) {
	// Ћоги в историю не пишем, чтобы не засор€ть чат Ч только в консоль.
	qDebug().noquote() << "[engine]" << line;
	if (line.startsWith("READY") || line.contains("loaded", Qt::CaseInsensitive)) {
		m_sendBtn->setEnabled(!m_streaming);
	}
}

void MainWindow::onEngineError(const QString &line) {
	qWarning().noquote() << "[engine:err]" << line;
	appendToHistory("\n[engine error] " + line + "\n");
	setStreaming(false);
}

void MainWindow::onSendClicked() {
	if (m_streaming) return;
	if (!m_engine->isRunning()) {
		QMessageBox::information(this, "The engine is not running",
			"First, launch the engine via the File menu..");
		return;
	}
	const QString text = m_input->toPlainText().trimmed();
	if (text.isEmpty()) return;

	m_input->clear();

	// ќбернуть в шаблон диалога (пока заглушка) и токенизировать
	const QString wrapped = m_tokenizer.wrapUserMessage(text);
	const QVector<int32_t> ids = m_tokenizer.encode(wrapped);

	// ќтрисовка
	appendToHistory("You: " + text + "\n\nAssistant: ");
	setStreaming(true);

	// ќтправка в движок
	QMap<QString, QString> params;
	params.insert("temperature", "0.7");
	m_engine->sendGenerate(ids, /*maxNew=*/512, params);
}

void MainWindow::onTokenReceived(int32_t id) {
	appendToHistory(m_tokenizer.decode(id));
}

void MainWindow::onDoneReceived(const QString &stats) {
	appendToHistory("\n\n");
	qDebug().noquote() << "[done]" << stats;
	setStreaming(false);
}
