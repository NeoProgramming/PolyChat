#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonArray>
#include <QUrl>

class HttpChatClient : public QObject {
    Q_OBJECT
public:
    explicit HttpChatClient(QObject *parent = nullptr);

    void setEndpoint(const QUrl &url) { m_endpoint = url; }
    void setModel(const QString &model) { m_model = model; }
    void setApiKey(const QString &key) { m_apiKey = key; }

    bool isStreaming() const { return m_reply != nullptr; }

    // messages — массив объектов {"role":..., "content":...}.
    // Полная история: сервер stateless, контекст передаём каждый раз.
    void sendChat(const QJsonArray &messages,
                  int maxTokens = 512,
                  double temperature = 0.7);
    void cancel();

signals:
    void chunkReceived(const QString &text);
    void finished(const QString &fullText);
    void errorOccurred(const QString &error);

private slots:
    void onReadyRead();
    void onFinished();

private:
    void processSseBuffer();

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    QByteArray m_sseBuffer;
    QString m_fullText;

    QUrl    m_endpoint = QUrl("http://127.0.0.1:8080/v1/chat/completions");
    QString m_model    = "gemma";
    QString m_apiKey;
};
