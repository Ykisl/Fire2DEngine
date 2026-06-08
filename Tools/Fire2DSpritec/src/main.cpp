// Fire2DSpritec — offline: `.sprite` (declarative) → `.texture` + `.fspr`.
//
// Source синтаксис (text):
//
//   sprite "Hero" {
//       source   "Hero.png"        // path relative to .sprite
//
//       // Pivot (0..1, Y-up). Default = 0.5 0.5 (центр).
//       pivot    0.5 0.0
//
//       // Texture bake options — те же что у Fire2DTexc.
//       mipmaps  true              // default false
//       srgb     false             // default false
//       premul   false             // default false (умножить RGB×A)
//
//       // Y-orientation: engine convention top-down (как видим в PNG).
//       // RHI флипает на upload где это нужно.
//
//       // Future-reserved (пока no-op):
//       // max_size  1024          // downscale до этого max-side
//       // filter    linear        // default filter hint в .fspr
//   }
//
// Output:
//   <out_dir>/<stem>.texture       — F2DT blob (baked pixel data)
//   <out_dir>/<stem>.fspr          — F2SP blob (name, pivot, ссылка на .texture)
//
// `.fspr` хранит texture URI как stem (без extension) — после default
// STRIP_EXT в fire2d_add_pack runtime URI = "fres://<stem>".
//
// CLI:
//   Fire2DSpritec --input <file.sprite>
//                 --output-texture <out.texture>
//                 --output-fspr    <out.fspr>
//                 [--texture-uri   <stem>]   default = stem of --output-texture
//                 [--verbose]

#include "Fire2D/IO/Sprite/Fspr.h"
#include "Fire2D/IO/Sprite/FsprHeader.h"
#include "Fire2D/IO/Texture/Texture.h"
#include "Fire2D/IO/Texture/TextureFlags.h"
#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/IO/Texture/TextureHeader.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#include "Fire2D/IO/Image/PngDecode.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

struct CliArgs {
    fs::path    input;
    fs::path    outTexture;
    fs::path    outFspr;
    std::string textureUri;
    bool        verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DSpritec — compile .sprite → .texture + .fspr\n\n"
        "Usage:\n"
        "  Fire2DSpritec --input <file.sprite>\n"
        "                --output-texture <out.texture>\n"
        "                --output-fspr    <out.fspr>\n"
        "                [--texture-uri <stem>]   default = stem of --output-texture\n"
        "                [--verbose]\n";
}

bool ParseCli(int argc, char** argv, CliArgs& out) {
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::cerr << "Missing " << what << "\n"; return nullptr; }
            return argv[++i];
        };
        if      (a == "--input")           { auto v = next(a.data()); if (!v) return false; out.input      = v; }
        else if (a == "--output-texture")  { auto v = next(a.data()); if (!v) return false; out.outTexture = v; }
        else if (a == "--output-fspr")     { auto v = next(a.data()); if (!v) return false; out.outFspr    = v; }
        else if (a == "--texture-uri")     { auto v = next(a.data()); if (!v) return false; out.textureUri = v; }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.outTexture.empty() || out.outFspr.empty()) {
        PrintUsage(); return false;
    }
    if (out.textureUri.empty()) {
        out.textureUri = out.outTexture.stem().generic_string();
    }
    return true;
}

// --- Tokenizer (line-based) — копия из Fire2DAtlasc ---
struct Decl {
    std::string name;
    std::string source;
    float       pivotX = 0.5f, pivotY = 0.5f;
    bool        mipmaps = false;
    bool        srgb    = false;
    bool        premul  = false;
};

std::vector<std::string> TokenizeLine(std::string_view line) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        if (c == '/' && i + 1 < line.size() && line[i+1] == '/') break;
        if (c == '{' || c == '}') { out.push_back(std::string(1, c)); ++i; continue; }
        if (c == '"') {
            std::string s; ++i;
            while (i < line.size() && line[i] != '"') { s.push_back(line[i]); ++i; }
            if (i < line.size()) ++i;
            out.push_back("\"" + s + "\"");
        } else {
            std::string s;
            while (i < line.size()) {
                const char ch = line[i];
                if (ch == ' ' || ch == '\t' || ch == '\r') break;
                if (ch == '/' && i + 1 < line.size() && line[i+1] == '/') break;
                if (ch == '{' || ch == '}' || ch == '"') break;
                s.push_back(ch); ++i;
            }
            if (!s.empty()) out.push_back(std::move(s));
        }
    }
    return out;
}

std::string StripQuotes(const std::string& tok) {
    if (tok.size() >= 2 && tok.front() == '"' && tok.back() == '"')
        return tok.substr(1, tok.size() - 2);
    return tok;
}

bool ParseBool(const std::string& v, bool& out) {
    if (v == "true"  || v == "1" || v == "yes" || v == "on")  { out = true;  return true; }
    if (v == "false" || v == "0" || v == "no"  || v == "off") { out = false; return true; }
    return false;
}

bool ParseDecl(const std::string& src, Decl& out, std::string& err) {
    std::istringstream stream(src);
    std::string line;
    std::vector<std::string> tokens;
    while (std::getline(stream, line)) {
        auto t = TokenizeLine(line);
        for (auto& tok : t) tokens.push_back(std::move(tok));
    }

    std::size_t i = 0;
    if (i >= tokens.size() || tokens[i] != "sprite") { err = "expected 'sprite'"; return false; }
    ++i;
    if (i >= tokens.size() || tokens[i].empty() || tokens[i].front() != '"') {
        err = "expected sprite name in quotes"; return false;
    }
    out.name = StripQuotes(tokens[i++]);
    if (i >= tokens.size() || tokens[i] != "{") { err = "expected '{'"; return false; }
    ++i;

    while (i < tokens.size() && tokens[i] != "}") {
        const std::string& key = tokens[i];

        if (key == "source") {
            if (i + 1 >= tokens.size()) { err = "source needs value"; return false; }
            out.source = StripQuotes(tokens[i + 1]);
            i += 2;
        } else if (key == "pivot") {
            if (i + 2 >= tokens.size()) { err = "pivot needs X Y"; return false; }
            out.pivotX = std::stof(tokens[i + 1]);
            out.pivotY = std::stof(tokens[i + 2]);
            i += 3;
        } else if (key == "mipmaps" || key == "srgb" || key == "premul") {
            if (i + 1 >= tokens.size()) { err = key + " needs bool"; return false; }
            bool v = false;
            if (!ParseBool(tokens[i + 1], v)) { err = key + ": invalid bool '" + tokens[i+1] + "'"; return false; }
            if      (key == "mipmaps") out.mipmaps = v;
            else if (key == "srgb")    out.srgb    = v;
            else if (key == "premul")  out.premul  = v;
            i += 2;
        } else if (key == "flip_y") {
            // Принимаем для backward compat, но игнорируем — flip всегда applied.
            if (i + 1 >= tokens.size()) { err = "flip_y needs bool"; return false; }
            i += 2;
        } else {
            err = "unknown key: " + key;
            return false;
        }
    }
    if (out.source.empty()) { err = "sprite needs 'source' (path to PNG)"; return false; }
    return true;
}

// --- Texture bake (копия из Fire2DTexc) ---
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

std::vector<uint8_t> SerializeTextureBlob(uint32_t w, uint32_t h,
                                            const std::vector<std::vector<uint8_t>>& mips,
                                            const Decl& d)
{
    std::size_t dataSize = 0;
    for (const auto& m : mips) dataSize += m.size();

    TextureHeader header{};
    std::memcpy(header.magic, kTextureBinaryMagic, 4);
    header.version  = kTextureBinaryVersion;
    header.flags    = 0;
    if (d.srgb)   header.flags |= static_cast<uint16_t>(TextureFlags::SRgb);
    if (d.premul) header.flags |= static_cast<uint16_t>(TextureFlags::PremulAlpha);
    // FlipYBaked НЕ устанавливаем — pixel data в engine convention top-down.
    header.width    = w;
    header.height   = h;
    header.format   = TextureFormat::RGBA8;
    header.mipCount = static_cast<uint16_t>(mips.size());
    header.dataSize = static_cast<uint32_t>(dataSize);

    std::vector<uint8_t> blob(sizeof(header) + dataSize);
    std::memcpy(blob.data(), &header, sizeof(header));
    std::size_t cursor = sizeof(header);
    for (const auto& m : mips) {
        std::memcpy(blob.data() + cursor, m.data(), m.size());
        cursor += m.size();
    }
    return blob;
}

// --- .fspr serialization ---
std::vector<uint8_t> SerializeFsprBlob(const Decl& d, const std::string& textureUri,
                                        uint32_t pixelW, uint32_t pixelH)
{
    // String pool: name + textureUri.
    std::vector<char> pool;
    auto intern = [&](const std::string& s) -> uint32_t {
        const uint32_t off = (uint32_t)pool.size();
        pool.insert(pool.end(), s.begin(), s.end());
        return off;
    };
    const uint32_t nameOff    = intern(d.name);
    const uint16_t nameLen    = (uint16_t)d.name.size();
    const uint32_t textureOff = intern(textureUri);
    const uint16_t textureLen = (uint16_t)textureUri.size();

    const uint64_t poolOff  = sizeof(FsprHeader);
    const uint32_t poolSize = (uint32_t)pool.size();
    const uint64_t total    = poolOff + poolSize;

    std::vector<uint8_t> blob(total, 0);

    FsprHeader h{};
    std::memcpy(h.magic, kFsprBinaryMagic, 4);
    h.version           = kFsprBinaryVersion;
    h.flags             = 0;
    h.nameOffset        = nameOff;
    h.nameLen           = nameLen;
    h.texturePathOffset = textureOff;
    h.texturePathLen    = textureLen;
    h.pivotX            = d.pivotX;
    h.pivotY            = d.pivotY;
    h.pixelW            = pixelW;
    h.pixelH            = pixelH;
    h.stringPoolOffset  = poolOff;
    h.stringPoolSize    = poolSize;
    std::memcpy(blob.data(), &h, sizeof(h));
    if (poolSize > 0)
        std::memcpy(blob.data() + poolOff, pool.data(), poolSize);
    return blob;
}

bool WriteFile(const fs::path& path, const void* data, std::size_t size) {
    const fs::path parent = path.parent_path();
    if (!parent.empty()) fs::create_directories(parent);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)size);
    return f.good();
}

} // namespace

int main(int argc, char** argv) {
    CliArgs args;
    if (!ParseCli(argc, argv, args)) return 1;

    // Read source .sprite.
    std::ifstream f(args.input, std::ios::binary);
    if (!f) { std::cerr << "Cannot read " << args.input << "\n"; return 1; }
    std::stringstream ss; ss << f.rdbuf();
    const std::string src = ss.str();

    Decl decl;
    std::string err;
    if (!ParseDecl(src, decl, err)) {
        std::cerr << "Fire2DSpritec parse error: " << err << "\n";
        return 1;
    }

    // Resolve source PNG relative to .sprite location.
    const fs::path baseDir = args.input.parent_path();
    const fs::path srcPath = baseDir / decl.source;

    // Read source + decode через canonical DecodePng (всегда RGBA8, всегда
    // flipped к GL convention).
    std::ifstream srcFile(srcPath, std::ios::binary | std::ios::ate);
    if (!srcFile) {
        std::cerr << "Fire2DSpritec: cannot open " << srcPath << "\n"; return 1;
    }
    const auto sz = srcFile.tellg();
    srcFile.seekg(0);
    std::vector<uint8_t> srcBytes(static_cast<std::size_t>(sz));
    if (sz > 0) srcFile.read(reinterpret_cast<char*>(srcBytes.data()), sz);

    auto decoded = Fire2D::IO::DecodePng(srcBytes.data(), srcBytes.size());
    if (!decoded.ok()) {
        std::cerr << "Fire2DSpritec: DecodePng failed for " << srcPath
                  << ": " << (decoded.error ? decoded.error : "fail") << "\n";
        return 1;
    }
    const uint32_t w = decoded.width;
    const uint32_t h = decoded.height;
    std::vector<uint8_t> mip0 = std::move(decoded.rgba);

    if (decl.premul) {
        PremultiplyRgba(mip0.data(), std::size_t(w) * h);
    }

    // Mipchain.
    std::vector<std::vector<uint8_t>> mips;
    mips.push_back(std::move(mip0));
    if (decl.mipmaps) {
        uint32_t curW = w, curH = h;
        while (curW > 1 || curH > 1) {
            const auto& prev = mips.back();
            auto next = Downsample2x(prev.data(), curW, curH, 4);
            curW = std::max<uint32_t>(curW / 2, 1);
            curH = std::max<uint32_t>(curH / 2, 1);
            mips.push_back(std::move(next));
        }
    }

    // Serialize & write.
    const auto texBlob  = SerializeTextureBlob(w, h, mips, decl);
    const auto fsprBlob = SerializeFsprBlob(decl, args.textureUri, w, h);

    if (!WriteFile(args.outTexture, texBlob.data(), texBlob.size())) {
        std::cerr << "Cannot write " << args.outTexture << "\n"; return 1;
    }
    if (!WriteFile(args.outFspr, fsprBlob.data(), fsprBlob.size())) {
        std::cerr << "Cannot write " << args.outFspr << "\n"; return 1;
    }

    std::cout << "Fire2DSpritec: " << decl.name
              << " " << w << "x" << h
              << " mips=" << mips.size()
              << " pivot=(" << decl.pivotX << "," << decl.pivotY << ")"
              << " → " << args.outTexture.filename()
              << " (" << texBlob.size() << " B) + "
              << args.outFspr.filename() << " (" << fsprBlob.size() << " B)\n";
    return 0;
}
