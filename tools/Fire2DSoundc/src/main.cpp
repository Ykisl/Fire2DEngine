// Fire2DSoundc - offline: wav/flac/mp3/ogg → .fsnd (Fire2D Sound).
//
// CLI поверх IO::CookSound движка (Fire2D/IO/Sound/SoundCook.h - конвейер,
// петля, обработка, кодеки, способ загрузки описаны там). Редакторы и тулы,
// которые пекут сами, зовут CookSound напрямую.
//
// CLI:
//   Fire2DSoundc --input <file> --output <out.fsnd>
//                [--codec pcm16|qoa|vorbis]
//                [--load decompress|compressed|stream]
//                [--mono] [--sample-rate <Hz>]
//                [--trim] [--trim-db <dBFS>]       порог тишины, default -60
//                [--normalize <dBFS>]              пик после обработки, напр. -1
//                [--loop-start <sec>] [--loop-end <sec>] [--no-loop]
//                [--verbose]

#include "Fire2D/IO/Sound/SoundCook.h"
#include "Fire2D/IO/Sound/AudioClipSerialization.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

struct CliArgs {
    fs::path         input;
    fs::path         output;
    SoundCookOptions options;
    bool             verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DSoundc - compile wav/flac/mp3/ogg → .fsnd\n\n"
        "Usage:\n"
        "  Fire2DSoundc --input <file> --output <out.fsnd>\n"
        "               [--codec pcm16|qoa|vorbis]          default: vorbis for .ogg, else qoa\n"
        "               [--load decompress|compressed|stream] default: by duration\n"
        "               [--mono] [--sample-rate <Hz>]\n"
        "               [--trim] [--trim-db <dBFS>]          silence threshold, default -60\n"
        "               [--normalize <dBFS>]                 peak, e.g. -1\n"
        "               [--loop-start <sec>] [--loop-end <sec>] [--no-loop]\n"
        "               [--verbose]\n";
}

std::optional<double> ParseNumber(std::string_view s) {
    std::string str(s);
    char* end = nullptr;
    const double v = std::strtod(str.c_str(), &end);
    if (str.empty() || end != str.c_str() + str.size() || !std::isfinite(v)) return std::nullopt;
    return v;
}

bool ParseArgs(int argc, char** argv, CliArgs& a) {
    SoundCookOptions& o = a.options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::cerr << "Fire2DSoundc: " << name << " needs a value\n"; return nullptr; }
            return argv[++i];
        };
        auto number = [&](const char* name) -> std::optional<double> {
            const char* v = value(name);
            if (!v) return std::nullopt;
            auto n = ParseNumber(v);
            if (!n) std::cerr << "Fire2DSoundc: " << name << " expects a number, got '" << v << "'\n";
            return n;
        };

        if      (arg == "--input")   { auto v = value("--input");  if (!v) return false; a.input  = fs::path(v); }
        else if (arg == "--output")  { auto v = value("--output"); if (!v) return false; a.output = fs::path(v); }
        else if (arg == "--codec") {
            auto v = value("--codec"); if (!v) return false;
            o.codec = ParseSoundCodec(v);
            if (!o.codec) { std::cerr << "Fire2DSoundc: unknown codec '" << v << "' (pcm16|qoa|vorbis)\n"; return false; }
        }
        else if (arg == "--load") {
            auto v = value("--load"); if (!v) return false;
            o.load = ParseSoundLoadType(v);
            if (!o.load) { std::cerr << "Fire2DSoundc: unknown load type '" << v << "' (decompress|compressed|stream)\n"; return false; }
        }
        else if (arg == "--mono")    o.mono = true;
        else if (arg == "--sample-rate") {
            auto n = number("--sample-rate");
            if (!n || *n < 1000.0 || *n > 384000.0 || *n != std::floor(*n)) {
                std::cerr << "Fire2DSoundc: --sample-rate expects an integer in 1000..384000\n";
                return false;
            }
            o.sampleRate = static_cast<uint32_t>(*n);
        }
        else if (arg == "--trim")    o.trim = true;
        else if (arg == "--trim-db") { auto n = number("--trim-db"); if (!n) return false; o.trimDb = *n; o.trim = true; }
        else if (arg == "--normalize") {
            auto n = number("--normalize");
            if (!n || *n > 0.0) { std::cerr << "Fire2DSoundc: --normalize expects a peak in dBFS <= 0\n"; return false; }
            o.normalizeDb = *n;
        }
        else if (arg == "--loop-start") { auto n = number("--loop-start"); if (!n || *n < 0) return false; o.loopStartSec = *n; }
        else if (arg == "--loop-end")   { auto n = number("--loop-end");   if (!n || *n < 0) return false; o.loopEndSec = *n; }
        else if (arg == "--no-loop")    o.noLoop = true;
        else if (arg == "--verbose" || arg == "-v") a.verbose = true;
        else if (arg == "--help" || arg == "-h") { PrintUsage(); std::exit(0); }
        else { std::cerr << "Fire2DSoundc: unknown argument '" << arg << "'\n"; return false; }
    }
    if (a.input.empty() || a.output.empty()) {
        std::cerr << "Fire2DSoundc: --input and --output are required\n";
        return false;
    }
    return true;
}

bool ReadFile(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool WriteFile(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

} // namespace

int main(int argc, char** argv) {
    CliArgs a;
    if (!ParseArgs(argc, argv, a)) { PrintUsage(); return 1; }

    std::vector<uint8_t> bytes;
    if (!ReadFile(a.input, bytes) || bytes.empty()) {
        std::cerr << "Fire2DSoundc: cannot read " << a.input.string() << "\n";
        return 1;
    }
    const SoundCookResult r = CookSound(bytes.data(), bytes.size(), a.options);
    if (!r.ok) {
        std::cerr << "Fire2DSoundc: " << a.input.string() << ": " << r.error << "\n";
        return 1;
    }
    const std::vector<uint8_t> file = WriteAudioClipData(r.data);   // раскладку знает только он
    if (file.empty() || !WriteFile(a.output, file)) {
        std::cerr << "Fire2DSoundc: cannot write " << a.output.string() << "\n";
        return 1;
    }

    if (a.verbose) {
        const AudioClipData& h        = r.data;
        const double         seconds  = h.LengthSeconds();
        const std::size_t    outBytes = file.size();
        std::cout << "Fire2DSoundc: " << a.input.filename().string() << " -> "
                  << a.output.filename().string() << "\n"
                  << "  " << h.channels << " ch, " << h.sampleRate << " Hz, " << h.frameCount
                  << " frames (" << seconds << " s)\n"
                  << "  codec " << SoundCodecName(h.codec) << ", load " << SoundLoadTypeName(h.loadType)
                  << ", " << outBytes << " bytes ("
                  << (h.frameCount * h.channels * 2.0 / std::max<std::size_t>(outBytes, 1)) << ":1 vs pcm16)\n";
        if (h.hasLoop)
            std::cout << "  loop [" << h.loopStart << ", " << h.loopEnd << ")\n";
        if (!r.notes.empty()) std::cout << "  " << r.notes << "\n";
    }
    return 0;
}
