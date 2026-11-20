#pragma once

// Описание структур и enum'ов для JSON одной строкой. Ставится ПОСЛЕ определения
// типа в ТОМ ЖЕ пространстве имён (функции находятся через ADL):
//
//   struct Item { std::string id; int count = 1; };
//   FIRE2D_JSON(Item, id, count)                                // ключи = имена полей (+ Naming)
//   FIRE2D_JSON_NAMED(Player, (name, "player_name"), (hp, "HP")) // свои ключи, Naming не трогает
//   enum class Weapon { Sword, Bow, Staff };
//   FIRE2D_JSON_ENUM(Weapon, Sword, Bow, Staff)                 // в файле "Bow", а не 1
//
// Поля - любые типы с ToJson/FromJson: скаляры, строки, std::vector/array/map/
// unordered_map/optional, вложенные FIRE2D_JSON-структуры, Vec2/3/4, Quat, Rect, Color.

#include "Fire2D/IO/Serialization/Json/Serialize.h"

#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace Fire2D::IO::Serialization::Json::detail {

template <class E>
struct EnumName {
    E                value;
    std::string_view name;
};

template <class E>
void WriteEnum(Value& out, E v, std::span<const EnumName<E>> names) {
    for (const auto& n : names)
        if (n.value == v) { out = n.name; return; }
    out = static_cast<std::underlying_type_t<E>>(v);     // значение вне списка - числом, без потерь
}

template <class E>
bool ReadEnum(const Value& in, E& v, std::span<const EnumName<E>> names, std::string_view enumName, ReadContext& ctx) {
    if (in.IsString()) {
        const std::string_view s = in.AsString();
        for (const auto& n : names)
            if (n.name == s) { v = n.value; return true; }
        std::string known;
        for (const auto& n : names) known += (known.empty() ? "" : ", ") + std::string(n.name);
        return ctx.Fail("unknown " + std::string(enumName) + " '" + std::string(s) + "' (expected one of: " + known + ")");
    }
    if (in.IsNumber()) {                                   // число - так WriteEnum пишет значение вне списка
        std::underlying_type_t<E> raw{};
        if (!FromJson(in, raw, ctx)) return false;
        v = static_cast<E>(raw);
        return true;
    }
    return ctx.TypeMismatch("string", in);
}

} // namespace Fire2D::IO::Serialization::Json::detail

// ---- перебор аргументов макроса (C++20 __VA_OPT__, до ~250 элементов) ----

#define FIRE2D_JSON_DETAIL_PARENS ()
#define FIRE2D_JSON_DETAIL_EXPAND(...)  FIRE2D_JSON_DETAIL_EXPAND3(FIRE2D_JSON_DETAIL_EXPAND3(FIRE2D_JSON_DETAIL_EXPAND3(FIRE2D_JSON_DETAIL_EXPAND3(__VA_ARGS__))))
#define FIRE2D_JSON_DETAIL_EXPAND3(...) FIRE2D_JSON_DETAIL_EXPAND2(FIRE2D_JSON_DETAIL_EXPAND2(FIRE2D_JSON_DETAIL_EXPAND2(FIRE2D_JSON_DETAIL_EXPAND2(__VA_ARGS__))))
#define FIRE2D_JSON_DETAIL_EXPAND2(...) FIRE2D_JSON_DETAIL_EXPAND1(FIRE2D_JSON_DETAIL_EXPAND1(FIRE2D_JSON_DETAIL_EXPAND1(FIRE2D_JSON_DETAIL_EXPAND1(__VA_ARGS__))))
#define FIRE2D_JSON_DETAIL_EXPAND1(...) __VA_ARGS__

// m(a) m(b) ...
#define FIRE2D_JSON_DETAIL_EACH(m, ...) __VA_OPT__(FIRE2D_JSON_DETAIL_EXPAND(FIRE2D_JSON_DETAIL_EACH_H(m, __VA_ARGS__)))
#define FIRE2D_JSON_DETAIL_EACH_H(m, a, ...) m(a) __VA_OPT__(FIRE2D_JSON_DETAIL_EACH_A FIRE2D_JSON_DETAIL_PARENS (m, __VA_ARGS__))
#define FIRE2D_JSON_DETAIL_EACH_A() FIRE2D_JSON_DETAIL_EACH_H

// m(a), m(b), ...
#define FIRE2D_JSON_DETAIL_LIST(m, ...) __VA_OPT__(FIRE2D_JSON_DETAIL_EXPAND(FIRE2D_JSON_DETAIL_LIST_H(m, __VA_ARGS__)))
#define FIRE2D_JSON_DETAIL_LIST_H(m, a, ...) m(a) __VA_OPT__(, FIRE2D_JSON_DETAIL_LIST_A FIRE2D_JSON_DETAIL_PARENS (m, __VA_ARGS__))
#define FIRE2D_JSON_DETAIL_LIST_A() FIRE2D_JSON_DETAIL_LIST_H

// m(x, a), m(x, b), ...
#define FIRE2D_JSON_DETAIL_LIST_X(m, x, ...) __VA_OPT__(FIRE2D_JSON_DETAIL_EXPAND(FIRE2D_JSON_DETAIL_LIST_X_H(m, x, __VA_ARGS__)))
#define FIRE2D_JSON_DETAIL_LIST_X_H(m, x, a, ...) m(x, a) __VA_OPT__(, FIRE2D_JSON_DETAIL_LIST_X_A FIRE2D_JSON_DETAIL_PARENS (m, x, __VA_ARGS__))
#define FIRE2D_JSON_DETAIL_LIST_X_A() FIRE2D_JSON_DETAIL_LIST_X_H

#define FIRE2D_JSON_DETAIL_NS ::Fire2D::IO::Serialization::Json

// ---- FIRE2D_JSON ----

#define FIRE2D_JSON_DETAIL_WRITE(f)                                                                  \
    {                                                                                                \
        const FIRE2D_JSON_DETAIL_NS::detail::FieldKey fire2dKey(#f, fire2dOptions.naming);           \
        FIRE2D_JSON_DETAIL_NS::detail::WriteField(fire2dOut, fire2dKey.key, fire2dValue.f, fire2dOptions); \
    }
#define FIRE2D_JSON_DETAIL_READ(f)                                                                   \
    {                                                                                                \
        const FIRE2D_JSON_DETAIL_NS::detail::FieldKey fire2dKey(#f, fire2dCtx.Options().naming);     \
        if (!FIRE2D_JSON_DETAIL_NS::detail::ReadField(fire2dIn, fire2dKey.key, fire2dValue.f, fire2dCtx)) \
            return false;                                                                            \
    }
#define FIRE2D_JSON_DETAIL_NAME(f) std::string_view(#f)

#define FIRE2D_JSON(Type, ...)                                                                       \
    inline void ToJson(FIRE2D_JSON_DETAIL_NS::Value& fire2dOut, const Type& fire2dValue,             \
                       const FIRE2D_JSON_DETAIL_NS::SerializeOptions& fire2dOptions) {               \
        fire2dOut = FIRE2D_JSON_DETAIL_NS::Object{};                                                 \
        FIRE2D_JSON_DETAIL_EACH(FIRE2D_JSON_DETAIL_WRITE, __VA_ARGS__)                               \
    }                                                                                                \
    inline bool FromJson(const FIRE2D_JSON_DETAIL_NS::Value& fire2dIn, Type& fire2dValue,            \
                         FIRE2D_JSON_DETAIL_NS::ReadContext& fire2dCtx) {                            \
        if (!fire2dIn.IsObject()) return fire2dCtx.TypeMismatch("object", fire2dIn);                 \
        FIRE2D_JSON_DETAIL_EACH(FIRE2D_JSON_DETAIL_READ, __VA_ARGS__)                                \
        if (!fire2dCtx.Options().rejectUnknown) return true;                                         \
        static constexpr std::string_view fire2dFields[] = {                                         \
            FIRE2D_JSON_DETAIL_LIST(FIRE2D_JSON_DETAIL_NAME, __VA_ARGS__) };                         \
        return fire2dCtx.CheckUnknownKeys(fire2dIn, fire2dFields, true);                             \
    }

// ---- FIRE2D_JSON_NAMED: (поле, "ключ") ----

#define FIRE2D_JSON_DETAIL_NWRITE(p) FIRE2D_JSON_DETAIL_NWRITE_I p
#define FIRE2D_JSON_DETAIL_NWRITE_I(f, k) \
    { FIRE2D_JSON_DETAIL_NS::detail::WriteField(fire2dOut, std::string_view(k), fire2dValue.f, fire2dOptions); }
#define FIRE2D_JSON_DETAIL_NREAD(p) FIRE2D_JSON_DETAIL_NREAD_I p
#define FIRE2D_JSON_DETAIL_NREAD_I(f, k) \
    { if (!FIRE2D_JSON_DETAIL_NS::detail::ReadField(fire2dIn, std::string_view(k), fire2dValue.f, fire2dCtx)) return false; }
#define FIRE2D_JSON_DETAIL_NNAME(p) FIRE2D_JSON_DETAIL_NNAME_I p
#define FIRE2D_JSON_DETAIL_NNAME_I(f, k) std::string_view(k)

#define FIRE2D_JSON_NAMED(Type, ...)                                                                 \
    inline void ToJson(FIRE2D_JSON_DETAIL_NS::Value& fire2dOut, const Type& fire2dValue,             \
                       const FIRE2D_JSON_DETAIL_NS::SerializeOptions& fire2dOptions) {               \
        fire2dOut = FIRE2D_JSON_DETAIL_NS::Object{};                                                 \
        FIRE2D_JSON_DETAIL_EACH(FIRE2D_JSON_DETAIL_NWRITE, __VA_ARGS__)                              \
    }                                                                                                \
    inline bool FromJson(const FIRE2D_JSON_DETAIL_NS::Value& fire2dIn, Type& fire2dValue,            \
                         FIRE2D_JSON_DETAIL_NS::ReadContext& fire2dCtx) {                            \
        if (!fire2dIn.IsObject()) return fire2dCtx.TypeMismatch("object", fire2dIn);                 \
        FIRE2D_JSON_DETAIL_EACH(FIRE2D_JSON_DETAIL_NREAD, __VA_ARGS__)                               \
        if (!fire2dCtx.Options().rejectUnknown) return true;                                         \
        static constexpr std::string_view fire2dFields[] = {                                         \
            FIRE2D_JSON_DETAIL_LIST(FIRE2D_JSON_DETAIL_NNAME, __VA_ARGS__) };                        \
        return fire2dCtx.CheckUnknownKeys(fire2dIn, fire2dFields, false);                            \
    }

// ---- FIRE2D_JSON_ENUM ----

#define FIRE2D_JSON_DETAIL_ENUM_ENTRY(E, v) FIRE2D_JSON_DETAIL_NS::detail::EnumName<E>{ E::v, #v }

#define FIRE2D_JSON_ENUM(Enum, ...)                                                                  \
    inline std::span<const FIRE2D_JSON_DETAIL_NS::detail::EnumName<Enum>> Fire2DJsonEnumNames(const Enum*) { \
        static constexpr FIRE2D_JSON_DETAIL_NS::detail::EnumName<Enum> fire2dNames[] = {             \
            FIRE2D_JSON_DETAIL_LIST_X(FIRE2D_JSON_DETAIL_ENUM_ENTRY, Enum, __VA_ARGS__) };           \
        return fire2dNames;                                                                          \
    }                                                                                                \
    inline void ToJson(FIRE2D_JSON_DETAIL_NS::Value& fire2dOut, Enum fire2dValue,                    \
                       const FIRE2D_JSON_DETAIL_NS::SerializeOptions&) {                             \
        FIRE2D_JSON_DETAIL_NS::detail::WriteEnum(fire2dOut, fire2dValue,                             \
                                                 Fire2DJsonEnumNames(static_cast<const Enum*>(nullptr))); \
    }                                                                                                \
    inline bool FromJson(const FIRE2D_JSON_DETAIL_NS::Value& fire2dIn, Enum& fire2dValue,            \
                         FIRE2D_JSON_DETAIL_NS::ReadContext& fire2dCtx) {                            \
        return FIRE2D_JSON_DETAIL_NS::detail::ReadEnum(fire2dIn, fire2dValue,                        \
            Fire2DJsonEnumNames(static_cast<const Enum*>(nullptr)), #Enum, fire2dCtx);               \
    }
