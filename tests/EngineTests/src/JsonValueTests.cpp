// Json::Value: безопасное чтение (цепочки не падают и не вставляют), сборка,
// вывод (точные строки компактно / с отступом / по ключам / ASCII), Pointer
// (примеры RFC 6901), Merge Patch (все примеры RFC 7386), сравнение,
// копирование с алиасингом, круговые Dump -> Parse на случайных документах.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/IO/Serialization/Json.h>

#include <random>
#include <string>

namespace Json = Fire2D::IO::Serialization::Json;
using namespace Fire2D;

namespace {

Json::Value P(std::string_view t) { return Json::Parse(t).value; }

// Случайный документ: все типы, крайние числа, строки с любыми символами Unicode.
Json::Value RandomValue(std::mt19937& rng, int depth) {
    const int kind = int(rng() % (depth > 5 ? 6 : 8));
    switch (kind) {
        case 0: return nullptr;
        case 1: return bool(rng() & 1);
        case 2: {
            const int64_t picks[] = { 0, -1, 1, INT64_MIN, INT64_MAX, int64_t(rng()) * int64_t(rng()) };
            return picks[rng() % 6];
        }
        case 3: return UINT64_MAX - uint64_t(rng() % 1000);
        case 4: {
            const double picks[] = { 0.1, -2.5e-300, 1e300, 3.14159, double(rng()) / 7.0, -0.0, 5e-324 };
            return picks[rng() % 7];
        }
        case 5: {
            std::string s;
            const int n = int(rng() % 12);
            for (int i = 0; i < n; ++i) {
                uint32_t cp = rng() % 4 == 0 ? rng() % 0x20 : rng() % 0x11000;   // управляющие, BMP, выше
                if (cp >= 0xD800 && cp <= 0xDFFF) cp = 'x';
                if (cp < 0x80) s += char(cp);
                else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
                else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
                else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
            }
            return s;
        }
        case 6: {
            Json::Value a = Json::Array{};
            const int n = int(rng() % 5);
            for (int i = 0; i < n; ++i) a.Push(RandomValue(rng, depth + 1));
            return a;
        }
        default: {
            Json::Value o = Json::Object{};
            const int n = int(rng() % 5);
            for (int i = 0; i < n; ++i) o["k" + std::to_string(rng() % 8)] = RandomValue(rng, depth + 1);
            return o;
        }
    }
}

} // namespace

void RunJsonValueTests() {
    Test::Suite s("Json/Value");

    // ---------- безопасное чтение ----------
    {
        const Json::Value doc = P("{\"data\":{\"items\":[{\"id\":7,\"name\":\"a\"}]},\"ok\":true,\"n\":3}");
        CHECK(doc["data"]["items"][0]["id"].AsInt() == 7);
        CHECK(doc["nope"]["x"][3]["y"].AsInt(-1) == -1);
        CHECK(doc["data"]["items"][5].IsNull() && doc["ok"]["x"].IsNull());
        CHECK(doc.Size() == 3 && doc["data"].Size() == 1);                     // const [] не вставляет
        CHECK(doc["ok"].AsBool() && !doc["n"].AsBool() && doc["n"].AsBool(true));   // без "истинности"
        CHECK(doc["n"].AsString("def") == "def" && doc["n"].AsFloat() == 3.0f);
        CHECK(doc.Get("missing", std::string("anon")) == "anon" && doc.Get("n", 0) == 3);
        CHECK(doc.Has("ok") && !doc.Has("OK") && doc.Find("nope") == nullptr);
        CHECK(doc.At("/data/items/0/name").AsString() == "a");
        CHECK(doc["data"]["items"][0].TryAs<int>() == std::nullopt);
        CHECK(doc["n"].As<int>(5) == 3 && doc["ok"].As<int>(5) == 5);
    }

    // ---------- сборка ----------
    {
        Json::Value v = Json::Object{ { "b", 1 }, { "a", Json::Array{ 1, "two", 3.5, nullptr } }, { "b", 2 } };
        CHECK(v.Size() == 2 && v["b"].AsInt() == 2 && v.Items()[0].key == "b");   // повтор - последнее, место первого
        v["meta"]["build"] = "1.4.2";
        v["list"].Push(1);
        v["list"].Push(Json::Object{});
        v.Set("b", false);
        CHECK(v["meta"]["build"].AsString() == "1.4.2" && v["list"].Size() == 2 && !v["b"].AsBool(true));
        Json::Value n = 5;
        n["x"] = 1;                                                            // не объект - становится объектом
        CHECK(n.IsObject() && n.Size() == 1);
        Json::Value arr;
        arr[2] = "z";                                                          // массив растёт null'ами
        CHECK(arr.IsArray() && arr.Size() == 3 && arr[0].IsNull() && arr[2].AsString() == "z");
        CHECK(v.Remove("a") && !v.Remove("a") && v.Size() == 3);
        CHECK(Json::Value(Math::Vec2{ 0.5f, 2.0f }).Dump() == "[0.5,2.0]");
        CHECK(Json::Value(Color{ 1, 0, 0, 1 }).Dump() == "[1.0,0.0,0.0,1.0]");
        CHECK(Json::Value(static_cast<const char*>(nullptr)).IsNull());
    }

    // ---------- вывод: точные строки ----------
    {
        const Json::Value v = Json::Object{ { "b", 1 }, { "a", Json::Array{ 1, 2 } }, { "s", "x\"y" } };
        CHECK(v.Dump() == "{\"b\":1,\"a\":[1,2],\"s\":\"x\\\"y\"}");
        CHECK(v.Dump({ .sortKeys = true }) == "{\"a\":[1,2],\"b\":1,\"s\":\"x\\\"y\"}");
        CHECK(v.Dump({ .indent = 2 }) == "{\n  \"b\": 1,\n  \"a\": [1, 2],\n  \"s\": \"x\\\"y\"\n}");
        CHECK(v.Dump({ .indent = 2, .inlineScalarArrays = false }) ==
              "{\n  \"b\": 1,\n  \"a\": [\n    1,\n    2\n  ],\n  \"s\": \"x\\\"y\"\n}");
        const Json::Value nested = Json::Object{ { "list", Json::Array{ Json::Object{ { "x", 1 } }, 2 } } };
        CHECK(nested.Dump({ .indent = 2 }) == "{\n  \"list\": [\n    {\n      \"x\": 1\n    },\n    2\n  ]\n}");
        CHECK(Json::Value(Json::Object{ { "a", 1 } }).Dump({ .indent = 0 }) == "{\n\"a\": 1\n}");
        CHECK(Json::Value(Json::Object{}).Dump({ .indent = 2 }) == "{}" && Json::Value(Json::Array{}).Dump({ .indent = 2 }) == "[]");

        const Json::Value text = std::string("tab\there\n\x01\xC3\xA9\xF0\x9F\x98\x80");
        CHECK(text.Dump() == "\"tab\\there\\n\\u0001\xC3\xA9\xF0\x9F\x98\x80\"");
        CHECK(text.Dump({ .escapeUnicode = true }) == "\"tab\\there\\n\\u0001\\u00e9\\ud83d\\ude00\"");
        const Json::Value broken = std::string("a\xFF" "b");                   // игра положила не UTF-8
        CHECK(broken.Dump() == "\"a\xEF\xBF\xBD" "b\"" && bool(Json::Parse(broken.Dump())));
    }

    // ---------- JSON Pointer: примеры RFC 6901 ----------
    {
        const Json::Value d = P(R"({"foo":["bar","baz"],"":0,"a/b":1,"c%d":2,"e^f":3,"g|h":4,"i\\j":5,"k\"l":6," ":7,"m~n":8})");
        CHECK(d.At("") == d && d.At("/foo") == P(R"(["bar","baz"])") && d.At("/foo/0").AsString() == "bar");
        CHECK(d.At("/").AsInt(-1) == 0 && d.At("/a~1b").AsInt() == 1 && d.At("/c%d").AsInt() == 2);
        CHECK(d.At("/e^f").AsInt() == 3 && d.At("/g|h").AsInt() == 4 && d.At("/i\\j").AsInt() == 5);
        CHECK(d.At("/k\"l").AsInt() == 6 && d.At("/ ").AsInt() == 7 && d.At("/m~0n").AsInt() == 8);
        CHECK(d.At("/foo/01").IsNull() && d.At("/foo/-").IsNull() && d.At("/foo/2").IsNull());
        CHECK(d.At("foo").IsNull() && d.At("/m~2n").IsNull() && d.At("/foo/0/x").IsNull());
    }

    // ---------- Merge Patch: примеры RFC 7386 ----------
    {
        const char* cases[][3] = {
            { R"({"a":"b"})", R"({"a":"c"})", R"({"a":"c"})" },
            { R"({"a":"b"})", R"({"b":"c"})", R"({"a":"b","b":"c"})" },
            { R"({"a":"b"})", R"({"a":null})", R"({})" },
            { R"({"a":"b","b":"c"})", R"({"a":null})", R"({"b":"c"})" },
            { R"({"a":["b"]})", R"({"a":"c"})", R"({"a":"c"})" },
            { R"({"a":"c"})", R"({"a":["b"]})", R"({"a":["b"]})" },
            { R"({"a":{"b":"c"}})", R"({"a":{"b":"d","c":null}})", R"({"a":{"b":"d"}})" },
            { R"({"a":[{"b":"c"}]})", R"({"a":[1]})", R"({"a":[1]})" },
            { R"(["a","b"])", R"(["c","d"])", R"(["c","d"])" },
            { R"({"a":"b"})", R"(["c"])", R"(["c"])" },
            { R"({"a":"foo"})", R"(null)", R"(null)" },
            { R"({"a":"foo"})", R"("bar")", R"("bar")" },
            { R"({"e":null})", R"({"a":1})", R"({"e":null,"a":1})" },
            { R"([1,2])", R"({"a":"b","c":null})", R"({"a":"b"})" },
            { R"({})", R"({"a":{"bb":{"ccc":null}}})", R"({"a":{"bb":{}}})" },
        };
        int ok = 0;
        for (const auto& c : cases) {
            Json::Value t = P(c[0]);
            t.Merge(P(c[1]));
            ok += t == P(c[2]);
            if (!(t == P(c[2]))) CHECK_MSG(false, c[1]);
        }
        CHECK_MSG(ok == int(std::size(cases)), "RFC 7386 merge patch examples");
        Json::Value self = P(R"({"x":{"y":1}})");
        self.Merge(self["x"]);                                                 // патч внутри цели
        CHECK(self == P(R"({"x":{"y":1},"y":1})"));
    }

    // ---------- сравнение и копии ----------
    {
        CHECK(P(R"({"a":1,"b":[1,2.0]})") == P(R"({"b":[1.0,2],"a":1})"));
        CHECK(!(P(R"({"a":1})") == P(R"({"a":1,"b":2})")) && !(P("[1,2]") == P("[2,1]")));
        CHECK(!(P("18446744073709551615") == P("-1")) && !(P("1") == P("true")) && !(P("\"1\"") == P("1")));
        Json::Value a = P(R"({"x":{"y":[1,2]}})");
        Json::Value b = a;
        b["x"]["y"].Push(3);
        CHECK(a["x"]["y"].Size() == 2 && b["x"]["y"].Size() == 3);
        a = a["x"];                                                            // присваивание своей части
        CHECK(a == P(R"({"y":[1,2]})"));
        a = a;
        CHECK(a["y"].Size() == 2);
        Json::Value moved = std::move(b);
        CHECK(moved["x"]["y"].Size() == 3 && b.IsNull());
    }

    // ---------- случайные документы: Dump -> Parse без потерь ----------
    {
        std::mt19937 rng(2026);
        int ok = 0;
        const int n = 400;
        for (int i = 0; i < n; ++i) {
            const Json::Value v = RandomValue(rng, 0);
            const bool compact = Json::Parse(v.Dump()).value == v;
            const bool pretty  = Json::Parse(v.Dump({ .indent = 3, .sortKeys = true })).value == v;
            const bool ascii   = Json::Parse(v.Dump({ .escapeUnicode = true })).value == v;
            ok += compact && pretty && ascii;
        }
        CHECK_MSG(ok == n, "random documents round-trip compact, pretty and ASCII-only");
    }
}
