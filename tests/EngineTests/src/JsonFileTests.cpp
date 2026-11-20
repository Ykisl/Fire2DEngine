// Json::SaveFile / LoadFile и Assets::LoadJson: атомарная запись (замена без
// остатка .tmp), сжатый файл (кадр LZ4) читается сам, ошибки с именем файла и
// позицией; JSON-ассет через VFS (папка-оверлей) - JSONC, кэш, битый файл.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/IO/Compression/Lz4.h>
#include <Fire2D/IO/Serialization/Json.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace Json = Fire2D::IO::Serialization::Json;
namespace fs = std::filesystem;
using namespace Fire2D;

namespace {

std::string ReadText(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), {});
}

void WriteText(const fs::path& p, std::string_view text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(text.data(), std::streamsize(text.size()));
}

} // namespace

void RunJsonFileTests() {
    Test::Suite s("Json/File");

    const fs::path dir = fs::temp_directory_path() / "fire2d_json_tests";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    const std::string save = (dir / "save.json").string();

    // ---------- запись, замена, чтение ----------
    {
        const Json::Value v1 = Json::Object{ { "level", 3 }, { "name", "\xD0\x93\xD0\xB5\xD1\x80\xD0\xBE\xD0\xB9" } };
        std::string err;
        CHECK(Json::SaveFile(save, v1, {}, &err) && ReadText(save) == v1.Dump());
        const Json::Value v2 = Json::Object{ { "level", 4 } };
        CHECK_MSG(Json::SaveFile(save, v2, { .write = { .indent = 2 } }), "replaces an existing file");
        CHECK(ReadText(save) == v2.Dump({ .indent = 2 }) && !fs::exists(save + ".tmp"));
        const Json::ParseResult r = Json::LoadFile(save);
        CHECK(r && r.value == v2);
        CHECK(Json::SaveFile(save, v1, { .atomic = false }) && Json::LoadFile(save).value == v1);
    }

    // ---------- сжатие ----------
    {
        Json::Value big = Json::Array{};
        for (int i = 0; i < 2000; ++i) big.Push(Json::Object{ { "tile", i % 7 }, { "solid", true } });
        const std::string packed = (dir / "level.json.lz4").string();
        CHECK(Json::SaveFile(packed, big, { .compress = true }));
        const std::string raw = ReadText(packed);
        CHECK(Fire2D::IO::Compression::Lz4::IsFrame(std::span<const uint8_t>(
                  reinterpret_cast<const uint8_t*>(raw.data()), raw.size())));
        CHECK_MSG(raw.size() * 10 < big.Dump().size(), "repetitive level data compresses well");
        CHECK(Json::LoadFile(packed).value == big);
        std::string broken = raw;
        broken[broken.size() / 2] ^= 0x55;
        WriteText(dir / "broken.lz4", broken);
        const Json::ParseResult b = Json::LoadFile((dir / "broken.lz4").string());
        CHECK(!b && b.error.message.rfind("corrupt compressed file", 0) == 0);
    }

    // ---------- ошибки ----------
    {
        std::string err;
        CHECK(!Json::SaveFile((dir / "no" / "such" / "dir" / "x.json").string(), Json::Value(1), {}, &err) && !err.empty());
        const Json::ParseResult missing = Json::LoadFile((dir / "missing.json").string());
        CHECK(!missing && missing.error.message == "cannot open the file" &&
              missing.error.ToString().find("missing.json: cannot open the file") != std::string::npos);
        WriteText(dir / "bad.json", "{\n  \"a\": 1\n  \"b\": 2\n}");
        const Json::ParseResult bad = Json::LoadFile((dir / "bad.json").string());
        CHECK(!bad && bad.error.line == 3 && bad.error.column == 3 &&
              bad.error.ToString().find("bad.json: line 3, column 3: expected ',' or '}'") != std::string::npos);
        const Json::ParseResult jsonc = Json::LoadFile((dir / "bad.json").string(), Json::ParseOptions::Jsonc());
        CHECK(!jsonc);
    }

    // ---------- Assets::LoadJson: VFS, JSONC, кэш ----------
    {
        WriteText(dir / "assets" / "Config" / "balance.json",
                  "// баланс\n{\n  \"enemyHp\": 30,   /* на волну */\n  \"waves\": [1, 2, 3,],\n}\n");
        WriteText(dir / "assets" / "Config" / "broken.json", "{\"a\": }");
        AssetManager am;
        AssetManager* prev = Assets::Current();
        Assets::SetCurrent(&am);
        IO::IMount* mount = Assets::MountDirectory((dir / "assets").string(), true);

        const auto cfg = Assets::LoadJson("fres://Config/balance.json");
        CHECK(cfg && (*cfg)["enemyHp"].AsInt() == 30 && (*cfg)["waves"].Size() == 3);
        CHECK_MSG(Assets::LoadJson("fres://Config/balance.json") == cfg, "cached: one document for everyone");
        CHECK(Assets::LoadJson("fres://Config/broken.json") == nullptr);
        CHECK(Assets::LoadJson("fres://Config/none.json") == nullptr);

        Assets::Unmount(mount);
        Assets::SetCurrent(prev);
    }

    fs::remove_all(dir, ec);
}
