// Fire2DTexc - offline: PNG/JPG/TGA/BMP/HDR → .ftex (Fire2D Texture).
//
// Usage:
//   Fire2DTexc --input <image> --output <name.ftex>
//              [--mipmaps]            генерить mipchain box-filter'ом
//              [--srgb]               пометить как sRGB color space
//              [--premul]             умножить RGB на A (premultiplied)
//              [--single-channel]     R8 (только красный канал)
//              [--filter <nearest|linear>]
//              [--compression <auto|none|bc7|bc6h>]  блочное сжатие (IO::BlockCompression)
//              [--platform <windows|linux|web|android>]  для auto (дефолт - windows)
//              [--quality <fast|normal|slow>]    перебор кодировщика BC7
//              [--flip-y]             сжатые блоки - для бэкенда с началом снизу (GL / WebGL):
//                                     кодируется перевёрнутая картинка, TextureData::rowsBottomUp
//              [--verbose]
//
// auto (политика платформы): windows / linux - BC7 (HDR-исходник - BC6H); web и
// android - без сжатия (ASTC / ETC2 - позже). Без сжатия всегда: --single-channel
// (R8), filter nearest (пиксель-арт), стороны не кратны 4. Явный bc7 / bc6h на
// картинке, не кратной 4, - ошибка. HDR без сжатия - RGBA16F (half float).
//
// Файл пишет IO::WriteTextureData (TextureSerialization.h) - раскладку знает только он.
//
// Engine convention: pixel data в .ftex лежит **top-down** (row 0 = top
// of image, PNG-natural). RHI слой адаптирует под native UV-convention
// backend'а на upload'е. Исключение - сжатые блоки: их нельзя перевернуть на
// заливке, поэтому под GL кук кодирует уже перевёрнутую картинку (--flip-y).
//
// BC7 - RGBA (8 бит/пиксель вместо 32); BC6H - HDR RGB (из .hdr или LDR-картинки,
// переведённой в линейные значения). Верхний уровень сжатой текстуры - стороны
// кратны 4 (D3D12); иначе BC7 откатывается на RGBA8 с предупреждением.

#include "Fire2D/IO/Image/PngDecode.h"
#include "Fire2D/IO/Texture/Codec/Bc6h.h"
#include "Fire2D/IO/Texture/Codec/Radiance.h"
#include "Fire2D/IO/Texture/Codec/BlockCompression.h"
#include "Fire2D/IO/Texture/TextureSerialization.h"

#include "Mips.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

enum class Compression { Auto, None, Bc7, Bc6h };

struct CliArgs {
    fs::path input;
    fs::path output;
    bool     mipmaps        = false;
    bool     srgb           = false;
    bool     premultiplied  = false;
    bool     singleChannel  = false;
    bool     flipY          = false;
    bool     verbose        = false;
    Compression  compression = Compression::None;
    std::string  platform    = "windows";
    Bc7::Quality quality     = Bc7::Quality::Normal;
    Fire2D::IO::TextureFilterChoice filter =
        Fire2D::IO::TextureFilterChoice::Default;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DTexc - compile PNG/JPG/TGA/HDR into .ftex blob\n\n"
        "Usage:\n"
        "  Fire2DTexc --input <image> --output <name.ftex>\n"
        "             [--mipmaps] [--srgb] [--premul]\n"
        "             [--single-channel] [--filter <nearest|linear>]\n"
        "             [--compression <auto|none|bc7|bc6h>] [--platform <windows|linux|web|android>]\n"
        "             [--quality <fast|normal|slow>]\n"
        "             [--flip-y] [--verbose]\n";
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
        else if (a == "--filter") {
            auto v = next(a.data()); if (!v) return false;
            const std::string_view s = v;
            if      (s == "nearest") out.filter = Fire2D::IO::TextureFilterChoice::Nearest;
            else if (s == "linear")  out.filter = Fire2D::IO::TextureFilterChoice::Linear;
            else {
                std::cerr << "Fire2DTexc: unknown filter '" << s
                          << "' (expected nearest|linear). Trilinear is "
                             "implicit when filter=linear + --mipmaps.\n";
                return false;
            }
        }
        else if (a == "--compression") {
            auto v = next(a.data()); if (!v) return false;
            const std::string_view s = v;
            if      (s == "auto") out.compression = Compression::Auto;
            else if (s == "none") out.compression = Compression::None;
            else if (s == "bc7")  out.compression = Compression::Bc7;
            else if (s == "bc6h") out.compression = Compression::Bc6h;
            else { std::cerr << "Fire2DTexc: unknown compression '" << s << "' (expected auto|none|bc7|bc6h)\n"; return false; }
        }
        else if (a == "--platform") {
            auto v = next(a.data()); if (!v) return false;
            out.platform = v;
            if (out.platform != "windows" && out.platform != "linux" && out.platform != "web" &&
                out.platform != "android") {
                std::cerr << "Fire2DTexc: unknown platform '" << out.platform
                          << "' (expected windows|linux|web|android)\n";
                return false;
            }
        }
        else if (a == "--quality") {
            auto v = next(a.data()); if (!v) return false;
            const std::string_view s = v;
            if      (s == "fast")   out.quality = Bc7::Quality::Fast;
            else if (s == "normal") out.quality = Bc7::Quality::Normal;
            else if (s == "slow")   out.quality = Bc7::Quality::Slow;
            else { std::cerr << "Fire2DTexc: unknown quality '" << s << "' (expected fast|normal|slow)\n"; return false; }
        }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.output.empty()) { PrintUsage(); return false; }
    return true;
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

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

float SrgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

} // namespace

int main(int argc, char** argv) {
    CliArgs args;
    if (!ParseCli(argc, argv, args)) return 1;

    std::ifstream f(args.input, std::ios::binary | std::ios::ate);
    if (!f) {
        std::cerr << "Fire2DTexc: cannot open " << args.input << "\n";
        return 1;
    }
    const auto sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> srcBytes(static_cast<std::size_t>(sz));
    if (sz > 0) f.read(reinterpret_cast<char*>(srcBytes.data()), sz);

    const bool hdrInput = Lower(args.input.extension().string()) == ".hdr" || Fire2D::IO::IsRadiance(srcBytes.data(),srcBytes.size());
    const bool autoChoice = args.compression == Compression::Auto;
    if (autoChoice) {
        // Политика платформы (см. шапку); размер проверяется после декода.
        const bool pc = args.platform == "windows" || args.platform == "linux";
        if (hdrInput)                                                    args.compression = Compression::Bc6h;
        else if (!pc || args.singleChannel ||
                 args.filter == Fire2D::IO::TextureFilterChoice::Nearest) args.compression = Compression::None;
        else                                                             args.compression = Compression::Bc7;
    }
    if (hdrInput && args.compression == Compression::Bc7) {
        std::cerr << "Fire2DTexc: " << args.input.filename()
                  << ": an HDR image is stored as BC6H or RGBA16F (compression none), not BC7\n";
        return 1;
    }
    if (args.singleChannel && args.compression != Compression::None) {
        std::cerr << "Fire2DTexc: --single-channel is already 1 byte per pixel (R8) - compression ignored\n";
        args.compression = Compression::None;
    }

    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;   // LDR
    std::vector<float>   rgbF;   // HDR / BC6H
    if (hdrInput) {
        Fire2D::IO::TextureData image;
        std::string error;
        if (!Fire2D::IO::DecodeRadiance(srcBytes.data(),srcBytes.size(),image,&error)) {
            std::cerr << "Fire2DTexc: " << args.input << ": " << error << "\n";
            return 1;
        }
        w=image.width;
        h=image.height;
        rgbF.resize(size_t(w)*h*3);
        for (size_t p=0;p<size_t(w)*h;++p) {
            uint16_t rgb[3];
            std::memcpy(rgb,image.storage.data()+p*8,sizeof rgb);
            for (int c=0;c<3;++c) rgbF[p*3+c]=Fire2D::IO::Bc6h::HalfToFloat(rgb[c]);
        }
    } else {
        auto decoded = Fire2D::IO::DecodePng(srcBytes.data(), srcBytes.size());
        if (!decoded.ok()) {
            std::cerr << "Fire2DTexc: DecodePng failed for " << args.input
                      << ": " << (decoded.error ? decoded.error : "fail") << "\n";
            return 1;
        }
        w = decoded.width;
        h = decoded.height;
        rgba = std::move(decoded.rgba);
    }

    // Сжатие: верхний уровень кратен 4 (BC в D3D12). auto тихо оставляет без
    // сжатия (иконки, UI нечётного размера; HDR - RGBA16F), явный выбор - ошибка.
    if (args.compression != Compression::None && (w % 4 != 0 || h % 4 != 0)) {
        if (!autoChoice) {
            std::cerr << "Fire2DTexc: " << args.input.filename() << " is " << w << "x" << h << " - "
                      << (args.compression == Compression::Bc6h ? "BC6H" : "BC7")
                      << " needs sides divisible by 4 (resize the image or use compression none)\n";
            return 1;
        }
        if (args.verbose)
            std::cout << "Fire2DTexc: " << args.input.filename() << " is " << w << "x" << h
                      << " - not divisible by 4, stored uncompressed\n";
        args.compression = Compression::None;
    }
    // Блоки под бэкенд с началом снизу: кодируется перевёрнутая картинка.
    const bool flip = args.flipY && args.compression != Compression::None;
    if (args.flipY && !flip && args.verbose)
        std::cout << "Fire2DTexc: --flip-y applies to compressed blocks only - pixels stay top-down\n";

    TextureData data;
    data.width         = w;
    data.height        = h;
    data.srgb          = args.srgb;
    data.premultiplied = args.premultiplied;
    data.rowsBottomUp  = flip;
    data.filter        = args.filter;

    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::vector<uint8_t>> levels;
    if (hdrInput || args.compression == Compression::Bc6h) {
        if (!hdrInput) {
            // LDR -> линейные значения (sRGB-кривая снимается, если картинка sRGB).
            rgbF.resize(std::size_t(w) * h * 3);
            for (std::size_t i = 0; i < std::size_t(w) * h; ++i)
                for (int c = 0; c < 3; ++c) {
                    const float v = float(rgba[i * 4 + c]) / 255.0f;
                    rgbF[i * 3 + c] = args.srgb ? SrgbToLinear(v) : v;
                }
        }
        data.srgb = false;   // HDR - всегда линейный
        if (flip) Texc::FlipRows(rgbF, w, h, 3);
        auto mips = Texc::BuildFloatMips(std::move(rgbF), w, h, args.mipmaps);
        uint32_t lw = w, lh = h;
        for (const auto& m : mips) {
            if (args.compression == Compression::Bc6h) {
                levels.push_back(BlockCompression::CompressBc6h(m.data(), lw, lh));
            } else {
                // RGBA16F без сжатия: half float, альфа 1.
                std::vector<uint8_t> px(std::size_t(lw) * lh * 8);
                auto* half = reinterpret_cast<uint16_t*>(px.data());
                for (std::size_t p = 0; p < std::size_t(lw) * lh; ++p) {
                    for (int c = 0; c < 3; ++c) half[p * 4 + c] = Bc6h::FloatToHalf(m[p * 3 + c]);
                    half[p * 4 + 3] = 0x3C00;
                }
                levels.push_back(std::move(px));
            }
            lw = std::max(lw / 2, 1u);
            lh = std::max(lh / 2, 1u);
        }
        data.format = args.compression == Compression::Bc6h ? TextureFormat::BC6H : TextureFormat::RGBA16F;
    } else {
        const uint32_t channels = args.singleChannel ? 1u : 4u;
        std::vector<uint8_t> mip0;
        if (args.singleChannel) {
            mip0.resize(std::size_t(w) * h);
            for (std::size_t i = 0; i < std::size_t(w) * h; ++i) mip0[i] = rgba[i * 4];
        } else {
            mip0 = std::move(rgba);
        }
        if (args.premultiplied && channels == 4) PremultiplyRgba(mip0.data(), std::size_t(w) * h);
        if (flip) Texc::FlipRows(mip0, w, h, channels);
        auto mips = Texc::BuildMips(std::move(mip0), w, h, channels, args.mipmaps);
        if (args.compression == Compression::Bc7) {
            data.format = TextureFormat::BC7;
            uint32_t lw = w, lh = h;
            for (const auto& m : mips) {
                levels.push_back(BlockCompression::CompressBc7(m.data(), lw, lh, Bc7::EncodeOptions{ args.quality, 1.0f }));
                lw = std::max(lw / 2, 1u);
                lh = std::max(lh / 2, 1u);
            }
        } else {
            data.format = args.singleChannel ? TextureFormat::R8 : TextureFormat::RGBA8;
            levels = std::move(mips);
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    for (const auto& m : levels) data.AddLevel(m);
    const std::vector<uint8_t> blob = WriteTextureData(data);
    if (blob.empty()) {
        std::cerr << "Fire2DTexc: internal error - levels do not match " << TextureFormatName(data.format) << "\n";
        return 1;
    }

    if (!WriteFile(args.output, blob.data(), blob.size())) {
        std::cerr << "Fire2DTexc: cannot write " << args.output << "\n";
        return 1;
    }

    std::cout << "Fire2DTexc: " << args.input.filename()
              << " " << w << "x" << h << " " << TextureFormatName(data.format)
              << " mips=" << data.mipCount
              << " " << blob.size() << "B";
    if (args.compression != Compression::None)
        std::cout << " (" << std::fixed << std::setprecision(2) << seconds << " s"
                  << (flip ? ", rows bottom-up" : "") << ")";
    std::cout << " → " << args.output << "\n";
    return 0;
}
