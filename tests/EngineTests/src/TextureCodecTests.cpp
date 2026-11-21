// IO::Bc7 / IO::Bc6h / IO::BlockCompression: свои кодировщики и распаковщики
// блочного сжатия текстур.
//
// Здесь - без GPU: блоки, собранные вручную по раскладке формата, распаковываются
// в ожидаемые значения (режим 6 BC7, режим 11 BC6H); круговое качество
// (PSNR / относительная ошибка) на типичных картинках - градиенты, шум, резкие
// края, альфа, сплошные цвета, HDR; half <-> float. Побитовое совпадение
// распаковки с GPU (случайные блоки всех режимов) - RenderTests TextureCompression.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/IO/Texture/Codec/Bc6h.h>
#include <Fire2D/IO/Texture/Codec/Bc7.h>
#include <Fire2D/IO/Texture/Codec/BlockCompression.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

using namespace Fire2D::IO;

namespace {

struct Bits {
    uint8_t block[16] = {};
    int pos = 0;
    void Put(uint32_t v, int n) {
        for (int i = 0; i < n; ++i, ++pos)
            if ((v >> i) & 1u) block[pos / 8] |= uint8_t(1u << (pos % 8));
    }
};

double Psnr(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    double se = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const double d = double(a[i]) - double(b[i]);
        se += d * d;
    }
    const double mse = se / double(a.size());
    return mse <= 1e-12 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}

double RoundTripPsnr(const std::vector<uint8_t>& img, uint32_t w, uint32_t h, Bc7::Quality q) {
    const auto blocks = BlockCompression::CompressBc7(img.data(), w, h, { q });
    return Psnr(img, BlockCompression::DecompressBc7(blocks.data(), w, h));
}

std::vector<uint8_t> Image(uint32_t w, uint32_t h, auto&& fn) {
    std::vector<uint8_t> img(std::size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) fn(x, y, &img[(std::size_t(y) * w + x) * 4]);
    return img;
}

void TestBc7Layout() {
    // Режим 6: концы R0 = 127|p1 -> 255, остальное 0|p1 -> 1; A0 = A1 = 255.
    // Индексы: пиксель 0 -> 0, пиксель 15 -> 15, остальные 8 (вес 34).
    Bits b;
    b.Put(1u << 6, 7);
    b.Put(127, 7); b.Put(0, 7);                 // R0 R1
    b.Put(0, 7); b.Put(0, 7);                   // G0 G1
    b.Put(0, 7); b.Put(0, 7);                   // B0 B1
    b.Put(127, 7); b.Put(127, 7);               // A0 A1
    b.Put(1, 1); b.Put(1, 1);                   // p0 p1
    for (int i = 0; i < 16; ++i) b.Put(i == 0 ? 0 : i == 15 ? 15 : 8, i == 0 ? 3 : 4);
    CHECK(b.pos == 128);
    uint8_t px[64];
    Bc7::DecodeBlock(b.block, px);
    CHECK(px[0] == 255 && px[1] == 1 && px[2] == 1 && px[3] == 255);
    CHECK(px[60] == 1 && px[61] == 1 && px[62] == 1 && px[63] == 255);
    const int mid = ((64 - 34) * 255 + 34 * 1 + 32) >> 6;    // 120
    CHECK(px[4] == mid && px[5] == 1 && px[7] == 255);

    // Зарезервированный режим (байт 0 = 0) - прозрачный чёрный.
    uint8_t zero[16] = {};
    std::memset(px, 0xAB, sizeof(px));
    Bc7::DecodeBlock(zero, px);
    bool allZero = true;
    for (uint8_t v : px) allZero = allZero && v == 0;
    CHECK(allZero);
}

void TestBc7Quality() {
    const uint32_t W = 64, H = 64;
    std::mt19937 rng(7);
    auto gradient = Image(W, H, [](uint32_t x, uint32_t y, uint8_t* p) {
        p[0] = uint8_t(x * 4); p[1] = uint8_t(y * 4); p[2] = uint8_t((x + y) * 2); p[3] = 255;
    });
    auto noise = Image(W, H, [&](uint32_t, uint32_t, uint8_t* p) {
        p[0] = uint8_t(rng()); p[1] = uint8_t(rng()); p[2] = uint8_t(rng()); p[3] = 255;
    });
    // Резкие края: квадраты 3x3 двух цветов - края режут блоки (нужны разбиения).
    auto edges = Image(W, H, [](uint32_t x, uint32_t y, uint8_t* p) {
        const bool a = ((x / 3) + (y / 3)) & 1;
        p[0] = a ? 230 : 20; p[1] = a ? 40 : 200; p[2] = a ? 90 : 160; p[3] = 255;
    });
    auto alpha = Image(W, H, [](uint32_t x, uint32_t y, uint8_t* p) {
        p[0] = uint8_t(200 - x); p[1] = uint8_t(60 + y); p[2] = 128; p[3] = uint8_t(x * 4);
    });
    const double pg = RoundTripPsnr(gradient, W, H, Bc7::Quality::Normal);
    const double pn = RoundTripPsnr(noise,    W, H, Bc7::Quality::Normal);
    const double pe = RoundTripPsnr(edges,    W, H, Bc7::Quality::Normal);
    const double pa = RoundTripPsnr(alpha,    W, H, Bc7::Quality::Normal);
    CHECK_MSG(pg > 45.0, "BC7 gradient PSNR");
    CHECK_MSG(pn > 18.0, "BC7 noise PSNR (worst case: no axis explains white noise)");
    CHECK_MSG(pe > 38.0, "BC7 hard edges PSNR (partitions)");
    CHECK_MSG(pa > 42.0, "BC7 alpha gradient PSNR");
    // Качество не хуже при более полном переборе.
    CHECK(RoundTripPsnr(edges, W, H, Bc7::Quality::Normal) + 0.01 >= RoundTripPsnr(edges, W, H, Bc7::Quality::Fast));
    CHECK(RoundTripPsnr(edges, W, H, Bc7::Quality::Slow) + 0.01 >= RoundTripPsnr(edges, W, H, Bc7::Quality::Normal));

    // Сплошной цвет блока - почти точно (до 1 на канал).
    for (int t = 0; t < 200; ++t) {
        uint8_t px[64], out[64], blk[16];
        const uint8_t c[4] = { uint8_t(rng()), uint8_t(rng()), uint8_t(rng()), uint8_t(t % 2 ? 255 : rng()) };
        for (int i = 0; i < 16; ++i) std::memcpy(px + i * 4, c, 4);
        Bc7::EncodeBlock(px, blk);
        Bc7::DecodeBlock(blk, out);
        int worst = 0;
        for (int i = 0; i < 64; ++i) worst = std::max(worst, std::abs(int(out[i]) - int(px[i])));
        CHECK_MSG(worst <= 1, "BC7 solid color within 1");
    }

    // Непрозрачная картинка остаётся непрозрачной: альфа ровно 255 на любом
    // уровне качества (режим 6 не жертвует p-битом альфы ради цвета).
    for (Bc7::Quality q : { Bc7::Quality::Fast, Bc7::Quality::Normal, Bc7::Quality::Slow })
        for (const auto* img : { &gradient, &noise, &edges }) {
            const auto b = BlockCompression::CompressBc7(img->data(), W, H, { q });
            const auto d = BlockCompression::DecompressBc7(b.data(), W, H);
            bool exact = true;
            for (std::size_t i = 3; i < d.size(); i += 4) exact = exact && d[i] == 255;
            CHECK_MSG(exact, "BC7 opaque image decodes with alpha exactly 255");
        }

    // Не кратная 4 картинка (крутой двумерный градиент): размер сохраняется,
    // края - без мусора.
    auto odd = Image(6, 5, [](uint32_t x, uint32_t y, uint8_t* p) {
        p[0] = uint8_t(x * 40); p[1] = uint8_t(y * 50); p[2] = 77; p[3] = 255;
    });
    const auto blocks = BlockCompression::CompressBc7(odd.data(), 6, 5);
    CHECK(blocks.size() == BlockCompression::Bytes(6, 5) && blocks.size() == 4 * 16);
    const auto back = BlockCompression::DecompressBc7(blocks.data(), 6, 5);
    CHECK(back.size() == odd.size() && Psnr(odd, back) > 30.0);
}

void TestHalf() {
    bool roundTrip = true;
    for (uint32_t h = 0; h <= 0x7BFF; ++h)
        roundTrip = roundTrip && Bc6h::FloatToHalf(Bc6h::HalfToFloat(uint16_t(h))) == h;
    CHECK_MSG(roundTrip, "every finite half survives half -> float -> half");
    CHECK(Bc6h::FloatToHalf(1.0f) == 0x3C00);
    CHECK(Bc6h::FloatToHalf(65504.0f) == 0x7BFF);
    CHECK(Bc6h::FloatToHalf(1e9f) == 0x7BFF);                     // предел, не бесконечность
    CHECK(Bc6h::FloatToHalf(std::ldexp(1.0f, -24)) == 1);         // наименьший денормализованный
    CHECK(Bc6h::FloatToHalf(std::ldexp(1.0f, -25)) == 0);         // ровно половина -> к чётному
    CHECK(Bc6h::FloatToHalf(1.0f + std::ldexp(1.0f, -11)) == 0x3C00);       // половина ULP -> к чётному
    CHECK(Bc6h::FloatToHalf(1.0f + 3.0f * std::ldexp(1.0f, -11)) == 0x3C02);
}

void TestBc6h() {
    // Режим 11, концы 0 и 1023, индексы 0 / 15 / 8.
    Bits b;
    b.Put(0x03, 5);
    for (int c = 0; c < 3; ++c) b.Put(0, 10);
    for (int c = 0; c < 3; ++c) b.Put(1023, 10);
    for (int i = 0; i < 16; ++i) b.Put(i == 0 ? 0 : i == 15 ? 15 : 8, i == 0 ? 3 : 4);
    CHECK(b.pos == 128);
    uint16_t h[48];
    Bc6h::DecodeBlock(b.block, h);
    CHECK(h[0] == 0 && h[45] == 0x7BFF);                          // (0xFFFF * 31) >> 6
    CHECK(h[3] == uint16_t(((((64 - 34) * 0 + 34 * 0xFFFF + 32) >> 6) * 31) >> 6));

    // HDR-картинка: яркость от 0.01 до 4000 по экспоненте + цвет (в блоке - до
    // 3.5 раза: предел режима 11 с концами по 10 бит - ~2.5% в среднем).
    const uint32_t W = 32, H = 32;
    std::vector<float> rgb(W * H * 3);
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) {
            const float lum = 0.01f * std::pow(400000.0f, float(x + y) / float(W + H - 2));
            float* p = &rgb[(y * W + x) * 3];
            p[0] = lum; p[1] = lum * 0.6f; p[2] = lum * (0.2f + 0.02f * float(y));
        }
    const auto blocks = BlockCompression::CompressBc6h(rgb.data(), W, H);
    const auto back   = BlockCompression::DecompressBc6h(blocks.data(), W, H);
    double worst = 0.0, sum = 0.0;
    for (uint32_t i = 0; i < W * H; ++i)
        for (int c = 0; c < 3; ++c) {
            const double a = rgb[i * 3 + c], d = Bc6h::HalfToFloat(back[i * 4 + c]);
            const double rel = std::fabs(d - a) / std::max(a, 1e-3);
            worst = std::max(worst, rel);
            sum += rel;
        }
    CHECK_MSG(sum / (W * H * 3) < 0.04, "BC6H HDR gradient: mean relative error < 4%");
    CHECK_MSG(worst < 0.15, "BC6H HDR gradient: worst relative error < 15%");
    CHECK(back[3] == 0x3C00);                                     // альфа = 1.0
}

} // namespace

void RunTextureCodecTests() {
    Test::Suite s("TextureCodec");
    TestBc7Layout();
    TestBc7Quality();
    TestHalf();
    TestBc6h();
}
