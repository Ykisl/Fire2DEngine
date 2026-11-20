// ReadContext (путь и первая ошибка чтения структуры) + чтение типов движка.

#include "Fire2D/IO/Serialization/Json/ReadContext.h"
#include "Fire2D/IO/Serialization/Json/Adapters.h"

#include <algorithm>
#include <charconv>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

namespace {

bool IsIdentifier(std::string_view s) {
    if (s.empty() || (s[0] >= '0' && s[0] <= '9')) return false;
    return std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    });
}

// [a, b, ...] ровно из n чисел.
bool ReadFloats(const Value& in, float* out, std::size_t n, const char* shape, ReadContext& ctx) {
    if (!in.IsArray() || in.Size() != n) return ctx.Fail(std::string("expected ") + shape + ", got " +
        (in.IsArray() ? "an array of " + std::to_string(in.Size()) : std::string(TypeName(in.GetType()))));
    for (std::size_t i = 0; i < n; ++i) {
        if (!in[i].IsNumber()) {
            ctx.PushIndex(i);
            return ctx.TypeMismatch("number", in[i]);
        }
        out[i] = in[i].AsFloat();
    }
    return true;
}

} // namespace

std::string ReadContext::Path() const {
    std::string s;
    for (const Segment& seg : m_Path) {
        if (!seg.isKey) {
            s += '[' + std::to_string(seg.index) + ']';
        } else if (IsIdentifier(seg.key)) {
            if (!s.empty()) s += '.';
            s += seg.key;
        } else {
            s += "[" + Value(seg.key).Dump() + "]";
        }
    }
    return s;
}

bool ReadContext::Fail(std::string message) {
    if (!m_Error) {
        Error e;
        e.message = std::move(message);
        e.path    = Path();
        m_Error   = std::move(e);
    }
    return false;
}

bool ReadContext::TypeMismatch(std::string_view expected, const Value& got) {
    std::string what = got.IsNumber() && !got.IsInteger() ? "fractional number" : TypeName(got.GetType());
    if (got.IsInteger()) what = "integer";
    return Fail("expected " + std::string(expected) + ", got " + what);
}

bool ReadContext::CheckUnknownKeys(const Value& object, std::span<const std::string_view> fieldNames, bool applyNaming) {
    std::vector<std::string> keys;
    keys.reserve(fieldNames.size());
    for (const std::string_view f : fieldNames)
        keys.push_back(applyNaming ? ApplyNaming(f, m_Options.naming) : std::string(f));
    for (const Member& m : object.Items()) {
        if (std::find(keys.begin(), keys.end(), m.key) == keys.end()) {
            PushKey(m.key);
            return Fail("unknown key '" + m.key + "'");
        }
    }
    return true;
}

// ---- типы движка ----

bool FromJson(const Value& in, Math::Vec2& v, ReadContext& ctx) {
    float f[2];
    if (!ReadFloats(in, f, 2, "[x, y]", ctx)) return false;
    v = { f[0], f[1] };
    return true;
}

bool FromJson(const Value& in, Math::Vec3& v, ReadContext& ctx) {
    float f[3];
    if (!ReadFloats(in, f, 3, "[x, y, z]", ctx)) return false;
    v = { f[0], f[1], f[2] };
    return true;
}

bool FromJson(const Value& in, Math::Vec4& v, ReadContext& ctx) {
    float f[4];
    if (!ReadFloats(in, f, 4, "[x, y, z, w]", ctx)) return false;
    v = { f[0], f[1], f[2], f[3] };
    return true;
}

bool FromJson(const Value& in, Math::Quat& q, ReadContext& ctx) {
    float f[4];
    if (!ReadFloats(in, f, 4, "[x, y, z, w]", ctx)) return false;
    q.x = f[0]; q.y = f[1]; q.z = f[2]; q.w = f[3];
    return true;
}

bool FromJson(const Value& in, Math::Rect& r, ReadContext& ctx) {
    float f[4];
    if (!ReadFloats(in, f, 4, "[x, y, width, height]", ctx)) return false;
    r = { f[0], f[1], f[2], f[3] };
    return true;
}

bool FromJson(const Value& in, Color& c, ReadContext& ctx) {
    if (in.IsString()) {                                  // "#RRGGBB" / "#RRGGBBAA"
        std::string_view s = in.AsString();
        if (!s.empty() && s[0] == '#') s.remove_prefix(1);
        uint32_t v = 0;
        const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 16);
        if ((s.size() != 6 && s.size() != 8) || r.ec != std::errc() || r.ptr != s.data() + s.size())
            return ctx.Fail("expected a color \"#RRGGBB\" / \"#RRGGBBAA\" or [r, g, b, a], got \"" +
                            std::string(in.AsString()) + "\"");
        c = s.size() == 6 ? Color::Hex(v, 1.0f) : Color::Hex(v);
        return true;
    }
    float f[4];
    if (!ReadFloats(in, f, 4, "[r, g, b, a] or \"#RRGGBBAA\"", ctx)) return false;
    c = { f[0], f[1], f[2], f[3] };
    return true;
}

} // namespace Fire2D::IO::Serialization::Json
