// Fire2DManifestc - текст .manifest → бинарный F2DM blob.
//
// Source format (line-based, простой парсер):
//
//   // комментарии
//   // base - optional directive в начале файла (или где угодно; last-wins).
//   //   "/"   → пути from assets root (default, backward-compat).
//   //   "./"  → пути relative к manifest dir; финальный prefix вычисляется
//   //          из манифеста pos'а под --assets-root.
//   //   "any/sub/" → произвольный prefix, prepend'ится ко всем entries.
//   base "./"
//
//   // <type> "<path>" [key=value ...]
//   texture "Sprites/Player"      group=gameplay priority=10
//   texture "Sprites/Enemy"       group=gameplay
//   font    "SegoeUI"             pixel_size=64
//   audio   "Audio/laser"         group=sfx
//   shader  "Sprite"
//
// Types: texture | font | audio | shader | raw | spriteatlas | sprite | model
// Options: priority=<int>, group=<ident>, pixel_size=<float>
//          texture: wrap=repeat|clamp, mipmaps=true|false, filter=nearest|linear
//          (параметры, с которыми текстуру загрузит потребитель: кэш - по пути,
//          первая загрузка решает; модели грузят свои текстуры wrap=repeat
//          mipmaps=true)
//
// Usage:
//   Fire2DManifestc --input <file.manifest> --output <out.fam>
//                   [--assets-root <dir>] [-v]
//
// --assets-root requires for "./" base mode (нужно знать manifest pos relative
// к assets root, чтобы вычислить prefix). Без него "./" degenerates в "/".

#include "Fire2D/IO/Manifest/Manifest.h"
#include "Fire2D/IO/Manifest/ManifestAssetType.h"
#include "Fire2D/IO/Manifest/ManifestEntry.h"
#include "Fire2D/IO/Manifest/ManifestHeader.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

struct CliArgs {
    fs::path input;
    fs::path output;
    fs::path assetsRoot;        // optional - нужен для "./" base mode
    bool     verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DManifestc - compile .manifest text → F2DM binary\n\n"
        "Usage:\n"
        "  Fire2DManifestc --input <file.manifest> --output <out.fam>\n"
        "                  [--assets-root <dir>] [--verbose]\n";
}

bool ParseCli(int argc, char** argv, CliArgs& out) {
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::cerr << "Missing value for " << what << "\n"; return nullptr; }
            return argv[++i];
        };
        if      (a == "--input")       { auto v = next(a.data()); if (!v) return false; out.input = v; }
        else if (a == "--output")      { auto v = next(a.data()); if (!v) return false; out.output = v; }
        else if (a == "--assets-root") { auto v = next(a.data()); if (!v) return false; out.assetsRoot = v; }
        else if (a == "--verbose" || a == "-v") { out.verbose = true; }
        else if (a == "--help"    || a == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << a << "\n"; PrintUsage(); return false; }
    }
    if (out.input.empty() || out.output.empty()) { PrintUsage(); return false; }
    return true;
}

// --- Простой токенизатор строк ----------------------------------------------
// Поддерживает:
//   - identifiers (буквы, digits, _, /, .)
//   - "quoted strings" (содержат любые байты до закрывающей кавычки)
//   - key=value (один токен, value может быть quoted)
// Игнорирует // комментарии до конца строки.

std::vector<std::string> TokenizeLine(std::string_view line) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
        if (c == '/' && i + 1 < line.size() && line[i+1] == '/') break;

        if (c == '"') {
            // Quoted string.
            std::string s;
            ++i;
            while (i < line.size() && line[i] != '"') { s.push_back(line[i]); ++i; }
            if (i < line.size()) ++i; // closing quote
            out.push_back("\"" + s + "\""); // keep quotes для distinguishing
        } else {
            // Identifier / key=value. До первого пробела или //.
            std::string s;
            while (i < line.size()) {
                const char ch = line[i];
                if (ch == ' ' || ch == '\t' || ch == '\r') break;
                if (ch == '/' && i + 1 < line.size() && line[i+1] == '/') break;
                if (ch == '"') {
                    // Value containing quoted string (key="value with spaces").
                    s.push_back(ch); ++i;
                    while (i < line.size() && line[i] != '"') { s.push_back(line[i]); ++i; }
                    if (i < line.size()) { s.push_back(line[i]); ++i; }
                } else {
                    s.push_back(ch); ++i;
                }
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

ManifestAssetType ParseType(std::string_view s) {
    if (s == "texture")     return ManifestAssetType::Texture;
    if (s == "font")        return ManifestAssetType::Font;
    if (s == "audio")       return ManifestAssetType::Audio;
    if (s == "shader")      return ManifestAssetType::Shader;
    if (s == "raw")         return ManifestAssetType::Raw;
    if (s == "spriteatlas") return ManifestAssetType::SpriteAtlas;
    if (s == "sprite")      return ManifestAssetType::Sprite;
    if (s == "model")       return ManifestAssetType::Model;
    return ManifestAssetType::Unknown;
}

const char* TypeName(ManifestAssetType t) {
    switch (t) {
        case ManifestAssetType::Texture:     return "texture";
        case ManifestAssetType::Font:        return "font";
        case ManifestAssetType::Audio:       return "audio";
        case ManifestAssetType::Shader:      return "shader";
        case ManifestAssetType::Raw:         return "raw";
        case ManifestAssetType::SpriteAtlas: return "spriteatlas";
        case ManifestAssetType::Sprite:      return "sprite";
        case ManifestAssetType::Model:       return "model";
        default:                              return "unknown";
    }
}

struct StagedEntry {
    ManifestAssetType type      = ManifestAssetType::Unknown;
    std::string       path;
    std::string       group;
    uint16_t          priority  = 0;
    float             pixelSize = 0.0f;
    uint16_t          textureFlags = 0;   // ManifestTextureFlags
    bool              textureOptions = false;   // задан wrap/mipmaps/filter
    int               lineNumber = 0;
};

// Парсит key=value токен.
bool ParseOption(const std::string& tok, StagedEntry& e, std::string& err) {
    const auto eq = tok.find('=');
    if (eq == std::string::npos) {
        err = "expected key=value, got: " + tok;
        return false;
    }
    const std::string key = tok.substr(0, eq);
    const std::string val = StripQuotes(tok.substr(eq + 1));

    if (key == "group") {
        e.group = val;
    } else if (key == "priority") {
        try { e.priority = static_cast<uint16_t>(std::stoi(val)); }
        catch (...) { err = "bad priority value: " + val; return false; }
    } else if (key == "pixel_size") {
        try { e.pixelSize = std::stof(val); }
        catch (...) { err = "bad pixel_size value: " + val; return false; }
    } else if (key == "wrap" || key == "mipmaps" || key == "filter") {
        e.textureOptions = true;
        auto flag = [&](uint16_t bit, bool on) {
            e.textureFlags = static_cast<uint16_t>(on ? (e.textureFlags | bit) : (e.textureFlags & ~bit));
        };
        if (key == "wrap" && (val == "repeat" || val == "clamp"))         flag(kManifestTextureRepeat, val == "repeat");
        else if (key == "mipmaps" && (val == "true" || val == "false"))   flag(kManifestTextureMipmaps, val == "true");
        else if (key == "filter" && (val == "nearest" || val == "linear")) flag(kManifestTextureNearest, val == "nearest");
        else {
            err = "bad " + key + " value: " + val + (key == "wrap" ? " (repeat | clamp)"
                : key == "mipmaps" ? " (true | false)" : " (nearest | linear)");
            return false;
        }
    } else {
        err = "unknown option key: " + key;
        return false;
    }
    return true;
}

// Резолвит `base "..."` literal в финальный prefix для prepend'а.
// - "" / "/" → ""           (root-relative, no prefix)
// - "./"     → manifestDir relative to assetsRoot + "/" (или "" если assetsRoot
//                                                       не задан или равен manifestDir)
// - any/    → use as-is (ensures trailing slash)
std::string ResolveBase(const std::string& raw,
                         const fs::path& manifestPath,
                         const fs::path& assetsRoot)
{
    if (raw.empty() || raw == "/") return "";
    if (raw == "./") {
        if (assetsRoot.empty()) return "";  // degenerate: no root provided
        std::error_code ec;
        const fs::path manifestDir = manifestPath.parent_path();
        const fs::path rel = fs::relative(manifestDir, assetsRoot, ec);
        if (ec) return "";
        std::string s = rel.generic_string();
        if (s.empty() || s == ".") return "";
        if (s.back() != '/') s += '/';
        return s;
    }
    // Arbitrary prefix - ensure trailing /.
    std::string s = raw;
    if (s.back() != '/') s += '/';
    return s;
}

bool ParseEntries(const std::string& source,
                   const fs::path& manifestPath,
                   const fs::path& assetsRoot,
                   std::vector<StagedEntry>& out,
                   std::string& err)
{
    std::istringstream stream(source);
    std::string line;
    int lineNum = 0;
    std::string basePrefix;   // resolved prefix; updates on `base` directive
    while (std::getline(stream, line)) {
        ++lineNum;
        const auto tokens = TokenizeLine(line);
        if (tokens.empty()) continue;

        // Optional manifest "name" {  / } wrapper'ы - игнорим, format flat.
        if (tokens[0] == "manifest" || tokens[0] == "{" || tokens[0] == "}") continue;

        // `base "<path>"` директива - устанавливает prefix для последующих entries.
        if (tokens[0] == "base") {
            if (tokens.size() < 2) {
                err = "line " + std::to_string(lineNum) + ": base needs a path";
                return false;
            }
            basePrefix = ResolveBase(StripQuotes(tokens[1]), manifestPath, assetsRoot);
            continue;
        }

        if (tokens.size() < 2) {
            err = "line " + std::to_string(lineNum) +
                  ": expected '<type> \"<path>\"', got: " + line;
            return false;
        }

        StagedEntry e;
        e.lineNumber = lineNum;
        e.type = ParseType(tokens[0]);
        if (e.type == ManifestAssetType::Unknown) {
            err = "line " + std::to_string(lineNum) + ": unknown type: " + tokens[0];
            return false;
        }
        const std::string rawPath = StripQuotes(tokens[1]);
        if (rawPath.empty()) {
            err = "line " + std::to_string(lineNum) + ": empty path";
            return false;
        }
        e.path = basePrefix + rawPath;

        for (std::size_t i = 2; i < tokens.size(); ++i) {
            if (!ParseOption(tokens[i], e, err)) {
                err = "line " + std::to_string(lineNum) + ": " + err;
                return false;
            }
        }
        if (e.textureOptions && e.type != ManifestAssetType::Texture) {
            err = "line " + std::to_string(lineNum) + ": wrap/mipmaps/filter apply to texture entries only";
            return false;
        }
        out.push_back(std::move(e));
    }
    return true;
}

// --- Сериализация в F2DM blob -----------------------------------------------

std::vector<uint8_t> BuildBlob(const std::vector<StagedEntry>& entries) {
    // String pool: интернируем path и group (dedup группы).
    std::vector<char> pool;
    std::unordered_map<std::string, uint32_t> internedGroups;
    auto intern = [&](const std::string& s) -> uint32_t {
        if (s.empty()) return 0;
        const uint32_t off = static_cast<uint32_t>(pool.size());
        pool.insert(pool.end(), s.begin(), s.end());
        return off;
    };
    auto internGroup = [&](const std::string& g) -> uint32_t {
        if (g.empty()) return 0;
        auto it = internedGroups.find(g);
        if (it != internedGroups.end()) return it->second;
        const uint32_t off = intern(g);
        internedGroups.emplace(g, off);
        return off;
    };

    std::vector<ManifestEntry> bin;
    bin.reserve(entries.size());
    for (const auto& e : entries) {
        ManifestEntry me{};
        me.type          = e.type;
        me.priority      = e.priority;
        me.pathOffset    = intern(e.path);
        me.pathLen       = static_cast<uint16_t>(e.path.size());
        me.groupOffset   = static_cast<uint16_t>(internGroup(e.group));
        me.groupLen      = static_cast<uint16_t>(e.group.size());
        me.fontPixelSize = e.pixelSize;
        me.textureFlags  = e.textureFlags;
        bin.push_back(me);
    }

    const uint64_t entriesOffset    = sizeof(ManifestHeader);
    const uint64_t entriesSize      = bin.size() * sizeof(ManifestEntry);
    const uint64_t stringPoolOffset = entriesOffset + entriesSize;
    const uint32_t stringPoolSize   = static_cast<uint32_t>(pool.size());
    const uint64_t totalSize        = stringPoolOffset + stringPoolSize;

    std::vector<uint8_t> blob(totalSize, 0);

    ManifestHeader header{};
    std::memcpy(header.magic, kManifestBinaryMagic, 4);
    header.version          = kManifestBinaryVersion;
    header.flags            = 0;
    header.entryCount       = static_cast<uint32_t>(bin.size());
    header.stringPoolSize   = stringPoolSize;
    header.stringPoolOffset = stringPoolOffset;
    std::memcpy(blob.data(), &header, sizeof(header));

    if (!bin.empty()) {
        std::memcpy(blob.data() + entriesOffset, bin.data(), entriesSize);
    }
    if (stringPoolSize > 0) {
        std::memcpy(blob.data() + stringPoolOffset, pool.data(), stringPoolSize);
    }
    return blob;
}

std::string ReadFileText(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open: " + path.string());
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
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

    std::string source;
    try { source = ReadFileText(args.input); }
    catch (const std::exception& e) {
        std::cerr << "Fire2DManifestc: " << e.what() << "\n";
        return 1;
    }

    std::vector<StagedEntry> entries;
    std::string err;
    if (!ParseEntries(source, args.input, args.assetsRoot, entries, err)) {
        std::cerr << "Fire2DManifestc: parse error: " << err << "\n";
        return 1;
    }

    if (args.verbose) {
        for (const auto& e : entries) {
            std::cout << "  [" << e.lineNumber << "] " << TypeName(e.type)
                      << " \"" << e.path << "\""
                      << " group=" << (e.group.empty() ? "-" : e.group)
                      << " priority=" << e.priority;
            if (e.type == ManifestAssetType::Font && e.pixelSize > 0)
                std::cout << " pixel_size=" << e.pixelSize;
            std::cout << "\n";
        }
    }

    const auto blob = BuildBlob(entries);
    if (!WriteFile(args.output, blob.data(), blob.size())) {
        std::cerr << "Fire2DManifestc: cannot write " << args.output << "\n";
        return 1;
    }

    std::cout << "Fire2DManifestc: " << entries.size() << " entries → "
              << args.output << " (" << blob.size() << " B)\n";
    return 0;
}
