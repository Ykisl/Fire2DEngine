// Fire2DTexc — offline: PNG/JPG/TGA/BMP → .texture (Fire2D Texture).
//
// Usage:
//   Fire2DTexc --input <png> --output <name.texture>
//              [--mipmaps]            генерить mipchain box-filter'ом
//              [--srgb]               пометить как sRGB color space
//              [--premul]             умножить RGB на A (premultiplied)
//              [--single-channel]     R8 (только красный канал)
//              [--flip-y]             flip mip-rows вертикально при packing'е
//              [--verbose]

#include "Fire2D/IO/Texture/Texture.h"
#include "Fire2D/IO/Texture/TextureFlags.h"
#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/IO/Texture/TextureHeader.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

struct CliArgs {
    fs::path input;
    fs::path output;
    bool     mipmaps        = false;
    bool     srgb           = false;
    bool     premultiplied  = false;
    bool     singleChannel  = false;
    bool     flipY          = false;
    bool     verbose        = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DTexc — compile PNG/JPG/TGA into .texture blob\n\n"
        "Usage:\n"
        "  Fire2DTexc --input <image> --output <name.texture>\n"
        "             [--mipmaps] [--srgb] [--premul]\n"
        "             [--single-channel] [--flip-y] [--verbose]\n";
}

bool ParseCli(int argc, char** argv, CliArgs& out) {
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << what << "\n";
                return nullptr;
            }
            return argv[++i];
        };

        if      (a == "--input")          { auto v = next(a.data()); if (!v) return false; out.input  = v; }
        else if (a == "--output")         { auto v = next(a.data()); if (!v) return false; out.output = v; }
        else if (a == "--mipmaps")        { out.mipmaps = true; }
        else if (a == "--srgb")           { out.srgb = true; }
        else if (a == "--premul")         { out.premultiplied = true; }
        else if (a == "--single-channel") { out.singleChannel = true; }
        else if (a == "--flip-y")         { out.flipY = true; }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.output.empty()) { PrintUsage(); return false; }
    return true;
}

// Box-filter downsample 2× по каждой оси. (w,h) -> (max(w/2,1), max(h/2,1)).
// channels — bytes per pixel (1 или 4).
std::vector<uint8_t> Downsample2x(const uint8_t* src,
                                    uint32_t srcW, uint32_t srcH,
                                    uint32_t channels) {
    const uint32_t dstW = std::max<uint32_t>(srcW / 2, 1);
    const uint32_t dstH = std::max<uint32_t>(srcH / 2, 1);
    std::vector<uint8_t> dst(static_cast<std::size_t>(dstW) * dstH * channels);

    for (uint32_t y = 0; y < dstH; ++y) {
        for (uint32_t x = 0; x < dstW; ++x) {
            const uint32_t sx0 = std::min(x * 2,     srcW - 1);
            const uint32_t sx1 = std::min(x * 2 + 1, srcW - 1);
            const uint32_t sy0 = std::min(y * 2,     srcH - 1);
            const uint32_t sy1 = std::min(y * 2 + 1, srcH - 1);

            for (uint32_t c = 0; c < channels; ++c) {
                uint32_t sum =
                    src[(sy0 * srcW + sx0) * channels + c] +
                    src[(sy0 * srcW + sx1) * channels + c] +
                    src[(sy1 * srcW + sx0) * channels + c] +
                    src[(sy1 * srcW + sx1) * channels + c];
                dst[(y * dstW + x) * channels + c] = static_cast<uint8_t>(sum / 4);
            }
        }
    }
    return dst;
}

void FlipVerticalInPlace(uint8_t* pixels, uint32_t w, uint32_t h, uint32_t channels) {
    const std::size_t rowBytes = std::size_t(w) * channels;
    std::vector<uint8_t> tmp(rowBytes);
    for (uint32_t y = 0; y < h / 2; ++y) {
        const uint32_t other = h - 1 - y;
        std::memcpy(tmp.data(),                  pixels + y * rowBytes,     rowBytes);
        std::memcpy(pixels + y * rowBytes,       pixels + other * rowBytes, rowBytes);
        std::memcpy(pixels + other * rowBytes,   tmp.data(),                rowBytes);
    }
}

void PremultiplyRgba(uint8_t* pixels, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        uint8_t* p = pixels + i * 4;
        const uint16_t a = p[3];
        p[0] = static_cast<uint8_t>((uint16_t(p[0]) * a) / 255);
        p[1] = static_cast<uint8_t>((uint16_t(p[1]) * a) / 255);
        p[2] = static_cast<uint8_t>((uint16_t(p[2]) * a) / 255);
    }
}

bool WriteFile(const fs::path& path, const void* data, std::size_t size) {
    const fs::path parent = path.parent_path();
    if (!parent.empty()) fs::create_directories(parent);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return f.good();
}

} // namespace

int main(int argc, char** argv) {
    CliArgs args;
    if (!ParseCli(argc, argv, args)) return 1;

    // Decode source через stb_image. Запросим RGBA или R в зависимости от
    // --single-channel.
    const int requestedChannels = args.singleChannel ? 1 : 4;
    int srcW = 0, srcH = 0, srcChannels = 0;
    uint8_t* raw = stbi_load(args.input.string().c_str(),
                              &srcW, &srcH, &srcChannels, requestedChannels);
    if (!raw) {
        std::cerr << "Fire2DTexc: stb_image failed for " << args.input
                  << ": " << stbi_failure_reason() << "\n";
        return 1;
    }

    const uint32_t channels = static_cast<uint32_t>(requestedChannels);
    const uint32_t w        = static_cast<uint32_t>(srcW);
    const uint32_t h        = static_cast<uint32_t>(srcH);

    // Копируем в свой vector и сразу освобождаем stb-аллокацию.
    std::vector<uint8_t> mip0(raw, raw + std::size_t(w) * h * channels);
    stbi_image_free(raw);

    if (args.flipY) {
        FlipVerticalInPlace(mip0.data(), w, h, channels);
    }
    if (args.premultiplied && channels == 4) {
        PremultiplyRgba(mip0.data(), std::size_t(w) * h);
    }

    // Build mipchain (если --mipmaps).
    std::vector<std::vector<uint8_t>> mips;
    mips.push_back(std::move(mip0));
    uint32_t curW = w, curH = h;
    if (args.mipmaps) {
        while (curW > 1 || curH > 1) {
            const auto& prev = mips.back();
            auto next = Downsample2x(prev.data(), curW, curH, channels);
            curW = std::max<uint32_t>(curW / 2, 1);
            curH = std::max<uint32_t>(curH / 2, 1);
            mips.push_back(std::move(next));
        }
    }

    // Compute total dataSize.
    std::size_t dataSize = 0;
    for (const auto& m : mips) dataSize += m.size();

    TextureHeader header{};
    std::memcpy(header.magic, kTextureBinaryMagic, 4);
    header.version  = kTextureBinaryVersion;
    header.flags    = 0;
    if (args.srgb)          header.flags |= static_cast<uint16_t>(TextureFlags::SRgb);
    if (args.premultiplied) header.flags |= static_cast<uint16_t>(TextureFlags::PremulAlpha);
    if (args.flipY)         header.flags |= static_cast<uint16_t>(TextureFlags::FlipYBaked);
    header.width    = w;
    header.height   = h;
    header.format   = args.singleChannel ? TextureFormat::R8 : TextureFormat::RGBA8;
    header.mipCount = static_cast<uint16_t>(mips.size());
    header.dataSize = static_cast<uint32_t>(dataSize);

    // Serialize: header + concatenated mips.
    std::vector<uint8_t> blob(sizeof(header) + dataSize);
    std::memcpy(blob.data(), &header, sizeof(header));
    std::size_t cursor = sizeof(header);
    for (const auto& m : mips) {
        std::memcpy(blob.data() + cursor, m.data(), m.size());
        cursor += m.size();
    }

    if (!WriteFile(args.output, blob.data(), blob.size())) {
        std::cerr << "Fire2DTexc: cannot write " << args.output << "\n";
        return 1;
    }

    std::cout << "Fire2DTexc: " << args.input.filename()
              << " " << w << "x" << h
              << " ch=" << channels
              << " mips=" << header.mipCount
              << " " << blob.size() << "B"
              << " → " << args.output << "\n";
    return 0;
}
