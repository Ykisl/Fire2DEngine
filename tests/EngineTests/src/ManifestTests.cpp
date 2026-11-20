// IO::AssetManifest: из .fam (Fire2DManifestc пишет параметры texture-записей -
// wrap / mipmaps / filter - в ManifestEntry::textureFlags, Load переводит их в
// TextureOptions; ключи манифеста из .fres - с fres://) и собранный в коде
// (цепочка, Priority / Group последней записи, Load добавляет к собранному).
// Фикстура - tests/EngineTests/manifests/Options.manifest (кук - настоящим тулом).

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/IO/AssetManifest.h>

#include <string>

using namespace Fire2D;

namespace {

bool IsRepeatMipmaps(const Graphics::TextureOptions& o) {
    return o.wrapU == RHI::TextureWrap::Repeat && o.wrapV == RHI::TextureWrap::Repeat && o.mipmaps &&
           o.minFilter == RHI::TextureFilter::Linear;
}

bool IsDefault(const Graphics::TextureOptions& o) {
    return o.wrapU == RHI::TextureWrap::ClampToEdge && !o.mipmaps && o.minFilter == RHI::TextureFilter::Linear;
}

const IO::AssetManifest::Entry* Find(const IO::AssetManifest& m, std::string_view path) {
    for (const auto& e : m.Entries()) if (e.path == path) return &e;
    return nullptr;
}

} // namespace

void RunManifestTests() {
    Test::Suite s("Manifest");

    // ---------- Флаги .fam -> TextureOptions ----------
    {
        CHECK(IsDefault(IO::ManifestTextureOptions(0)));
        const Graphics::TextureOptions all = IO::ManifestTextureOptions(
            IO::kManifestTextureRepeat | IO::kManifestTextureMipmaps | IO::kManifestTextureNearest);
        CHECK(all.wrapU == RHI::TextureWrap::Repeat && all.wrapV == RHI::TextureWrap::Repeat);
        CHECK(all.mipmaps);
        CHECK(all.minFilter == RHI::TextureFilter::Nearest && all.magFilter == RHI::TextureFilter::Nearest);
    }

    // ---------- Сборка в коде ----------
    {
        Graphics::TextureOptions repeat;
        repeat.wrapU = repeat.wrapV = RHI::TextureWrap::Repeat;
        repeat.mipmaps = true;
        IO::AssetManifest m;
        m.Model("fres://Models/Ship")
         .Texture("fres://Models/Tex/hull", repeat).Priority(7)
         .Audio("fres://Music/Stage1").Group("music")
         .Font("fres://Fonts/Hud", 32.0f).Priority(3).Group("ui")
         .Shader("fres://Shaders/Toon")
         .SpriteAtlas("fres://Atlas").Sprite("fres://Hero").Raw("fres://Config.json");
        CHECK(m.EntryCount() == 8);
        const auto* ship = Find(m, "fres://Models/Ship");
        const auto* hull = Find(m, "fres://Models/Tex/hull");
        const auto* song = Find(m, "fres://Music/Stage1");
        const auto* font = Find(m, "fres://Fonts/Hud");
        CHECK(ship && hull && song && font);
        if (ship && hull && song && font) {
            CHECK(ship->type == IO::ManifestAssetType::Model && ship->priority == 0 && ship->group.empty());
            CHECK(hull->type == IO::ManifestAssetType::Texture && IsRepeatMipmaps(hull->textureOptions));
            CHECK_MSG(hull->priority == 7, "Priority applies to the last entry");
            CHECK(song->type == IO::ManifestAssetType::Audio && song->group == "music" && song->priority == 0);
            CHECK(font->type == IO::ManifestAssetType::Font && font->fontPixelSize == 32.0f &&
                  font->priority == 3 && font->group == "ui");
        }
        CHECK(m.Entries()[7].type == IO::ManifestAssetType::Raw);
        m.Clear();
        CHECK(m.EntryCount() == 0);
    }

#if defined(FIRE2D_TEST_MANIFEST_OUT)
    // ---------- Кук и чтение .fam с диска: пути как записаны ----------
    {
        IO::AssetManifest m;
        CHECK(m.Load(std::string(FIRE2D_TEST_MANIFEST_OUT) + "/Options.fam"));
        const auto* repeat = Find(m, "Tex/Repeat");
        const auto* pixel  = Find(m, "Tex/Pixel");
        const auto* plain  = Find(m, "Tex/Plain");
        const auto* back   = Find(m, "Tex/Back");
        const auto* ship   = Find(m, "Models/Ship");
        CHECK(repeat && pixel && plain && back && ship);
        if (repeat && pixel && plain && back && ship) {
            CHECK(IsRepeatMipmaps(repeat->textureOptions));
            CHECK(repeat->priority == 5 && repeat->group == "gameplay");
            CHECK(pixel->textureOptions.minFilter == RHI::TextureFilter::Nearest &&
                  pixel->textureOptions.magFilter == RHI::TextureFilter::Nearest &&
                  pixel->textureOptions.wrapU == RHI::TextureWrap::ClampToEdge);
            CHECK(IsDefault(plain->textureOptions));
            CHECK_MSG(IsDefault(back->textureOptions), "a later option overrides an earlier one");
            CHECK(ship->type == IO::ManifestAssetType::Model);
        }
        // Нет файла - false, собранное не тронуто.
        CHECK(!m.Load(std::string(FIRE2D_TEST_MANIFEST_OUT) + "/Missing.fam"));
        CHECK(m.EntryCount() == 5);
    }

    // ---------- .fam из .fres: ключи - с fres://; Load добавляет к собранному ----------
    // (игра запрашивает "fres://Tex/Repeat"; без префикса preload клал бы в кэш
    // под другим ключом). Папка как mount - DirMount сам допишет .fam.
    {
        IO::IMount* mount = Assets::MountDirectory(FIRE2D_TEST_MANIFEST_OUT, /*front*/ true);
        IO::AssetManifest m;
        m.Texture("fres://Extra");
        CHECK(m.Load("fres://Options"));
        CHECK_MSG(m.EntryCount() == 6 && m.Entries()[0].path == "fres://Extra", "Load appends to entries built in code");
        bool prefixed = true;
        for (const auto& e : m.Entries()) prefixed = prefixed && e.path.rfind("fres://", 0) == 0;
        CHECK_MSG(prefixed, "entries of a .fres manifest are fres:// keys");
        CHECK(Find(m, "fres://Tex/Repeat") != nullptr);
        Assets::Unmount(mount);
    }
#endif
}
