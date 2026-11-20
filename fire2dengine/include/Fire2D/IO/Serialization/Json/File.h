#pragma once

#include "Fire2D/IO/Serialization/Json/ParseOptions.h"
#include "Fire2D/IO/Serialization/Json/ParseResult.h"
#include "Fire2D/IO/Serialization/Json/SaveOptions.h"
#include "Fire2D/IO/Serialization/Json/Value.h"

#include <string>

namespace Fire2D::IO::Serialization::Json {

// Записать документ в файл. Атомарно (по умолчанию): пишется <path>.tmp, затем
// заменяет <path> - выключенная посреди записи игра не оставит битый сейв.
// compress - кадр LZ4 (.lz4). false - не записалось, причина в *error.
//   Json::SaveFile(Platform::PersistentDataPath() + "/save.json", Json::ToValue(save));
bool SaveFile(const std::string& path, const Value& document, const SaveOptions& options = {},
              std::string* error = nullptr);

// Прочитать и разобрать файл; сжатый SaveFile'ом (кадр LZ4) распаковывается сам.
// Ошибка чтения файла - тоже в r.error (без номера строки).
ParseResult LoadFile(const std::string& path, const ParseOptions& options = {});

} // namespace Fire2D::IO::Serialization::Json
