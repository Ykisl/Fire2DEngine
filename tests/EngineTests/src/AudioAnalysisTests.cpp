// Анализ звука (Audio::GetOutputData / GetSpectrumData / Fft): БПФ - против
// известных ответов, спектр синусоиды через микшер без устройства - пик в
// своей полосе с амплитудой синусоиды.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Audio/AudioAnalysis.h>
#include <Fire2D/Audio/AudioClip.h>
#include <Fire2D/Audio/AudioEngine.h>
#include <Fire2D/Audio/AudioPlayParams.h>

#include <cmath>
#include <complex>
#include <vector>

using namespace Fire2D;

void RunAudioAnalysisTests() {
    Test::Suite s("AudioAnalysis");

    // ---------- БПФ ----------
    {
        // Импульс -> ровный спектр из единиц.
        std::vector<std::complex<float>> a(16, { 0.0f, 0.0f });
        a[0] = { 1.0f, 0.0f };
        Audio::Fft(a);
        bool flat = true;
        for (const auto& c : a) flat = flat && std::abs(std::abs(c) - 1.0f) < 1e-5f;
        CHECK_MSG(flat, "impulse -> flat spectrum");

        // Косинус в полосе 3 из 64 -> пики 32 в полосах 3 и 61, остальное ~0.
        std::vector<std::complex<float>> b(64);
        for (int i = 0; i < 64; ++i) b[size_t(i)] = { std::cos(2.0f * 3.14159265f * 3.0f * float(i) / 64.0f), 0.0f };
        const std::vector<std::complex<float>> orig = b;
        Audio::Fft(b);
        CHECK_NEAR(std::abs(b[3]), 32.0f, 1e-3f);
        CHECK_NEAR(std::abs(b[61]), 32.0f, 1e-3f);
        CHECK(std::abs(b[10]) < 1e-3f);

        // Обратное (без деления на N) возвращает исходное * N.
        Audio::Fft(b, /*inverse*/ true);
        bool back = true;
        for (int i = 0; i < 64; ++i) back = back && std::abs(b[size_t(i)] / 64.0f - orig[size_t(i)]) < 1e-4f;
        CHECK_MSG(back, "inverse FFT restores the signal");
    }

    // ---------- Окна ----------
    CHECK_NEAR(Audio::WindowWeight(FFTWindow::Hanning, 0, 65), 0.0f, 1e-6f);
    CHECK_NEAR(Audio::WindowWeight(FFTWindow::Hanning, 32, 65), 1.0f, 1e-6f);
    CHECK_NEAR(Audio::WindowWeight(FFTWindow::Rectangular, 7, 65), 1.0f, 1e-6f);

    // ---------- Спектр микса ----------
    {
        AudioEngine eng;
        eng.InitHeadless(48000);
        AudioEngine* prev = Audio::Current();
        Audio::SetCurrent(&eng);

        std::vector<float> pcm(48000);
        for (std::size_t i = 0; i < pcm.size(); ++i)
            pcm[i] = 0.5f * std::sin(2.0f * 3.14159265f * 1500.0f * float(i) / 48000.0f);
        eng.Play(AudioClip::FromPCM(pcm, 48000, 1), AudioPlayParams{});

        std::vector<float> mix(4096 * 2);
        eng.OnData(mix.data(), 4096);

        float tail[4];
        Audio::GetOutputData(tail, 0);
        bool same = true;
        for (int i = 0; i < 4; ++i) same = same && tail[i] == mix[size_t((4092 + i) * 2)];
        CHECK_MSG(same, "GetOutputData returns the last mixed samples");

        float spectrum[512];
        Audio::GetSpectrumData(spectrum, 0, FFTWindow::BlackmanHarris);
        int peak = 0;
        for (int k = 1; k < 512; ++k) if (spectrum[k] > spectrum[peak]) peak = k;
        CHECK_MSG(peak == 32, "1500 Hz -> band 32 of 512 (48 kHz)");   // 1500 * 1024 / 48000
        CHECK_MSG(spectrum[32] > 0.4f && spectrum[32] < 0.6f, "peak ~ sine amplitude 0.5");
        CHECK_MSG(spectrum[200] < 0.01f, "far bands are quiet (window keeps leakage low)");

        float wrong[100];
        Audio::GetSpectrumData(wrong, 0, FFTWindow::Hanning);
        CHECK_MSG(wrong[0] == 0.0f && wrong[99] == 0.0f, "non power-of-two size -> zeros");

        Audio::SetCurrent(prev);
    }
}
