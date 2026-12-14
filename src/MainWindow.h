#pragma once
#include <QMainWindow>
#include <QJsonArray>
#include <QFont>
#include "tokenizer.h"

class QPlainTextEdit;
class QPushButton;
class QAction;
class EngineProcess;
class HttpChatClient;
class StatusPoller;
class QLabel;

class MainWindow : public QMainWindow {
	Q_OBJECT
public:
	explicit MainWindow(QWidget *parent = nullptr);
	~MainWindow() override;

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override;

private slots:
	void onStartEngine();
	void onStopEngine();
	void onSendClicked();
	void onLaunchBatch();

	// History operations
	void onCopyAll();
	void onClearHistory();
	void onSaveHistory();
	void onLoadHistory();

	// Local engine (QProcess)
	void onTokenReceived(int32_t id);
	void onEngineDone(const QString &stats);
	void onEngineError(const QString &line);
	void onEngineLog(const QString &line);
	void onEngineStopped();

	// HTTP client
	void onHttpChunk(const QString &text);
	void onHttpFinished(const QString &fullText);
	void onHttpError(const QString &error);

private:
	void appendToHistory(const QString &text);
	void setStreaming(bool streaming);
	void updateModeUi();
	void stopGeneration();

	// Parse the editable history into messages. Format:
	//   "User: ...", "Assistant: ...", "System: ..."
	QJsonArray parseHistory() const;

	// ==== ПУТИ (отредактируйте под себя) ====
	static constexpr const char *ENGINE_EXE =
		"E:/MySoft/_AI/PolyStrata-main/terminal/engine-poly/strata-poly.exe";
	static constexpr const char *MODEL_PATH =
		"E:/AI/llm/Gemma4-26B-A4B-Q8_K_P-HaukauCS/"
		"Gemma4-26B-A4B-Uncensored-HauhauCS-Balanced-Q8_K_P.gguf";
	static constexpr const char *HTTP_URL =
		"http://127.0.0.1:8080/v1/chat/completions";
	static constexpr const char *POLY_BAT =
		"E:/MySoft/_AI/PolyStrata-main/START-HERE.bat";
	static constexpr const char *CONEMU_EXE =
		"E:/MySoft/_System/ConEmu/ConEmu64.exe";   // поправьте, если путь другой

	QPlainTextEdit *m_history = nullptr;
	QPlainTextEdit *m_input = nullptr;
	QPushButton    *m_sendBtn = nullptr;
	QAction *m_startAct = nullptr;
	QAction *m_stopAct = nullptr;
	QAction *m_httpModeAct = nullptr;

	EngineProcess  *m_engine = nullptr;
	HttpChatClient *m_http = nullptr;
	Tokenizer       m_tokenizer;
	StatusPoller *m_poller = nullptr;
	QLabel *m_statusLabel = nullptr;

	bool m_streaming = false;
	QFont m_font;
};
