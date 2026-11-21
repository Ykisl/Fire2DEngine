#include "TextureDecode.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/TextureFormatSupport.h"
#include "Fire2D/IO/Texture/Codec/BlockCompression.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <atomic>
#include <cstring>
#include <string>
#include <vector>

namespace Fire2D::Graphics::detail {

namespace {

void FlipRows(uint8_t* px, uint32_t w, uint32_t h, uint32_t bpp) {
    const std::size_t row = std::size_t(w) * bpp;
    std::vector<uint8_t> tmp(row);
    for (uint32_t y = 0; y < h / 2; ++y) {
        uint8_t* a = px + y * row;
        uint8_t* b = px + (h - 1 - y) * row;
        std::memcpy(tmp.data(), a, row);
        std::memcpy(a, b, row);
        std::memcpy(b, tmp.data(), row);
    }
}

} // namespace

bool DecodeForDevice(const IO::TextureData& in, IO::TextureData& out) {
    if (!IO::IsBlockCompressed(in.format)) return false;
    // Без устройства (headless, фоновый поток до OnInit) - тоже распаковка: такие
    // данные подходят любому устройству.
    if (GetTextureFormatSupport(in) == TextureFormatSupport::Native) return false;

    const bool bc7 = in.format == IO::TextureFormat::BC7;
    static std::atomic<bool> warned[2]{};
    if (!warned[bc7 ? 0 : 1].exchange(true)) {
        const bool srgb = in.srgb && ColorPipeline::LinearEnabled();
        FIRE2D_WARN(std::string("Texture: ") + IO::TextureFormatName(in.format) + " blocks are decoded on the CPU (" +
                    (!CurrentDevice() ? "no render device"
                     : !SupportsTextureFormat(in.format, srgb) ? "format not supported by the device"
                                                               : "cooked for the other row order") + ")");
    }

    out = IO::TextureData{};
    out.width         = in.width;
    out.height        = in.height;
    out.format        = bc7 ? IO::TextureFormat::RGBA8 : IO::TextureFormat::RGBA16F;
    out.srgb          = in.srgb;
    out.premultiplied = in.premultiplied;
    out.filter        = in.filter;
    for (uint32_t i = 0; i < in.mipCount; ++i) {
        const uint32_t w = in.LevelWidth(i), h = in.LevelHeight(i);
        const uint8_t* blocks = in.Level(i).data();
        std::vector<uint8_t> px;
        if (bc7) {
            px = IO::BlockCompression::DecompressBc7(blocks, w, h);
        } else {
            const auto halfs = IO::BlockCompression::DecompressBc6h(blocks, w, h);
            px.resize(halfs.size() * sizeof(uint16_t));
            std::memcpy(px.data(), halfs.data(), px.size());
        }
        if (in.rowsBottomUp) FlipRows(px.data(), w, h, bc7 ? 4 : 8);   // в соглашение движка: сверху вниз
        out.AddLevel(px);
    }
    return true;
}

} // namespace Fire2D::Graphics::detail
