#pragma once

// Структуры <-> JSON. Любой тип с ToJson/FromJson (встроенные - Adapters.h, свои -
// FIRE2D_JSON или те же две функции руками):
//
//   std::string text = Json::Serialize(save, { .write = { .indent = 2 } });
//   SaveData loaded;
//   if (auto err = Json::Deserialize(text, loaded))
//       FIRE2D_WARN(err->ToString());          // "items[3].count: expected integer, got string"
//
//   Json::Value v = Json::ToValue(save);       // в дерево - дописать поля, отправить
//   if (auto err = Json::FromValue(resp["player"], player)) ...

#include "Fire2D/IO/Serialization/Json/Adapters.h"
#include "Fire2D/IO/Serialization/Json/DeserializeOptions.h"
#include "Fire2D/IO/Serialization/Json/Parse.h"
#include "Fire2D/IO/Serialization/Json/ReadContext.h"
#include "Fire2D/IO/Serialization/Json/SerializeOptions.h"
#include "Fire2D/IO/Serialization/Json/Value.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Fire2D::IO::Serialization::Json {

template <class T>
Value ToValue(const T& object, const SerializeOptions& options = {}) {
    Value out;
    ToJson(out, object, options);
    return out;
}

template <class T>
std::string Serialize(const T& object, const SerializeOptions& options = {}) {
    return ToValue(object, options).Dump(options.write);
}

// Пусто - прочитано. Иначе - первая ошибка с путём в документе; поля, прочитанные
// до неё, уже записаны, остальные - как были.
template <class T>
std::optional<Error> FromValue(const Value& in, T& object, const DeserializeOptions& options = {}) {
    ReadContext ctx(options);
    if (FromJson(in, object, ctx)) return std::nullopt;
    if (ctx.HasError()) return ctx.TakeError();
    Error e;
    e.message = "could not read the value";
    return e;
}

template <class T>
std::optional<Error> Deserialize(std::string_view text, T& object, const DeserializeOptions& options = {}) {
    ParseResult r = Parse(text, options.parse);
    if (!r) return std::move(r.error);
    return FromValue(r.value, object, options);
}

// ---- поля структур (FIRE2D_JSON) ----

namespace detail {

template <class M>
void WriteField(Value& out, std::string_view key, const M& member, const SerializeOptions& o) {
    if constexpr (kIsOptional<M>) {
        if (!member) {
            if (o.writeNulls) out.Set(key, nullptr);
            return;
        }
    }
    ToJson(out[key], member, o);
}

template <class M>
bool ReadField(const Value& in, std::string_view key, M& member, ReadContext& ctx) {
    const Value* field = in.Find(key);
    if (!field) {
        if (ctx.Options().requireAll && !kIsOptional<M>)
            return ctx.Fail("missing field '" + std::string(key) + "'");
        return true;                                   // нет поля - остаётся значение по умолчанию
    }
    ctx.PushKey(key);
    const bool ok = FromJson(*field, member, ctx);
    ctx.Pop();
    return ok;
}

// Ключ поля по политике имён: AsIs - без аллокации.
struct FieldKey {
    std::string      storage;
    std::string_view key;
    FieldKey(const FieldKey&)            = delete;   // key смотрит в собственный storage
    FieldKey& operator=(const FieldKey&) = delete;
    FieldKey(std::string_view name, Naming naming) {
        if (naming == Naming::AsIs) { key = name; return; }
        storage = ApplyNaming(name, naming);
        key = storage;
    }
};

} // namespace detail

} // namespace Fire2D::IO::Serialization::Json
