// IO: Crc32 (golden + streaming) + запечённая текстура <-> IO::TextureData (чтение, запись, распаковка без устройства)
// + FlipPixelsY + DirMount / FileSystem::Mount (порядок, overlay, Unmount).
// Blob'ы собираются через packed-структуры (byte-exact).
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/IO/Crc32.h>
#include <Fire2D/IO/DirMount.h>
#include <Fire2D/IO/FileSystem.h>
#include <Fire2D/IO/Image/PngDecode.h>
#include <Fire2D/IO/Image/PngEncode.h>
#include <Fire2D/IO/Texture/ImageConversion.h>
#include <Fire2D/IO/Texture/TextureSerialization.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Graphics/TextureFormatSupport.h>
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

    // ---------- Запечённая текстура (.ftex) <-> IO::TextureData ----------
    // Заголовок собирается байтами (раскладка файла заморожена), читает
    // IO::ReadTextureData, распаковку под устройство - Texture::PrepareData.
    auto read = [](const std::vector<uint8_t>& blob, IO::TextureData& d) {
        return IO::ReadTextureData(blob.data(), blob.size(), d);
    };
    {   // один уровень RGBA8 2x2: байты как есть
        std::vector<uint8_t> px(16);
        for (int i = 0; i < 16; ++i) px[i] = (uint8_t)(i * 7 + 1);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px);
        IO::TextureData d;
        CHECK(read(blob, d));
        CHECK(d.width == 2 && d.height == 2 && d.format == IO::TextureFormat::RGBA8);
        CHECK(d.mipCount == 1 && d.Level(0).size() == 16);
        CHECK(std::memcmp(d.Level(0).data(), px.data(), 16) == 0);   // байт в байт, без переворота
        CHECK(!d.premultiplied && !d.srgb && !d.rowsBottomUp);
        // Передача буфера - без копии: уровни за заголовком того же буфера.
        IO::TextureData moved;
        std::vector<uint8_t> copy = blob;
        const uint8_t* where = copy.data();
        CHECK(IO::ReadTextureData(std::move(copy), moved));
        CHECK(moved.Level(0).data() == where + sizeof(IO::TextureHeader));
    }
    {   // цепочка 4x4 RGBA8: 64 + 16 + 4
        std::vector<uint8_t> px(84, 0xAB);
        auto blob = BuildFtex(4, 4, IO::TextureFormat::RGBA8, 3, px);
        IO::TextureData d;
        CHECK(read(blob, d) && d.mipCount == 3);
        CHECK(d.Level(0).size() == 64 && d.Level(1).size() == 16 && d.Level(2).size() == 4);
        CHECK(d.LevelWidth(2) == 1 && d.LevelHeight(2) == 1);
    }
    {   // R8: байт на пиксель
        std::vector<uint8_t> px(4, 0x10);
        auto blob = BuildFtex(2, 2, IO::TextureFormat::R8, 1, px);
        IO::TextureData d;
        CHECK(read(blob, d) && d.format == IO::TextureFormat::R8 && d.Level(0).size() == 4);
    }
    {   // флаги: sRGB, premultiplied, строки снизу вверх
        std::vector<uint8_t> px(16, 0x40);
        const uint16_t flags = (uint16_t)IO::TextureFlags::PremulAlpha | (uint16_t)IO::TextureFlags::SRgb |
                               (uint16_t)IO::TextureFlags::RowsBottomUp;
        IO::TextureData d;
        CHECK(read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, flags), d));
        CHECK(d.premultiplied && d.srgb && d.rowsBottomUp);
    }
    {   // фильтр: Default (старые ассеты, биты 0), Nearest, Linear; рядом с другими флагами
        std::vector<uint8_t> px(16, 0x55);
        IO::TextureData d;
        CHECK(read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, 0), d) &&
              d.filter == IO::TextureFilterChoice::Default);
        CHECK(read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, IO::EncodeFilter(IO::TextureFilterChoice::Linear)), d) &&
              d.filter == IO::TextureFilterChoice::Linear);
        const uint16_t flags = (uint16_t)IO::TextureFlags::SRgb | IO::EncodeFilter(IO::TextureFilterChoice::Nearest);
        CHECK(IO::ExtractFilter(flags) == IO::TextureFilterChoice::Nearest);
        CHECK(read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, flags), d) &&
              d.filter == IO::TextureFilterChoice::Nearest && d.srgb);
    }
    {   // запись -> чтение: все поля и байты
        IO::TextureData src;
        src.width = 4; src.height = 2; src.format = IO::TextureFormat::RGBA16F;
        src.premultiplied = true; src.filter = IO::TextureFilterChoice::Nearest;
        std::vector<uint8_t> l0(4 * 2 * 8), l1(2 * 1 * 8), l2(1 * 1 * 8);
        for (std::size_t i = 0; i < l0.size(); ++i) l0[i] = uint8_t(i);
        CHECK(src.AddLevel(l0) && src.AddLevel(l1) && src.AddLevel(l2));
        CHECK(!src.AddLevel(l2));   // 4-й уровень 4x2 не бывает: размер не тот
        const auto file = IO::WriteTextureData(src);
        CHECK(file.size() == sizeof(IO::TextureHeader) + l0.size() + l1.size() + l2.size());
        IO::TextureData back;
        CHECK(read(file, back));
        CHECK(back.width == 4 && back.height == 2 && back.format == IO::TextureFormat::RGBA16F &&
              back.mipCount == 3 && back.premultiplied && back.filter == IO::TextureFilterChoice::Nearest);
        CHECK(std::memcmp(back.Level(0).data(), l0.data(), l0.size()) == 0);
        CHECK(IO::WriteTextureData(IO::TextureData{}).empty());   // битые данные не пишутся
    }
    {   // отказы: неизвестный формат, dataSize больше буфера, уровней больше цепочки,
        // версия новее движка, не F2DT
        std::vector<uint8_t> px(16, 0);
        IO::TextureData d;
        std::string error;
        CHECK(!read(BuildFtex(2, 2, IO::TextureFormat::Unknown, 1, px), d));
        CHECK(!read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px, 0, /*dataSize=*/999), d));
        CHECK(!read(BuildFtex(2, 2, IO::TextureFormat::RGBA8, 40, px), d));
        auto newer = BuildFtex(2, 2, IO::TextureFormat::RGBA8, 1, px);
        newer[4] = uint8_t(IO::kTextureBinaryVersion + 1);
        CHECK(!IO::ReadTextureData(newer.data(), newer.size(), d, &error) && error.find("newer") != std::string::npos);
        uint8_t junk[2] = { 1, 2 };
        CHECK(!IO::ReadTextureData(junk, 2, d) && !IO::IsSerializedTexture(junk, 2));
    }
    // Формат: байты на пиксель / уровень, имена
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::RGBA8) == 4);
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::R8) == 1);
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::RGBA16F) == 8);
    CHECK(IO::TextureBytesPerPixel(IO::TextureFormat::Unknown) == 0);
    CHECK(IO::TextureLevelBytes(IO::TextureFormat::BC7, 6, 5) == 4 * 16);
    CHECK(std::string(IO::TextureFormatName(IO::TextureFormat::BC7)) == "BC7");
    CHECK(std::string(IO::TextureFormatName(IO::TextureFormat(200))) == "Unknown");
    // Запрос поддержки без устройства (headless, до OnInit) - Unsupported для всего,
    // а блоки всё равно распаковываются на CPU (данные готовы к заливке позже).
    CHECK(Graphics::GetTextureFormatSupport(IO::TextureFormat::RGBA8) == Graphics::TextureFormatSupport::Unsupported);
    CHECK(Graphics::GetTextureFormatSupport(IO::TextureFormat::BC7) == Graphics::TextureFormatSupport::Unsupported);
    CHECK(!Graphics::SupportsTextureFormat(RHI::PixelFormat::RGBA8));
    {
        std::vector<uint8_t> blk(16, 0);
        blk[0] = 0x40;   // режим 6, всё нули: прозрачный чёрный
        IO::TextureData d;
        CHECK(read(BuildFtex(4, 4, IO::TextureFormat::BC7, 1, blk), d));
        CHECK(Graphics::Texture::PrepareData(d));
        CHECK(d.format == IO::TextureFormat::RGBA8 && d.mipCount == 1 && d.Level(0).size() == 64);
        CHECK(Graphics::Texture::PrepareData(d) && d.format == IO::TextureFormat::RGBA8);   // повторно - как есть
        IO::TextureData bad;
        CHECK(!Graphics::Texture::PrepareData(bad));
    }
    {   // картинка -> TextureData (PNG из IO::EncodePng): RGBA8, один уровень, сверху вниз
        const uint8_t px[8] = { 255, 0, 0, 255,  0, 0, 255, 255 };   // 1x2: красный сверху, синий снизу
        const auto png = IO::EncodePng(px, 1, 2);
        IO::TextureData d;
        CHECK(IO::ReadTextureOrImage(png.data(), png.size(), d));
        CHECK(d.format == IO::TextureFormat::RGBA8 && d.width == 1 && d.height == 2 && d.mipCount == 1);
        CHECK(d.Level(0)[0] == 255 && d.Level(0)[6] == 255);
        std::string error;
        const uint8_t junk[4] = { 1, 2, 3, 4 };
        CHECK(!IO::ReadTextureOrImage(junk, 4, d, &error) && !error.empty());
    }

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
