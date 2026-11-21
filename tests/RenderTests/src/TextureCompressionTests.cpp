// BC7 / BC6H на живом устройстве: своя распаковка (IO::Bc7 / IO::Bc6h) против
// аппаратной - до бита.
//
// Случайные 128-битные блоки (BC7 - каждого из 8 режимов, BC6H - режима 11,
// который пишет наш кодировщик) проходят запись/чтение ассета, создаются
// Texture::Create (блоки - на GPU как есть), рисуются 1:1 в RGBA8 и читаются обратно. BC6H -
// через HalfBits.shader: биты half побайтно (float-цели не читаются). Те же
// блоки с другим порядком строк (rowsBottomUp) Texture::Create распаковывает на CPU -
// картинка обязана совпасть. Плюс мипы 8x8 -> 1x1 (уровни меньше блока).

#include "TestHarness.h"

#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Shader.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Graphics/TextureFormatSupport.h>
#include <Fire2D/IO/Shader/ShaderSerialization.h>
#include <Fire2D/IO/Texture/Codec/Bc6h.h>
#include <Fire2D/IO/Texture/Codec/Bc7.h>
#include <Fire2D/IO/Texture/Codec/BlockCompression.h>
#include <Fire2D/IO/Texture/TextureSerialization.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace Fire2D::Shading {
extern const std::uint8_t kShader_HalfBits[];
extern const std::size_t  kShader_HalfBits_Size;
}

using namespace Fire2D;
using namespace Fire2D::Graphics;

namespace {

// Данные текстуры из уровней; через запись и чтение ассета (как с диска).
IO::TextureData Data(IO::TextureFormat fmt, uint32_t w, uint32_t h, bool rowsBottomUp,
                     const std::vector<std::vector<uint8_t>>& mips) {
    IO::TextureData d;
    d.width = w; d.height = h; d.format = fmt; d.rowsBottomUp = rowsBottomUp;
    for (const auto& m : mips) d.AddLevel(m);
    IO::TextureData back;
    IO::ReadTextureData(IO::WriteTextureData(d), back);
    return back;
}

std::shared_ptr<Texture> Load(const IO::TextureData& data) {
    TextureOptions o;
    o.minFilter = RHI::TextureFilter::Nearest;
    o.magFilter = RHI::TextureFilter::Nearest;
    return Texture::Create(data, o);
}

// Строки снизу вверх -> сверху вниз (и наоборот), bpp байт на пиксель.
std::vector<uint8_t> FlipRows(const std::vector<uint8_t>& px, uint32_t w, uint32_t h, uint32_t bpp) {
    std::vector<uint8_t> out(px.size());
    const std::size_t row = std::size_t(w) * bpp;
    for (uint32_t y = 0; y < h; ++y) std::memcpy(&out[y * row], &px[(h - 1 - y) * row], row);
    return out;
}

std::vector<uint8_t> Draw(const std::shared_ptr<Texture>& tex, uint32_t w, uint32_t h, Material* mat) {
    RenderTextureOptions o;
    o.colorFormat = RHI::PixelFormat::RGBA8;
    o.filter      = RHI::TextureFilter::Nearest;
    auto rt = RenderTexture::Create(w, h, o);
    if (!rt || !tex) return {};
    if (mat) Blit(tex, *rt, *mat);
    else     Blit(tex, *rt);
    const PixelReadback r = rt->ReadPixels();
    return r.ok ? r.pixels : std::vector<uint8_t>{};
}

// Первое расхождение - в лог (номер блока / режим для разбора).
int Mismatches(const std::vector<uint8_t>& got, const std::vector<uint8_t>& want, uint32_t w, const char* what) {
    if (got.size() != want.size()) return int(want.size());
    int bad = 0;
    for (std::size_t i = 0; i < want.size(); ++i)
        if (got[i] != want[i]) {
            if (bad++ == 0) {
                const std::size_t px = i / 4;
                std::printf("    %s: first mismatch at pixel (%zu, %zu) channel %zu: gpu %d, cpu %d\n", what,
                            px % w, px / w, i % 4, int(got[i]), int(want[i]));
            }
        }
    return bad;
}

void Bc7Fuzz(RHI::IRenderDevice* device) {
    const uint32_t blocksW = 128, blocksH = 4, W = blocksW * 4, H = blocksH * 4;
    std::mt19937 rng(20261121u);
    std::vector<uint8_t> blocks(std::size_t(blocksW) * blocksH * 16);
    for (std::size_t b = 0; b < blocksW * blocksH; ++b) {
        uint8_t* blk = &blocks[b * 16];
        for (int i = 0; i < 16; ++i) blk[i] = uint8_t(rng());
        const int mode = int(b % 8);                                   // все режимы поровну
        blk[0] = uint8_t((blk[0] & ~((2u << mode) - 1u)) | (1u << mode));
    }
    const bool gl = device->IsYFlipped();
    const std::vector<uint8_t> decoded = IO::BlockCompression::DecompressBc7(blocks.data(), W, H);
    for (int pass = 0; pass < 2; ++pass) {
        const bool baked = pass == 0 ? gl : !gl;   // 0 - блоки на GPU, 1 - распаковка на CPU
        if (pass == 0 && !device->SupportsTextureFormat(RHI::PixelFormat::BC7)) {
            CHECK_MSG(true, "BC7 not supported - GPU comparison skipped");
            continue;
        }
        auto tex = Load(Data(IO::TextureFormat::BC7, W, H, baked, { blocks }));
        CHECK_MSG(tex != nullptr, "BC7 .ftex loads");
        const std::vector<uint8_t> got = Draw(tex, W, H, nullptr);
        // Блоки rowsBottomUp описывают картинку снизу вверх: сверху вниз - перевёрнутая распаковка.
        const std::vector<uint8_t> expect = baked ? FlipRows(decoded, W, H, 4) : decoded;
        const int bad = Mismatches(got, expect, W, pass == 0 ? "BC7 GPU" : "BC7 CPU path");
        CHECK_MSG(bad == 0, pass == 0 ? "BC7: CPU decode == GPU decode for random blocks of all 8 modes"
                                      : "BC7: CPU fallback (other row order) == decoded image");
    }
}

void Bc6hFuzz(RHI::IRenderDevice* device) {
    if (!device->SupportsTextureFormat(RHI::PixelFormat::BC6H)) {
        CHECK_MSG(true, "BC6H not supported - GPU comparison skipped");
        return;
    }
    IO::ShaderData shaderData;
    auto shader = IO::ReadShaderData(Shading::kShader_HalfBits, Shading::kShader_HalfBits_Size, shaderData)
                      ? Shader::Create(shaderData) : nullptr;
    CHECK_MSG(shader != nullptr, "HalfBits shader loads");
    if (!shader) return;
    const uint32_t blocksW = 64, blocksH = 4, W = blocksW * 4, H = blocksH * 4;
    std::mt19937 rng(77u);
    std::vector<uint8_t> blocks(std::size_t(blocksW) * blocksH * 16);
    for (std::size_t b = 0; b < blocksW * blocksH; ++b) {
        // Режим 11: 5 бит режима, концы 6 x 10 бит, индексы 3 + 15 x 4 бита.
        uint8_t* blk = &blocks[b * 16];
        std::memset(blk, 0, 16);
        int pos = 0;
        auto put = [&](uint32_t v, int n) {
            for (int i = 0; i < n; ++i, ++pos)
                if ((v >> i) & 1u) blk[pos / 8] |= uint8_t(1u << (pos % 8));
        };
        put(0x03, 5);
        for (int e = 0; e < 6; ++e) put(rng() & 1023u, 10);
        for (int i = 0; i < 16; ++i) put(rng(), i == 0 ? 3 : 4);
    }
    const bool gl = device->IsYFlipped();
    const std::vector<uint16_t> halfs = IO::BlockCompression::DecompressBc6h(blocks.data(), W, H);
    std::vector<uint8_t> decoded(halfs.size() * 2);
    std::memcpy(decoded.data(), halfs.data(), decoded.size());
    const std::vector<uint8_t> top = gl ? FlipRows(decoded, W, H, 8) : decoded;   // RGBA16F сверху вниз
    auto tex = Load(Data(IO::TextureFormat::BC6H, W, H, gl, { blocks }));
    CHECK_MSG(tex != nullptr, "BC6H .ftex loads");
    Material mat(shader);
    int bad = 0;
    for (int pair = 0; pair < 2; ++pair) {
        mat.SetFloat("_Pair", float(pair));
        const std::vector<uint8_t> got = Draw(tex, W, H, &mat);
        std::vector<uint8_t> want(std::size_t(W) * H * 4);
        for (std::size_t p = 0; p < std::size_t(W) * H; ++p) {
            const uint8_t* s = &top[p * 8];
            if (pair == 0) std::memcpy(&want[p * 4], s, 4);                         // R, G
            else { want[p * 4] = s[4]; want[p * 4 + 1] = s[5]; want[p * 4 + 2] = 0; want[p * 4 + 3] = 0; }   // B
        }
        bad += Mismatches(got, want, W, pair == 0 ? "BC6H R/G" : "BC6H B");
    }
    CHECK_MSG(bad == 0, "BC6H: CPU decode == GPU decode (mode 11 blocks) to the bit");
}

void Mips(RHI::IRenderDevice* device) {
    // 8x8 с мипами 4x4, 2x2, 1x1 (уровни меньше блока - целый блок данных).
    std::vector<std::vector<uint8_t>> mips;
    for (uint32_t s = 8; s >= 1; s /= 2) {
        std::vector<uint8_t> px(std::size_t(s) * s * 4);
        for (std::size_t i = 0; i < px.size(); i += 4) { px[i] = uint8_t(s * 30); px[i + 1] = 90; px[i + 2] = 200; px[i + 3] = 255; }
        mips.push_back(IO::BlockCompression::CompressBc7(px.data(), s, s));
    }
    auto tex = Load(Data(IO::TextureFormat::BC7, 8, 8, device->IsYFlipped(), mips));
    CHECK_MSG(tex != nullptr, "BC7 8x8 with mips down to 1x1 loads");
    const std::vector<uint8_t> got = Draw(tex, 8, 8, nullptr);
    CHECK(got.size() == 8 * 8 * 4 && std::abs(int(got[0]) - 240) <= 2 && std::abs(int(got[2]) - 200) <= 2);
}

void Support(RHI::IRenderDevice* device) {
    using Graphics::TextureFormatSupport;
    // Несжатое - всегда как есть, неизвестное - никак.
    CHECK(GetTextureFormatSupport(IO::TextureFormat::RGBA8) == TextureFormatSupport::Native);
    CHECK(GetTextureFormatSupport(IO::TextureFormat::RGBA8, true) == TextureFormatSupport::Native);
    CHECK(GetTextureFormatSupport(IO::TextureFormat::R8) == TextureFormatSupport::Native);
    CHECK(GetTextureFormatSupport(IO::TextureFormat::Unknown) == TextureFormatSupport::Unsupported);
    CHECK(GetTextureFormatSupport(IO::TextureFormat(200)) == TextureFormatSupport::Unsupported);
    CHECK(Graphics::SupportsTextureFormat(RHI::PixelFormat::RGBA8));
    CHECK(!Graphics::SupportsTextureFormat(RHI::PixelFormat::Unknown));
    // Блоки: как есть - ровно когда устройство их читает, иначе распаковка на CPU.
    for (auto [fmt, px] : { std::pair{ IO::TextureFormat::BC7, RHI::PixelFormat::BC7 },
                            std::pair{ IO::TextureFormat::BC6H, RHI::PixelFormat::BC6H } }) {
        const bool hw = device->SupportsTextureFormat(px);
        CHECK(GetTextureFormatSupport(fmt) == (hw ? TextureFormatSupport::Native : TextureFormatSupport::Decoded));
        CHECK(Graphics::SupportsTextureFormat(fmt) == hw);
        CHECK(Graphics::SupportsTextureFormat(px) == hw);
    }
    // Конкретные данные: запрос == решение Texture::Create (формат текстуры на GPU)
    // для обоих порядков строк; чужой порядок - всегда распаковка.
    std::vector<uint8_t> px(8 * 8 * 4, 200);
    const auto blocks = IO::BlockCompression::CompressBc7(px.data(), 8, 8);
    for (const bool baked : { false, true }) {
        const IO::TextureData data = Data(IO::TextureFormat::BC7, 8, 8, baked, { blocks });
        const TextureFormatSupport support = GetTextureFormatSupport(data);
        if (baked != device->IsYFlipped()) CHECK(support == TextureFormatSupport::Decoded);
        auto tex = Load(data);
        CHECK(tex != nullptr);
        const RHI::PixelFormat expect = support == TextureFormatSupport::Native ? RHI::PixelFormat::BC7
                                                                                : RHI::PixelFormat::RGBA8;
        CHECK_MSG(tex && tex->Format() == expect, "GetTextureFormatSupport(data) matches how Texture::Create uploads it");
    }
    CHECK(std::string(Graphics::TextureFormatSupportName(TextureFormatSupport::Decoded)) == "Decoded");
}

} // namespace

void RunTextureCompressionTests(RHI::IRenderDevice* device) {
    Test::Suite suite("TextureCompression");
    if (!device) return;
    Bc7Fuzz(device);
    Bc6hFuzz(device);
    Mips(device);
    Support(device);
}
