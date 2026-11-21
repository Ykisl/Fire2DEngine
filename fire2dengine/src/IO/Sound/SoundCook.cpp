// IO::CookSound - запекание wav/flac/mp3/ogg → .fsnd в памяти. Тот же код
// собирается в тул Fire2DSoundc (CLI поверх CookSound), поэтому здесь только
// std + miniaudio + кодеки + Resampler, без остального движка (Log и т.п.).

#include "Fire2D/IO/Sound/SoundCook.h"

#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/IO/Sound/AudioClipSerialization.h"

#include "qoa.h"
// Декларации stb_vorbis ДО miniaudio - как в реализации miniaudio движка
// (ThirdParty/miniaudio_impl.cpp); реализация stb_vorbis - в Fire2DSoundCodec.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include "miniaudio.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string_view>

namespace Fire2D::IO {

namespace {

constexpr uint64_t kLoopToEnd = std::numeric_limits<uint64_t>::max();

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

uint32_t Read32(const uint8_t* b, std::size_t p) {
    return uint32_t(b[p]) | uint32_t(b[p + 1]) << 8 | uint32_t(b[p + 2]) << 16 | uint32_t(b[p + 3]) << 24;
}

bool IsOgg(const uint8_t* b, std::size_t size) {
    return size >= 4 && std::memcmp(b, "OggS", 4) == 0;
}

// Первая петля WAV-чанка `smpl` (sampler: Start/End - кадры, End включительно).
LoopRegion ReadWavLoop(const uint8_t* b, std::size_t size) {
    if (size < 12 || std::memcmp(b, "RIFF", 4) || std::memcmp(b + 8, "WAVE", 4)) return {};
    std::size_t p = 12;
    while (p + 8 <= size) {
        const uint32_t    chunk = Read32(b, p + 4);
        const std::size_t body  = p + 8;
        if (chunk > size - body) break;
        if (std::memcmp(b + p, "smpl", 4) == 0 && chunk >= 36 + 24 && Read32(b, body + 28) >= 1) {
            const uint32_t start = Read32(b, body + 36 + 8);
            const uint32_t end   = Read32(b, body + 36 + 12);
            if (end >= start) return { start, uint64_t(end) + 1 };
        }
        p = body + chunk + (chunk & 1u);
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

bool Decode(const uint8_t* bytes, std::size_t size, Pcm& out) {
    ma_decoder dec;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(bytes, size, &cfg, &dec) != MA_SUCCESS) return false;
    if (dec.outputChannels > 2) {      // surround → стерео (miniaudio сводит)
        ma_decoder_uninit(&dec);
        cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
        if (ma_decoder_init_memory(bytes, size, &cfg, &dec) != MA_SUCCESS) return false;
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

// Срезать тишину (ниже порога) по краям, не заходя внутрь петли. leadCut -
// срезанные в начале кадры; false - звук целиком тише порога.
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

// QOA; snrDb - отношение сигнал/шум после кодирования (для notes).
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

SoundLoadType AutoLoad(double seconds) {
    if (seconds < 10.0) return SoundLoadType::DecompressOnLoad;
    if (seconds < 60.0) return SoundLoadType::CompressedInMemory;
    return SoundLoadType::Streaming;
}

// Петля из опций (секунды → кадры при частоте rate), поверх петли исходника.
LoopRegion ApplyOptionLoop(const SoundCookOptions& o, LoopRegion fromSource, uint32_t rate) {
    if (o.noLoop) fromSource = {};
    if (!o.loopStartSec && !o.loopEndSec) return fromSource;
    LoopRegion r;
    r.start = static_cast<uint64_t>(std::llround(std::max(0.0, o.loopStartSec.value_or(0.0)) * rate));
    r.end   = o.loopEndSec ? static_cast<uint64_t>(std::llround(std::max(0.0, *o.loopEndSec) * rate))
                           : kLoopToEnd;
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

SoundCookResult Fail(std::string why) {
    SoundCookResult r;
    r.error = std::move(why);
    return r;
}

} // namespace

const char* SoundCodecName(SoundCodec codec) {
    switch (codec) {
        case SoundCodec::Pcm16:  return "pcm16";
        case SoundCodec::Qoa:    return "qoa";
        case SoundCodec::Vorbis: return "vorbis";
    }
    return "?";
}

const char* SoundLoadTypeName(SoundLoadType load) {
    switch (load) {
        case SoundLoadType::DecompressOnLoad:   return "decompress";
        case SoundLoadType::CompressedInMemory: return "compressed";
        case SoundLoadType::Streaming:          return "stream";
    }
    return "?";
}

std::optional<SoundCodec> ParseSoundCodec(const std::string& name) {
    const std::string c = Lower(name);
    if (c == "pcm16")  return SoundCodec::Pcm16;
    if (c == "qoa")    return SoundCodec::Qoa;
    if (c == "vorbis") return SoundCodec::Vorbis;
    return std::nullopt;
}

std::optional<SoundLoadType> ParseSoundLoadType(const std::string& name) {
    const std::string l = Lower(name);
    if (l == "decompress") return SoundLoadType::DecompressOnLoad;
    if (l == "compressed") return SoundLoadType::CompressedInMemory;
    if (l == "stream")     return SoundLoadType::Streaming;
    return std::nullopt;
}

SoundCookResult CookSound(const void* source, std::size_t size, const SoundCookOptions& o) {
    const auto* bytes = static_cast<const uint8_t*>(source);
    if (!bytes || size == 0) return Fail("empty source");
    if (o.normalizeDb && *o.normalizeDb > 0.0) return Fail("normalizeDb expects a peak in dBFS <= 0");
    if (o.sampleRate && (o.sampleRate < 1000 || o.sampleRate > 384000)) {
        return Fail("sampleRate expects 1000..384000 Hz");
    }

    const bool       ogg        = IsOgg(bytes, size);
    const SoundCodec codec      = o.codec.value_or(ogg ? SoundCodec::Vorbis : SoundCodec::Qoa);
    const bool       processing = o.mono || o.trim || o.sampleRate || o.normalizeDb;

    SoundCookResult r;
    AudioClipData&       h = r.data;
    h.codec = codec;
    std::vector<uint8_t> payload;
    LoopRegion           loop;

    if (codec == SoundCodec::Vorbis) {
        // --- Ogg Vorbis как есть ----------------------------------------------
        if (!ogg) {
            return Fail("codec vorbis needs an .ogg source (re-encoding into Vorbis is not "
                        "supported yet; use qoa)");
        }
        if (processing) {
            return Fail("vorbis packs the .ogg as is - mono/trim/sampleRate/normalize need "
                        "codec qoa or pcm16");
        }
        int err = 0;
        stb_vorbis* v = stb_vorbis_open_memory(bytes, static_cast<int>(size), &err, nullptr);
        if (!v) return Fail("cannot read Ogg Vorbis (stb_vorbis error " + std::to_string(err) + ")");
        const stb_vorbis_info info   = stb_vorbis_get_info(v);
        const unsigned int    frames = stb_vorbis_stream_length_in_samples(v);
        const LoopRegion      tags   = ReadOggLoop(v);
        stb_vorbis_close(v);
        if (info.channels < 1 || info.channels > 2) {
            return Fail("vorbis passthrough supports mono/stereo only (got " +
                        std::to_string(info.channels) + " channels; use codec qoa)");
        }
        if (frames == 0) return Fail("cannot determine the Ogg stream length");
        h.channels   = static_cast<uint32_t>(info.channels);
        h.sampleRate = info.sample_rate;
        h.frameCount = frames;
        payload.assign(bytes, bytes + size);
        loop = ApplyOptionLoop(o, tags, h.sampleRate);
    } else {
        // --- Декод + обработка + PCM16/QOA ------------------------------------
        Pcm pcm;
        if (!Decode(bytes, size, pcm)) return Fail("unsupported or corrupt audio (wav/flac/mp3/ogg)");
        LoopRegion fromSource;
        if (ogg) {
            int err = 0;
            if (stb_vorbis* v = stb_vorbis_open_memory(bytes, static_cast<int>(size), &err, nullptr)) {
                fromSource = ReadOggLoop(v);
                stb_vorbis_close(v);
            }
        } else {
            fromSource = ReadWavLoop(bytes, size);
        }
        loop = ApplyOptionLoop(o, fromSource, pcm.rate);

        if (o.mono && pcm.channels == 2) { ToMono(pcm); r.notes += " mono"; }
        if (o.trim) {
            const uint64_t before = pcm.Frames();
            uint64_t lead = 0;
            if (!Trim(pcm, o.trimDb, loop, lead)) {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "the whole sound is below the trim threshold (%.1f dBFS)",
                              o.trimDb);
                return Fail(buf);
            }
            r.notes += " trim(-" + std::to_string(lead) + "/-" +
                       std::to_string(before - lead - pcm.Frames()) + " frames)";
        }
        if (o.sampleRate && o.sampleRate != pcm.rate) {
            const double k = static_cast<double>(o.sampleRate) / pcm.rate;
            pcm.data = Fire2D::Resampler::Convert(pcm.data.data(), static_cast<uint32_t>(pcm.Frames()),
                                                   pcm.channels, pcm.rate, o.sampleRate);
            if (loop.Valid()) {
                loop.start = static_cast<uint64_t>(std::llround(loop.start * k));
                if (loop.end != kLoopToEnd) loop.end = static_cast<uint64_t>(std::llround(loop.end * k));
            }
            r.notes += " resample(" + std::to_string(pcm.rate) + "->" + std::to_string(o.sampleRate) + ")";
            pcm.rate = o.sampleRate;
        }
        if (o.normalizeDb) {
            const float peak   = Peak(pcm);
            const float target = static_cast<float>(std::pow(10.0, *o.normalizeDb / 20.0));
            if (peak > 0.0f) {
                const float gain = target / peak;
                for (float& s : pcm.data) s *= gain;
                char buf[64];
                std::snprintf(buf, sizeof(buf), " normalize(%+.2f dB)", 20.0 * std::log10(gain));
                r.notes += buf;
            }
        }

        h.channels   = static_cast<uint32_t>(pcm.channels);
        h.sampleRate = pcm.rate;
        h.frameCount = pcm.Frames();
        if (codec == SoundCodec::Pcm16) {
            payload = EncodePcm16(pcm);
        } else {
            double snr = 0.0;
            if (!EncodeQoa(pcm, payload, snr)) {
                return Fail("QOA encoding failed (sound too long or rate too high)");
            }
            char buf[48];
            std::snprintf(buf, sizeof(buf), " qoa-snr(%.1f dB)", snr);
            r.notes += buf;
        }
    }

    if (const auto clamped = ClampLoop(loop, h.frameCount)) {
        h.hasLoop   = true;
        h.loopStart = clamped->start;
        h.loopEnd   = clamped->end;
    }
    const double seconds = static_cast<double>(h.frameCount) / h.sampleRate;
    h.loadType = o.load.value_or(AutoLoad(seconds));
    h.SetPayload(std::move(payload));

    if (!r.notes.empty() && r.notes.front() == ' ') {
        r.notes.erase(0, 1);
    }
    std::string why;
    if (!h.IsValid(&why)) return Fail("internal error, invalid sound data: " + why);
    r.ok = true;
    return r;
}

bool ReadAudioClipOrSource(std::vector<uint8_t>&& bytes, AudioClipData& out, std::string* error) {
    if (IsSerializedAudioClip(bytes.data(), bytes.size())) return ReadAudioClipData(std::move(bytes), out, error);
    // Исходник: PCM16 в родных каналах и частоте, распаковка при загрузке.
    SoundCookOptions o;
    o.codec = SoundCodec::Pcm16;
    o.load  = SoundLoadType::DecompressOnLoad;
    SoundCookResult r = CookSound(bytes.data(), bytes.size(), o);
    if (!r.ok) {
        if (error) *error = r.error;
        return false;
    }
    out = std::move(r.data);
    return true;
}

} // namespace Fire2D::IO
