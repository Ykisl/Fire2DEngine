#pragma once

#include <cstddef>
#include <string>

namespace Fire2D::IO::Serialization::Json {

// Ошибка разбора текста (line/column > 0), чтения структуры (path) или файла (source).
struct Error {
    std::string message;
    std::string source;           // файл / URI ассета (LoadFile, Assets::LoadJson); пусто - текст в памяти
    std::string path;             // где в документе: "items[3].count" (чтение структур)
    std::size_t offset = 0;       // байт от начала текста (разбор)
    std::size_t line   = 0;       // 1.. (разбор); 0 - не про позицию в тексте
    std::size_t column = 0;       // 1.., в символах UTF-8

    // "save.json: line 12, column 5: expected ',' or '}'" / "items[3].count: expected integer, got string"
    std::string ToString() const {
        std::string s;
        if (!source.empty()) s = source + ": ";
        if (line > 0) s += "line " + std::to_string(line) + ", column " + std::to_string(column) + ": ";
        else if (!path.empty()) s += path + ": ";
        return s + message;
    }
};

} // namespace Fire2D::IO::Serialization::Json
