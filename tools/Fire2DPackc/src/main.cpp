// Fire2DPackc - assets/ → .fres (+ inline или external .fpck).
//
// Usage:
//   Fire2DPackc --input <dir> [--input <dir> ...]  --output <file.fres>
//               [--external]              .fpck отдельным файлом рядом
//                                          (default: inline в .fres)
//               [--name <logical>]        логическое имя .fpck (default "assets")
//               [--codec lz4|raw]         (default lz4 - авто-fallback на raw
//                                          если файл уже сжат)
//               [--exclude-ext <.ext>]    исключить файлы с этим расширением
//                                          (можно несколько раз). default - нет.
//               [--strip-ext <.ext>]      для файлов с этим расширением - хранить
//                                          в .fres имя без extension (cooked
//                                          artifacts типа .fnt/.ftex)
//               [--verbose]               детальный лог
//
// Multi-input: ассеты сливаются в один логический namespace. Если одинаковое
// относительное имя встретилось в нескольких input dirs - побеждает ПОСЛЕДНИЙ
// (позволяет cooked-папке overlay'ить source-папку).

#include "Fire2D/Tools/PackCompiler.h"
#include "Fire2D/IO/Fpck/Fpck.h"
#include "Fire2D/IO/Fres/Fres.h"

#include "Fire2D/IO/Compression/Lz4.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;
using namespace Fire2D::IO::Pack;

namespace {

struct CliArgs {
    std::vector<fs::path>    inputDirs;
    fs::path                 outputFres;
    bool                     external  = false;
    std::string              fpckName  = "assets";
    bool                     forceRaw  = false;
    bool                     verbose   = false;
    std::vector<std::string> excludeExts; // ".font", ".tmp" - lowercased
    std::vector<std::string> stripExts;   // ".fnt", ".ftex" - lowercased
};

void PrintUsage() {
    std::cerr <<
        "Fire2DPackc - pack assets/ folder into .fres + .fpck\n\n"
        "Usage:\n"
        "  Fire2DPackc --input <dir> [--input <dir> ...] --output <file.fres>\n"
        "              [--external] [--name <logical>]\n"
        "              [--codec lz4|raw] [--exclude-ext <.ext>] [--verbose]\n";
}

std::string ToLower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool ParseCli(int argc, char** argv, CliArgs& out) {
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << what << "\n";
                return nullptr;
            }
            return argv[++i];
        };

        if (arg == "--input") {
            auto v = next("--input"); if (!v) return false;
            out.inputDirs.emplace_back(v);
        } else if (arg == "--output") {
            auto v = next("--output"); if (!v) return false;
            out.outputFres = v;
        } else if (arg == "--external") {
            out.external = true;
        } else if (arg == "--name") {
            auto v = next("--name"); if (!v) return false;
            out.fpckName = v;
        } else if (arg == "--codec") {
            auto v = next("--codec"); if (!v) return false;
            std::string_view c = v;
            if (c == "raw")       out.forceRaw = true;
            else if (c == "lz4")  out.forceRaw = false;
            else { std::cerr << "Unknown codec: " << c << "\n"; return false; }
        } else if (arg == "--exclude-ext") {
            auto v = next("--exclude-ext"); if (!v) return false;
            std::string ext = v;
            if (!ext.empty() && ext.front() != '.') ext = "." + ext;
            out.excludeExts.push_back(ToLower(std::move(ext)));
        } else if (arg == "--strip-ext") {
            auto v = next("--strip-ext"); if (!v) return false;
            std::string ext = v;
            if (!ext.empty() && ext.front() != '.') ext = "." + ext;
            out.stripExts.push_back(ToLower(std::move(ext)));
        } else if (arg == "--verbose" || arg == "-v") {
            out.verbose = true;
        } else if (arg == "--help" || arg == "-h") {
            PrintUsage(); return false;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            PrintUsage(); return false;
        }
    }
    if (out.inputDirs.empty() || out.outputFres.empty()) {
        PrintUsage(); return false;
    }
    return true;
}

// Asset на диске: относительный путь от input/, raw bytes.
std::string NormalizeRelPath(const fs::path& rel) {
    std::string s = rel.generic_string(); // forward slashes
    // Удалим "./" префикс если есть.
    if (s.rfind("./", 0) == 0) s.erase(0, 2);
    return s;
}

std::vector<uint8_t> ReadFileBytes(const fs::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open: " + path.string());
    const auto size = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> bytes(static_cast<std::size_t>(size));
    if (size > 0) f.read(reinterpret_cast<char*>(bytes.data()), size);
    return bytes;
}

void WriteFileBytes(const fs::path& path, const void* data, std::size_t size) {
    fs::create_directories(path.parent_path());
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("cannot write: " + path.string());
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
}

bool IsExcluded(const std::string& relPath,
                 const std::vector<std::string>& excludeExts) {
    if (excludeExts.empty()) return false;
    const auto dot = relPath.rfind('.');
    if (dot == std::string::npos) return false;
    const std::string ext = ToLower(relPath.substr(dot));
    for (const auto& e : excludeExts) if (ext == e) return true;
    return false;
}

// Применяет --strip-ext: если файл ENDS WITH одного из суффиксов, обрезает
// его и возвращает stem. Суффикс должен включать ведущую точку и может быть
// составным (.fgs как один логический suffix).
std::string MaybeStripExt(const std::string& relPath,
                           const std::vector<std::string>& stripExts) {
    if (stripExts.empty()) return relPath;
    const std::string lower = ToLower(relPath);
    for (const auto& e : stripExts) {
        if (e.size() >= lower.size()) continue;
        if (lower.compare(lower.size() - e.size(), e.size(), e) == 0) {
            return relPath.substr(0, relPath.size() - e.size());
        }
    }
    return relPath;
}

// Сканит все input dirs в общий map<relPath, AssetFile>. При дубликате
// последний input побеждает (overlay-семантика для cooked поверх source).
// stripExts применяется к final имени ПОСЛЕ дедуп ключа (дедуп на полном
// имени с extension, чтобы Player.png и Player.ftex не collide'или
// если оба попали).
std::vector<AssetFile> ScanFolders(const std::vector<fs::path>& roots,
                                     const std::vector<std::string>& excludeExts,
                                     const std::vector<std::string>& stripExts) {
    std::unordered_map<std::string, AssetFile> map;
    for (const auto& root : roots) {
        if (!fs::exists(root) || !fs::is_directory(root)) {
            std::cerr << "skip non-existing input: " << root << "\n";
            continue;
        }
        for (auto& entry : fs::recursive_directory_iterator(root)) {
            if (!entry.is_regular_file()) continue;
            const auto rel = fs::relative(entry.path(), root);
            AssetFile a;
            a.relPath = NormalizeRelPath(rel);
            if (IsExcluded(a.relPath, excludeExts)) continue;
            a.rawData = ReadFileBytes(entry.path());
            map[a.relPath] = std::move(a);
        }
    }

    std::vector<AssetFile> out;
    out.reserve(map.size());
    for (auto& [_, a] : map) {
        a.sourcePath = a.relPath;
        a.relPath = MaybeStripExt(a.relPath, stripExts);
        out.push_back(std::move(a));
    }
    std::sort(out.begin(), out.end(),
              [](const AssetFile& a, const AssetFile& b) { return a.relPath < b.relPath; });

    // После strip'а два ассета могут получить один ключ (Ship.fmesh + Ship.ftex
    // из Ship.fbx + Ship.png -> "Ship"): рантайм увидел бы только один из них.
    // Не пакуем молча - громкая ошибка с подсказкой.
    bool clash = false;
    for (size_t i = 1; i < out.size(); ++i) {
        if (out[i].relPath != out[i - 1].relPath) continue;
        std::cerr << "error: assets '" << out[i - 1].sourcePath << "' and '"
                  << out[i].sourcePath << "' map to the same key '" << out[i].relPath
                  << "' (extensions are stripped) - rename one of the source files\n";
        clash = true;
    }
    if (clash) throw std::runtime_error("duplicate asset keys after extension strip");
    return out;
}

} // namespace

int main(int argc, char** argv) try {
    CliArgs args;
    if (!ParseCli(argc, argv, args)) return 1;

    std::cout << "Fire2DPackc: scan " << args.inputDirs.size() << " input dir(s)\n";
    for (const auto& d : args.inputDirs) std::cout << "  - " << d << "\n";
    std::vector<AssetFile> assets;
    try {
        assets = ScanFolders(args.inputDirs, args.excludeExts, args.stripExts);
    } catch (const std::exception& e) {
        std::cerr << "scan failed: " << e.what() << "\n";
        return 1;
    }

    if (assets.empty()) {
        std::cerr << "no asset files found in any input dir\n";
        return 1;
    }

    uint64_t totalRaw      = 0;
    uint64_t totalPacked   = 0;
    std::vector<StagedEntry> staged;
    staged.reserve(assets.size());
    for (auto& a : assets) {
        StagedEntry s = StageEntry(std::move(a), args.forceRaw);
        totalRaw    += s.rawSize;
        totalPacked += s.dataBlob.size();
        if (args.verbose) {
            std::cout << "  " << s.name
                      << "  raw=" << s.rawSize
                      << "  packed=" << s.dataBlob.size()
                      << "  codec=" << (s.codec == FpckCodec::Lz4 ? "lz4" : "raw")
                      << "\n";
        }
        staged.push_back(std::move(s));
    }

    const std::vector<uint8_t> fpckBlob = BuildFpck(staged);
    const std::vector<uint8_t> fresBlob = BuildFres(
        staged, fpckBlob, args.external ? args.fpckName+".fpck" : args.fpckName, !args.external);

    try {
        WriteFileBytes(args.outputFres, fresBlob.data(), fresBlob.size());
        if (args.external) {
            const auto fpckPath = args.outputFres.parent_path() /
                                  (args.fpckName + ".fpck");
            WriteFileBytes(fpckPath, fpckBlob.data(), fpckBlob.size());
            std::cout << "Wrote " << args.outputFres
                      << "  (+ external " << fpckPath << ")\n";
        } else {
            std::cout << "Wrote " << args.outputFres << "\n";
        }
    } catch (const std::exception& e) {
        std::cerr << "write failed: " << e.what() << "\n";
        return 1;
    }

    std::cout << "Packed " << assets.size() << " files"
              << "  raw=" << totalRaw
              << "  data=" << totalPacked
              << "  fres=" << fresBlob.size()
              << (totalRaw > 0
                  ? "  (ratio=" + std::to_string(100ULL * totalPacked / totalRaw) + "%)"
                  : "")
              << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "pack failed: " << e.what() << "\n";
    return 1;
}
