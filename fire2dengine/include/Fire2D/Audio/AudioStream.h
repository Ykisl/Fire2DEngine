#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioVoice.h"
#include "Fire2D/Audio/Resampler.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace Fire2D {

// AudioStream - голос, который кормит другой поток готовыми PCM-кадрами в
// СВОЕЙ частоте (эмулятор/синтезатор игры, декодер видео, сетевой голос).
//
//   AudioStream::Desc d;
//   d.sampleRate = 63360;                       // частота producer'а
//   auto stream = std::make_shared<AudioStream>(d);
//   Audio::Current()->AddSource(stream);
//   ...
//   stream->Write(frames, count);               // game-thread, каждый кадр
//
// Как устроено:
//   - producer пишет в lock-free SPSC-кольцо (один писатель, один читатель -
//     audio-thread); Write никогда не блокирует, лишнее при полном кольце
//     отбрасывается (DroppedFrames);
//   - Render ресемплирует из кольца в частоту устройства (Resampler);
//   - часы producer'а и устройства независимы (фиксированный шаг игры против
//     кварца звуковой карты), поэтому соотношение частот подстраивается в
//     пределах ±kMaxDrift так, чтобы в кольце держалось ~latency секунд;
//     сильный перебор (устройство стояло) срезается прыжком к цели;
//   - кольцо опустело -> тишина до следующего набора latency (Underruns).
//
// Thread-model: Write/BufferedFrames - один producer-поток; Render - audio-
// thread; Stop/статистика - любой поток.
class FIRE2D_EXPORT AudioStream : public AudioVoice {
public:
    struct Desc {
        uint32_t sampleRate = 48000;    // частота кадров, которые пишет producer
        uint32_t channels   = 2;        // 1 (mono -> оба уха) или 2 (interleaved LR)
        float    latency    = 0.05f;    // целевой запас в кольце, секунды
        float    capacity   = 0.25f;    // ёмкость кольца, секунды: latency + самая большая
                                        // пачка, которую producer пишет между двумя Render
                                        // (догон fixed-step'а, см. Time::SetMaximumDeltaTime);
                                        // не влезшее отбрасывается (DroppedFrames)
        Resampler::Quality quality = Resampler::Quality::Sinc;
        bool     driftCorrection = true;
    };

    // outputRate = 0 -> частота текущего AudioEngine (48000 без движка).
    explicit AudioStream(const Desc& desc, uint32_t outputRate = 0);

    // --- Producer ---
    // Записать `count` interleaved-кадров. Возвращает сколько поместилось.
    uint32_t Write(const float* frames, uint32_t count);
    uint32_t BufferedFrames() const;
    uint32_t CapacityFrames() const { return m_Capacity; }

    // --- AudioVoice (audio-thread) ---
    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override { return m_Stopped.load(std::memory_order_relaxed); }
    void     Stop() override { m_Stopped.store(true, std::memory_order_relaxed); }

    // --- Статистика (любой поток) ---
    uint64_t Underruns() const     { return m_Underruns.load(std::memory_order_relaxed); }
    uint64_t DroppedFrames() const { return m_Dropped.load(std::memory_order_relaxed); }
    // Текущая поправка скорости (1.0 = номинал), опубликованная Render'ом.
    double   DriftRatio() const    { return m_DriftPub.load(std::memory_order_relaxed); }
    // Сглаженный запас (кадров источника), который видит Render: кольцо + история
    // ресемплера. Это задержка стрима поверх буфера устройства.
    double   FillFrames() const    { return m_FillPub.load(std::memory_order_relaxed); }

    uint32_t SampleRate() const { return m_SampleRate; }
    uint32_t OutputRate() const { return m_OutputRate; }
    uint32_t Channels() const   { return m_Channels; }

private:
    static constexpr double   kMaxDrift   = 0.005;  // ±0.5% - на слух не заметно
    static constexpr double   kDriftGain  = 0.01;   // поправка на относительную ошибку заполнения
    static constexpr double   kFillTau    = 0.5;    // сглаживание заполнения, секунды
    static constexpr uint32_t kSkipFactor = 3;      // заполнение > цели * k -> прыжок к цели
    static constexpr uint32_t kScratchFrames = 1024;
    static constexpr uint32_t kKernelSlack   = 2 * 64 + 2; // вход сверх нужного: история ядра Resampler'а

    const float* RingAt(uint64_t pos) const {
        return &m_Ring[static_cast<std::size_t>(pos & m_Mask) * m_Channels];
    }

    uint32_t m_SampleRate = 48000;
    uint32_t m_OutputRate = 48000;
    uint32_t m_Channels   = 2;
    uint32_t m_Capacity   = 0;      // кадров, степень двойки
    uint64_t m_Mask       = 0;
    uint32_t m_TargetFrames = 0;
    bool     m_Drift      = true;

    std::vector<float>    m_Ring;
    std::atomic<uint64_t> m_WritePos{0};   // пишет producer
    std::atomic<uint64_t> m_ReadPos{0};    // пишет audio-thread

    // AUDIO-THREAD-PRIVATE
    Resampler          m_Resampler;
    std::vector<float> m_Scratch;          // mono -> stereo
    double             m_BaseRatio = 1.0;
    double             m_FillAvg   = 0.0;
    bool               m_Priming   = true;

    std::atomic<bool>     m_Stopped{false};
    std::atomic<uint64_t> m_Underruns{0};
    std::atomic<uint64_t> m_Dropped{0};
    std::atomic<double>   m_DriftPub{1.0};
    std::atomic<double>   m_FillPub{0.0};
};

} // namespace Fire2D
