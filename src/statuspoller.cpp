#include "statuspoller.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QDebug>

StatusPoller::StatusPoller(QObject *parent) : QObject(parent) {
	m_nam = new QNetworkAccessManager(this);
	connect(&m_timer, &QTimer::timeout, this, &StatusPoller::poll);
}

void StatusPoller::start(const QUrl &endpoint, int intervalMs) {
	m_endpoint = endpoint;
	m_timer.start(intervalMs);
	poll();
}

void StatusPoller::stop() {
	m_timer.stop();
	if (m_reply) {
		m_reply->abort();
		m_reply->deleteLater();
		m_reply = nullptr;
	}
}

void StatusPoller::poll() {
	if (m_reply) return;
	QNetworkRequest req(m_endpoint);
	req.setRawHeader("Accept", "application/json");
	m_reply = m_nam->get(req);
	connect(m_reply, &QNetworkReply::finished, this, [this]() {
		if (!m_reply) return;
		const QByteArray data = m_reply->readAll();
		m_reply->deleteLater();
		m_reply = nullptr;
		if (!data.isEmpty()) parseMetrics(data);
	});
}

void StatusPoller::parseMetrics(const QByteArray &json) {
	QJsonParseError err{};
	const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) return;

	const QJsonObject root = doc.object();
	const QJsonObject engine = root.value("engine").toObject();
	const QJsonObject live = root.value("live").toObject();
	const QJsonObject hw = root.value("hardware").toObject();
	const QJsonArray  requests = root.value("requests").toArray();

	const QString state = live.value("state").toString("?");

	// --- Context fill ---
	const int ctxMax = engine.value("max_context").toInt();
	int ctxUsed = 0;
	if (state == "running") {
		ctxUsed = live.value("prompt_tokens").toInt()
			+ live.value("generated").toInt();
	}
	else if (!requests.isEmpty()) {
		const QJsonObject r0 = requests.at(0).toObject();
		ctxUsed = r0.value("prompt_tokens").toInt()
			+ r0.value("output_tokens").toInt();
	}

	// --- Decode tok/s: live or last request ---
	double liveTps = live.value("tok_s").toDouble(0.0);
	if (liveTps == 0.0 && !requests.isEmpty())
		liveTps = requests.at(0).toObject().value("decode_tok_s").toDouble(0.0);

	// --- Min/max/avg tok/s over the kept requests ---
	double minTps = 1e9, maxTps = 0.0, sumTps = 0.0;
	int   count = 0;
	for (const QJsonValue &v : requests) {
		const double t = v.toObject().value("decode_tok_s").toDouble(0.0);
		if (t > 0.0) {
			minTps = qMin(minTps, t);
			maxTps = qMax(maxTps, t);
			sumTps += t;
			count++;
		}
	}
	const double avgTps = count > 0 ? sumTps / count : 0.0;

	// --- Prefill tok/s: live, else from last request's prompt ---
	double prefill = live.value("prefill_tok_s_mean").toDouble(0.0);
	if (prefill == 0.0 && !requests.isEmpty()) {
		const QJsonObject r0 = requests.at(0).toObject();
		const double ms = r0.value("prompt_ms").toDouble(0.0);
		const int    rd = r0.value("prompt_read").toInt();
		if (ms > 0.0 && rd > 0) prefill = rd / (ms / 1000.0);
	}

	// --- Hardware ---
	const double gpuUtil = hw.value("gpu_util").toDouble(0.0);
	const double gpuTemp = hw.value("gpu_temp").toDouble(0.0);
	const double gpuPower = hw.value("gpu_power").toDouble(0.0);
	const double gpuPowerLimit = hw.value("gpu_power_limit").toDouble(0.0);
	const double vramUsed = hw.value("gpu_mem_used").toDouble(0.0);
	const double vramTotal = hw.value("gpu_mem_total").toDouble(0.0);
	const double ramUsed = hw.value("ram_used").toDouble(0.0);
	const double ramTotal = hw.value("ram_total").toDouble(0.0);
	const double swapUsed = hw.value("swap_used").toDouble(0.0);
	const double swapTotal = hw.value("swap_total").toDouble(0.0);

	// --- Expert hit rate of last request ---
	double hitRate = -1.0;
	if (!requests.isEmpty())
		hitRate = requests.at(0).toObject().value("hit_rate").toDouble(-1.0);

	auto gib = [](double b) { return b / 1073741824.0; };

	QStringList parts;
	parts << state;

	if (ctxMax > 0)
		parts << QString("ctx %1K/%2K (%3%)")
		.arg(ctxUsed / 1024.0, 0, 'f', 1)
		.arg(ctxMax / 1024.0, 0, 'f', 0)
		.arg(100.0 * ctxUsed / ctxMax, 0, 'f', 0);

	if (liveTps > 0.0) {
		if (count > 0)
			parts << QString("tps %1 (min %2 / avg %3 / max %4)")
			.arg(liveTps, 0, 'f', 1)
			.arg(minTps, 0, 'f', 1)
			.arg(avgTps, 0, 'f', 1)
			.arg(maxTps, 0, 'f', 1);
		else
			parts << QString("tps %1").arg(liveTps, 0, 'f', 1);
	}

	if (prefill > 0.0)
		parts << QString("prefill %1 t/s").arg(prefill, 0, 'f', 0);

	parts << QString("GPU %1% %2°C %3/%4W")
		.arg(gpuUtil, 0, 'f', 0)
		.arg(gpuTemp, 0, 'f', 0)
		.arg(gpuPower, 0, 'f', 1)
		.arg(gpuPowerLimit, 0, 'f', 0);

	if (vramTotal > 0.0)
		parts << QString("VRAM %1/%2 GiB")
		.arg(gib(vramUsed), 0, 'f', 1)
		.arg(gib(vramTotal), 0, 'f', 1);

	if (hitRate >= 0.0)
		parts << QString("exp %1%").arg(hitRate * 100.0, 0, 'f', 0);

	if (ramTotal > 0.0)
		parts << QString("RAM %1/%2 GiB")
		.arg(gib(ramUsed), 0, 'f', 1)
		.arg(gib(ramTotal), 0, 'f', 1);

	if (swapTotal > 0.0)
		parts << QString("swap %1/%2 GiB")
		.arg(gib(swapUsed), 0, 'f', 1)
		.arg(gib(swapTotal), 0, 'f', 1);

	emit statsUpdated(parts.join("  |  "));
}
