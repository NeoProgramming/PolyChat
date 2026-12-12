#pragma once
#include <QString>
#include <QVector>
#include <QtGlobal>

// Заглушка. Сюда вы встроите код из llama.cpp (llama-vocab.cpp и т.п.)
// и чтение GGUF-метаданных (tokenizer.ggml.tokens / scores / merges).
class Tokenizer {
public:
    bool load(const QString &ggufPath);

    QVector<int32_t> encode(const QString &text) const;
    QString decode(int32_t id) const;

    // Формат диалога Gemma. Здесь же потом будет шаблон
    // "<bos><start_of_turn>user\n...<end_of_turn>\n<start_of_turn>model\n"
    QString wrapUserMessage(const QString &text) const;

private:
    bool m_loaded = false;
};
