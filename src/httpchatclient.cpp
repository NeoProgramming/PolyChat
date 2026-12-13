#include "httpchatclient.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkRequest>

HttpChatClient::HttpChatClient(QObject *parent) : QObject(parent) {
    m_nam = new QNetworkAccessManager(this);
}

void HttpChatClient::cancel() {
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
}

void HttpChatClient::sendChat(const QJsonArray &messages,
                              int maxTokens,
                              double temperature) {
    if (m_reply) cancel();

    QJsonObject root;
    root["model"]       = m_model;
    root["stream"]      = true;
    root["max_tokens"]  = maxTokens;
    root["temperature"] = temperature;
	root["reasoning_effort"] = "none"; //@add
    root["messages"]    = messages;

    QNetworkRequest req(m_endpoint);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Accept", "text/event-stream");
    if (!m_apiKey.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    m_fullText.clear();
    m_sseBuffer.clear();

	QByteArray ba = QJsonDocument(root).toJson(QJsonDocument::Compact);
	qDebug() << ba;
    m_reply = m_nam->post(req, ba);
    connect(m_reply, &QNetworkReply::readyRead, this, &HttpChatClient::onReadyRead);
    connect(m_reply, &QNetworkReply::finished,  this, &HttpChatClient::onFinished);
}

void HttpChatClient::onReadyRead() {
    m_sseBuffer.append(m_reply->readAll());
    processSseBuffer();
}

void HttpChatClient::processSseBuffer() {
    // SSE-события разделены \n\n
    int idx;
	bool done = false;
    while ((idx = m_sseBuffer.indexOf("\n\n")) >= 0) {
        QByteArray event = m_sseBuffer.left(idx);
        m_sseBuffer.remove(0, idx + 2);

        for (QByteArray line : event.split('\n')) {
            if (line.endsWith('\r')) line.chop(1);
            if (!line.startsWith("data: ")) continue;
            QByteArray data = line.mid(6);
            if (data == "[DONE]") { 
				done = true; 
				break; 
			}

            QJsonParseError err{};
            QJsonDocument doc = QJsonDocument::fromJson(data, &err);
            if (err.error != QJsonParseError::NoError) continue;

            QJsonObject obj = doc.object();
            if (obj.contains("error")) {
                emit errorOccurred(obj.value("error").toObject()
                                      .value("message").toString());
                continue;
            }
            const QJsonArray choices = obj.value("choices").toArray();
            if (choices.isEmpty()) continue;

			const QJsonObject choice = choices.at(0).toObject();
			const QString finishReason = choice.value("finish_reason").toString();
			if (!finishReason.isEmpty())
				qDebug() << "[http] finish_reason =" << finishReason;

            const QJsonObject delta = choices.at(0).toObject()
                                        .value("delta").toObject();
            const QString content = delta.value("content").toString();
            if (!content.isEmpty()) {
                m_fullText += content;
                emit chunkReceived(content);
            }
        }
		if (done) 
			return;
    }
}

void HttpChatClient::onFinished() 
{
    if (!m_reply) return;
    const auto err = m_reply->error();
    const QByteArray rest = m_reply->readAll();
	if (!rest.isEmpty())
		m_sseBuffer.append(rest);

	// Сначала обрабатываем всё, что накопилось
	processSseBuffer();

	// Затем — хвост без завершающего "\n\n"
	if (!m_sseBuffer.trimmed().isEmpty()) {
		m_sseBuffer.append("\n\n");   // принудительно закрыть событие
		processSseBuffer();
	}

    if (err == QNetworkReply::NoError) {
        emit finished(m_fullText);
    } else if (err != QNetworkReply::OperationCanceledError) {
        emit errorOccurred(m_reply->errorString());
    }
    m_reply->deleteLater();
    m_reply = nullptr;
}
