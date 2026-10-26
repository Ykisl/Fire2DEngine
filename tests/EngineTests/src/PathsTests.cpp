// ProjectSettings (F2PS blob parse + code-defaults) + Platform paths
// (persistent/data/temp). Pure-cpu. Глобальное состояние - сброс в конце.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Core/ProjectSettings.h>
#include <Fire2D/IO/ProjectSettings/ProjectSettingsBin.h>
#include <Fire2D/Platform/PlatformPaths.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace PS = Fire2D::ProjectSettings;
namespace P  = Fire2D::Platform;

namespace {
// Собрать F2PS-блоб (тот же layout, что пишет Fire2DSettingsc).
std::vector<std::uint8_t> BuildF2PS(const std::vector<std::pair<std::string, std::string>>& kv) {
    std::vector<std::uint8_t> b;
    auto u16 = [&](uint16_t v) { b.push_back((std::uint8_t)(v & 0xFF)); b.push_back((std::uint8_t)(v >> 8)); };
    b.insert(b.end(), { 'F', '2', 'P', 'S' });
    u16(Fire2D::IO::kProjectSettingsVersion);
    u16((uint16_t)kv.size());
    for (auto& [k, v] : kv) {
        u16((uint16_t)k.size()); b.insert(b.end(), k.begin(), k.end());
        u16((uint16_t)v.size()); b.insert(b.end(), v.begin(), v.end());
    }
    return b;
}
}

void RunPathsTests() {
    Test::Suite s("Paths");

    // ---------- ProjectSettings code-defaults (no baked blob) ----------
    PS::SetBakedBlob(nullptr, 0);
    CHECK(PS::Company() == "DefaultCompany");
    CHECK(PS::Product() == "App");
    CHECK(PS::Version() == "0.1.0");
    CHECK(PS::Get("missing", "fallback") == "fallback");

    // ---------- baked blob round-trip ----------
    {
        // Значения намеренно ОТЛИЧНЫ от code-дефолтов (DefaultCompany/App/0.1.0),
        // иначе тест не отличил бы "распарсено из блоба" от "упало в дефолт".
        auto blob = BuildF2PS({ {"company", "TestCompany"},
                                {"product", "ProjectName"},
                                {"version", "1.2.3"},
                                {"extra",   "xyz"} });
        PS::SetBakedBlob(blob.data(), blob.size());
        CHECK(PS::Company() == "TestCompany");
        CHECK(PS::Product() == "ProjectName");
        CHECK(PS::Version() == "1.2.3");
        CHECK(PS::Get("extra") == "xyz");
        CHECK(PS::Get("missing", "fb") == "fb");
    }

    // ---------- invalid blob falls back to defaults ----------
    {
        const std::uint8_t bad[8] = { 'X', 'X', 'X', 'X', 1, 0, 0, 0 };
        PS::SetBakedBlob(bad, 8);
        CHECK(PS::Company() == "DefaultCompany");   // bad magic -> defaults
    }
    PS::SetBakedBlob(nullptr, 0);   // reset global

    // ---------- Platform paths ----------
    {
        P::SetAppIdentity("Fire2DEngineTestCo", "Fire2DEngineTestProd");
        const std::string& pd = P::PersistentDataPath();
        CHECK(!pd.empty());
        CHECK(pd.find("Fire2DEngineTestCo") != std::string::npos);
        CHECK(pd.find("Fire2DEngineTestProd") != std::string::npos);
        std::error_code ec;
        CHECK(std::filesystem::is_directory(pd, ec));   // создан create_directories
        // cleanup созданных пустых каталогов
        std::filesystem::remove(pd, ec);                                   // leaf
        std::filesystem::remove(std::filesystem::path(pd).parent_path(), ec); // company (если пуст)

        CHECK(!P::DataPath().empty());
        CHECK(!P::TemporaryCachePath().empty());
    }

    // sanitize: сепараторы в company/product не ломают путь
    {
        P::SetAppIdentity("a/b\\c", "");   // пустой product -> fallback
        const std::string& pd = P::PersistentDataPath();
        CHECK(pd.find("a/b") == std::string::npos);   // слэши заменены на _
        std::error_code ec;
        std::filesystem::remove(pd, ec);
        std::filesystem::remove(std::filesystem::path(pd).parent_path(), ec);
    }
}
