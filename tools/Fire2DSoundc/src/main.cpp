// Fire2DSoundc - offline: wav/flac/mp3/ogg → .fsnd (Fire2D Sound).
//
// Конвейер:
//   1. Исходник декодируется miniaudio в родных каналах (больше двух - сводятся
//      в стерео) и частоте. Исключение - .ogg с кодеком vorbis (дефолт для
//      .ogg): упаковывается как есть, без перекодирования и потери поколения.
//   2. Петля: --loop-start/--loop-end (секунды) либо из исходника - WAV-чанк
//      `smpl`, Ogg-теги LOOPSTART + LOOPLENGTH/LOOPEND (в сэмплах, конвенция
//      RPG Maker). --no-loop игнорирует петлю исходника.
//   3. Обработка (по флагам, в этом порядке): --mono → --trim → --sample-rate
//      (sinc-Resampler движка) → --normalize (пик).
//   4. Кодек: pcm16 | qoa (дефолт) | vorbis (только .ogg без обработки).
//   5. Способ загрузки: --load, иначе по длительности: < 10 с - decompress,
//      < 60 с - compressed, длиннее - stream.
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

#include "MiniaudioConfig.h"
#include "qoa.h"

#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/IO/Sound/Fsnd.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace Fire2D::IO;

namespace {

constexpr uint64_t kLoopToEnd = std::numeric_limits<uint64_t>::max();

struct CliArgs {
    fs::path                     input;
    fs::path                     output;
    std::optional<SoundCodec>    codec;
    std::optional<SoundLoadType> load;
    bool                         mono       = false;
    uint32_t                     sampleRate = 0;
    bool                         trim       = false;
    double                       trimDb     = -60.0;
    std::optional<double>        normalizeDb;
    std::optional<double>        loopStartSec;
    std::optional<double>        loopEndSec;
    bool                         noLoop     = false;
    bool                         verbose    = false;
};

// Звук в работе: interleaved float32.
struct Pcm {
    std::vector<float> data;
    uint32_t           channels = 0;
    uint32_t           rate     = 0;
    uint64_t Frames() const { return channels ? data.size() / channels : 0; }
};

// Петля [start, end) в кадрах; end = kLoopToEnd - до конца звука.
struct LoopRegion {
    uint64_t start = 0;
    uint64_t end   = 0;
    bool Valid() const { return end > start; }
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

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::optional<double> ParseNumber(std::string_view s) {
    std::string str(s);
    char* end = nullptr;
    const double v = std::strtod(str.c_str(), &end);
    if (str.empty() || end != str.c_str() + str.size() || !std::isfinite(v)) return std::nullopt;
    return v;
}

bool ParseArgs(int argc, char** argv, CliArgs& a) {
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
            const std::string c = Lower(v);
            if      (c == "pcm16")  a.codec = SoundCodec::Pcm16;
            else if (c == "qoa")    a.codec = SoundCodec::Qoa;
            else if (c == "vorbis") a.codec = SoundCodec::Vorbis;
            else { std::cerr << "Fire2DSoundc: unknown codec '" << v << "' (pcm16|qoa|vorbis)\n"; return false; }
        }
        else if (arg == "--load") {
            auto v = value("--load"); if (!v) return false;
            const std::string l = Lower(v);
            if      (l == "decompress") a.load = SoundLoadType::DecompressOnLoad;
            else if (l == "compressed") a.load = SoundLoadType::CompressedInMemory;
            else if (l == "stream")     a.load = SoundLoadType::Streaming;
            else { std::cerr << "Fire2DSoundc: unknown load type '" << v << "' (decompress|compressed|stream)\n"; return false; }
        }
        else if (arg == "--mono")    a.mono = true;
        else if (arg == "--sample-rate") {
            auto n = number("--sample-rate");
            if (!n || *n < 1000.0 || *n > 384000.0 || *n != std::floor(*n)) {
                std::cerr << "Fire2DSoundc: --sample-rate expects an integer in 1000..384000\n";
                return false;
            }
            a.sampleRate = static_cast<uint32_t>(*n);
        }
        else if (arg == "--trim")    a.trim = true;
        else if (arg == "--trim-db") { auto n = number("--trim-db"); if (!n) return false; a.trimDb = *n; a.trim = true; }
        else if (arg == "--normalize") {
            auto n = number("--normalize");
            if (!n || *n > 0.0) { std::cerr << "Fire2DSoundc: --normalize expects a peak in dBFS <= 0\n"; return false; }
            a.normalizeDb = *n;
        }
        else if (arg == "--loop-start") { auto n = number("--loop-start"); if (!n || *n < 0) return false; a.loopStartSec = *n; }
        else if (arg == "--loop-end")   { auto n = number("--loop-end");   if (!n || *n < 0) return false; a.loopEndSec = *n; }
        else if (arg == "--no-loop")    a.noLoop = true;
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

uint32_t Read32(const std::vector<uint8_t>& b, std::size_t p) {
    return uint32_t(b[p]) | uint32_t(b[p + 1]) << 8 | uint32_t(b[p + 2]) << 16 | uint32_t(b[p + 3]) << 24;
}

bool IsOgg(const std::vector<uint8_t>& b) {
    return b.size() >= 4 && std::memcmp(b.data(), "OggS", 4) == 0;
}

// Первая петля WAV-чанка `smpl` (sampler: Start/End - кадры, End включительно).
LoopRegion ReadWavLoop(const std::vector<uint8_t>& b) {
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) return {};
    std::size_t p = 12;
    while (p + 8 <= b.size()) {
        const uint32_t    size = Read32(b, p + 4);
        const std::size_t body = p + 8;
        if (size > b.size() - body) break;
        if (std::memcmp(b.data() + p, "smpl", 4) == 0 && size >= 36 + 24 && Read32(b, body + 28) >= 1) {
            const uint32_t start = Read32(b, body + 36 + 8);
            const uint32_t end   = Read32(b, body + 36 + 12);
            if (end >= start) return { start, uint64_t(end) + 1 };
        }
        p = body + size + (size & 1u);
    }
    return {};
}

// Ogg-теги петли (RPG Maker/игровая конвенция, в сэмплах): LOOPSTART и
// LOOPLENGTH либо LOOPEND (исключительно); один LOOPSTART - петля до конца.
LoopRegion ReadOggLoop(stb_vorbis* v) {
    const stb_vorbis_comment c = stb_vorbis_get_comment(v);
    std::optional<uint64_t> start, length, end;
    for (int i = 0; i < c.comment_list_length; ++i) {
        const std::string_view kv = c.comment_list[i];
        const auto eq = kv.find('=');
        if (eq == std::string_view::npos) continue;
        std::string key(kv.substr(0, eq));
        for (char& ch : key) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        const auto n = ParseNumber(kv.substr(eq + 1));
        if (!n || *n < 0) continue;
        const uint64_t val = static_cast<uint64_t>(*n);
        if      (key == "LOOPSTART")  start  = val;
        else if (key == "LOOPLENGTH") length = val;
        else if (key == "LOOPEND")    end    = val;
    }
    if (!start) return {};
    if (length) return { *start, *start + *length };
    if (end)    return { *start, *end };
    return { *start, kLoopToEnd };
}

bool DecodeWithMiniaudio(const std::vector<uint8_t>& bytes, Pcm& out) {
    ma_decoder dec;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(bytes.data(), bytes.size(), &cfg, &dec) != MA_SUCCESS) return false;
    if (dec.outputChannels > 2) {      // surround → стерео (miniaudio сводит)
        ma_decoder_uninit(&dec);
        cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
        if (ma_decoder_init_memory(bytes.data(), bytes.size(), &cfg, &dec) != MA_SUCCESS) return false;
    }
    out.channels = dec.outputChannels;
    out.rate     = dec.outputSampleRate;
    out.data.clear();
    constexpr ma_uint64 kChunk = 16384;
    for (;;) {
        const std::size_t before = out.data.size();
        out.data.resize(before + kChunk * out.channels);
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, out.data.data() + before, kChunk, &got);
        out.data.resize(before + static_cast<std::size_t>(got) * out.channels);
        if (got < kChunk) break;
    }
    ma_decoder_uninit(&dec);
    return out.Frames() > 0;
}

void ToMono(Pcm& p) {
    if (p.channels != 2) return;
    const uint64_t n = p.Frames();
    for (uint64_t i = 0; i < n; ++i) p.data[i] = 0.5f * (p.data[i * 2] + p.data[i * 2 + 1]);
    p.data.resize(n);
    p.channels = 1;
}

float Peak(const Pcm& p) {
    float peak = 0.0f;
    for (float s : p.data) peak = std::max(peak, std::fabs(s));
    return peak;
}

// Срезать тишину (ниже порога) по краям, не заходя внутрь петли. Возвращает
// число срезанных в начале кадров; false - звук целиком тише порога.
bool Trim(Pcm& p, double thresholdDb, LoopRegion& loop, uint64_t& leadCut) {
    const float    thr = static_cast<float>(std::pow(10.0, thresholdDb / 20.0));
    const uint64_t n   = p.Frames();
    auto loud = [&](uint64_t f) {
        for (uint32_t c = 0; c < p.channels; ++c)
            if (std::fabs(p.data[f * p.channels + c]) > thr) return true;
        return false;
    };
    uint64_t first = 0;
    while (first < n && !loud(first)) ++first;
    if (first == n) return false;
    uint64_t last = n;                         // исключительно
    while (last > first && !loud(last - 1)) --last;
    if (loop.Valid()) {
        first = std::min(first, loop.start);
        if (loop.end != kLoopToEnd) last = std::max(last, std::min(loop.end, n));
        else                        last = n;
    }
    p.data.erase(p.data.begin() + static_cast<std::ptrdiff_t>(last * p.channels), p.data.end());
    p.data.erase(p.data.begin(), p.data.begin() + static_cast<std::ptrdiff_t>(first * p.channels));
    leadCut = first;
    if (loop.Valid()) {
        loop.start -= first;
        if (loop.end != kLoopToEnd) loop.end -= first;
    }
    return true;
}

int16_t ToInt16(float x) {
    x = std::clamp(x, -1.0f, 1.0f);
    return static_cast<int16_t>(std::lrintf(x * 32767.0f));
}

std::vector<int16_t> ToInt16(const Pcm& p) {
    std::vector<int16_t> s(p.data.size());
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = ToInt16(p.data[i]);
    return s;
}

std::vector<uint8_t> EncodePcm16(const Pcm& p) {
    const auto s = ToInt16(p);
    std::vector<uint8_t> out(s.size() * 2);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const uint16_t u = static_cast<uint16_t>(s[i]);
        out[i * 2]     = static_cast<uint8_t>(u & 0xff);
        out[i * 2 + 1] = static_cast<uint8_t>(u >> 8);
    }
    return out;
}

// QOA; snrDb - отношение сигнал/шум после кодирования (для --verbose).
bool EncodeQoa(const Pcm& p, std::vector<uint8_t>& out, double& snrDb) {
    if (p.Frames() > std::numeric_limits<uint32_t>::max() || p.rate > 16777215u) return false;
    const auto s = ToInt16(p);
    qoa_desc desc{};
    desc.channels   = p.channels;
    desc.samplerate = p.rate;
    desc.samples    = static_cast<unsigned int>(p.Frames());
    unsigned int len = 0;
    void* enc = qoa_encode(s.data(), &desc, &len);
    if (!enc) return false;
    out.assign(static_cast<uint8_t*>(enc), static_cast<uint8_t*>(enc) + len);
    std::free(enc);

    qoa_desc back{};
    short* dec = qoa_decode(out.data(), static_cast<int>(out.size()), &back);
    snrDb = 0.0;
    if (dec) {
        double sig = 0.0, err = 0.0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            sig += double(s[i]) * s[i];
            err += double(s[i] - dec[i]) * (s[i] - dec[i]);
        }
        snrDb = err > 0.0 ? 10.0 * std::log10(sig / err) : 999.0;
        std::free(dec);
    }
    return true;
}

const char* CodecName(SoundCodec c) {
    switch (c) {
        case SoundCodec::Pcm16:  return "pcm16";
        case SoundCodec::Qoa:    return "qoa";
        case SoundCodec::Vorbis: return "vorbis";
    }
    return "?";
}

const char* LoadName(SoundLoadType l) {
    switch (l) {
        case SoundLoadType::DecompressOnLoad:   return "decompress";
        case SoundLoadType::CompressedInMemory: return "compressed";
        case SoundLoadType::Streaming:          return "stream";
    }
    return "?";
}

SoundLoadType AutoLoad(double seconds) {
    if (seconds < 10.0) return SoundLoadType::DecompressOnLoad;
    if (seconds < 60.0) return SoundLoadType::CompressedInMemory;
    return SoundLoadType::Streaming;
}

// Петля из CLI (секунды → кадры при частоте rate), поверх петли исходника.
LoopRegion ApplyCliLoop(const CliArgs& a, LoopRegion fromSource, uint32_t rate) {
    if (a.noLoop) fromSource = {};
    if (!a.loopStartSec && !a.loopEndSec) return fromSource;
    LoopRegion r;
    r.start = static_cast<uint64_t>(std::llround(a.loopStartSec.value_or(0.0) * rate));
    r.end   = a.loopEndSec ? static_cast<uint64_t>(std::llround(*a.loopEndSec * rate)) : kLoopToEnd;
    return r;
}

// Петля в границах [0, frames]; nullopt - нет петли (или весь звук).
std::optional<LoopRegion> ClampLoop(LoopRegion r, uint64_t frames) {
    if (!r.Valid()) return std::nullopt;
    r.end = std::min(r.end, frames);
    if (r.start >= r.end) return std::nullopt;
    if (r.start == 0 && r.end == frames) return std::nullopt;
    return r;
}

bool WriteFsnd(const fs::path& path, FsndHeader h, const std::vector<uint8_t>& payload) {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::memcpy(h.magic, kFsndBinaryMagic, sizeof(h.magic));
    h.version       = kFsndBinaryVersion;
    h.payloadOffset = sizeof(FsndHeader);
    h.payloadSize   = payload.size();
    f.write(reinterpret_cast<const char*>(&h), sizeof(h));
    f.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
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
    const bool ogg = IsOgg(bytes);
    const SoundCodec codec = a.codec.value_or(ogg ? SoundCodec::Vorbis : SoundCodec::Qoa);
    const bool processing  = a.mono || a.trim || a.sampleRate || a.normalizeDb;

    FsndHeader h{};
    h.codec = codec;
    std::vector<uint8_t> payload;
    LoopRegion  sourceLoop;
    std::string notes;

    if (codec == SoundCodec::Vorbis) {
        // --- Ogg Vorbis как есть ----------------------------------------------
        if (!ogg) {
            std::cerr << "Fire2DSoundc: --codec vorbis needs an .ogg source (re-encoding into Vorbis "
                         "is not supported yet; use qoa)\n";
            return 1;
        }
        if (processing) {
            std::cerr << "Fire2DSoundc: vorbis packs the .ogg as is - --mono/--trim/--sample-rate/"
                         "--normalize need --codec qoa or pcm16\n";
            return 1;
        }
        int err = 0;
        stb_vorbis* v = stb_vorbis_open_memory(bytes.data(), static_cast<int>(bytes.size()), &err, nullptr);
        if (!v) {
            std::cerr << "Fire2DSoundc: cannot read Ogg Vorbis (stb_vorbis error " << err << ")\n";
            return 1;
        }
        const stb_vorbis_info info = stb_vorbis_get_info(v);
        const unsigned int frames  = stb_vorbis_stream_length_in_samples(v);
        sourceLoop = ReadOggLoop(v);
        stb_vorbis_close(v);
        if (info.channels < 1 || info.channels > 2) {
            std::cerr << "Fire2DSoundc: vorbis passthrough supports mono/stereo only (got "
                      << info.channels << " channels; use --codec qoa)\n";
            return 1;
        }
        if (frames == 0) {
            std::cerr << "Fire2DSoundc: cannot determine the Ogg stream length\n";
            return 1;
        }
        h.channels   = static_cast<uint8_t>(info.channels);
        h.sampleRate = info.sample_rate;
        h.frameCount = frames;
        payload      = std::move(bytes);
    } else {
        // --- Декод + обработка + PCM16/QOA ------------------------------------
        Pcm pcm;
        if (!DecodeWithMiniaudio(bytes, pcm)) {
            std::cerr << "Fire2DSoundc: unsupported or corrupt audio (wav/flac/mp3/ogg): "
                      << a.input.string() << "\n";
            return 1;
        }
        if (ogg) {
            int err = 0;
            if (stb_vorbis* v = stb_vorbis_open_memory(bytes.data(), static_cast<int>(bytes.size()), &err, nullptr)) {
                sourceLoop = ReadOggLoop(v);
                stb_vorbis_close(v);
            }
        } else {
            sourceLoop = ReadWavLoop(bytes);
        }
        LoopRegion loop = ApplyCliLoop(a, sourceLoop, pcm.rate);

        if (a.mono && pcm.channels == 2) { ToMono(pcm); notes += " mono"; }
        if (a.trim) {
            const uint64_t before = pcm.Frames();
            uint64_t lead = 0;
            if (!Trim(pcm, a.trimDb, loop, lead)) {
                std::cerr << "Fire2DSoundc: the whole sound is below the trim threshold ("
                          << a.trimDb << " dBFS)\n";
                return 1;
            }
            notes += " trim(-" + std::to_string(lead) + "/-" +
                     std::to_string(before - lead - pcm.Frames()) + " frames)";
        }
        if (a.sampleRate && a.sampleRate != pcm.rate) {
            const double k = static_cast<double>(a.sampleRate) / pcm.rate;
            pcm.data = Fire2D::Resampler::Convert(pcm.data.data(), static_cast<uint32_t>(pcm.Frames()),
                                                   pcm.channels, pcm.rate, a.sampleRate);
            if (loop.Valid()) {
                loop.start = static_cast<uint64_t>(std::llround(loop.start * k));
                if (loop.end != kLoopToEnd) loop.end = static_cast<uint64_t>(std::llround(loop.end * k));
            }
            notes += " resample(" + std::to_string(pcm.rate) + "->" + std::to_string(a.sampleRate) + ")";
            pcm.rate = a.sampleRate;
        }
        if (a.normalizeDb) {
            const float peak   = Peak(pcm);
            const float target = static_cast<float>(std::pow(10.0, *a.normalizeDb / 20.0));
            if (peak > 0.0f) {
                const float gain = target / peak;
                for (float& s : pcm.data) s *= gain;
                char buf[64];
                std::snprintf(buf, sizeof(buf), " normalize(%+.2f dB)", 20.0 * std::log10(gain));
                notes += buf;
            }
        }
        sourceLoop = loop;

        h.channels   = static_cast<uint8_t>(pcm.channels);
        h.sampleRate = pcm.rate;
        h.frameCount = pcm.Frames();
        if (codec == SoundCodec::Pcm16) {
            payload = EncodePcm16(pcm);
        } else {
            double snr = 0.0;
            if (!EncodeQoa(pcm, payload, snr)) {
                std::cerr << "Fire2DSoundc: QOA encoding failed (sound too long or rate too high)\n";
                return 1;
            }
            char buf[48];
            std::snprintf(buf, sizeof(buf), " qoa-snr(%.1f dB)", snr);
            notes += buf;
        }
    }

    if (codec == SoundCodec::Vorbis) sourceLoop = ApplyCliLoop(a, sourceLoop, h.sampleRate);
    if (const auto loop = ClampLoop(sourceLoop, h.frameCount)) {
        h.flags    |= static_cast<uint16_t>(SoundFlags::HasLoop);
        h.loopStart = loop->start;
        h.loopEnd   = loop->end;
    }
    const double seconds = static_cast<double>(h.frameCount) / h.sampleRate;
    h.loadType = a.load.value_or(AutoLoad(seconds));

    if (!WriteFsnd(a.output, h, payload)) {
        std::cerr << "Fire2DSoundc: cannot write " << a.output.string() << "\n";
        return 1;
    }

    if (a.verbose) {
        const std::size_t outBytes = sizeof(FsndHeader) + payload.size();
        std::cout << "Fire2DSoundc: " << a.input.filename().string() << " -> "
                  << a.output.filename().string() << "\n"
                  << "  " << int(h.channels) << " ch, " << h.sampleRate << " Hz, " << h.frameCount
                  << " frames (" << seconds << " s)\n"
                  << "  codec " << CodecName(h.codec) << ", load " << LoadName(h.loadType)
                  << ", " << outBytes << " bytes ("
                  << (h.frameCount * h.channels * 2.0 / std::max<std::size_t>(outBytes, 1)) << ":1 vs pcm16)\n";
        if (h.flags & static_cast<uint16_t>(SoundFlags::HasLoop))
            std::cout << "  loop [" << h.loopStart << ", " << h.loopEnd << ")\n";
        if (!notes.empty()) std::cout << " " << notes << "\n";
    }
    return 0;
}
