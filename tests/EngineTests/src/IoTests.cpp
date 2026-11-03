// IO: Crc32 (golden + streaming) + .ftex F2DT decode (DecodeFromMemory CPU half)
// + FlipPixelsY + DirMount / FileSystem::Mount (порядок, overlay, Unmount).
// Blob'ы собираются через packed-структуры (byte-exact).
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/IO/Crc32.h>
#include <Fire2D/IO/DirMount.h>
#include <Fire2D/IO/FileSystem.h>
#include <Fire2D/IO/Image/PngDecode.h>
#include <Fire2D/IO/Texture/Texture.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/RHI/RHITypes.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>

using namespace Fire2D;
using IO::Crc32;

namespace {
// Собрать .ftex blob: header + dataSize байт payload'а.
std::vector<uint8_t> BuildFtex(uint32_t w, uint32_t h, IO::TextureFormat fmt,
                               uint16_t mipCount, const std::vector<uint8_t>& data,
                               uint16_t flags = 0, uint32_t dataSizeOverride = 0xFFFFFFFF) {
    IO::TextureHeader hd{};
    std::memcpy(hd.magic, IO::kTextureBinaryMagic, 4);
    hd.version  = IO::kTextureBinaryVersion;
    hd.flags    = flags;
    hd.width    = w;
    hd.height   = h;
    hd.format   = fmt;
    hd.mipCount = mipCount;
    hd.dataSize = (dataSizeOverride == 0xFFFFFFFF) ? (uint32_t)data.size() : dataSizeOverride;
    hd.reserved = 0;
    std::vector<uint8_t> blob(sizeof(hd) + data.size());
    std::memcpy(blob.data(), &hd, sizeof(hd));
    if (!data.empty()) std::memcpy(blob.data() + sizeof(hd), data.data(), data.size());
    return blob;
}

void WriteText(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
}

std::string AsText(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}
}

void RunIoTests() {
    Test::Suite s("IO");

    // ---------- Crc32 ----------
    CHECK(Crc32::Compute("123456789", 9) == 0xCBF43926u);   // canonical golden
    CHECK(Crc32::Compute("", 0) == 0x00000000u);            // empty
    {   // streaming == one-shot
        const char* buf = "the quick brown fox";
        std::size_t n = std::strlen(buf);
        Crc32 c; c.Update(buf, 5); c.Update(buf + 5, n - 5);
        CHECK(c.Final() == Crc32::Compute(buf, n));
    }
    {   // Reset re-usability
        Crc32 c; c.Update("XYZ", 3); (void)c.Final();
        c.Reset(); c.Update("123456789", 9);
        CHECK(c.Final() == 0xCBF43926u);
    }

    // ---------- .ftex F2DT decode (CPU half: DecodeFromMemory) ----------
    {   // single-mip RGBA8 2x2
        std::vector<uint8_t> px(16);
        for (int i = 0; i < 16; ++i) px[i] = (uint8_t)(i * 7 + 1);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok);
        CHECK(d.width == 2 && d.height == 2);
        CHECK(d.format == RHI::PixelFormat::RGBA8);
        CHECK(d.mips.size() == 1 && d.mips[0].size() == 16);
        CHECK(std::memcmp(d.mips[0].data(), px.data(), 16) == 0); // byte-exact, no flip
        CHECK(!d.premultiplied);
    }
    {   // mipchain 4x4 RGBA8: 64+16+4 = 84
        std::vector<uint8_t> px(84, 0xAB);
        auto blob = BuildFtex(4, 4, IO::TextureFormat::RGBA8, 3, px);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok && d.mips.size() == 3);
        CHECK(d.mips[0].size() == 64 && d.mips[1].size() == 16 && d.mips[2].size() == 4);
    }
    {   // R8: bpp 1
        std::vector<uint8_t> px(4, 0x10);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::R8, 1, px);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok && d.format == RHI::PixelFormat::R8 && d.mips[0].size() == 4);
    }
    {   // PremulAlpha flag
        std::vector<uint8_t> px(16, 0x40);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px,
                              (uint16_t)IO::TextureFlags::PremulAlpha);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok && d.premultiplied);
    }
    {   // Filter=Default (flags=0): backward-compat sentinel - old .ftex
        std::vector<uint8_t> px(16, 0x55);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, /*flags=*/0);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok);
        CHECK(d.filter == IO::TextureFilterChoice::Default);
    }
    {   // Filter=Nearest round-trip via EncodeFilter
        std::vector<uint8_t> px(16, 0x55);
        const uint16_t flags = IO::EncodeFilter(IO::TextureFilterChoice::Nearest);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, flags);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok);
        CHECK(d.filter == IO::TextureFilterChoice::Nearest);
    }
    {   // Filter=Linear round-trip via EncodeFilter
        std::vector<uint8_t> px(16, 0x55);
        const uint16_t flags = IO::EncodeFilter(IO::TextureFilterChoice::Linear);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, flags);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok);
        CHECK(d.filter == IO::TextureFilterChoice::Linear);
    }
    {   // Combined: SRgb | EncodeFilter(Nearest) - both detected, no bit overlap.
        // ExtractFilter pulls the filter sub-field without disturbing other flags.
        const uint16_t flags = (uint16_t)IO::TextureFlags::SRgb
                             | IO::EncodeFilter(IO::TextureFilterChoice::Nearest);
        CHECK(IO::ExtractFilter(flags) == IO::TextureFilterChoice::Nearest);
        CHECK((flags & (uint16_t)IO::TextureFlags::SRgb) != 0);
        // And round-trip through .ftex blob → DecodeFromMemory preserves filter.
        std::vector<uint8_t> px(16, 0x55);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, flags);
        auto d = Graphics::Texture::DecodeFromMemory(blob.data(), blob.size());
        CHECK(d.ok);
        CHECK(d.filter == IO::TextureFilterChoice::Nearest);
    }
    {   // rejection: unknown format
        std::vector<uint8_t> px(16, 0);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::Unknown, 1, px);
        CHECK(!Graphics::Texture::DecodeFromMemory(blob.data(), blob.size()).ok);
    }
    {   // rejection: dataSize lies (claims more than buffer holds)
        std::vector<uint8_t> px(16, 0);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, 0, /*dataSize=*/999);
        CHECK(!Graphics::Texture::DecodeFromMemory(blob.data(), blob.size()).ok);
    }
    {   // rejection: tiny non-F2DT buffer
        uint8_t junk[2] = { 1, 2 };
        CHECK(!Graphics::Texture::DecodeFromMemory(junk, 2).ok);
    }
    // TextureBytesPerPixel helper
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::RGBA8) == 4);
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::R8) == 1);
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::Unknown) == 0);

    // ---------- FlipPixelsY (header-only, no fixture) ----------
    {   // 1x4 RGBA: each row filled with its index; flip reverses, twice = identity
        const uint32_t w = 1, h = 4, ch = 4;
        std::vector<uint8_t> a(w * h * ch);
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t k = 0; k < ch; ++k) a[y * ch + k] = (uint8_t)y;
        std::vector<uint8_t> b = a;
        IO::FlipPixelsY(b.data(), w, h, ch);
        CHECK(b[0 * ch] == 3 && b[3 * ch] == 0);          // rows reversed
        IO::FlipPixelsY(b.data(), w, h, ch);
        CHECK(b == a);                                     // involution
    }
    {   // h<2 no-op; null no-op
        std::vector<uint8_t> one(4, 7);
        IO::FlipPixelsY(one.data(), 1, 1, 4); CHECK(one[0] == 7);
        IO::FlipPixelsY(nullptr, 2, 2, 4);                 // must not crash
        CHECK(true);
    }

    // ---------- DirMount ----------
    namespace fs = std::filesystem;
    const fs::path base = fs::temp_directory_path() / "fire2d_dirmount_test";
    std::error_code ec;
    fs::remove_all(base, ec);
    const fs::path dirA = base / "a";
    const fs::path dirB = base / "b";
    WriteText(dirA / "plain.txt",          "plain");
    WriteText(dirA / "sub" / "deep.bin",   "deep");
    WriteText(dirA / "tiles_atlas.png",    "png-bytes");     // raw: ключ без расширения
    WriteText(dirA / "cooked.ftex",        "ftex-bytes");    // cooked побеждает raw
    WriteText(dirA / "cooked.png",         "png-bytes");
    WriteText(dirA / "lvl.v2.bgl",         "level");         // точный путь с точками
    WriteText(base / "outside.txt",        "secret");        // за пределами root
    WriteText(dirA / "dirmount_test" / "shared.txt", "from-a");
    WriteText(dirB / "dirmount_test" / "shared.txt", "from-b");
    WriteText(dirB / "dirmount_test" / "only_b.txt", "only-b");
    {
        IO::DirMount m(dirA);
        std::vector<uint8_t> out;
        CHECK(m.ReadAsset("plain.txt", out) && AsText(out) == "plain");
        CHECK(m.ReadAsset("sub/deep.bin", out) && AsText(out) == "deep");
        CHECK(m.ReadAsset("tiles_atlas", out) && AsText(out) == "png-bytes");
        CHECK(m.ReadAsset("cooked", out) && AsText(out) == "ftex-bytes");
        CHECK(m.ReadAsset("lvl.v2.bgl", out) && AsText(out) == "level");
        CHECK(m.ReadAsset("./sub/../plain.txt", out) && AsText(out) == "plain");
        CHECK(!m.ReadAsset("missing", out));
        CHECK(!m.ReadAsset("", out));
        CHECK(!m.ReadAsset("sub", out));                      // папка - не ассет
        CHECK(!m.ReadAsset("../outside.txt", out));           // за root - нельзя
        CHECK(!m.ReadAsset("sub/../../outside.txt", out));
        CHECK(!m.ReadAsset((base / "outside.txt").string(), out));   // абсолютный
        CHECK(m.Exists("tiles_atlas") && m.Exists("sub/deep.bin"));
        CHECK(!m.Exists("missing") && !m.Exists("../outside.txt"));
    }
    {   // Свой список расширений: .png не в нём - ключ без расширения не находится.
        IO::DirMount m(dirA, { ".ftex" });
        std::vector<uint8_t> out;
        CHECK(!m.ReadAsset("tiles_atlas", out));
        CHECK(m.ReadAsset("cooked", out) && AsText(out) == "ftex-bytes");
    }

    // ---------- FileSystem::Mount / Unmount: порядок и overlay ----------
    {
        auto& vfs = IO::FileSystem::Instance();
        std::vector<uint8_t> out;
        CHECK(vfs.Mount(nullptr) == nullptr);

        IO::IMount* back  = vfs.Mount(std::make_unique<IO::DirMount>(dirB));
        CHECK(back != nullptr);
        CHECK(vfs.ReadAsset("fres://dirmount_test/shared.txt", out) && AsText(out) == "from-b");

        // В конец: уже смонтированный b по-прежнему первый.
        IO::IMount* tail = vfs.Mount(std::make_unique<IO::DirMount>(dirA));
        CHECK(vfs.ReadAsset("fres://dirmount_test/shared.txt", out) && AsText(out) == "from-b");
        CHECK(vfs.Unmount(tail));

        // В начало: overlay перекрывает одноимённый ключ, остальное - из b.
        IO::IMount* front = vfs.Mount(std::make_unique<IO::DirMount>(dirA), true);
        CHECK(vfs.ReadAsset("fres://dirmount_test/shared.txt", out) && AsText(out) == "from-a");
        CHECK(vfs.ReadAsset("dirmount_test/only_b.txt", out) && AsText(out) == "only-b");
        CHECK(vfs.Exists("fres://tiles_atlas"));

        CHECK(vfs.Unmount(front));
        CHECK(!vfs.Unmount(front));                            // уже снят
        CHECK(vfs.ReadAsset("fres://dirmount_test/shared.txt", out) && AsText(out) == "from-b");
        CHECK(!vfs.Exists("fres://tiles_atlas"));

        CHECK(vfs.Unmount(back));
        CHECK(!vfs.ReadAsset("fres://dirmount_test/shared.txt", out));
    }
    fs::remove_all(base, ec);
}
