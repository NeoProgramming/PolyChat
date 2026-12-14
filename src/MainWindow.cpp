#include "mainwindow.h"
#include "engineprocess.h"
#include "httpchatclient.h"
#include "statuspoller.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QTextCursor>
#include <QTextStream>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>
#include <QDebug>
#include <QStatusBar>
#include <QLabel>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
	setWindowTitle("PolyChat");
	resize(1000, 700);

	m_font = QFont("Consolas", 12);

	// ==== Menu ====
	QMenu *fileMenu = menuBar()->addMenu("&File");

	m_httpModeAct = fileMenu->addAction("Use HTTP API");
	m_httpModeAct->setCheckable(true);
	m_httpModeAct->setChecked(true);
	connect(m_httpModeAct, &QAction::toggled,
		this, &MainWindow::updateModeUi);

	fileMenu->addSeparator();
	m_startAct = fileMenu->addAction("Start local engine",
		this, &MainWindow::onStartEngine);
	m_stopAct = fileMenu->addAction("Stop local engine",
		this, &MainWindow::onStopEngine);
	m_stopAct->setEnabled(false);
	fileMenu->addSeparator();
	fileMenu->addAction("Launch PolyStrata in console...",
		this, &MainWindow::onLaunchBatch);
	fileMenu->addSeparator();
	fileMenu->addAction("Exit", this, &QWidget::close);

	// ==== Toolbar (history operations) ====
	QToolBar *toolbar = addToolBar("History");
	toolbar->setMovable(false);
	toolbar->addAction("Copy All", this, &MainWindow::onCopyAll);
	toolbar->addAction("Clear", this, &MainWindow::onClearHistory);
	toolbar->addAction("Save...", this, &MainWindow::onSaveHistory);
	toolbar->addAction("Load...", this, &MainWindow::onLoadHistory);

	// ==== Central area ====
	auto *central = new QWidget(this);
	auto *layout = new QVBoxLayout(central);

	m_history = new QPlainTextEdit(central);
	m_history->setPlaceholderText(
		"Chat history (editable). Format:\n"
		"User: ...\n"
		"Assistant: ...\n"
		"(each block starts with the role on its own line, "
		"System: also supported)");
	m_history->setFont(m_font);

	m_input = new QPlainTextEdit(central);
	m_input->setPlaceholderText(
		"Type a message (Enter to send, Shift+Enter for new line)");
	m_input->setMaximumHeight(140);
	m_input->installEventFilter(this);
	m_input->setFont(m_font);

	m_sendBtn = new QPushButton("Send", central);

	auto *splitter = new QSplitter(Qt::Vertical, central);
	splitter->addWidget(m_history);
	splitter->addWidget(m_input);
	splitter->setStretchFactor(0, 4);
	splitter->setStretchFactor(1, 1);

	layout->addWidget(splitter);
	layout->addWidget(m_sendBtn);
	setCentralWidget(central);

	// ==== Local engine ====
	m_engine = new EngineProcess(this);
	connect(m_engine, &EngineProcess::tokenReceived, this, &MainWindow::onTokenReceived);
	connect(m_engine, &EngineProcess::doneReceived, this, &MainWindow::onEngineDone);
	connect(m_engine, &EngineProcess::errorLine, this, &MainWindow::onEngineError);
	connect(m_engine, &EngineProcess::logLine, this, &MainWindow::onEngineLog);
	connect(m_engine, &EngineProcess::engineStopped, this, &MainWindow::onEngineStopped);

	// ==== HTTP client ====
	m_http = new HttpChatClient(this);
	m_http->setEndpoint(QUrl(HTTP_URL));
	m_http->setModel("gemma");
	connect(m_http, &HttpChatClient::chunkReceived, this, &MainWindow::onHttpChunk);
	connect(m_http, &HttpChatClient::finished, this, &MainWindow::onHttpFinished);
	connect(m_http, &HttpChatClient::errorOccurred, this, &MainWindow::onHttpError);

	connect(m_sendBtn, &QPushButton::clicked, this, &MainWindow::onSendClicked);

	// Строка состояния
	m_statusLabel = new QLabel(this);
	statusBar()->addPermanentWidget(m_statusLabel);

	m_poller = new StatusPoller(this);
	connect(m_poller, &StatusPoller::statsUpdated, m_statusLabel, &QLabel::setText);
	m_poller->start(QUrl("http://127.0.0.1:8080/metrics"), 1000);

	m_tokenizer.load(MODEL_PATH);
	appendToHistory("Ready. HTTP mode: " + QString(HTTP_URL) + "\n\n");
	updateModeUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::updateModeUi() {
	const bool http = m_httpModeAct->isChecked();
	m_startAct->setEnabled(!http);
	m_stopAct->setEnabled(!http && m_engine->isRunning());
	setStreaming(m_streaming);
}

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
	const bool canSend = !streaming &&
		(m_httpModeAct->isChecked() || m_engine->isRunning());
	m_sendBtn->setEnabled(canSend);
	m_sendBtn->setText(streaming ? "Stop" : "Send");
}

void MainWindow::stopGeneration() {
	if (m_http->isStreaming()) m_http->cancel();
	setStreaming(false);
}

// ==================== History parsing ====================

QJsonArray MainWindow::parseHistory() const {
	QJsonArray msgs;
	const QString text = m_history->toPlainText();
	const QStringList lines = text.split('\n');

	QString role;
	QString content;

	auto flush = [&]() {
		const QString trimmed = content.trimmed();
		if (!role.isEmpty() && !trimmed.isEmpty()) {
			QJsonObject m;
			m["role"] = role;
			m["content"] = trimmed;
			msgs.append(m);
		}
		role.clear();
		content.clear();
	};

	for (const QString &line : lines) {
		if (line.startsWith("User: ")) {
			flush();
			role = "user";
			content = line.mid(6);
		}
		else if (line.startsWith("Assistant: ")) {
			flush();
			role = "assistant";
			content = line.mid(11);
		}
		else if (line.startsWith("System: ")) {
			flush();
			role = "system";
			content = line.mid(8);
		}
		else if (!role.isEmpty()) {
			if (!content.isEmpty()) content += '\n';
			content += line;
		}
		// Leading text before any marker is ignored.
	}
	flush();
	return msgs;
}

// ==================== History toolbar ====================

void MainWindow::onCopyAll() {
	QApplication::clipboard()->setText(m_history->toPlainText());
}

void MainWindow::onClearHistory() {
	if (m_history->toPlainText().trimmed().isEmpty()) return;
	const auto ans = QMessageBox::question(
		this, "Clear history",
		"Clear the entire chat history?",
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (ans == QMessageBox::Yes)
		m_history->clear();
}

void MainWindow::onSaveHistory() {
	const QString path = QFileDialog::getSaveFileName(
		this, "Save history",
		QDir::homePath() + "/polychat-history.txt",
		"Text files (*.txt);;All files (*)");
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::warning(this, "Save failed", f.errorString());
		return;
	}
	QTextStream ts(&f);
	ts.setCodec("UTF-8");
	ts << m_history->toPlainText();
	f.close();
}

void MainWindow::onLoadHistory() {
	const QString path = QFileDialog::getOpenFileName(
		this, "Load history",
		QDir::homePath(),
		"Text files (*.txt);;All files (*)");
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::warning(this, "Load failed", f.errorString());
		return;
	}
	QTextStream ts(&f);
	ts.setCodec("UTF-8");
	m_history->setPlainText(ts.readAll());
	f.close();
	m_history->moveCursor(QTextCursor::End);
}

// ==================== Local engine ====================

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
	if (!m_httpModeAct->isChecked()) {
		m_startAct->setEnabled(true);
		m_stopAct->setEnabled(false);
	}
	setStreaming(false);
	appendToHistory("[engine] stopped\n\n");
}

void MainWindow::onEngineLog(const QString &line) {
	qDebug().noquote() << "[engine]" << line;
	if (line.startsWith("READY") || line.contains("loaded", Qt::CaseInsensitive))
		setStreaming(m_streaming);
}

void MainWindow::onEngineError(const QString &line) {
	qWarning().noquote() << "[engine:err]" << line;
	appendToHistory("\n[engine error] " + line + "\n");
	setStreaming(false);
}

void MainWindow::onTokenReceived(int32_t id) {
	appendToHistory(m_tokenizer.decode(id));
}

void MainWindow::onEngineDone(const QString &stats) {
	appendToHistory("\n\n");
	qDebug().noquote() << "[done]" << stats;
	setStreaming(false);
}

// ==================== HTTP ====================

void MainWindow::onHttpChunk(const QString &text) {
	appendToHistory(text);
}

void MainWindow::onHttpFinished(const QString &fullText) {
	Q_UNUSED(fullText);
	// History already contains the streamed text.
	appendToHistory("\n\n");
	setStreaming(false);
}

void MainWindow::onHttpError(const QString &error) {
	appendToHistory("\n[http error] " + error + "\n");
	setStreaming(false);
}

// ==================== Send ====================

void MainWindow::onSendClicked() {
	if (m_streaming) { stopGeneration(); return; }

	const QString text = m_input->toPlainText().trimmed();
	if (text.isEmpty()) return;

	if (!m_httpModeAct->isChecked() && !m_engine->isRunning()) {
		QMessageBox::information(this, "Engine not running",
			"Start the local engine, or enable HTTP API mode.");
		return;
	}

	m_input->clear();
	appendToHistory("User: " + text + "\n\nAssistant: ");
	setStreaming(true);

	if (m_httpModeAct->isChecked()) {
		QJsonArray messages = parseHistory();
		if (messages.isEmpty()) {
			appendToHistory("[nothing to send]\n\n");
			setStreaming(false);
			return;
		}
		m_http->sendChat(messages, /*maxTokens=*/4096, /*temperature=*/0.7);
	}
	else {
		// Local engine mode: still single-turn (tokenizer is a stub).
		const QString wrapped = m_tokenizer.wrapUserMessage(text);
		const QVector<int32_t> ids = m_tokenizer.encode(wrapped);
		QMap<QString, QString> params;
		params.insert("temperature", "0.7");
		m_engine->sendGenerate(ids, /*maxNew=*/512, params);
	}
}

// ==================== Console launcher ====================

void MainWindow::onLaunchBatch() {
	const QString bat = QString::fromUtf8(POLY_BAT);
	if (!QFileInfo::exists(bat)) {
		QMessageBox::warning(this, "Not found",
			"Missing file:\n" + bat);
		return;
	}

	const QString workDir = QFileInfo(bat).absolutePath();
	const QString conemu = QString::fromUtf8(CONEMU_EXE);

	bool started = false;
	if (QFileInfo::exists(conemu)) {
		started = QProcess::startDetached(
			conemu,
			{ "-Single", "-run", "cmd", "/k", QDir::toNativeSeparators(bat) },
			workDir);
	}
	if (!started) {
		started = QProcess::startDetached(
			"cmd.exe",
			{ "/c", "start", "\"PolyStrata\"", "cmd.exe", "/k",
			 QDir::toNativeSeparators(bat) },
			workDir);
	}
	if (!started) {
		QMessageBox::warning(this, "Launch failed",
			"Could not start a console with PolyStrata.");
	}
}
