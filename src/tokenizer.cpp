#include "tokenizer.h"
#include <QDebug>

bool Tokenizer::load(const QString &ggufPath) {
    Q_UNUSED(ggufPath);
    // TODO: прочитать GGUF, вытащить tokenizer.ggml.tokens,
    // tokenizer.ggml.scores, tokenizer.ggml.merges, chat_template.
    // Пока — просто отметить, что загрузка "прошла".
    m_loaded = true;
    return true;
}

QVector<int32_t> Tokenizer::encode(const QString &text) const {
    // ВРЕМЕННАЯ ЗАГЛУШКА для проверки пайплайна.
    // Каждый UTF-8 байт — как отдельный "токен". Модель это не поймёт,
    // но QProcess-обмен и стриминг токенов вы увидите.
    QVector<int32_t> ids;
    const QByteArray utf8 = text.toUtf8();
    ids.reserve(utf8.size());
    for (char c : utf8) ids.append(int32_t(static_cast<unsigned char>(c)));
    return ids;
}

QString Tokenizer::decode(int32_t id) const {
    // ВРЕМЕННАЯ ЗАГЛУШКА. Замените на настоящий детокенизатор.
    if (id >= 0 && id < 256)
        return QString::fromLatin1(QByteArray(1, char(id)));
    return QStringLiteral("<?>");
}

QString Tokenizer::wrapUserMessage(const QString &text) const {
    // TODO: для Gemma 4 читать tokenizer.chat_template из GGUF
    // и подставлять сюда. Пока — как есть.
    return text;
}
