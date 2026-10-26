// Fire2DTexc - offline: PNG/JPG/TGA/BMP → .ftex (Fire2D Texture).
//
// Usage:
//   Fire2DTexc --input <png> --output <name.ftex>
//              [--mipmaps]            генерить mipchain box-filter'ом
//              [--srgb]               пометить как sRGB color space
//              [--premul]             умножить RGB на A (premultiplied)
//              [--single-channel]     R8 (только красный канал)
//              [--verbose]
//
// Engine convention: pixel data в .ftex лежит **top-down** (row 0 = top
// of image, PNG-natural - как мы видим картинку). RHI слой адаптирует под
// native UV-convention backend'а на upload'е. Никаких per-tool flip опций.

#include "Fire2D/IO/Image/PngDecode.h"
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
    bool     verbose        = false;
    Fire2D::IO::TextureFilterChoice filter =
        Fire2D::IO::TextureFilterChoice::Default;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DTexc - compile PNG/JPG/TGA into .ftex blob\n\n"
        "Usage:\n"
        "  Fire2DTexc --input <image> --output <name.ftex>\n"
        "             [--mipmaps] [--srgb] [--premul]\n"
        "             [--single-channel] [--filter <nearest|linear>]\n"
        "             [--verbose]\n";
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
        else if (a == "--filter") {
            if (i + 1 >= argc) {
                std::cerr << "Fire2DTexc: --filter requires a value (nearest|linear)\n";
                return false;
            }
            std::string_view v = argv[++i];
            if      (v == "nearest") out.filter = Fire2D::IO::TextureFilterChoice::Nearest;
            else if (v == "linear")  out.filter = Fire2D::IO::TextureFilterChoice::Linear;
            else {
                std::cerr << "Fire2DTexc: unknown filter '" << v
                          << "' (expected nearest|linear). Trilinear is "
                             "implicit when filter=linear + --mipmaps. Other "
                             "filter modes (anisotropic, etc.) are reserved "
                             "but not yet supported.\n";
                return false;
            }
        }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.output.empty()) { PrintUsage(); return false; }
    return true;
}

// Box-filter downsample 2× по каждой оси. (w,h) -> (max(w/2,1), max(h/2,1)).
// channels - bytes per pixel (1 или 4).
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

    // Read bytes + decode через canonical DecodePng (всегда RGBA8, всегда
    // flipped к GL convention). single-channel = drop'аем G/B/A после decode'а.
    std::ifstream f(args.input, std::ios::binary | std::ios::ate);
    if (!f) {
        std::cerr << "Fire2DTexc: cannot open " << args.input << "\n";
        return 1;
    }
    const auto sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> srcBytes(static_cast<std::size_t>(sz));
    if (sz > 0) f.read(reinterpret_cast<char*>(srcBytes.data()), sz);

    auto decoded = Fire2D::IO::DecodePng(srcBytes.data(), srcBytes.size());
    if (!decoded.ok()) {
        std::cerr << "Fire2DTexc: DecodePng failed for " << args.input
                  << ": " << (decoded.error ? decoded.error : "fail") << "\n";
        return 1;
    }

    const uint32_t w = decoded.width;
    const uint32_t h = decoded.height;
    const uint32_t channels = args.singleChannel ? 1u : 4u;

    std::vector<uint8_t> mip0;
    if (args.singleChannel) {
        // Берём R-канал из RGBA8 буфера.
        mip0.resize(std::size_t(w) * h);
        for (std::size_t i = 0; i < std::size_t(w) * h; ++i) {
            mip0[i] = decoded.rgba[i * 4];
        }
    } else {
        mip0 = std::move(decoded.rgba);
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
    header.flags |= Fire2D::IO::EncodeFilter(args.filter);
    // FlipYBaked НЕ устанавливаем - engine convention: pixel data всегда
    // top-down (PNG-natural). RHI слой адаптирует под native UV-convention
    // backend'а (GL flips on upload, Vulkan/D3D as-is).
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
