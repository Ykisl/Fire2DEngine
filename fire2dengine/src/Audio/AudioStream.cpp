#include "Fire2D/Audio/AudioStream.h"

#include "Fire2D/Audio/AudioEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Fire2D {

namespace {

uint32_t NextPow2(uint32_t v) {
    uint32_t p = 1;
    while (p < v && p < (1u << 30)) p <<= 1;
    return p;
}

} // namespace

AudioStream::AudioStream(const Desc& desc, uint32_t outputRate)
    : m_Resampler(std::clamp<uint32_t>(desc.channels, 1, 2), desc.quality) {
    m_SampleRate = desc.sampleRate > 0 ? desc.sampleRate : 48000;
    m_Channels   = std::clamp<uint32_t>(desc.channels, 1, 2);
    if (outputRate == 0) {
        const AudioEngine* engine = Audio::Current();
        outputRate = engine && engine->SampleRate() > 0 ? engine->SampleRate() : 48000;
    }
    m_OutputRate = outputRate;
    m_Drift      = desc.driftCorrection;

    const double latency  = std::max(0.0f, desc.latency);
    const double capacity = std::max<double>(desc.capacity, latency * 2.0 + 0.02);
    m_TargetFrames = static_cast<uint32_t>(std::ceil(latency * m_SampleRate));
    m_Capacity     = NextPow2(static_cast<uint32_t>(std::ceil(capacity * m_SampleRate)));
    m_Mask         = m_Capacity - 1;
    m_Ring.assign(static_cast<std::size_t>(m_Capacity) * m_Channels, 0.0f);

    m_BaseRatio = static_cast<double>(m_SampleRate) / m_OutputRate;
    // Ядра под базовое ratio и его дрейф строим здесь (game-thread): Render
    // зовёт SetRatio на audio-thread'е, где ядра не строятся.
    Resampler::PrepareRatio(m_BaseRatio * (1.0 - kMaxDrift));
    Resampler::PrepareRatio(m_BaseRatio);
    Resampler::PrepareRatio(m_BaseRatio * (1.0 + kMaxDrift));
    m_Resampler.SetRatio(m_BaseRatio);
    m_FillAvg = m_TargetFrames;
    if (m_Channels == 1) m_Scratch.resize(kScratchFrames);
}

uint32_t AudioStream::Write(const float* frames, uint32_t count) {
    const uint64_t w    = m_WritePos.load(std::memory_order_relaxed);
    const uint64_t r    = m_ReadPos.load(std::memory_order_acquire);
    const uint32_t free = m_Capacity - static_cast<uint32_t>(w - r);
    const uint32_t n    = std::min(count, free);
    if (n < count) m_Dropped.fetch_add(count - n, std::memory_order_relaxed);

    // Кольцо - до двух непрерывных кусков.
    const uint32_t start = static_cast<uint32_t>(w & m_Mask);
    const uint32_t first = std::min(n, m_Capacity - start);
    std::memcpy(&m_Ring[static_cast<std::size_t>(start) * m_Channels], frames,
                sizeof(float) * first * m_Channels);
    if (n > first)
        std::memcpy(m_Ring.data(), frames + static_cast<std::size_t>(first) * m_Channels,
                    sizeof(float) * (n - first) * m_Channels);

    m_WritePos.store(w + n, std::memory_order_release);
    return n;
}

uint32_t AudioStream::BufferedFrames() const {
    const uint64_t w = m_WritePos.load(std::memory_order_acquire);
    const uint64_t r = m_ReadPos.load(std::memory_order_acquire);
    return static_cast<uint32_t>(w - r);
}

uint32_t AudioStream::Render(float* out, uint32_t frames) {
    if (m_Stopped.load(std::memory_order_relaxed)) return 0;

    const uint64_t w = m_WritePos.load(std::memory_order_acquire);
    uint64_t       r = m_ReadPos.load(std::memory_order_relaxed);   // пишет только этот поток
    uint32_t available = static_cast<uint32_t>(w - r);

    // Устройство долго не забирало звук (или producer рванул) - не тащим за
    // собой секунды задержки: прыжок к целевому запасу.
    if (m_TargetFrames > 0 && available > m_TargetFrames * kSkipFactor) {
        r += available - m_TargetFrames;
        available = m_TargetFrames;
        m_FillAvg = m_TargetFrames;
    }

    const uint32_t fill = available + m_Resampler.BufferedFrames();
    if (m_Priming) {
        if (available == 0 || fill < m_TargetFrames) {
            m_ReadPos.store(r, std::memory_order_release);
            std::memset(out, 0, sizeof(float) * frames * 2);
            return frames;
        }
        m_Priming = false;
    }

    // Подстройка скорости по сглаженному заполнению (пропорциональный регулятор):
    // больше цели -> читаем чуть быстрее, меньше -> чуть медленнее.
    if (m_Drift && m_TargetFrames > 0) {
        const double alpha = std::min(1.0, frames / (kFillTau * m_OutputRate));
        m_FillAvg += (fill - m_FillAvg) * alpha;
        const double err    = (m_FillAvg - m_TargetFrames) / m_TargetFrames;
        const double adjust = 1.0 + std::clamp(err * kDriftGain, -kMaxDrift, kMaxDrift);
        m_Resampler.SetRatioRealtime(m_BaseRatio * adjust);   // audio-thread: ядра не строим
        m_DriftPub.store(adjust, std::memory_order_relaxed);
        m_FillPub.store(m_FillAvg, std::memory_order_relaxed);
    }

    uint32_t produced = 0;
    while (produced < frames) {
        // Непрерывный кусок кольца от позиции чтения - не больше, чем нужно на
        // этот вызов (+ ядро): остальное ждёт в кольце, и BufferedFrames()
        // у producer'а показывает реальный запас.
        const uint32_t start = static_cast<uint32_t>(r & m_Mask);
        const uint32_t need  = static_cast<uint32_t>(std::ceil((frames - produced) * m_Resampler.Ratio())) + kKernelSlack;
        const uint32_t chunk = std::min({ available, m_Capacity - start, need });
        uint32_t used = 0;
        uint32_t made = 0;
        if (m_Channels == 2) {
            made = m_Resampler.Process(RingAt(r), chunk, used,
                                       out + static_cast<std::size_t>(produced) * 2, frames - produced);
        } else {
            const uint32_t want = std::min(frames - produced, kScratchFrames);
            made = m_Resampler.Process(RingAt(r), chunk, used, m_Scratch.data(), want);
            float* dst = out + static_cast<std::size_t>(produced) * 2;
            for (uint32_t i = 0; i < made; ++i) dst[i * 2] = dst[i * 2 + 1] = m_Scratch[i];
        }
        r         += used;
        available -= used;
        produced  += made;

        if (made == 0 && used == 0) {
            // Кольцо пусто: тишина и ждём новый запас (без "рваного" звука по кадру).
            std::memset(out + static_cast<std::size_t>(produced) * 2, 0,
                        sizeof(float) * (frames - produced) * 2);
            m_Priming = true;
            m_Underruns.fetch_add(1, std::memory_order_relaxed);
            break;
        }
    }

    m_ReadPos.store(r, std::memory_order_release);
    return frames;
}

} // namespace Fire2D
