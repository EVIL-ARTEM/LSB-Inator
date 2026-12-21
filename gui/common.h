#pragma once

#include "../utf8.h"

#include <QString>
#include <stdexcept>
#include <string>
#include <vector>

namespace gui
{
    inline std::string toPath(const QString &path)
    {
        const QByteArray utf8 = path.toUtf8();
        return std::string(utf8.constData(), static_cast<std::size_t>(utf8.size()));
    }

    inline std::vector<unsigned char> toBytes(const QString &text)
    {
        const QByteArray utf8 = text.toUtf8();
        return std::vector<unsigned char>(utf8.begin(), utf8.end());
    }

    // GUI работает только с корректным текстом UTF-8. Произвольные бинарные
    // сообщения поддерживаются консольной версией через чтение/сохранение файла.
    inline QString toText(const std::vector<unsigned char> &bytes)
    {
        const std::string raw(bytes.begin(), bytes.end());
        (void)utf8::countCodePoints(raw);
        return QString::fromUtf8(raw.data(), static_cast<qsizetype>(raw.size()));
    }

    inline QString errorText(const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
