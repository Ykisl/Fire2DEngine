#pragma once

// Встроенные ToJson / FromJson: скаляры, строки, enum, std-контейнеры, типы движка.
// Свой тип подключается теми же двумя функциями в ЕГО пространстве имён
// (FIRE2D_JSON генерирует их сам):
//   void ToJson(Json::Value& out, const T& v, const Json::SerializeOptions& options);
//   bool FromJson(const Json::Value& in, T& v, Json::ReadContext& ctx);
// Вызовы идут через ADL с аргументами наших типов (Value, ReadContext), поэтому
// порядок объявлений и #include не важен.

#include "Fire2D/IO/Serialization/Json/ReadContext.h"
#include "Fire2D/IO/Serialization/Json/SerializeOptions.h"
#include "Fire2D/IO/Serialization/Json/Value.h"

#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

namespace detail {

template <class T> inline constexpr bool kIsOptional = false;
template <class T> inline constexpr bool kIsOptional<std::optional<T>> = true;

template <class T>
inline constexpr bool kIsJsonInteger =
    std::is_integral_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, char> &&
    !std::is_same_v<T, wchar_t> && !std::is_same_v<T, char8_t> &&
    !std::is_same_v<T, char16_t> && !std::is_same_v<T, char32_t>;

// Число в целое типа I без потерь: целое в диапазоне или дробное, точно равное целому.
template <class I>
bool ToInteger(const Value& in, I& out) {
    using L = std::numeric_limits<I>;
    if (in.IsInteger()) {
        if constexpr (std::is_signed_v<I>) {
            const int64_t v = in.AsInt(L::max());
            if (v != in.AsInt(L::min())) return false;          // хранится как uint64 > INT64_MAX
            if (v < int64_t(L::min()) || v > int64_t(L::max())) return false;
            out = I(v);
        } else {
            const uint64_t v = in.AsUInt(L::max());
            if (v != in.AsUInt(0)) return false;                // отрицательное
            if (v > uint64_t(L::max())) return false;
            out = I(v);
        }
        return true;
    }
    if (!in.IsNumber()) return false;
    const double d = in.AsDouble();
    if (!std::isfinite(d) || d != std::floor(d)) return false;
    if (d < double(L::min()) || d >= double(L::max()) + 1.0) return false;
    out = I(d);
    return true;
}

} // namespace detail

// ---- скаляры ----

inline void ToJson(Value& out, bool v, const SerializeOptions&) { out = v; }
inline bool FromJson(const Value& in, bool& v, ReadContext& ctx) {
    if (!in.IsBool()) return ctx.TypeMismatch("boolean", in);
    v = in.AsBool();
    return true;
}

template <class I> requires detail::kIsJsonInteger<I>
void ToJson(Value& out, I v, const SerializeOptions&) { out = v; }
template <class I> requires detail::kIsJsonInteger<I>
bool FromJson(const Value& in, I& v, ReadContext& ctx) {
    if (!in.IsNumber()) return ctx.TypeMismatch("integer", in);
    if (!detail::ToInteger(in, v))
        return ctx.Fail("number " + in.Dump() + " does not fit an integer from " +
                        std::to_string(std::numeric_limits<I>::min()) + " to " +
                        std::to_string(std::numeric_limits<I>::max()));
    return true;
}

template <class F> requires std::is_floating_point_v<F>
void ToJson(Value& out, F v, const SerializeOptions&) { out = double(v); }
template <class F> requires std::is_floating_point_v<F>
bool FromJson(const Value& in, F& v, ReadContext& ctx) {
    if (!in.IsNumber()) return ctx.TypeMismatch("number", in);
    v = F(in.AsDouble());
    return true;
}

inline void ToJson(Value& out, const std::string& v, const SerializeOptions&) { out = v; }
inline bool FromJson(const Value& in, std::string& v, ReadContext& ctx) {
    if (!in.IsString()) return ctx.TypeMismatch("string", in);
    v = std::string(in.AsString());
    return true;
}

inline void ToJson(Value& out, const Value& v, const SerializeOptions&) { out = v; }
inline bool FromJson(const Value& in, Value& v, ReadContext&) { v = in; return true; }

// enum без FIRE2D_JSON_ENUM - числом (базовый целый тип). С макросом - именем.
template <class E> requires std::is_enum_v<E>
void ToJson(Value& out, E v, const SerializeOptions&) { out = static_cast<std::underlying_type_t<E>>(v); }
template <class E> requires std::is_enum_v<E>
bool FromJson(const Value& in, E& v, ReadContext& ctx) {
    std::underlying_type_t<E> raw{};
    if (!FromJson(in, raw, ctx)) return false;
    v = static_cast<E>(raw);
    return true;
}

// ---- контейнеры ----

template <class T>
void ToJson(Value& out, const std::vector<T>& v, const SerializeOptions& o) {
    out = Array{};
    for (const auto& e : v) ToJson(out.Push(nullptr), static_cast<const T&>(e), o);
}
template <class T>
bool FromJson(const Value& in, std::vector<T>& v, ReadContext& ctx) {
    if (!in.IsArray()) return ctx.TypeMismatch("array", in);
    v.clear();
    v.resize(in.Size());
    for (std::size_t i = 0; i < in.Size(); ++i) {
        ctx.PushIndex(i);
        bool ok;
        if constexpr (std::is_same_v<T, bool>) {   // vector<bool>: элемент - не bool&
            bool b = false;
            ok = FromJson(in[i], b, ctx);
            v[i] = b;
        } else {
            ok = FromJson(in[i], v[i], ctx);
        }
        if (!ok) return false;
        ctx.Pop();
    }
    return true;
}

template <class T, std::size_t N>
void ToJson(Value& out, const std::array<T, N>& v, const SerializeOptions& o) {
    out = Array{};
    for (const auto& e : v) ToJson(out.Push(nullptr), e, o);
}
template <class T, std::size_t N>
bool FromJson(const Value& in, std::array<T, N>& v, ReadContext& ctx) {
    if (!in.IsArray()) return ctx.TypeMismatch("array", in);
    if (in.Size() != N)
        return ctx.Fail("expected an array of " + std::to_string(N) + " elements, got " + std::to_string(in.Size()));
    for (std::size_t i = 0; i < N; ++i) {
        ctx.PushIndex(i);
        if (!FromJson(in[i], v[i], ctx)) return false;
        ctx.Pop();
    }
    return true;
}

template <class T>
void ToJson(Value& out, const std::optional<T>& v, const SerializeOptions& o) {
    if (v) ToJson(out, *v, o);
    else   out = nullptr;
}
template <class T>
bool FromJson(const Value& in, std::optional<T>& v, ReadContext& ctx) {
    if (in.IsNull()) { v.reset(); return true; }
    T t{};
    if (!FromJson(in, t, ctx)) return false;
    v = std::move(t);
    return true;
}

namespace detail {

// Ключ словаря: строка как есть, целое - текстом ("42"). Прочие ключи - static_assert.
template <class K>
std::string KeyToString(const K& k) {
    if constexpr (std::is_convertible_v<const K&, std::string_view>) {
        return std::string(std::string_view(k));
    } else {
        static_assert(kIsJsonInteger<K>, "JSON object keys: std::string or an integer type");
        char buf[24];
        const auto r = std::to_chars(buf, buf + sizeof buf, k);
        return std::string(buf, r.ptr);
    }
}
template <class K>
bool KeyFromString(std::string_view s, K& k) {
    if constexpr (std::is_same_v<K, std::string>) {
        k = std::string(s);
        return true;
    } else {
        static_assert(kIsJsonInteger<K>, "JSON object keys: std::string or an integer type");
        const auto r = std::from_chars(s.data(), s.data() + s.size(), k);
        return r.ec == std::errc() && r.ptr == s.data() + s.size();
    }
}

template <class Map>
void WriteMap(Value& out, const Map& m, const SerializeOptions& o) {
    out = Object{};
    for (const auto& [k, v] : m) ToJson(out[KeyToString(k)], v, o);
}
template <class Map>
bool ReadMap(const Value& in, Map& m, ReadContext& ctx) {
    if (!in.IsObject()) return ctx.TypeMismatch("object", in);
    m.clear();
    for (const auto& member : in.Items()) {
        typename Map::key_type key{};
        if (!KeyFromString(member.key, key)) return ctx.Fail("bad object key '" + member.key + "'");
        ctx.PushKey(member.key);
        if (!FromJson(member.value, m[key], ctx)) return false;
        ctx.Pop();
    }
    return true;
}

} // namespace detail

template <class K, class T, class C, class A>
void ToJson(Value& out, const std::map<K, T, C, A>& m, const SerializeOptions& o) { detail::WriteMap(out, m, o); }
template <class K, class T, class C, class A>
bool FromJson(const Value& in, std::map<K, T, C, A>& m, ReadContext& ctx) { return detail::ReadMap(in, m, ctx); }
template <class K, class T, class H, class E, class A>
void ToJson(Value& out, const std::unordered_map<K, T, H, E, A>& m, const SerializeOptions& o) { detail::WriteMap(out, m, o); }
template <class K, class T, class H, class E, class A>
bool FromJson(const Value& in, std::unordered_map<K, T, H, E, A>& m, ReadContext& ctx) { return detail::ReadMap(in, m, ctx); }

// ---- типы движка: массивами (Color при чтении - ещё и "#RRGGBB" / "#RRGGBBAA") ----

inline void ToJson(Value& out, Math::Vec2 v, const SerializeOptions&) { out = v; }
inline void ToJson(Value& out, Math::Vec3 v, const SerializeOptions&) { out = v; }
inline void ToJson(Value& out, Math::Vec4 v, const SerializeOptions&) { out = v; }
inline void ToJson(Value& out, Math::Quat q, const SerializeOptions&) { out = q; }
inline void ToJson(Value& out, Math::Rect r, const SerializeOptions&) { out = r; }
inline void ToJson(Value& out, Color c, const SerializeOptions&)      { out = c; }
bool FromJson(const Value& in, Math::Vec2& v, ReadContext& ctx);
bool FromJson(const Value& in, Math::Vec3& v, ReadContext& ctx);
bool FromJson(const Value& in, Math::Vec4& v, ReadContext& ctx);
bool FromJson(const Value& in, Math::Quat& q, ReadContext& ctx);
bool FromJson(const Value& in, Math::Rect& r, ReadContext& ctx);
bool FromJson(const Value& in, Color& c, ReadContext& ctx);

} // namespace Fire2D::IO::Serialization::Json
