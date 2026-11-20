#pragma once

#include "Fire2D/IO/Serialization/Json/WriteOptions.h"

namespace Fire2D::IO::Serialization::Json {

// Как SaveFile пишет документ на диск.
struct SaveOptions {
    WriteOptions write;              // формат текста (по умолчанию компактно)
    bool         compress = false;   // кадр LZ4 (.lz4) через IO::Compression; LoadFile узнаёт сам
    bool         atomic   = true;    // через временный файл + замена: сбой посреди записи не портит старый файл
};

} // namespace Fire2D::IO::Serialization::Json
