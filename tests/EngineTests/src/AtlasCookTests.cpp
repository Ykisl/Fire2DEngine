// AtlasCookTests - .spriteatlas, запечённый НАСТОЯЩИМ Fire2DAtlasc при билде
// (tests/EngineTests/atlases -> FIRE2D_TEST_ATLAS_OUT):
//   * Sheet.spriteatlas - готовый атлас как есть (image + rect + grid): UV по
//     прямоугольникам в пикселях с верхнего левого угла, пропуск пустых клеток,
//     приоритет pivot'ов, текстура = исходная картинка без переворота;
//   * SheetRepack.spriteatlas - нарезка листа + отдельный файл, перепаковка с
//     padding/extrude: пиксели кусков переехали без искажений.

#include "TestHarness.h"

#include "Fire2D/IO/SpriteAtlas/Fsa.h"
#include "Fire2D/IO/Texture/TextureSerialization.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace Fire2D;

namespace {

std::vector<uint8_t> ReadBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}

struct CookedSprite {
    float uvX, uvY, uvW, uvH;
    uint32_t pixelW, pixelH;
    float pivotX, pivotY;
};

struct CookedAtlas {
    bool ok = false;
    std::string texturePath;
    std::map<std::string, CookedSprite> sprites;
    uint32_t texW = 0, texH = 0;
    std::vector<uint8_t> pixels;   // RGBA8, top-down

    // Пиксель атласа в координатах спрайта (sx, sy от его верхнего левого угла).
    const uint8_t* SpritePixel(const CookedSprite& s, uint32_t sx, uint32_t sy) const {
        const uint32_t x0 = uint32_t(std::lround(s.uvX * texW));
        const uint32_t y0 = uint32_t(std::lround(s.uvY * texH));
        return &pixels[((y0 + sy) * texW + (x0 + sx)) * 4];
    }
};

CookedAtlas Load(const std::string& fsaPath, const std::string& ftexPath) {
    CookedAtlas a;
    const auto fsa = ReadBytes(fsaPath);
    const auto tex = ReadBytes(ftexPath);
    if (fsa.size() < sizeof(IO::FsaHeader)) return a;

    IO::FsaHeader h;
    std::memcpy(&h, fsa.data(), sizeof h);
    if (std::memcmp(h.magic, IO::kFsaBinaryMagic, 4) != 0) return a;
    const char* pool = reinterpret_cast<const char*>(fsa.data() + h.stringPoolOffset);
    a.texturePath.assign(pool + h.texturePathOffset, h.texturePathLen);
    for (uint32_t i = 0; i < h.spriteCount; ++i) {
        IO::FsaSpriteEntry e;
        std::memcpy(&e, fsa.data() + sizeof(IO::FsaHeader) + i * sizeof e, sizeof e);
        a.sprites[std::string(pool + e.nameOffset, e.nameLen)] =
            { e.uvX, e.uvY, e.uvW, e.uvH, e.pixelW, e.pixelH, e.pivotX, e.pivotY };
    }

    IO::TextureData td;
    if (!IO::ReadTextureData(tex.data(), tex.size(), td) || td.format != IO::TextureFormat::RGBA8) return a;
    a.texW = td.width;
    a.texH = td.height;
    a.pixels.assign(td.Level(0).begin(), td.Level(0).end());
    a.ok = a.pixels.size() == size_t(a.texW) * a.texH * 4;
    return a;
}

bool IsColor(const uint8_t* p, uint8_t r, uint8_t g, uint8_t b) {
    return p[0] == r && p[1] == g && p[2] == b && p[3] == 255;
}

} // namespace

void RunAtlasCookTests() {
    Test::Suite s("AtlasCook");
#if defined(FIRE2D_TEST_ATLAS_OUT)
    const std::string out = FIRE2D_TEST_ATLAS_OUT;

    // ---------- Готовый атлас как есть ----------
    {
        const CookedAtlas a = Load(out + "/Sheet.fsa", out + "/Sheet_atlas.ftex");
        CHECK(a.ok);
        if (a.ok) {
            CHECK(a.texturePath == "Sheet_atlas");
            CHECK(a.texW == 64 && a.texH == 48);          // картинка без перепаковки
            // Сетка 4x3, count 8: клетки 3, 5, 7 пустые -> пропущены, номера
            // остальных не сдвинулись. Плюс "wide" из rect.
            CHECK(a.sprites.size() == 6);
            for (const char* n : { "cell_0", "cell_1", "cell_2", "cell_4", "cell_6", "wide" })
                CHECK_MSG(a.sprites.count(n) == 1, n);
            CHECK(a.sprites.count("cell_3") == 0 && a.sprites.count("cell_5") == 0);
            CHECK(a.sprites.count("cell_8") == 0);          // за count

            if (a.sprites.count("cell_1") && a.sprites.count("cell_4") && a.sprites.count("wide")) {
                const CookedSprite& c1 = a.sprites.at("cell_1");
                CHECK_NEAR(c1.uvX, 16.0 / 64.0, 1e-6);     // inset false: ровно по пикселям
                CHECK_NEAR(c1.uvY, 0.0, 1e-6);              // верхний ряд = v 0 (top-down)
                CHECK_NEAR(c1.uvW, 16.0 / 64.0, 1e-6);
                CHECK_NEAR(c1.uvH, 16.0 / 48.0, 1e-6);
                CHECK(c1.pixelW == 16 && c1.pixelH == 16);
                CHECK_NEAR(c1.pivotX, 0.5, 1e-6);           // default_pivot 0.5 0.0
                CHECK_NEAR(c1.pivotY, 0.0, 1e-6);

                const CookedSprite& c4 = a.sprites.at("cell_4");
                CHECK_NEAR(c4.uvY, 16.0 / 48.0, 1e-6);      // второй ряд

                const CookedSprite& w = a.sprites.at("wide");
                CHECK_NEAR(w.uvY, 32.0 / 48.0, 1e-6);
                CHECK_NEAR(w.uvW, 0.5, 1e-6);
                CHECK(w.pixelW == 32 && w.pixelH == 16);
                CHECK_NEAR(w.pivotX, 0.25, 1e-6);           // inline pivot rect'а
                CHECK_NEAR(w.pivotY, 0.5, 1e-6);
            }
            if (a.sprites.count("cell_6")) {
                const CookedSprite& c6 = a.sprites.at("cell_6");
                CHECK_NEAR(c6.pivotX, 1.0, 1e-6);           // pivot "cell_6" 1 1
                CHECK_NEAR(c6.pivotY, 1.0, 1e-6);
            }
            // Текстура = исходник, строка 0 = верх картинки (как PNG).
            CHECK(IsColor(&a.pixels[0], 255, 0, 0));                           // (0,0) красный
            CHECK(IsColor(&a.pixels[(32 * 64 + 0) * 4], 255, 0, 255));          // (0,32) magenta
            // Цвет под UV каждого спрайта - его клетка.
            if (a.sprites.count("cell_2") && a.sprites.count("cell_6") && a.sprites.count("wide")) {
                CHECK(IsColor(a.SpritePixel(a.sprites.at("cell_2"), 8, 8), 0, 0, 255));
                CHECK(IsColor(a.SpritePixel(a.sprites.at("cell_6"), 8, 8), 255, 255, 0));
                CHECK(IsColor(a.SpritePixel(a.sprites.at("wide"), 31, 15), 255, 0, 255));
            }
        }
    }

    // ---------- Нарезка + отдельный файл, перепаковка ----------
    {
        const CookedAtlas a = Load(out + "/SheetRepack.fsa", out + "/SheetRepack_atlas.ftex");
        CHECK(a.ok);
        if (a.ok) {
            CHECK(a.texturePath == "SheetRepack_atlas");
            CHECK(a.sprites.size() == 6);                   // 5 клеток + single
            CHECK(a.texW == a.texH && (a.texW & (a.texW - 1)) == 0);   // упакован в POT
            const struct { const char* name; uint8_t r, g, b; } expect[] = {
                { "cell_0", 255, 0, 0 }, { "cell_1", 0, 255, 0 }, { "cell_2", 0, 0, 255 },
                { "cell_4", 255, 255, 255 }, { "cell_6", 255, 255, 0 }, { "single", 0, 255, 255 },
            };
            for (const auto& e : expect) {
                if (!a.sprites.count(e.name)) { CHECK_MSG(false, e.name); continue; }
                const CookedSprite& sp = a.sprites.at(e.name);
                // Углы куска - его цвет (переехал целиком, без сдвига).
                CHECK_MSG(IsColor(a.SpritePixel(sp, 0, 0), e.r, e.g, e.b), e.name);
                CHECK_MSG(IsColor(a.SpritePixel(sp, sp.pixelW - 1, sp.pixelH - 1), e.r, e.g, e.b), e.name);
                // extrude 1: пиксель сразу за кромкой - копия кромки.
                const uint8_t* bleed = a.SpritePixel(sp, sp.pixelW, 0);
                CHECK_MSG(IsColor(bleed, e.r, e.g, e.b), e.name);
            }
            if (a.sprites.count("cell_0")) {
                CHECK_NEAR(a.sprites.at("cell_0").pivotX, 0.5, 1e-6);   // pivot сетки
                CHECK_NEAR(a.sprites.at("cell_0").pivotY, 0.5, 1e-6);
            }
        }
    }
#else
    std::printf("    (Fire2DAtlasc not built - atlas cook fixtures skipped)\n");
#endif
}
