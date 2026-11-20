// Json::Parse: что строгий разбор принимает и отклоняет (RFC 8259), числа на
// границах int64/uint64/double, позиция ошибки (строка, столбец в символах),
// JSONC, лимит глубины, повтор ключей, большие объекты (хеш-индекс), порча
// входа в охраняемом буфере (нет чтения за концом, нет падений).
#include "GuardedBuffer.h"
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/IO/Serialization/Json.h>

#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace Json = Fire2D::IO::Serialization::Json;

namespace {

bool Accepts(std::string_view text, const Json::ParseOptions& o = {}) {
    Test::GuardedBuffer buf(std::vector<uint8_t>(text.begin(), text.end()));
    return bool(Json::Parse(buf.view(), o));
}

Json::Error ErrorOf(std::string_view text, const Json::ParseOptions& o = {}) {
    Json::ParseResult r = Json::Parse(text, o);
    return r ? Json::Error{} : r.error;
}

} // namespace

void RunJsonParseTests() {
    Test::Suite s("Json/Parse");

    // ---------- принимает ----------
    const char* good[] = {
        "null", "true", "false", "0", "-0", "1", "-1", "1.5", "-1.5e10", "1E+2", "1e-2", "0.0",
        "-1.0e-0", "1e308", "\"\"", "\"a\"", "[]", "{}", "[1,2,3]", "{\"a\":1}",
        "  {\"a\" : [ true , null ] }  ", "\"\\u0041\"", "\"\\uD83D\\uDE00\"",
        "\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "[\"\xC3\xA9\"]", "\"\\u0000\"", "\xEF\xBB\xBF{}",
        "[[[[]]]]", "{\"a\":{\"b\":{\"c\":[]}}}", "123456789012345678", "\"\xF0\x9F\x98\x80\"",
        "\t\r\n 7 \n",
    };
    int accepted = 0;
    for (const char* t : good) accepted += Accepts(t);
    CHECK_MSG(accepted == int(std::size(good)), "every valid document is accepted");
    for (const char* t : good) if (!Accepts(t)) CHECK_MSG(false, t);

    // ---------- отклоняет ----------
    const char* bad[] = {
        "", "   ", "nul", "True", "01", "-01", "1.", ".5", "+1", "-", "1e", "1e+", "0x10", "NaN",
        "Infinity", "-Infinity", "[1,]", "{\"a\":1,}", "[1 2]", "{\"a\" 1}", "{a:1}", "{\"a\":}",
        "['a']", "\"abc", "\"\\x\"", "\"\\u12\"", "\"\\uZZZZ\"", "\"\\uD83D\"", "\"\\uDE00\"",
        "\"\\uD83D\\u0041\"", "\"a\tb\"", "\"\xC0\x80\"", "\"\xED\xA0\x80\"", "\"\xF5\x80\x80\x80\"",
        "\"\xE2\x82\"", "\"\x80\"", "1 2", "{} {}", "[1]x", "/* c */ 1", "// c\n1", "1e400",
        "[", "{", "{\"a\":1", "]", "}", "[1,,2]", "{,}", "\"\\", "tru", "nullnull",
    };
    int rejected = 0;
    for (const char* t : bad) rejected += !Accepts(t);
    CHECK_MSG(rejected == int(std::size(bad)), "every invalid document is rejected");
    for (const char* t : bad) if (Accepts(t)) CHECK_MSG(false, t);

    // ---------- JSONC ----------
    {
        const auto jsonc = Json::ParseOptions::Jsonc();
        CHECK(Accepts("// config\n{ /* x */ \"a\": [1, 2,], }\n// end", jsonc));
        CHECK(!Accepts("/* unterminated", jsonc));
        CHECK(!Accepts("{\"a\": 1,,}", jsonc));
        CHECK(ErrorOf("[1,]").message.find("allowTrailingCommas") != std::string::npos);
        CHECK(ErrorOf("// c\n1").message.find("allowComments") != std::string::npos);
    }

    // ---------- числа: точно и на границах ----------
    {
        const auto v = [](std::string_view t) { return Json::Parse(t).value; };
        CHECK(v("9223372036854775807").IsInteger() && v("9223372036854775807").AsInt() == INT64_MAX);
        CHECK(v("-9223372036854775808").AsInt() == INT64_MIN && v("-9223372036854775808").IsInteger());
        CHECK(v("-9223372036854775808").Dump() == "-9223372036854775808");
        CHECK(v("18446744073709551615").AsUInt() == UINT64_MAX && v("18446744073709551615").AsInt(-5) == -5);
        CHECK(v("18446744073709551616").IsNumber() && !v("18446744073709551616").IsInteger());
        CHECK(v("-9223372036854775809").IsNumber() && !v("-9223372036854775809").IsInteger());
        CHECK(!v("1.0").IsInteger() && v("1.0").AsInt() == 1);
        CHECK(v("2.5").AsInt(7) == 7 && v("2.5").AsDouble() == 2.5);
        CHECK(v("-5").AsUInt(9) == 9);
        CHECK(v("1e-400").AsDouble(1.0) == 0.0);
        CHECK(ErrorOf("1e400").message.find("out of range") != std::string::npos);
        // За пределы double: направление - по порядку числа, а не по виду записи.
        CHECK(ErrorOf("0.4e99999").message.find("out of range") != std::string::npos);
        CHECK(ErrorOf("[-0.4e0066999999999999999999999999]").message.find("out of range") != std::string::npos);
        CHECK(ErrorOf(std::string(400, '1') + "e-1").message.find("out of range") != std::string::npos);
        CHECK(v("123.456e-789").AsDouble(1.0) == 0.0 && v("0.0e99999").AsDouble(1.0) == 0.0);
        CHECK(std::signbit(v("-1e-400").AsDouble()) && v("-1e-400").AsDouble(1.0) == 0.0);
        const double tiny = v("0." + std::string(400, '0') + "1e300").AsDouble();
        CHECK(tiny > 0.99e-101 && tiny < 1.01e-101);
        CHECK(v("0.1").Dump() == "0.1");
        CHECK(Json::Value(0.1 + 0.2).Dump() == "0.30000000000000004");
        CHECK(Json::Value(1.0).Dump() == "1.0" && Json::Value(1e100).Dump() == "1e+100");
        CHECK(Json::Value(-0.0).Dump() == "-0.0");
        CHECK(Json::Value(INT64_MIN).Dump() == "-9223372036854775808");
        CHECK(Json::Value(UINT64_MAX).Dump() == "18446744073709551615");
        CHECK(Json::Value(std::numeric_limits<double>::quiet_NaN()).Dump() == "null");
    }

    // ---------- позиция ошибки: строка и столбец в символах UTF-8 ----------
    {
        const Json::Error e = ErrorOf("{\n  \"a\": 1,\n  \"b\": ]\n}");
        CHECK(e.line == 3 && e.column == 8);
        CHECK(e.ToString().rfind("line 3, column 8: ", 0) == 0);
        const Json::Error u = ErrorOf("[\"\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82\", x]");   // ["привет", x]
        CHECK(u.line == 1 && u.column == 12);
        const Json::Error t = ErrorOf("{\"a\": \"no end");
        CHECK(t.line == 1 && t.column == 7 && t.message.find("unterminated") != std::string::npos);
        CHECK(ErrorOf("\xEF\xBB\xBF  ]").column == 3);                     // BOM - не символ
        CHECK(ErrorOf("[1,2] 3").message.find("after the JSON value") != std::string::npos);
        CHECK(ErrorOf("01").message.find("leading zeros") != std::string::npos);
        const Json::Error z = ErrorOf("[1, -007]");
        CHECK(z.message.find("leading zeros") != std::string::npos && z.column == 5);
    }

    // ---------- глубина ----------
    {
        CHECK(Accepts(std::string(256, '[') + std::string(256, ']')));
        CHECK(!Accepts(std::string(257, '[') + std::string(257, ']')));
        Json::ParseOptions o;
        o.maxDepth = 3;
        CHECK(Accepts("[[[]]]", o) && !Accepts("[[[[]]]]", o));
        CHECK_MSG(!Accepts(std::string(200000, '[')), "hostile nesting is an error, not a stack overflow");
    }

    // ---------- повтор ключей ----------
    {
        const Json::Value v = Json::Parse("{\"a\":1,\"b\":2,\"a\":3}").value;
        CHECK(v.Size() == 2 && v["a"].AsInt() == 3 && v.Items()[0].key == "a");
        Json::ParseOptions o;
        o.duplicateKeys = Json::DuplicateKeys::Error;
        const Json::Error e = ErrorOf("{\"a\":1,\"a\":3}", o);
        CHECK(e.message == "duplicate key 'a'" && e.column == 8);
    }

    // ---------- большой объект: хеш-индекс ----------
    {
        std::string text = "{";
        for (int i = 0; i < 1000; ++i) text += (i ? "," : "") + std::string("\"k") + std::to_string(i) + "\":" + std::to_string(i);
        text += ",\"k5\":-1}";
        Json::Value v = Json::Parse(text).value;
        bool all = v.Size() == 1000 && v["k5"].AsInt() == -1;
        for (int i = 0; i < 1000 && all; i += 7) all = i == 5 || v["k" + std::to_string(i)].AsInt() == i;
        CHECK_MSG(all, "1000-key object: lookups, last duplicate wins");
        CHECK(v.Remove("k500") && !v.Has("k500") && v["k999"].AsInt() == 999 && v.Size() == 999);
        v["new"] = 1;
        CHECK(v["new"].AsInt() == 1 && v["k0"].AsInt() == 0 && v.Items().back().key == "new");
    }

    // ---------- порча входа: охраняемый буфер, без падений, без чтения за концом ----------
    {
        const std::string doc =
            "{\"name\":\"\xD0\x93\xD0\xB5\xD1\x80\xD0\xBE\xD0\xB9\",\"hp\":[1,2.5,-3e2],\"esc\":\"\\u00e9\\uD83D\\uDE00\\n\","
            "\"nested\":{\"a\":[true,false,null,{}],\"b\":\"x\"},\"big\":18446744073709551615}";
        CHECK(Accepts(doc));
        std::mt19937 rng(42);
        int stable = 0, total = 0;
        for (int i = 0; i < 3000; ++i) {
            std::string m = doc;
            const int edits = 1 + int(rng() % 4);
            for (int k = 0; k < edits; ++k) m[rng() % m.size()] = char(rng());
            if (i % 3 == 0) m.resize(rng() % m.size());
            Test::GuardedBuffer buf(std::vector<uint8_t>(m.begin(), m.end()));
            const Json::ParseResult r = Json::Parse(buf.view());
            if (r) {                                    // принятое - снова принимается после Dump
                ++total;
                stable += Json::Parse(r.value.Dump()).value == r.value;
            }
        }
        CHECK_MSG(stable == total, "anything accepted survives Dump -> Parse unchanged");
    }
}
