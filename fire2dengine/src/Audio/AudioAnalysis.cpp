#include "Fire2D/Audio/AudioAnalysis.h"

#include "Fire2D/Audio/AudioEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Fire2D::Audio {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool IsPow2(std::size_t n) { return n >= 1 && (n & (n - 1)) == 0; }

} // namespace

void Fft(std::span<std::complex<float>> a, bool inverse) {
    const std::size_t n = a.size();
    if (!IsPow2(n) || n < 2) return;
    // Перестановка по обратным битам индекса.
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    // Бабочки: длина блока 2, 4, ..., n.
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = 2.0 * kPi / double(len) * (inverse ? 1.0 : -1.0);
        const std::complex<float> wlen(float(std::cos(ang)), float(std::sin(ang)));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k];
                const std::complex<float> v = a[i + k + len / 2] * w;
                a[i + k]           = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

float WindowWeight(FFTWindow window, int i, int n) {
    if (n <= 1) return 1.0f;
    const double x = double(i) / double(n - 1);   // 0..1
    switch (window) {
        case FFTWindow::Triangle:      return float(1.0 - std::abs(2.0 * x - 1.0));
        case FFTWindow::Hamming:       return float(0.54 - 0.46 * std::cos(2.0 * kPi * x));
        case FFTWindow::Hanning:       return float(0.5 - 0.5 * std::cos(2.0 * kPi * x));
        case FFTWindow::Blackman:
            return float(0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x));
        case FFTWindow::BlackmanHarris:
            return float(0.35875 - 0.48829 * std::cos(2.0 * kPi * x) + 0.14128 * std::cos(4.0 * kPi * x)
                         - 0.01168 * std::cos(6.0 * kPi * x));
        default:                       return 1.0f;
    }
}

void GetOutputData(std::span<float> samples, int channel) {
    std::fill(samples.begin(), samples.end(), 0.0f);
    if (AudioEngine* e = Current()) e->GetOutputData(samples, channel);
}

void GetSpectrumData(std::span<float> spectrum, int channel, FFTWindow window) {
    std::fill(spectrum.begin(), spectrum.end(), 0.0f);
    const std::size_t bins = spectrum.size();
    if (!IsPow2(bins) || bins < 64 || bins > 4096) return;
    const std::size_t n = bins * 2;
    std::vector<float> samples(n);
    GetOutputData(samples, channel);

    std::vector<std::complex<float>> a(n);
    double windowSum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const float w = WindowWeight(window, int(i), int(n));
        windowSum += w;
        a[i] = { samples[i] * w, 0.0f };
    }
    Fft(a);
    // Амплитуда синусоиды A делится поровну между +f и -f: |X_k| = A * sum(w) / 2.
    const float scale = windowSum > 0.0 ? float(2.0 / windowSum) : 0.0f;
    for (std::size_t k = 0; k < bins; ++k) spectrum[k] = std::abs(a[k]) * scale;
}

} // namespace Fire2D::Audio
