// Структуры <-> JSON: FIRE2D_JSON / _NAMED / _ENUM из своего пространства имён
// (ADL), все встроенные типы полей, круговая запись, ошибки с путём,
// requireAll / rejectUnknown, политика имён, Value::As<T>.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/IO/Serialization/Json.h>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Json = Fire2D::IO::Serialization::Json;
using namespace Fire2D;

namespace JsonGame {   // как код игры: свой namespace, макросы рядом с типами

enum class Weapon { Sword, Bow, Staff };
FIRE2D_JSON_ENUM(Weapon, Sword, Bow, Staff)

enum class Rarity : uint8_t { Common, Rare };          // без макроса - числом

struct Item {
    std::string id;
    int         count  = 1;
    Rarity      rarity = Rarity::Common;
};
FIRE2D_JSON(Item, id, count, rarity)

struct Save {
    std::string                          name;
    int                                  level    = 1;
    uint8_t                              lives    = 3;
    float                                speed    = 1.5f;
    double                               gold     = 0.0;
    bool                                 hardcore = false;
    std::vector<Item>                    items;
    std::optional<std::string>           guild;
    std::map<std::string, int>           stats;
    std::unordered_map<int, std::string> slots;
    std::array<int, 3>                   rgb{};
    Weapon                               weapon = Weapon::Sword;
    Math::Vec2                           pos;
    Math::Vec3                           vel;
    Color                                tint = Color::White();
    Math::Rect                           area;
    Math::Quat                           rot;
    std::vector<bool>                    flags;
    std::vector<std::vector<int>>        grid;
    Json::Value                          extra;
};
FIRE2D_JSON(Save, name, level, lives, speed, gold, hardcore, items, guild, stats, slots, rgb, weapon,
            pos, vel, tint, area, rot, flags, grid, extra)

struct PlayerDto {
    std::string playerName;
    int         maxHP      = 0;
    int         level2Boss = 0;
};
FIRE2D_JSON(PlayerDto, playerName, maxHP, level2Boss)

struct Renamed {
    std::string name;
    int         hp = 0;
};
FIRE2D_JSON_NAMED(Renamed, (name, "player_name"), (hp, "HP"))

} // namespace JsonGame

namespace {

std::string ErrorText(std::string_view text, auto& object, const Json::DeserializeOptions& o = {}) {
    const auto err = Json::Deserialize(text, object, o);
    return err ? err->ToString() : std::string("OK");
}

} // namespace

void RunJsonMappingTests() {
    Test::Suite s("Json/Mapping");
    using namespace JsonGame;

    // ---------- круговая запись всех типов полей ----------
    {
        Save a;
        a.name = "Hero"; a.level = 42; a.lives = 255; a.speed = 2.25f; a.gold = 1e12 + 0.5; a.hardcore = true;
        a.items = { { "sword", 1, Rarity::Rare }, { "potion", 5, Rarity::Common } };
        a.guild = "Ash"; a.stats = { { "str", 10 }, { "dex", 7 } }; a.slots = { { 3, "bow" } };
        a.rgb = { 1, 2, 3 }; a.weapon = Weapon::Bow; a.pos = { 1.5f, -2 }; a.vel = { 0, 1, 0 };
        a.tint = { 1, 0.5f, 0, 1 }; a.area = { 0, 0, 10, 5 }; a.rot = { 0, 0, 0.7071f, 0.7071f };
        a.flags = { true, false, true }; a.grid = { { 1, 2 }, {}, { 3 } };
        a.extra = Json::Object{ { "any", Json::Array{ 1, "x" } } };

        const std::string text = Json::Serialize(a, { .write = { .indent = 2 } });
        Save b;
        const auto err = Json::Deserialize(text, b);
        CHECK(!err);
        CHECK_MSG(Json::ToValue(a) == Json::ToValue(b), "every field type survives Serialize -> Deserialize");
        const Json::Value v = Json::ToValue(a);
        CHECK(v["weapon"].AsString() == "Bow" && v["items"][0]["rarity"].AsInt() == 1);
        CHECK(v["slots"]["3"].AsString() == "bow" && v["pos"].Dump() == "[1.5,-2.0]");
        CHECK(v["lives"].AsInt() == 255 && v["flags"].Dump() == "[true,false,true]");
        CHECK(v.Items()[0].key == "name" && v.Items()[1].key == "level");   // порядок полей
    }

    // ---------- optional, значения по умолчанию ----------
    {
        Save s0;
        CHECK(!Json::ToValue(s0).Has("guild"));
        CHECK(Json::ToValue(s0, { .writeNulls = true })["guild"].IsNull() &&
              Json::ToValue(s0, { .writeNulls = true }).Has("guild"));
        Save d;
        d.level = 9;
        CHECK(!Json::Deserialize(R"({"name":"x","guild":null})", d));
        CHECK(d.name == "x" && d.level == 9 && !d.guild && d.lives == 3);    // нет поля - не трогается
        CHECK(!Json::Deserialize(R"({"guild":"G","tint":"#FF8000"})", d) && d.guild == "G");
        CHECK(d.tint.r == 1.0f && d.tint.g > 0.5f && d.tint.g < 0.51f && d.tint.b == 0.0f && d.tint.a == 1.0f);
        CHECK(!Json::Deserialize(R"({"tint":"#00FF0080"})", d) && d.tint.a > 0.5f && d.tint.a < 0.51f);
    }

    // ---------- ошибки с путём ----------
    {
        Save e;
        CHECK(ErrorText(R"({"items":[{"id":"a"},{"id":"b","count":"many"}]})", e) ==
              "items[1].count: expected integer, got string");
        CHECK(ErrorText(R"({"lives":300})", e) == "lives: number 300 does not fit an integer from 0 to 255");
        CHECK(ErrorText(R"({"level":2.5})", e) == "level: number 2.5 does not fit an integer from -2147483648 to 2147483647");
        CHECK(ErrorText(R"({"weapon":"Axe"})", e) == "weapon: unknown Weapon 'Axe' (expected one of: Sword, Bow, Staff)");
        CHECK(ErrorText(R"({"rgb":[1,2]})", e) == "rgb: expected an array of 3 elements, got 2");
        CHECK(ErrorText(R"({"pos":[1]})", e) == "pos: expected [x, y], got an array of 1");
        CHECK(ErrorText(R"({"vel":[1,"a",3]})", e) == "vel[1]: expected number, got string");
        CHECK(ErrorText(R"({"tint":"#ZZ0000"})", e).rfind("tint: expected a color", 0) == 0);
        CHECK(ErrorText(R"({"stats":{"str":"high"}})", e) == "stats.str: expected integer, got string");
        CHECK(ErrorText(R"({"slots":{"x":"bow"}})", e) == "slots: bad object key 'x'");
        CHECK(ErrorText(R"({"grid":[[1],[2,"z"]]})", e) == "grid[1][1]: expected integer, got string");
        CHECK(ErrorText(R"({"stats":{"a b":"q"}})", e) == "stats[\"a b\"]: expected integer, got string");
        CHECK(ErrorText("[1]", e) == "expected object, got array");
        CHECK(ErrorText("{\"name\":", e).rfind("line 1, column 9: ", 0) == 0);
        CHECK(ErrorText(R"({"hardcore":1})", e) == "hardcore: expected boolean, got integer");
    }

    // ---------- строгие режимы ----------
    {
        Save r;
        Json::DeserializeOptions all;
        all.requireAll = true;
        CHECK(ErrorText(R"({"name":"x"})", r, all) == "missing field 'level'");
        Json::DeserializeOptions strict;
        strict.rejectUnknown = true;
        CHECK(ErrorText(R"({"name":"x","bogus":1})", r, strict) == "bogus: unknown key 'bogus'");
        CHECK(ErrorText(R"({"name":"x"})", r, strict) == "OK");
    }

    // ---------- политика имён ----------
    {
        CHECK(Json::ApplyNaming("playerName", Json::Naming::SnakeCase) == "player_name");
        CHECK(Json::ApplyNaming("maxHP", Json::Naming::SnakeCase) == "max_hp");
        CHECK(Json::ApplyNaming("HTTPServer", Json::Naming::SnakeCase) == "http_server");
        CHECK(Json::ApplyNaming("level2Boss", Json::Naming::SnakeCase) == "level2_boss");
        CHECK(Json::ApplyNaming("already_snake", Json::Naming::SnakeCase) == "already_snake");
        CHECK(Json::ApplyNaming("player_name", Json::Naming::CamelCase) == "playerName");
        CHECK(Json::ApplyNaming("PlayerName", Json::Naming::CamelCase) == "playerName");
        CHECK(Json::ApplyNaming("player_name", Json::Naming::PascalCase) == "PlayerName");
        CHECK(Json::ApplyNaming("x", Json::Naming::PascalCase) == "X");

        PlayerDto p{ "Ann", 120, 3 };
        const Json::Value v = Json::ToValue(p, { .naming = Json::Naming::SnakeCase });
        CHECK(v.Dump() == R"({"player_name":"Ann","max_hp":120,"level2_boss":3})");
        PlayerDto back;
        Json::DeserializeOptions o;
        o.naming = Json::Naming::SnakeCase;
        o.rejectUnknown = true;
        CHECK(!Json::FromValue(v, back, o) && back.playerName == "Ann" && back.maxHP == 120 && back.level2Boss == 3);

        Renamed n{ "Bo", 7 };
        CHECK(Json::Serialize(n, { .naming = Json::Naming::SnakeCase }) == R"({"player_name":"Bo","HP":7})");
        Renamed n2;
        Json::DeserializeOptions ro;
        ro.rejectUnknown = true;
        CHECK(!Json::Deserialize(R"({"player_name":"Q","HP":2})", n2, ro) && n2.name == "Q" && n2.hp == 2);
        CHECK(ErrorText(R"({"name":"Q"})", n2, ro) == "name: unknown key 'name'");
    }

    // ---------- Value::As / TryAs / Get, FromValue части документа ----------
    {
        const Json::Value doc = Json::Parse(R"({"items":[{"id":"a","count":2},{"id":"b"}],"weapon":"Staff"})").value;
        const auto items = doc["items"].As<std::vector<Item>>();
        CHECK(items.size() == 2 && items[0].count == 2 && items[1].count == 1 && items[1].id == "b");
        CHECK(doc.Get("weapon", Weapon::Sword) == Weapon::Staff && doc.Get("nope", Weapon::Bow) == Weapon::Bow);
        CHECK(!doc["items"].TryAs<Item>() && doc["items"][0].TryAs<Item>()->id == "a");
        Item it;
        CHECK(!Json::FromValue(doc["items"][1], it) && it.id == "b");
    }
}
