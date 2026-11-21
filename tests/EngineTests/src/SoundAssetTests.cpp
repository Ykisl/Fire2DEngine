// SoundAssetTests - запечённый звук (.fsnd) <-> IO::AudioClipData: чтение
// (валидный + битые), запись (чтение -> запись = исходные байты), AudioClip из
// данных (PCM16, частота при загрузке, петля), голос (моно, петля, ресемплинг на
// лету) и end-to-end по фикстурам, которые при билде кукает НАСТОЯЩИЙ
// Fire2DSoundc (tests/EngineTests/sounds -> FIRE2D_TEST_SOUND_OUT).

#include "TestHarness.h"

#include "Fire2D/Animation/Tween.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/OneShotVoice.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/IO/Sound/AudioClipSerialization.h"
#include "Fire2D/IO/Sound/SoundCook.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using namespace Fire2D;

namespace {

constexpr double kTwoPi = 6.283185307179586;

std::vector<uint8_t> ReadBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}

#if defined(FIRE2D_TEST_SOUND_SRC) && defined(FIRE2D_TEST_SOUND_OUT)
#define FIRE2D_HAS_SOUND_FIXTURES 1   // тулы собраны - фикстуры запечены
std::string Src(const char* name) { return std::string(FIRE2D_TEST_SOUND_SRC) + "/" + name; }
std::string Out(const char* name) { return std::string(FIRE2D_TEST_SOUND_OUT) + "/" + name; }
#endif

// Ручной PCM16 .fsnd (тестирует рантайм независимо от тула).
std::vector<uint8_t> MakePcmFsnd(const std::vector<int16_t>& s, uint8_t channels, uint32_t rate,
                                 uint64_t loopStart = 0, uint64_t loopEnd = 0) {
    IO::FsndHeader h{};
    std::memcpy(h.magic, IO::kFsndBinaryMagic, 4);
    h.version       = IO::kFsndBinaryVersion;
    h.codec         = IO::SoundCodec::Pcm16;
    h.loadType      = IO::SoundLoadType::DecompressOnLoad;
    h.channels      = channels;
    h.sampleRate    = rate;
    h.frameCount    = s.size() / channels;
    if (loopEnd > loopStart) {
        h.flags    |= static_cast<uint16_t>(IO::SoundFlags::HasLoop);
        h.loopStart = loopStart;
        h.loopEnd   = loopEnd;
    }
    h.payloadOffset = sizeof(IO::FsndHeader);
    h.payloadSize   = s.size() * 2;
    std::vector<uint8_t> blob(sizeof(h) + s.size() * 2);
    std::memcpy(blob.data(), &h, sizeof(h));
    std::memcpy(blob.data() + sizeof(h), s.data(), s.size() * 2);   // LE-хост
    return blob;
}

IO::FsndHeader& HeaderOf(std::vector<uint8_t>& blob) {
    return *reinterpret_cast<IO::FsndHeader*>(blob.data());
}

float SampleF(const AudioClip& c, std::size_t i) { return c.samples[i] / 32767.0f; }

bool ReadData(const std::vector<uint8_t>& b, IO::AudioClipData& d) {
    return IO::ReadAudioClipData(b.data(), b.size(), d);
}

// Клип из байтов ассета (запечённый или исходник) - как Assets::LoadAudioClip.
std::shared_ptr<AudioClip> ClipOf(std::vector<uint8_t> bytes, uint32_t target = 0) {
    IO::AudioClipData d;
    if (!IO::ReadAudioClipOrSource(std::move(bytes), d)) return nullptr;
    return AudioClip::Create(std::move(d), target);
}

// Отношение сигнал/шум b относительно a (по общему числу сэмплов), dB.
double SnrDb(const AudioClip& a, const AudioClip& b) {
    const std::size_t n = std::min(a.samples.size(), b.samples.size());
    double sig = 0.0, err = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double x = a.samples[i], d = x - b.samples[i];
        sig += x * x;
        err += d * d;
    }
    return err > 0.0 ? 10.0 * std::log10(sig / err) : 999.0;
}

std::shared_ptr<AudioClip> MonoSine(double hz, uint32_t rate, uint32_t frames, float amp) {
    std::vector<float> pcm(frames);
    for (uint32_t i = 0; i < frames; ++i) pcm[i] = amp * static_cast<float>(std::sin(kTwoPi * hz * i / rate));
    return AudioClip::FromPCM(pcm, rate, 1);
}

// Ровно `frames` кадров голоса (для зацикленных).
std::vector<float> RenderN(OneShotVoice& v, uint32_t frames) {
    std::vector<float> out(static_cast<std::size_t>(frames) * 2, 0.0f);
    uint32_t done = 0;
    while (done < frames) {
        const uint32_t n = v.Render(out.data() + static_cast<std::size_t>(done) * 2, std::min(frames - done, 300u));
        if (n == 0) break;
        done += n;
    }
    out.resize(static_cast<std::size_t>(done) * 2);
    return out;
}

double MaxDiff(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size()) return 1e9;
    double m = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) m = std::max(m, static_cast<double>(std::fabs(a[i] - b[i])));
    return m;
}

// Голос целиком, блоками; стерео-выход.
std::vector<float> RenderAll(OneShotVoice& v, uint32_t block = 256, uint32_t maxFrames = 1u << 20) {
    std::vector<float> out, buf(static_cast<std::size_t>(block) * 2);
    while (out.size() / 2 < maxFrames) {
        const uint32_t n = v.Render(buf.data(), block);
        out.insert(out.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n) * 2);
        if (n < block) break;
    }
    return out;
}

// WAV PCM16 в памяти (вход IO::CookSound): каналы interleaved, необязательная
// тишина по краям и петля в чанке `smpl` (End включительно).
std::vector<uint8_t> MakeWav(const std::vector<float>& pcm, uint16_t channels, uint32_t rate,
                             int64_t smplStart = -1, int64_t smplEnd = -1) {
    std::vector<uint8_t> b;
    auto u16 = [&](uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); };
    auto tag = [&](const char* t) { b.insert(b.end(), t, t + 4); };
    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * 2);
    const bool     smpl      = smplStart >= 0;
    tag("RIFF"); u32(0); tag("WAVE");
    tag("fmt "); u32(16); u16(1); u16(channels); u32(rate); u32(rate * channels * 2);
    u16(static_cast<uint16_t>(channels * 2)); u16(16);
    if (smpl) {
        tag("smpl"); u32(36 + 24);
        for (int i = 0; i < 7; ++i) u32(0);
        u32(1); u32(0);                                          // 1 петля, без доп. данных
        u32(0); u32(0); u32(static_cast<uint32_t>(smplStart)); u32(static_cast<uint32_t>(smplEnd)); u32(0); u32(0);
    }
    tag("data"); u32(dataBytes);
    for (float f : pcm) u16(static_cast<uint16_t>(static_cast<int16_t>(std::lrint(std::clamp(f, -1.0f, 1.0f) * 32767.0f))));
    const uint32_t riff = static_cast<uint32_t>(b.size() - 8);
    std::memcpy(b.data() + 4, &riff, 4);
    return b;
}

} // namespace

void RunSoundAssetTests() {
    Test::Suite suite("SoundAsset");

    // ---- ReadAudioClipData / WriteAudioClipData: валидный blob и отказы на битых ----
    {
        const std::vector<int16_t> s = { 0, 100, -100, 200, -200, 300 };
        auto good = MakePcmFsnd(s, 2, 48000, 1, 3);
        IO::AudioClipData v;
        CHECK(ReadData(good, v));
        CHECK(v.channels == 2 && v.frameCount == 3 && v.hasLoop && v.loopStart == 1 && v.loopEnd == 3);
        CHECK(v.payloadSize == s.size() * 2);
        CHECK(IO::WriteAudioClipData(v) == good);   // чтение -> запись = те же байты
        // Передача буфера - без копии: поток за заголовком того же буфера.
        std::vector<uint8_t> copy = good;
        const uint8_t* where = copy.data();
        IO::AudioClipData moved;
        CHECK(IO::ReadAudioClipData(std::move(copy), moved));
        CHECK(moved.Payload().data() == where + sizeof(IO::FsndHeader));
        IO::AudioClipData bad = v;
        bad.channels = 3;
        std::string error;
        CHECK(IO::WriteAudioClipData(bad, &error).empty() && !error.empty());   // битые не пишутся

        auto fails = [&](auto mutate, const char* what) {
            auto b = good;
            mutate(b);
            IO::AudioClipData x;
            std::string why;
            CHECK_MSG(!IO::ReadAudioClipData(b.data(), b.size(), x, &why), what);
            CHECK_MSG(!why.empty(), what);
        };
        fails([](auto& b) { b[0] = 'X'; },                                  "bad magic");
        fails([](auto& b) { HeaderOf(b).version = 99; },                    "bad version");
        fails([](auto& b) { HeaderOf(b).channels = 3; },                    "3 channels");
        fails([](auto& b) { HeaderOf(b).sampleRate = 0; },                  "zero rate");
        fails([](auto& b) { HeaderOf(b).payloadSize += 2; },                "payload out of bounds");
        fails([](auto& b) { HeaderOf(b).frameCount = 2; },                  "pcm16 size mismatch");
        fails([](auto& b) { HeaderOf(b).loopEnd = 4; },                     "loop past end");
        fails([](auto& b) { HeaderOf(b).loopStart = 3; },                   "empty loop");
        fails([](auto& b) { b.resize(40); },                                "truncated header");
        fails([](auto& b) { HeaderOf(b).codec = static_cast<IO::SoundCodec>(9); }, "unknown codec");
    }

    // ---- PCM16 .fsnd -> AudioClip: точные сэмплы, моно остаётся моно, петля ----
    {
        const std::vector<int16_t> s = { 0, 1000, -1000, 32767, -32767, 5 };
        auto blob = MakePcmFsnd(s, 1, 48000, 1, 4);
        for (uint32_t target : { 0u, 48000u }) {
            auto c = ClipOf(blob, target);
            CHECK(c != nullptr);
            if (!c) continue;
            CHECK(c->channels == 1 && c->frames == 6 && c->sampleRate == 48000);
            CHECK(c->samples == s);
            CHECK(c->loopStart == 1 && c->loopEnd == 4);
            CHECK_NEAR(c->Length(), 6.0 / 48000.0, 1e-9);
        }
        HeaderOf(blob).version = 99;
        CHECK(ClipOf(blob) == nullptr);   // битый -> nullptr
    }

    // ---- Частота приводится при загрузке (sinc): длина, петля, форма ----
    {
        const uint32_t frames = 2400;
        std::vector<int16_t> s(frames);
        for (uint32_t i = 0; i < frames; ++i)
            s[i] = static_cast<int16_t>(std::lrint(0.5 * 32767.0 * std::sin(kTwoPi * 1000.0 * i / 24000.0)));
        auto blob = MakePcmFsnd(s, 1, 24000, 600, 1800);
        auto c = ClipOf(blob, 48000);
        CHECK(c != nullptr);
        if (c) {
            CHECK(c->sampleRate == 48000 && c->frames == 4800);
            CHECK(c->loopStart == 1200 && c->loopEnd == 3600);
            double maxErr = 0.0;
            for (uint32_t i = 200; i < 4600; ++i)
                maxErr = std::max(maxErr, std::fabs(SampleF(*c, i) - 0.5 * std::sin(kTwoPi * 1000.0 * i / 48000.0)));
            CHECK_MSG(maxErr < 0.01, "resampled sine matches analytic 48 kHz sine");
        }
    }

    // ---- Resampler::Convert ----
    {
        std::vector<float> dc(1000, 0.25f);
        auto up = Resampler::Convert(dc.data(), 1000, 1, 44100, 48000);
        CHECK(up.size() == 1088);   // round(1000 * 48000 / 44100)
        double maxDev = 0.0;
        for (std::size_t i = 100; i + 100 < up.size(); ++i) maxDev = std::max(maxDev, std::fabs(up[i] - 0.25));
        CHECK_MSG(maxDev < 1e-3, "DC preserved");
        auto same = Resampler::Convert(dc.data(), 1000, 1, 22050, 22050);
        CHECK(same == dc);
        CHECK(Resampler::Convert(dc.data(), 1000, 1, 0, 48000).empty());
        CHECK(Resampler::Convert(nullptr, 1000, 1, 22050, 48000).empty());
        std::vector<float> st(200 * 2, 0.5f);
        CHECK(Resampler::Convert(st.data(), 200, 2, 48000, 24000).size() == 100 * 2);
    }

    // ---- Голос: моно -> оба уха; петля клипа; без loop - клип целиком ----
    {
        auto mono = AudioClip::FromPCM(std::vector<float>(8, 0.5f), 48000, 1);
        OneShotVoice v(mono, 1.0f, 48000);
        float out[16] = {};
        CHECK(v.Render(out, 8) == 8);
        CHECK_NEAR(out[0], 0.5f, 1e-4); CHECK_NEAR(out[1], 0.5f, 1e-4);
        CHECK_NEAR(out[14], 0.5f, 1e-4); CHECK_NEAR(out[15], 0.5f, 1e-4);

        std::vector<float> ramp(10);
        for (int i = 0; i < 10; ++i) ramp[i] = 0.01f * i;
        auto clip = AudioClip::FromPCM(ramp, 48000, 1);
        clip->loopStart = 2;
        clip->loopEnd   = 5;

        OneShotVoice looped(clip, 1.0f, 48000);
        looped.SetLoop(true);
        float lo[24];
        CHECK(looped.Render(lo, 12) == 12);
        const int expect[12] = { 0, 1, 2, 3, 4, 2, 3, 4, 2, 3, 4, 2 };
        bool ok = true;
        for (int i = 0; i < 12; ++i) if (std::fabs(lo[i * 2] - 0.01f * expect[i]) > 1e-4f) ok = false;
        CHECK_MSG(ok, "loop: intro once, then [loopStart, loopEnd)");

        OneShotVoice once(clip, 1.0f, 48000);
        float on[24];
        CHECK(once.Render(on, 12) == 10);        // без loop петля не мешает доиграть
        CHECK_NEAR(on[9 * 2], 0.09f, 1e-4);
        CHECK(once.IsFinished());
    }

    // ---- Голос: частота клипа != микса -> ресемплинг на лету ----
    {
        auto clip = MonoSine(1000.0, 24000, 2400, 0.5f);   // 0.1 с
        OneShotVoice direct(clip, 1.0f, 24000);
        CHECK(RenderAll(direct).size() / 2 == 2400);      // та же частота - без ресемплера

        OneShotVoice v(clip, 1.0f, 48000);
        const auto out = RenderAll(v);
        const std::size_t frames = out.size() / 2;
        CHECK_MSG(frames == 4800, "exactly 2x frames (output stops at the last real input frame)");
        CHECK(v.IsFinished());
        int crossings = 0;
        if (frames >= 4800) {
        float peak = 0.0f;
        for (std::size_t i = 1; i < 4800; ++i) {
            if ((out[(i - 1) * 2] < 0.0f) != (out[i * 2] < 0.0f)) ++crossings;
            if (i > 200 && i < 4600) peak = std::max(peak, std::fabs(out[i * 2]));
        }
        CHECK_MSG(std::abs(crossings - 200) <= 4, "pitch preserved (1 kHz at 48 kHz)");
        CHECK_NEAR(peak, 0.5f, 0.02);
        CHECK_NEAR(out[2400 * 2], out[2400 * 2 + 1], 1e-6);   // моно -> L == R
        }

        OneShotVoice s(clip, 1.0f, 48000);
        s.SeekFrame(1200);
        float buf[512];
        CHECK(s.Render(buf, 256) == 256);
        CHECK(s.CursorFrame() >= 1200 && s.CursorFrame() <= 1200 + 256);
    }

    // ---- AudioHandle: петля / перемотка / время / громкость; Tween::Volume по handle ----
    {
        auto clip = MonoSine(440.0, 48000, 48000, 0.5f);   // 1 с
        AudioEngine eng; eng.InitHeadless(48000);
        AudioHandle h = eng.PlayOneShot(clip, 0.8f);
        CHECK_NEAR(h.Volume(), 0.8f, 1e-6);
        CHECK(!h.IsLoop());
        h.SetLoop(true);
        CHECK(h.IsLoop());
        h.SetTime(0.5f);
        std::vector<float> out(480 * 2);
        eng.OnData(out.data(), 480);
        CHECK_NEAR(h.Time(), 0.51f, 1e-4);              // 0.5 с + 480 кадров
        h.SetTime(0.995f);
        eng.OnData(out.data(), 480);                    // через конец -> петля, голос жив
        CHECK(h.IsPlaying());
        CHECK(h.Time() < 0.01f);

        auto& tm = Animation::TweenManager::Instance();
        tm.KillAll();
        Animation::Tween::Volume(h, 0.0f, 1.0f);
        tm.Tick(0.5f);
        CHECK_NEAR(h.Volume(), 0.4f, 1e-4);             // 0.8 -> 0 на половине
        h.Stop();
        eng.OnData(out.data(), 16);                     // голос снят
        tm.Tick(0.5f);                                  // handle мёртв - apply no-op, без краша
        CHECK(!h.IsValid());
        CHECK_NEAR(h.Volume(), 0.0f, 1e-6);
        tm.KillAll();
    }

#ifdef FIRE2D_HAS_SOUND_FIXTURES
    // ---- End-to-end: фикстуры, запечённые Fire2DSoundc при билде ----
    auto rawTone = ClipOf(ReadBytes(Src("ToneLoop.wav")));            // dev-путь: исходник -> PCM16
    CHECK(rawTone && rawTone->channels == 1 && rawTone->frames == 8820 && rawTone->sampleRate == 22050);

    // QOA по умолчанию; петля из WAV-чанка smpl
    {
        auto bytes = ReadBytes(Out("ToneLoop.fsnd"));
        IO::AudioClipData v;
        CHECK(ReadData(bytes, v));
        CHECK(v.codec == IO::SoundCodec::Qoa);
        CHECK(v.loadType == IO::SoundLoadType::DecompressOnLoad);
        CHECK(v.channels == 1 && v.sampleRate == 22050 && v.frameCount == 8820);
        CHECK(v.hasLoop && v.loopStart == 3305 && v.loopEnd == 5505);
        CHECK_MSG(v.payloadSize * 4 < 8820 * 2, "QOA ~5:1 vs pcm16");
        CHECK(IO::WriteAudioClipData(v) == bytes);   // запись == кук тула

        auto c = ClipOf(bytes);
        CHECK(c && c->frames == 8820 && c->loopStart == 3305 && c->loopEnd == 5505);
        if (c && rawTone) CHECK_MSG(SnrDb(*rawTone, *c) > 30.0, "QOA close to source");
    }
    // pcm16: payload == исходник (тот же путь декода, что dev-загрузка)
    {
        auto c = ClipOf(ReadBytes(Out("ToneLoop_pcm16.fsnd")));
        CHECK(c != nullptr);
        if (c && rawTone) CHECK(c->samples == rawTone->samples);
    }
    // обработка: trim + 48 кГц + нормализация -1 dBFS + stream; петля сдвинута/масштабирована
    {
        auto bytes = ReadBytes(Out("ToneLoop_processed.fsnd"));
        IO::AudioClipData v;
        CHECK(ReadData(bytes, v));
        CHECK(v.sampleRate == 48000);
        CHECK(v.loadType == IO::SoundLoadType::Streaming);
        CHECK_NEAR(static_cast<double>(v.frameCount), 4409.0 * 48000.0 / 22050.0, 2.0);
        CHECK(v.hasLoop);
        CHECK_NEAR(static_cast<double>(v.loopEnd - v.loopStart), 2200.0 * 48000.0 / 22050.0, 2.0);
        auto c = ClipOf(bytes);
        CHECK(c && c->IsCompressed());                 // stream -> сжатый, звук - через голос
        if (c) {
            OneShotVoice voice(c, 1.0f, 48000);
            const auto o = RenderAll(voice);
            float peak = 0.0f, head = 0.0f;
            for (float x : o) peak = std::max(peak, std::fabs(x));
            for (std::size_t i = 0; i < 100 && i * 2 < o.size(); ++i) head = std::max(head, std::fabs(o[i * 2]));
            CHECK_NEAR(peak, 0.891f, 0.03);            // -1 dBFS
            CHECK_MSG(head > 0.1f, "leading silence trimmed");   // исходник начинался 0.1 с тишины
        }
    }
    // Ogg: Vorbis без перекодирования, петля из LOOPSTART/LOOPLENGTH; сырой .ogg
    // теперь тоже грузится (miniaudio + stb_vorbis)
    {
        auto ogg   = ReadBytes(Src("StereoLoop.ogg"));
        auto bytes = ReadBytes(Out("StereoLoop.fsnd"));
        IO::AudioClipData v;
        CHECK(ReadData(bytes, v));
        CHECK(v.codec == IO::SoundCodec::Vorbis);
        CHECK(v.channels == 2 && v.sampleRate == 44100 && v.frameCount == 44100);
        CHECK(v.hasLoop && v.loopStart == 11025 && v.loopEnd == 33075);
        CHECK(v.payloadSize == ogg.size() &&
              std::memcmp(v.Payload().data(), ogg.data(), ogg.size()) == 0);    // байт-в-байт исходник

        auto cooked = ClipOf(bytes);
        auto raw    = ClipOf(ogg);
        CHECK_MSG(raw != nullptr, "raw .ogg decodes (Vorbis backend enabled)");
        CHECK(cooked && cooked->channels == 2 && cooked->frames == 44100);
        if (cooked && raw) CHECK_MSG(SnrDb(*raw, *cooked) > 60.0, "same Vorbis stream");
    }
    // Ogg -> QOA моно, петля из CLI перекрывает теги (loop_start 0.5 с, до конца)
    {
        auto bytes = ReadBytes(Out("StereoLoop_mono.fsnd"));
        IO::AudioClipData v;
        CHECK(ReadData(bytes, v));
        CHECK(v.codec == IO::SoundCodec::Qoa && v.channels == 1);
        CHECK(v.hasLoop && v.loopStart == 22050 && v.loopEnd == 44100);
        auto c = ClipOf(bytes, 48000);
        CHECK(c && c->channels == 1 && c->sampleRate == 48000);
        if (c) CHECK(c->loopStart == 24000 && c->LoopEndFrame() == c->frames);   // петля до конца
    }
    // CompressedInMemory (QOA): данные в клипе, каждый голос декодирует сам;
    // выход идентичен распакованному клипу - целиком, с петлёй, после seek
    {
        auto a = ClipOf(ReadBytes(Out("ToneLoop.fsnd")));                       // decompress, 22050
        auto b = ClipOf(ReadBytes(Out("ToneLoop_compressed.fsnd")), 48000);
        CHECK(a && b);
        if (a && b) {
            CHECK(b->loadType == AudioClipLoadType::CompressedInMemory);
            CHECK(b->IsCompressed() && b->samples.empty() && b->CompressedData() != nullptr);
            CHECK(b->sampleRate == 22050 && b->channels == 1 && b->frames == 8820);   // родная частота
            CHECK(b->loopStart == 3305 && b->loopEnd == 5505);
            CHECK(a->loadType == AudioClipLoadType::DecompressOnLoad && !a->IsCompressed());

            OneShotVoice va(a, 1.0f, 22050), vb(b, 1.0f, 22050);
            const auto oa = RenderAll(va), ob = RenderAll(vb);
            CHECK(oa.size() == 8820 * 2);
            CHECK_MSG(MaxDiff(oa, ob) < 1e-6, "compressed voice == decompressed clip");

            OneShotVoice la(a, 1.0f, 22050), lb(b, 1.0f, 22050);
            la.SetLoop(true); lb.SetLoop(true);
            CHECK_MSG(MaxDiff(RenderN(la, 20000), RenderN(lb, 20000)) < 1e-6, "loop wraps identically");

            OneShotVoice sa(a, 1.0f, 22050), sb(b, 1.0f, 22050);
            sa.SeekFrame(5000); sb.SeekFrame(5000);
            CHECK_MSG(MaxDiff(RenderN(sa, 300), RenderN(sb, 300)) < 1e-6, "seek identical");

            OneShotVoice v1(b, 1.0f, 22050), v2(b, 1.0f, 22050);   // два голоса - свои позиции
            RenderN(v1, 1000);
            const auto first = RenderN(v2, 10);
            CHECK(MaxDiff(first, std::vector<float>(oa.begin(), oa.begin() + 20)) < 1e-6);

            OneShotVoice r(b, 1.0f, 48000);                          // родная 22050 -> микс 48000
            const std::size_t rf = RenderAll(r).size() / 2;
            // 22050/48000 = 147/320 в double неточно - накопленная позиция даёт ±1 кадр
            CHECK_MSG(rf >= 19199 && rf <= 19201, "compressed clip resampled by the voice (exact length)");
        }
    }
    // Streaming (Vorbis): голос декодирует .ogg сам, петля через seek Vorbis
    {
        auto a = ClipOf(ReadBytes(Out("StereoLoop.fsnd")));                     // decompress, 44100
        auto b = ClipOf(ReadBytes(Out("StereoLoop_stream.fsnd")));
        CHECK(a && b);
        if (a && b) {
            CHECK(b->loadType == AudioClipLoadType::Streaming && b->IsCompressed());
            CHECK(b->channels == 2 && b->sampleRate == 44100 && b->frames == 44100);
            OneShotVoice la(a, 1.0f, 44100), lb(b, 1.0f, 44100);
            la.SetLoop(true); lb.SetLoop(true);
            const auto oa = RenderN(la, 100000), ob = RenderN(lb, 100000);   // 3+ витка петли
            CHECK(ob.size() == 100000 * 2);
            CHECK_MSG(MaxDiff(oa, ob) < 1e-3, "streamed Vorbis == decompressed (PCM16 rounding)");
        }
    }
#endif

    // ---- IO::CookSound в памяти (тот же кук, что у Fire2DSoundc) ----
    {
        const uint32_t rate = 22050;
        // Стерео (оба канала - синус 0.5), по краям 0.25 с тишины.
        const uint32_t pad = rate / 4, body = rate;   // 0.25 c + 1 c + 0.25 c
        std::vector<float> st;
        for (uint32_t i = 0; i < pad + body + pad; ++i) {
            const float v = (i >= pad && i < pad + body)
                ? 0.5f * static_cast<float>(std::sin(kTwoPi * 440.0 * i / rate)) : 0.0f;
            st.push_back(v);
            st.push_back(v);
        }
        const auto wav = MakeWav(st, 2, rate);

        // Петля из опций (секунды), моно, pcm16: заголовок и AudioClip.
        IO::SoundCookOptions o;
        o.codec        = IO::SoundCodec::Pcm16;
        o.mono         = true;
        o.loopStartSec = 0.5;
        o.loopEndSec   = 1.0;
        auto r = IO::CookSound(wav.data(), wav.size(), o);
        CHECK_MSG(r.ok, r.error.c_str());
        if (r.ok) {
            const IO::AudioClipData& v = r.data;
            CHECK(v.channels == 1 && v.sampleRate == rate);
            CHECK(v.frameCount == pad + body + pad);
            CHECK(v.hasLoop && v.loopStart == rate / 2 && v.loopEnd == rate);
            CHECK(v.loadType == IO::SoundLoadType::DecompressOnLoad);   // < 10 с
            auto c = AudioClip::Create(r.data);
            CHECK(c && c->channels == 1 && c->loopStart == rate / 2 && c->loopEnd == rate);
        }

        // Обрезка тишины сдвигает петлю; нормализация до -6 dBFS; qoa.
        o = {};
        o.trim         = true;
        o.normalizeDb  = -6.0;
        o.loopStartSec = 0.5;                       // кадр 11025 исходника = 5512 после обрезки
        r = IO::CookSound(wav.data(), wav.size(), o);
        CHECK_MSG(r.ok, r.error.c_str());
        if (r.ok) {
            CHECK(r.data.codec == IO::SoundCodec::Qoa && r.data.channels == 2);
            // Начальная тишина срезана; хвост остаётся - петля идёт до конца, а
            // обрезка в петлю не заходит.
            CHECK_MSG(r.data.frameCount >= body + pad - 2 && r.data.frameCount <= body + pad,
                      "trim cut the lead silence, kept the looped tail");
            CHECK(r.data.loopStart + pad >= rate / 2 - 2 && r.data.loopStart + pad <= rate / 2 + 2);
            CHECK(r.data.loopEnd == r.data.frameCount);
            auto c = AudioClip::Create(r.data);
            CHECK(c != nullptr);
            if (c) {
                float peak = 0.0f;
                for (int16_t x : c->samples) peak = std::max(peak, std::fabs(x / 32767.0f));
                CHECK_MSG(std::fabs(peak - 0.501f) < 0.02f, "normalized to -6 dBFS peak");
            }
        }

        // Петля из чанка smpl исходника; noLoop её игнорирует.
        const auto looped = MakeWav(st, 2, rate, 1000, 1999);
        o = {};
        r = IO::CookSound(looped.data(), looped.size(), o);
        CHECK(r.ok && r.data.hasLoop);
        CHECK(r.data.loopStart == 1000 && r.data.loopEnd == 2000);
        o.noLoop = true;
        r = IO::CookSound(looped.data(), looped.size(), o);
        CHECK(r.ok && !r.data.hasLoop);

        // Отказы: vorbis из wav, пустой вход, мусор.
        o = {};
        o.codec = IO::SoundCodec::Vorbis;
        r = IO::CookSound(wav.data(), wav.size(), o);
        CHECK(!r.ok && !r.error.empty());
        CHECK(!IO::CookSound(nullptr, 0, {}).ok);
        const std::vector<uint8_t> junk(64, 7);
        CHECK(!IO::CookSound(junk.data(), junk.size(), {}).ok);

        // Имена кодеков/загрузки - туда и обратно.
        CHECK(IO::ParseSoundCodec("QOA") == IO::SoundCodec::Qoa);
        CHECK(IO::ParseSoundLoadType(IO::SoundLoadTypeName(IO::SoundLoadType::Streaming)) ==
              IO::SoundLoadType::Streaming);
        CHECK(!IO::ParseSoundCodec("mp3"));
    }
#if FIRE2D_HAS_SOUND_FIXTURES
    // Ogg как есть: CookSound побайтно = тул (фикстура StereoLoop_stream).
    {
        const auto ogg = ReadBytes(Src("StereoLoop.ogg"));
        IO::SoundCookOptions o;
        o.load = IO::SoundLoadType::Streaming;
        const auto r = IO::CookSound(ogg.data(), ogg.size(), o);
        CHECK_MSG(r.ok, r.error.c_str());
        CHECK_MSG(IO::WriteAudioClipData(r.data) == ReadBytes(Out("StereoLoop_stream.fsnd")),
                  "in-process cook == Fire2DSoundc");
    }
#endif
}
