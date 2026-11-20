// Value::Dump: компактно или с отступом, ключи в порядке добавления (или по
// алфавиту), числа - кратчайшей записью, которая читается обратно в то же число.
// Вывод - всегда корректный JSON: неверный UTF-8 в строке, собранной игрой,
// заменяется на U+FFFD, NaN/бесконечность пишутся как null.

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

namespace {

// Декод одного символа UTF-8 с p; неверная последовательность - U+FFFD и 1 байт.
uint32_t DecodeUtf8(const unsigned char*& p, const unsigned char* end) {
    const unsigned char c = *p;
    auto cont = [&](int i, unsigned char lo = 0x80, unsigned char hi = 0xBF) {
        return p + i < end && p[i] >= lo && p[i] <= hi;
    };
    uint32_t cp = 0xFFFD;
    int      n  = 1;
    if (c < 0x80) { cp = c; }
    else if (c >= 0xC2 && c <= 0xDF && cont(1)) { cp = ((c & 0x1Fu) << 6) | (p[1] & 0x3Fu); n = 2; }
    else if (c >= 0xE0 && c <= 0xEF &&
             cont(1, c == 0xE0 ? 0xA0 : 0x80, c == 0xED ? 0x9F : 0xBF) && cont(2)) {
        cp = ((c & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu); n = 3;
    } else if (c >= 0xF0 && c <= 0xF4 &&
               cont(1, c == 0xF0 ? 0x90 : 0x80, c == 0xF4 ? 0x8F : 0xBF) && cont(2) && cont(3)) {
        cp = ((c & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu); n = 4;
    }
    p += n;
    return cp;
}

void AppendHex4(std::string& out, uint32_t v) {
    static const char* kHex = "0123456789abcdef";
    out += "\\u";
    for (int s = 12; s >= 0; s -= 4) out += kHex[(v >> s) & 0xF];
}

void WriteString(std::string& out, std::string_view s, bool escapeUnicode) {
    out += '"';
    const auto* p   = reinterpret_cast<const unsigned char*>(s.data());
    const auto* end = p + s.size();
    while (p < end) {
        const unsigned char c = *p;
        if (c >= 0x20 && c < 0x80 && c != '"' && c != '\\') {
            const auto* run = p;
            while (p < end && *p >= 0x20 && *p < 0x80 && *p != '"' && *p != '\\') ++p;
            out.append(reinterpret_cast<const char*>(run), std::size_t(p - run));
            continue;
        }
        if (c < 0x80) {
            ++p;
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b";  break;
                case '\f': out += "\\f";  break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:   AppendHex4(out, c); break;
            }
            continue;
        }
        const auto*    seq = p;
        const uint32_t cp  = DecodeUtf8(p, end);
        const bool     bad = cp == 0xFFFD && !(p - seq == 3 && seq[0] == 0xEF && seq[1] == 0xBF && seq[2] == 0xBD);
        if (escapeUnicode) {
            if (cp >= 0x10000) {
                AppendHex4(out, 0xD800 + ((cp - 0x10000) >> 10));
                AppendHex4(out, 0xDC00 + ((cp - 0x10000) & 0x3FF));
            } else {
                AppendHex4(out, cp);
            }
        } else if (bad) {
            out += "\xEF\xBF\xBD";                             // U+FFFD вместо битого байта
        } else {
            out.append(reinterpret_cast<const char*>(seq), std::size_t(p - seq));
        }
    }
    out += '"';
}

class Writer {
public:
    Writer(std::string& out, const WriteOptions& o) : m_Out(out), m_O(o) {}

    void Write(const Value& v, int depth) {
        switch (v.GetType()) {
            case Type::Null:   m_Out += "null"; break;
            case Type::Bool:   m_Out += v.AsBool() ? "true" : "false"; break;
            case Type::Number: WriteNumber(v); break;
            case Type::String: WriteString(m_Out, v.AsString(), m_O.escapeUnicode); break;
            case Type::Array:  WriteArray(v, depth); break;
            case Type::Object: WriteObject(v, depth); break;
        }
    }

private:
    std::string&        m_Out;
    const WriteOptions& m_O;

    bool Pretty() const { return m_O.indent >= 0; }

    void NewLine(int depth) {
        m_Out += '\n';
        m_Out.append(std::size_t(std::max(0, m_O.indent) * depth), ' ');
    }

    void WriteNumber(const Value& v) {
        char buf[32];
        if (v.IsInteger()) {
            const auto r = v.AsUInt(1) == v.AsUInt(2) && v.AsInt(1) != v.AsInt(2)
                         ? std::to_chars(buf, buf + sizeof buf, v.AsUInt())   // > INT64_MAX
                         : std::to_chars(buf, buf + sizeof buf, v.AsInt());
            m_Out.append(buf, r.ptr);
            return;
        }
        const double d = v.AsDouble();
        if (!std::isfinite(d)) { m_Out += "null"; return; }
        const auto r = std::to_chars(buf, buf + sizeof buf, d);     // кратчайшая обратимая запись
        const std::string_view s(buf, std::size_t(r.ptr - buf));
        m_Out += s;
        if (s.find_first_of(".eE") == std::string_view::npos) m_Out += ".0";   // остаётся дробным
    }

    void WriteArray(const Value& v, int depth) {
        const auto items = v.Elements();
        if (items.empty()) { m_Out += "[]"; return; }
        const bool inlineRow = !Pretty() || (m_O.inlineScalarArrays &&
            std::none_of(items.begin(), items.end(), [](const Value& e) { return e.IsArray() || e.IsObject(); }));
        m_Out += '[';
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i) m_Out += (Pretty() && inlineRow) ? ", " : ",";
            if (!inlineRow) NewLine(depth + 1);
            Write(items[i], depth + 1);
        }
        if (!inlineRow) NewLine(depth);
        m_Out += ']';
    }

    void WriteObject(const Value& v, int depth) {
        const auto members = v.Items();
        if (members.empty()) { m_Out += "{}"; return; }
        std::vector<const Member*> order;
        order.reserve(members.size());
        for (const Member& m : members) order.push_back(&m);
        if (m_O.sortKeys)
            std::sort(order.begin(), order.end(), [](const Member* a, const Member* b) { return a->key < b->key; });
        m_Out += '{';
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (i) m_Out += ',';
            if (Pretty()) NewLine(depth + 1);
            WriteString(m_Out, order[i]->key, m_O.escapeUnicode);
            m_Out += Pretty() ? ": " : ":";
            Write(order[i]->value, depth + 1);
        }
        if (Pretty()) NewLine(depth);
        m_Out += '}';
    }
};

} // namespace

std::string Value::Dump(const WriteOptions& options) const {
    std::string out;
    Writer(out, options).Write(*this, 0);
    return out;
}

} // namespace Fire2D::IO::Serialization::Json
