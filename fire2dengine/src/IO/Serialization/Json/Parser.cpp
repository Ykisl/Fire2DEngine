// Разбор JSON (RFC 8259) без рекурсии: явный стек открытых массивов/объектов,
// поэтому глубокая вложенность во вражеском вводе не роняет стек, а лимит
// глубины (ParseOptions::maxDepth) - просто счётчик.
//
// Строго по умолчанию: без ведущих нулей, NaN/Infinity, '+', висячих запятых,
// комментариев и управляющих символов в строках; UTF-8 проверяется, \u-суррогаты
// только парами. JSONC (ParseOptions::Jsonc) добавляет // /* */ и висячие запятые.

#include "Fire2D/IO/Serialization/Json/Parse.h"
#include "ObjectData.h"
#include "../../ParseFloating.h"

#include <algorithm>
#include <charconv>
#include <string>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

namespace {

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// Длина корректной UTF-8 последовательности с p (первый байт >= 0x80); 0 - некорректна
// (лишний продолжающий байт, overlong, суррогаты, > U+10FFFF, обрыв).
std::size_t Utf8Length(const char* p, const char* end) {
    const auto b = [&](std::size_t i) { return uint8_t(p[i]); };
    const auto cont = [&](std::size_t i, uint8_t lo = 0x80, uint8_t hi = 0xBF) {
        return p + i < end && b(i) >= lo && b(i) <= hi;
    };
    const uint8_t c = b(0);
    if (c >= 0xC2 && c <= 0xDF) return cont(1) ? 2 : 0;
    if (c == 0xE0)              return cont(1, 0xA0) && cont(2) ? 3 : 0;
    if (c >= 0xE1 && c <= 0xEC) return cont(1) && cont(2) ? 3 : 0;
    if (c == 0xED)              return cont(1, 0x80, 0x9F) && cont(2) ? 3 : 0;   // без суррогатов
    if (c >= 0xEE && c <= 0xEF) return cont(1) && cont(2) ? 3 : 0;
    if (c == 0xF0)              return cont(1, 0x90) && cont(2) && cont(3) ? 4 : 0;
    if (c >= 0xF1 && c <= 0xF3) return cont(1) && cont(2) && cont(3) ? 4 : 0;
    if (c == 0xF4)              return cont(1, 0x80, 0x8F) && cont(2) && cont(3) ? 4 : 0;
    return 0;
}

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

class Parser {
public:
    Parser(std::string_view text, const ParseOptions& options)
        : m_Begin(text.data()), m_Pos(text.data()), m_End(text.data() + text.size()),
          m_Options(options), m_MaxDepth(std::clamp(options.maxDepth, 1, 4096)) {}

    ParseResult Run() {
        ParseResult r;
        if (m_End - m_Pos >= 3 && uint8_t(m_Pos[0]) == 0xEF && uint8_t(m_Pos[1]) == 0xBB && uint8_t(m_Pos[2]) == 0xBF) {
            m_Pos += 3;                                            // BOM
            m_TextStart = m_Pos;
        }
        if (SkipWhitespace() && m_Pos == m_End) Fail("empty input");
        if (!m_Failed) ParseDocument(r.value);
        if (m_Failed) {
            r.value = Value();
            r.error = m_Error;
            FillPosition(r.error);
            return r;
        }
        r.ok = true;
        return r;
    }

private:
    struct Frame {
        Value* value;
        bool   isObject;
    };

    const char*  m_Begin;
    const char*  m_Pos;
    const char*  m_End;
    const char*  m_TextStart = m_Begin;
    ParseOptions m_Options;
    int          m_MaxDepth;
    bool         m_Failed = false;
    Error        m_Error;

    bool Fail(std::string message, const char* at = nullptr) {
        if (!m_Failed) {
            m_Failed = true;
            m_Error.message = std::move(message);
            m_Error.offset  = std::size_t((at ? at : m_Pos) - m_Begin);
        }
        return false;
    }

    // Строка и столбец (в символах UTF-8, с 1) по смещению ошибки.
    void FillPosition(Error& e) const {
        std::size_t line = 1, column = 1;
        const char* stop = m_Begin + std::min<std::size_t>(e.offset, std::size_t(m_End - m_Begin));
        for (const char* p = m_TextStart; p < stop; ++p) {
            if (*p == '\n') { ++line; column = 1; }
            else if ((uint8_t(*p) & 0xC0) != 0x80) ++column;
        }
        e.line   = line;
        e.column = column;
    }

    bool SkipWhitespace() {
        for (;;) {
            while (m_Pos < m_End && (*m_Pos == ' ' || *m_Pos == '\t' || *m_Pos == '\n' || *m_Pos == '\r')) ++m_Pos;
            if (m_Pos == m_End || *m_Pos != '/') return true;
            if (!m_Options.allowComments) return Fail("comments are not allowed (ParseOptions::allowComments)");
            if (m_End - m_Pos >= 2 && m_Pos[1] == '/') {
                while (m_Pos < m_End && *m_Pos != '\n') ++m_Pos;
            } else if (m_End - m_Pos >= 2 && m_Pos[1] == '*') {
                const std::string_view rest(m_Pos + 2, std::size_t(m_End - m_Pos - 2));
                const std::size_t close = rest.find("*/");
                if (close == std::string_view::npos) return Fail("unterminated /* comment");
                m_Pos += 2 + close + 2;
            } else {
                return Fail("unexpected '/'");
            }
        }
    }

    void ParseDocument(Value& root) {
        std::vector<Frame> stack;
        Value* slot      = &root;
        bool   needValue = true;

        for (;;) {
            if (needValue) {
                if (!SkipWhitespace()) return;
                if (m_Pos == m_End) { Fail("unexpected end of input, expected a value"); return; }
                const char c = *m_Pos;
                if (c == '{' || c == '[') {
                    if (int(stack.size()) >= m_MaxDepth) {
                        Fail("nesting is deeper than " + std::to_string(m_MaxDepth) + " levels (ParseOptions::maxDepth)");
                        return;
                    }
                    ++m_Pos;
                    const bool isObject = c == '{';
                    if (isObject) *slot = Object{};
                    else          *slot = Array{};
                    stack.push_back({ slot, isObject });
                    if (!SkipWhitespace()) return;
                    if (m_Pos < m_End && *m_Pos == (isObject ? '}' : ']')) {    // пустой контейнер
                        ++m_Pos;
                        stack.pop_back();
                        needValue = false;
                        continue;
                    }
                    if (!OpenElement(stack.back(), slot)) return;
                    continue;
                }
                if (!ParseScalar(*slot)) return;
                needValue = false;
            }

            // Значение закончено: дальше ',' или закрывающая скобка.
            if (stack.empty()) break;
            const Frame frame  = stack.back();
            const char  closer = frame.isObject ? '}' : ']';
            if (!SkipWhitespace()) return;
            if (m_Pos == m_End) {
                Fail(std::string("unexpected end of input, expected ',' or '") + closer + "'");
                return;
            }
            const char* at = m_Pos;
            const char  c  = *m_Pos++;
            if (c == closer) { stack.pop_back(); continue; }
            if (c != ',') {
                Fail(frame.isObject ? "expected ',' or '}' after an object member"
                                    : "expected ',' or ']' after an array element", at);
                return;
            }
            if (!SkipWhitespace()) return;
            if (m_Pos < m_End && *m_Pos == closer) {
                if (!m_Options.allowTrailingCommas) {
                    Fail(std::string("trailing comma before '") + closer + "' (ParseOptions::allowTrailingCommas)", at);
                    return;
                }
                ++m_Pos;
                stack.pop_back();
                continue;
            }
            if (!OpenElement(frame, slot)) return;
            needValue = true;
        }

        if (!SkipWhitespace()) return;
        if (m_Pos != m_End) Fail("unexpected data after the JSON value");
    }

    // Следующий элемент контейнера: у массива - новый null, у объекта - "ключ":.
    bool OpenElement(const Frame& frame, Value*& slot) {
        if (!frame.isObject) {
            slot = &frame.value->Push(nullptr);
            return true;
        }
        if (m_Pos == m_End || *m_Pos != '"') return Fail("expected a string key");
        const char* keyAt = m_Pos;
        std::string key;
        if (!ParseString(key)) return false;
        if (!SkipWhitespace()) return false;
        if (m_Pos == m_End || *m_Pos != ':') return Fail("expected ':' after the object key");
        ++m_Pos;
        Value::ObjectData& object = *frame.value->m_.o;        // frame.value - объект (открыт выше)
        const std::size_t  i      = object.Find(key);
        if (i != Value::ObjectData::npos) {
            if (m_Options.duplicateKeys == DuplicateKeys::Error)
                return Fail("duplicate key '" + key + "'", keyAt);
            object.members[i].value = Value();
            slot = &object.members[i].value;
        } else {
            slot = &object.Append(std::move(key));               // без второго поиска и копии ключа
        }
        return true;
    }

    bool ParseScalar(Value& out) {
        const char c = *m_Pos;
        if (c == '"') {
            std::string s;
            if (!ParseString(s)) return false;
            out = std::move(s);
            return true;
        }
        if (c == '-' || IsDigit(c)) return ParseNumber(out);
        if (c == 't') return ParseLiteral("true", Value(true), out);
        if (c == 'f') return ParseLiteral("false", Value(false), out);
        if (c == 'n') return ParseLiteral("null", Value(), out);
        if (uint8_t(c) >= 0x20 && uint8_t(c) < 0x7F) return Fail(std::string("unexpected character '") + c + "', expected a value");
        return Fail("unexpected character, expected a value");
    }

    bool ParseLiteral(std::string_view word, Value v, Value& out) {
        if (std::size_t(m_End - m_Pos) < word.size() || std::string_view(m_Pos, word.size()) != word)
            return Fail("invalid literal (expected true, false or null)");
        m_Pos += word.size();
        out = std::move(v);
        return true;
    }

    bool ParseNumber(Value& out) {
        const char* start    = m_Pos;
        const bool  negative = *m_Pos == '-';
        if (negative) ++m_Pos;
        if (m_Pos == m_End || !IsDigit(*m_Pos)) return Fail("invalid number", start);
        const bool intIsZero = *m_Pos == '0';
        if (intIsZero) {
            ++m_Pos;
            if (m_Pos < m_End && IsDigit(*m_Pos)) return Fail("leading zeros are not allowed in numbers", start);
        } else {
            while (m_Pos < m_End && IsDigit(*m_Pos)) ++m_Pos;
        }
        const char* intEnd    = m_Pos;
        const char* fracBegin = m_Pos;
        const char* fracEnd   = m_Pos;
        const char* expBegin  = nullptr;                       // цифры показателя: [expBegin, m_Pos)
        bool        integral  = true;
        bool        expNeg    = false;
        if (m_Pos < m_End && *m_Pos == '.') {
            integral = false;
            fracBegin = ++m_Pos;
            if (m_Pos == m_End || !IsDigit(*m_Pos)) return Fail("expected a digit after '.'", m_Pos);
            while (m_Pos < m_End && IsDigit(*m_Pos)) ++m_Pos;
            fracEnd = m_Pos;
        }
        if (m_Pos < m_End && (*m_Pos == 'e' || *m_Pos == 'E')) {
            integral = false;
            ++m_Pos;
            if (m_Pos < m_End && (*m_Pos == '+' || *m_Pos == '-')) expNeg = *m_Pos++ == '-';
            if (m_Pos == m_End || !IsDigit(*m_Pos)) return Fail("expected a digit in the exponent", m_Pos);
            expBegin = m_Pos;
            while (m_Pos < m_End && IsDigit(*m_Pos)) ++m_Pos;
        }

        if (integral) {                                        // точно в int64 / uint64, если влезает
            uint64_t magnitude = 0;
            bool     overflow  = false;
            for (const char* p = start + (negative ? 1 : 0); p < intEnd; ++p) {
                const uint64_t d = uint64_t(*p - '0');
                if (magnitude > (UINT64_MAX - d) / 10) { overflow = true; break; }
                magnitude = magnitude * 10 + d;
            }
            if (!overflow) {
                if (!negative) { out = magnitude; return true; }
                if (magnitude <= uint64_t(INT64_MAX)) { out = -int64_t(magnitude); return true; }
                if (magnitude == uint64_t(INT64_MAX) + 1) { out = INT64_MIN; return true; }
            }
        }

        double d = 0.0;
        const auto res = ParseFloating(start, m_Pos, d);
        if (res.ec == std::errc::result_out_of_range) {
            // Вверх или вниз за пределы double - по десятичному порядку числа:
            // порядок первой значащей цифры + показатель.
            int64_t order = 0;
            if (!intIsZero) {
                order = intEnd - (start + (negative ? 1 : 0)) - 1;
            } else {
                const char* p = fracBegin;
                while (p < fracEnd && *p == '0') ++p;
                if (p == fracEnd) { out = negative ? -0.0 : 0.0; return true; }   // все цифры - нули
                order = -(p - fracBegin) - 1;
            }
            int64_t exponent = 0;
            for (const char* p = expBegin; p && p < m_Pos; ++p)
                exponent = std::min<int64_t>(exponent * 10 + (*p - '0'), int64_t(1) << 40);   // насыщение
            order += expNeg ? -exponent : exponent;
            if (order > 0) return Fail("number is out of range", start);
            out = negative ? -0.0 : 0.0;                           // меньше наименьшего double
            return true;
        }
        if (res.ec != std::errc() || res.ptr != m_Pos) return Fail("invalid number", start);
        out = d;
        return true;
    }

    bool ParseHex4(uint32_t& cp) {
        if (m_End - m_Pos < 4) return Fail("invalid \\u escape (need 4 hex digits)");
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            const int h = HexDigit(m_Pos[i]);
            if (h < 0) return Fail("invalid \\u escape (need 4 hex digits)");
            cp = cp * 16 + uint32_t(h);
        }
        m_Pos += 4;
        return true;
    }

    bool ParseString(std::string& out) {
        const char* start = m_Pos++;                           // '"'
        for (;;) {
            const char* run = m_Pos;
            while (m_Pos < m_End) {
                const uint8_t c = uint8_t(*m_Pos);
                if (c == '"' || c == '\\' || c < 0x20 || c >= 0x80) break;
                ++m_Pos;
            }
            out.append(run, m_Pos);
            if (m_Pos == m_End) return Fail("unterminated string", start);
            const uint8_t c = uint8_t(*m_Pos);
            if (c == '"') { ++m_Pos; return true; }
            if (c < 0x20) return Fail("control character in a string (must be escaped)");
            if (c >= 0x80) {
                const std::size_t n = Utf8Length(m_Pos, m_End);
                if (n == 0) return Fail("invalid UTF-8 in a string");
                out.append(m_Pos, n);
                m_Pos += n;
                continue;
            }
            const char* escAt = m_Pos++;                       // '\\'
            if (m_Pos == m_End) return Fail("unterminated string", start);
            switch (const char e = *m_Pos++) {
                case '"':  out += '"';  break;
                case '\\': out += '\\'; break;
                case '/':  out += '/';  break;
                case 'b':  out += '\b'; break;
                case 'f':  out += '\f'; break;
                case 'n':  out += '\n'; break;
                case 'r':  out += '\r'; break;
                case 't':  out += '\t'; break;
                case 'u': {
                    uint32_t cp;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xDC00 && cp <= 0xDFFF) return Fail("unpaired surrogate in a \\u escape", escAt);
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        uint32_t low;
                        if (m_End - m_Pos < 2 || m_Pos[0] != '\\' || m_Pos[1] != 'u')
                            return Fail("unpaired surrogate in a \\u escape", escAt);
                        m_Pos += 2;
                        if (!ParseHex4(low)) return false;
                        if (low < 0xDC00 || low > 0xDFFF) return Fail("unpaired surrogate in a \\u escape", escAt);
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default:
                    if (uint8_t(e) >= 0x20 && uint8_t(e) < 0x7F)
                        return Fail(std::string("invalid escape '\\") + e + "'", escAt);
                    return Fail("invalid escape", escAt);
            }
        }
    }
};

ParseResult Parse(std::string_view text, const ParseOptions& options) {
    return Parser(text, options).Run();
}

} // namespace Fire2D::IO::Serialization::Json
