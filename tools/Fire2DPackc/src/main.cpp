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

#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fpck/Fpck.h"
#include "Fire2D/IO/Fres/Fres.h"

#include "lz4hc.h"
#include "lz4.h"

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
struct AssetFile {
    std::string          relPath;   // forward-slash normalized: "Sprites/Player.png"
    std::string          sourcePath; // относительный путь ДО strip'а (для сообщений)
    std::vector<uint8_t> rawData;
};

// Entry собранный для записи в .fpck blob.
struct StagedEntry {
    std::string          name;
    std::vector<uint8_t> dataBlob;   // compressed or raw
    FpckCodec            codec;
    uint32_t             rawSize;
    uint32_t             crc32;
};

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

// Попробовать lz4-сжать; если выигрыш < 5% - оставить raw.
StagedEntry StageEntry(const AssetFile& af, bool forceRaw) {
    StagedEntry s;
    s.name    = af.relPath;
    s.rawSize = static_cast<uint32_t>(af.rawData.size());
    s.crc32   = Crc32::Compute(af.rawData.data(), af.rawData.size());

    if (forceRaw || af.rawData.empty()) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = af.rawData;
        return s;
    }

    const int srcSize = static_cast<int>(af.rawData.size());
    const int bound   = LZ4_compressBound(srcSize);
    std::vector<uint8_t> tmp(static_cast<std::size_t>(bound));
    const int compressedSize = LZ4_compress_HC(
        reinterpret_cast<const char*>(af.rawData.data()),
        reinterpret_cast<char*>(tmp.data()),
        srcSize, bound, LZ4HC_CLEVEL_MAX);

    const bool worthIt = compressedSize > 0 &&
                         compressedSize < static_cast<int>(srcSize * 0.95);
    if (!worthIt) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = af.rawData;
    } else {
        s.codec = FpckCodec::Lz4;
        tmp.resize(static_cast<std::size_t>(compressedSize));
        s.dataBlob = std::move(tmp);
    }
    return s;
}

// --- Сериализация .fpck blob -------------------------------------------------
//
// Layout:
//   FpckHeader   (32)
//   FpckEntry[N] (32 каждая)
//   StringPool   (UTF-8, plain bytes)
//   DataBlob     (entry blobs последовательно)

std::vector<uint8_t> BuildFpck(const std::vector<StagedEntry>& staged) {
    // 1. Layout offsets.
    const uint64_t headerOffset = 0;
    const uint64_t tocOffset    = sizeof(FpckHeader);
    const uint64_t tocSize      = staged.size() * sizeof(FpckEntry);

    const uint64_t stringPoolOffset = tocOffset + tocSize;
    uint32_t stringPoolSize = 0;
    std::vector<uint32_t> nameOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        nameOffsets[i] = stringPoolSize;
        stringPoolSize += static_cast<uint32_t>(staged[i].name.size());
    }

    const uint64_t dataBlobOffset = stringPoolOffset + stringPoolSize;
    uint64_t totalSize = dataBlobOffset;
    std::vector<uint64_t> entryDataOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        entryDataOffsets[i] = totalSize;
        totalSize += staged[i].dataBlob.size();
    }

    // 2. Allocate + write.
    std::vector<uint8_t> blob(totalSize, 0);

    FpckHeader header{};
    std::memcpy(header.magic, kFpckBinaryMagic, 4);
    header.version          = kFpckBinaryVersion;
    header.flags            = 0;
    header.entryCount       = static_cast<uint32_t>(staged.size());
    header.stringPoolOffset = stringPoolOffset;
    header.stringPoolSize   = stringPoolSize;
    std::memcpy(blob.data() + headerOffset, &header, sizeof(header));

    for (std::size_t i = 0; i < staged.size(); ++i) {
        FpckEntry e{};
        e.nameOffset     = nameOffsets[i];
        e.nameLen        = static_cast<uint16_t>(staged[i].name.size());
        e.codec          = staged[i].codec;
        e.crc32          = staged[i].crc32;
        e.rawSize        = staged[i].rawSize;
        e.dataOffset     = entryDataOffsets[i];
        e.compressedSize = static_cast<uint32_t>(staged[i].dataBlob.size());
        std::memcpy(blob.data() + tocOffset + i * sizeof(FpckEntry),
                    &e, sizeof(FpckEntry));
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(blob.data() + stringPoolOffset + nameOffsets[i],
                    staged[i].name.data(), staged[i].name.size());
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(blob.data() + entryDataOffsets[i],
                    staged[i].dataBlob.data(), staged[i].dataBlob.size());
    }

    return blob;
}

// --- Сериализация .fres blob -------------------------------------------------
//
// Layout (один .fpck в v1):
//   FresHeader            (32)
//   FresFpckEntry[1]      (40)
//   FresAssetEntry[N]     (16 каждая)
//   StringPool            (fpck-имя или external-путь + все asset-пути)
//   [optional] inline .fpck blob

std::vector<uint8_t> BuildFres(const std::vector<StagedEntry>& staged,
                                const std::vector<uint8_t>&    fpckBlob,
                                const std::string&             fpckName,
                                bool                           inlinePack)
{
    const uint64_t fpckCount  = 1;
    const uint64_t assetCount = staged.size();

    const uint64_t headerOffset    = 0;
    const uint64_t fpckTableOffset = sizeof(FresHeader);
    const uint64_t fpckTableSize   = fpckCount * sizeof(FresFpckEntry);

    const uint64_t assetTableOffset = fpckTableOffset + fpckTableSize;
    const uint64_t assetTableSize   = assetCount * sizeof(FresAssetEntry);

    const uint64_t stringPoolOffset = assetTableOffset + assetTableSize;

    // String pool: имя .fpck + все asset paths.
    const uint32_t fpckNameOffset = 0;
    uint32_t       cursor         = static_cast<uint32_t>(fpckName.size());
    std::vector<uint32_t> assetNameOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        assetNameOffsets[i] = cursor;
        cursor += static_cast<uint32_t>(staged[i].name.size());
    }
    const uint32_t stringPoolSize = cursor;

    const uint64_t inlineBlobOffset = stringPoolOffset + stringPoolSize;
    const uint64_t totalSize        = inlineBlobOffset +
                                       (inlinePack ? fpckBlob.size() : 0);

    std::vector<uint8_t> out(totalSize, 0);

    FresHeader header{};
    std::memcpy(header.magic, kFresBinaryMagic, 4);
    header.version          = kFresBinaryVersion;
    header.flags            = 0;
    header.fpckCount        = static_cast<uint32_t>(fpckCount);
    header.assetCount       = static_cast<uint32_t>(assetCount);
    header.stringPoolSize   = stringPoolSize;
    header.stringPoolOffset = stringPoolOffset;
    std::memcpy(out.data() + headerOffset, &header, sizeof(header));

    FresFpckEntry fp{};
    fp.nameOffset = fpckNameOffset;
    fp.nameLen    = static_cast<uint16_t>(fpckName.size());
    fp.flags      = inlinePack
        ? static_cast<uint16_t>(FresFpckFlags::Inline)
        : static_cast<uint16_t>(FresFpckFlags::External);
    fp.crc32      = Crc32::Compute(fpckBlob.data(), fpckBlob.size());
    fp.fileOffset = inlinePack ? inlineBlobOffset : 0;
    fp.fileSize   = fpckBlob.size();
    std::memcpy(out.data() + fpckTableOffset, &fp, sizeof(fp));

    for (std::size_t i = 0; i < staged.size(); ++i) {
        FresAssetEntry ae{};
        ae.nameOffset = assetNameOffsets[i];
        ae.nameLen    = static_cast<uint16_t>(staged[i].name.size());
        ae.fpckIndex  = 0;
        ae.entryIndex = static_cast<uint32_t>(i);
        std::memcpy(out.data() + assetTableOffset + i * sizeof(FresAssetEntry),
                    &ae, sizeof(ae));
    }

    std::memcpy(out.data() + stringPoolOffset + fpckNameOffset,
                fpckName.data(), fpckName.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(out.data() + stringPoolOffset + assetNameOffsets[i],
                    staged[i].name.data(), staged[i].name.size());
    }

    if (inlinePack && !fpckBlob.empty()) {
        std::memcpy(out.data() + inlineBlobOffset,
                    fpckBlob.data(), fpckBlob.size());
    }

    return out;
}

} // namespace

int main(int argc, char** argv) {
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
    for (const auto& a : assets) {
        StagedEntry s = StageEntry(a, args.forceRaw);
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
        staged, fpckBlob, args.fpckName, /*inlinePack=*/!args.external);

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
}
