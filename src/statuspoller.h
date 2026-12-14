#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

class StatusPoller : public QObject {
    Q_OBJECT
public:
    explicit StatusPoller(QObject *parent = nullptr);

    // endpoint: http://127.0.0.1:8080/metrics
    void start(const QUrl &endpoint, int intervalMs = 1000);
    void stop();

signals:
    // Готовая строка для статус-бара. Пустая — если данных нет.
    void statsUpdated(const QString &text);

private slots:
    void poll();

private:
    void parseMetrics(const QByteArray &json);

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    QTimer m_timer;
    QUrl m_endpoint;
};
