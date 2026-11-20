#pragma once

// JSON движка (Fire2D::IO::Serialization::Json): дерево Value, строгий и JSONC-
// разбор, вывод, JSON Pointer / Merge Patch, структуры одной строкой, файлы.
//
//   #include <Fire2D/IO/Serialization/Json.h>
//   namespace Json = Fire2D::IO::Serialization::Json;
//
//   Json::ParseResult r = Json::Parse(text);
//   if (!r) FIRE2D_WARN(r.error.ToString());
//   int rank = r.value["data"]["rank"].AsInt();
//
//   Json::Value req = Json::Object{ { "score", 1200 }, { "tags", Json::Array{ "pvp" } } };
//   std::string body = req.Dump();
//
//   struct Save { std::string name; int level = 1; };
//   FIRE2D_JSON(Save, name, level)
//   std::string text = Json::Serialize(save);
//   if (auto err = Json::Deserialize(text, save)) FIRE2D_WARN(err->ToString());

#include "Fire2D/IO/Serialization/Json/Array.h"
#include "Fire2D/IO/Serialization/Json/File.h"
#include "Fire2D/IO/Serialization/Json/Macros.h"
#include "Fire2D/IO/Serialization/Json/Object.h"
#include "Fire2D/IO/Serialization/Json/Parse.h"
#include "Fire2D/IO/Serialization/Json/Serialize.h"
#include "Fire2D/IO/Serialization/Json/Value.h"
