// AudioStreamTests - headless регрессия Resampler (DC, частота, анти-алиасинг,
// счёт кадров) и AudioStream (прайминг, непрерывность, underrun, переполнение,
// подстройка дрейфа). Звук считается по сэмплам, без устройства.

#include "TestHarness.h"

#include "Fire2D/Audio/AudioStream.h"
#include "Fire2D/Audio/Resampler.h"

#include <cmath>
#include <cstdint>
#include <vector>

using namespace Fire2D;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<float> Sine(double freq, double rate, uint32_t frames, uint32_t channels) {
    std::vector<float> v(static_cast<std::size_t>(frames) * channels);
    for (uint32_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < channels; ++c)
            v[static_cast<std::size_t>(i) * channels + c] = static_cast<float>(std::sin(2.0 * kPi * freq * i / rate));
    return v;
}

// Прогнать весь вход через ресемплер кусками (как audio-thread).
std::vector<float> RunAll(Resampler& rs, const std::vector<float>& in, uint32_t channels) {
    std::vector<float> out;
    const uint32_t inFrames = static_cast<uint32_t>(in.size() / channels);
    uint32_t pos = 0;
    float block[512 * Resampler::kMaxChannels];
    for (;;) {
        uint32_t used = 0;
        const uint32_t made = rs.Process(in.data() + static_cast<std::size_t>(pos) * channels,
                                         inFrames - pos, used, block, 512);
        pos += used;
        out.insert(out.end(), block, block + static_cast<std::size_t>(made) * channels);
        if (made == 0 && used == 0) break;
    }
    return out;
}

double Rms(const std::vector<float>& v, uint32_t channels, uint32_t channel, std::size_t from) {
    double sum = 0.0;
    std::size_t n = 0;
    for (std::size_t i = from; i * channels + channel < v.size(); ++i, ++n) {
        const double s = v[i * channels + channel];
        sum += s * s;
    }
    return n ? std::sqrt(sum / n) : 0.0;
}

// Частота по числу переходов через ноль (вход - синус).
double ZeroCrossFreq(const std::vector<float>& v, uint32_t channels, double rate, std::size_t from) {
    int crossings = 0;
    std::size_t first = 0, last = 0;
    for (std::size_t i = from + 1; i * channels < v.size(); ++i) {
        if ((v[(i - 1) * channels] < 0.0f) != (v[i * channels] < 0.0f)) {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
    }
    if (crossings < 2) return 0.0;
    return (crossings - 1) / 2.0 / ((last - first) / rate);
}

} // namespace

void RunAudioStreamTests() {
    Test::Suite suite("AudioStream");

    // ---- Resampler: DC проходит с единичным усилением (обе стороны) ----
    {
        Resampler rs(2);
        rs.SetRates(63360, 48000);
        std::vector<float> in(20000 * 2, 0.5f);
        auto out = RunAll(rs, in, 2);
        CHECK(out.size() > 14000 * 2);
        CHECK_NEAR(out[8000 * 2], 0.5, 1e-3);
        CHECK_NEAR(out[8000 * 2 + 1], 0.5, 1e-3);

        Resampler up(1);
        up.SetRates(22050, 48000);
        std::vector<float> in1(5000, -0.25f);
        auto o1 = RunAll(up, in1, 1);
        CHECK_NEAR(o1[6000], -0.25, 1e-3);
    }

    // ---- Счёт кадров: N входных -> ~N / ratio выходных ----
    {
        Resampler rs(2);
        rs.SetRates(63360, 48000);
        std::vector<float> in(63360 * 2, 0.0f);   // 1 секунда
        auto out = RunAll(rs, in, 2);
        const double frames = out.size() / 2.0;
        CHECK(frames > 48000 - 64 && frames <= 48001);
    }

    // ---- Частота синуса сохраняется, амплитуда в полосе - 1 ----
    {
        Resampler rs(2);
        rs.SetRates(63360, 48000);
        auto in  = Sine(1000.0, 63360, 63360, 2);
        auto out = RunAll(rs, in, 2);
        CHECK_NEAR(ZeroCrossFreq(out, 2, 48000, 1000), 1000.0, 1.0);
        CHECK_NEAR(Rms(out, 2, 0, 1000), 1.0 / std::sqrt(2.0), 5e-3);
        CHECK_NEAR(Rms(out, 2, 1, 1000), 1.0 / std::sqrt(2.0), 5e-3);
    }

    // ---- Анти-алиасинг: 30 кГц на 63360 -> 48000 подавлен (иначе зеркало на 18 кГц) ----
    {
        Resampler rs(1);
        rs.SetRates(63360, 48000);
        auto in  = Sine(30000.0, 63360, 63360, 1);
        auto out = RunAll(rs, in, 1);
        CHECK(Rms(out, 1, 0, 2000) < 1e-3);   // < -57 dB от 0.707

        Resampler lin(1, Resampler::Quality::Linear);   // линейный не фильтрует - зеркало есть
        lin.SetRates(63360, 48000);
        auto outLin = RunAll(lin, in, 1);
        CHECK(Rms(outLin, 1, 0, 2000) > 0.05);
    }

    // ---- Мелкая подстройка ratio не перестраивает ядро и не рвёт сигнал ----
    {
        Resampler rs(1);
        rs.SetRates(48000, 48000);
        auto in = Sine(440.0, 48000, 48000, 1);
        std::vector<float> out;
        uint32_t pos = 0;
        float block[256];
        for (int step = 0; pos < 48000; ++step) {
            rs.SetRatio(1.0 + ((step & 1) ? 0.004 : -0.004));
            uint32_t used = 0;
            const uint32_t made = rs.Process(in.data() + pos, 48000 - pos, used, block, 256);
            pos += used;
            out.insert(out.end(), block, block + made);
            if (!made && !used) break;
        }
        double maxStep = 0.0;   // синус 440 Гц: соседние отсчёты отличаются < 2*pi*440/48000
        for (std::size_t i = 100; i < out.size(); ++i)
            maxStep = std::max(maxStep, std::fabs(static_cast<double>(out[i] - out[i - 1])));
        CHECK(maxStep < 0.06);
    }

    // ---- AudioStream: прайминг, затем непрерывный сигнал ----
    {
        AudioStream::Desc d;
        d.sampleRate = 48000;
        d.channels   = 2;
        d.latency    = 0.01f;            // 480 кадров
        d.driftCorrection = false;
        AudioStream s(d, 48000);
        float out[256 * 2];

        std::vector<float> chunk(300 * 2, 0.25f);
        CHECK(s.Write(chunk.data(), 300) == 300);
        s.Render(out, 256);               // меньше цели - ещё тишина
        CHECK_NEAR(out[0], 0.0, 1e-9);
        CHECK_NEAR(out[511], 0.0, 1e-9);

        CHECK(s.Write(chunk.data(), 300) == 300);   // 600 >= 480 - пошёл звук
        s.Render(out, 256);
        s.Render(out, 256);
        CHECK_NEAR(out[200 * 2], 0.25, 1e-3);
        CHECK(s.Underruns() == 0);
    }

    // ---- AudioStream: underrun -> тишина + счётчик; переполнение -> Dropped ----
    {
        AudioStream::Desc d;
        d.sampleRate = 48000;
        d.channels   = 1;
        d.latency    = 0.005f;           // 240 кадров
        d.capacity   = 0.02f;
        d.driftCorrection = false;
        AudioStream s(d, 48000);
        float out[512 * 2];

        std::vector<float> mono(400, 0.5f);
        s.Write(mono.data(), 400);
        s.Render(out, 512);               // хватит на ~400 - потом underrun
        CHECK(s.Underruns() == 1);
        CHECK_NEAR(out[100 * 2], 0.5, 1e-3);
        CHECK_NEAR(out[100 * 2 + 1], 0.5, 1e-3);   // mono -> оба уха
        CHECK_NEAR(out[511 * 2], 0.0, 1e-9);

        std::vector<float> big(s.CapacityFrames() + 100, 0.1f);
        const uint32_t n = s.Write(big.data(), static_cast<uint32_t>(big.size()));
        CHECK(n == s.CapacityFrames());
        CHECK(s.DroppedFrames() == 100);
    }

    // ---- AudioStream: заполнение выше цели -> поправка > 1 (читаем быстрее) ----
    {
        AudioStream::Desc d;
        d.sampleRate = 48000;
        d.latency    = 0.02f;            // 960 кадров
        AudioStream s(d, 48000);
        std::vector<float> chunk(1800 * 2, 0.0f);
        float out[128 * 2];
        s.Write(chunk.data(), 1800);      // почти вдвое больше цели
        for (int i = 0; i < 4; ++i) s.Render(out, 128);
        CHECK(s.DriftRatio() > 1.0);
        CHECK(s.DriftRatio() <= 1.005 + 1e-9);
    }
}
