#pragma once
#include <QMainWindow>
#include "tokenizer.h"

class QPlainTextEdit;
class QPushButton;
class QAction;
class EngineProcess;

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

	void onTokenReceived(int32_t id);
	void onDoneReceived(const QString &stats);
	void onEngineError(const QString &line);
	void onEngineLog(const QString &line);
	void onEngineStopped();

private:
	void appendToHistory(const QString &text);
	void setStreaming(bool streaming);

	// ==== ПУТИ (отредактируйте под себя) ====
	static constexpr const char *ENGINE_EXE =
		"E:/MySoft/_AI/PolyStrata-main/terminal/engine-poly/strata-poly.exe";
	static constexpr const char *MODEL_PATH =
		"E:/AI/llm/Gemma4-26B-A4B-Q8_K_P-HaukauCS/"
		"Gemma4-26B-A4B-Uncensored-HauhauCS-Balanced-Q8_K_P.gguf";

	QPlainTextEdit *m_history = nullptr;
	QPlainTextEdit *m_input = nullptr;
	QPushButton *m_sendBtn = nullptr;
	QAction *m_startAct = nullptr;
	QAction *m_stopAct = nullptr;

	EngineProcess *m_engine = nullptr;
	Tokenizer m_tokenizer;
	bool m_streaming = false;
};
