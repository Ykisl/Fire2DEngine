// AssetManager: ReadAssetBytes (disk fallback + fres:// guard), sprite registry,
// frame keep-alive (THE documented weak-cache trap). Pure-cpu (no device).
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Audio/AudioClip.h>
#include <Fire2D/Graphics/AtlasSprite.h>
#include <Fire2D/Math/Rect.h>

#include <fstream>
#include <filesystem>
#include <memory>
#include <vector>

using namespace Fire2D;

void RunAssetCacheTests() {
    Test::Suite s("AssetCache");

    // ---------- ReadAssetBytes (static) ----------
    {
        std::filesystem::path tmp =
            std::filesystem::temp_directory_path() / "fire2d_asset_test.bin";
        std::ofstream of(tmp, std::ios::binary);
        const unsigned char payload[] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01 };
        if (of) {
            of.write((const char*)payload, sizeof(payload));
            of.close();
            std::vector<uint8_t> out;
            CHECK(AssetManager::ReadAssetBytes(tmp.string(), out));   // disk fallback
            CHECK(out.size() == sizeof(payload));
            CHECK(out.size() == 5 && out[0] == 0xDE && out[4] == 0x01);
            std::error_code ec; std::filesystem::remove(tmp, ec);
        }
        std::vector<uint8_t> out2;
        CHECK(!AssetManager::ReadAssetBytes("fres://nope_unmounted", out2)); // fres:// no disk-fallback
        CHECK(!AssetManager::ReadAssetBytes(
            (std::filesystem::temp_directory_path() / "fire2d_missing_q.bin").string(), out2));
    }

    // ---------- sprite registry + Assets:: indirection ----------
    {
        AssetManager mgr;
        Assets::SetCurrent(&mgr);

        Graphics::AtlasSprite spr;            // null texture OK headless
        spr.uvRect    = { 0.25f, 0.5f, 0.5f, 0.25f };
        spr.pixelSize = { 32, 16 };
        spr.pivot     = { 0.0f, 1.0f };
        mgr.RegisterSprite("hero", spr);

        const Graphics::AtlasSprite* got = mgr.GetSprite("hero");
        CHECK(got != nullptr);
        CHECK_NEAR(got->uvRect.x, 0.25, 1e-6);
        CHECK_NEAR(got->uvRect.width, 0.5, 1e-6);
        CHECK_NEAR(got->pixelSize.x, 32.0, 1e-6);
        CHECK_NEAR(got->pivot.y, 1.0, 1e-6);
        CHECK(mgr.GetSprite("missing") == nullptr);

        CHECK(Assets::GetSprite("hero") == got);   // global routes to current
        Assets::SetCurrent(nullptr);
        CHECK(Assets::GetSprite("hero") == nullptr);
    }

    // ---------- frame keep-alive (weak cache + strong keep-alive list) ----------
    {
        AssetManager mgr;
        Assets::SetCurrent(&mgr);

        std::weak_ptr<AudioClip> w;
        {
            auto beep = AudioClip::MakeSineBeep(440.0f, 0.02f);  // pure-cpu, no device
            w = beep;
            mgr.CacheAudioClip("beep", beep);
        }   // caller's shared_ptr dropped
        CHECK(!w.expired());          // frame keep-alive holds a strong ref...
        mgr.EndFrameKeepAlive();
        CHECK(w.expired());           // ...released at frame end, weak cache lets it die

        Assets::SetCurrent(nullptr);
    }

    // ---------- Clear ----------
    {
        AssetManager mgr;
        Assets::SetCurrent(&mgr);
        Graphics::AtlasSprite spr;
        mgr.RegisterSprite("a", spr);
        mgr.RegisterSprite("b", spr);
        CHECK(mgr.GetSprite("a") != nullptr);
        mgr.Clear();
        CHECK(mgr.GetSprite("a") == nullptr);     // registry cleared
        Assets::SetCurrent(nullptr);
    }
}
