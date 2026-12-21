#pragma once

#include <string>
#include <vector>
#include <cstddef>
#include <limits>

namespace fileio {

// Читает файл целиком в бинарном режиме; проверяет размер и полноту чтения.
std::vector<unsigned char> readFile(const std::string& fileName,
    std::size_t limit = std::numeric_limits<std::size_t>::max());

// Публикация нового файла без замены существующего. В Linux права 0600.
void writeNew(const std::string& fileName, const std::vector<unsigned char>& data);
void requireNew(const std::string& fileName);

// Записывает файл через временный файл и атомарную замену целевого файла.
void writeFile(const std::string& fileName, const std::vector<unsigned char>& data);

// Сравнивает пути с учётом нормализации и идентичности существующих файлов.
bool sameFilePath(const std::string& first, const std::string& second);

} // namespace fileio
