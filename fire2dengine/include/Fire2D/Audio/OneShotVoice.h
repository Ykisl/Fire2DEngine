#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioVoice.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D {

class AudioClip;
class Resampler;
class SoundDecoder;

// Voice, проигрывающий AudioClip. По умолчанию one-shot (играет раз и
// завершается); умеет loop/pause/seek/pitch/фейды - служит И fire-and-forget
// one-shot'ам (Audio::Play / PlayOneShot / PlayClipAtPoint), И primary-голосу
// AudioSource-компонента. Зацикленный голос уважает петлю клипа
// (loopStart/loopEnd: интро играет один раз).
//
// Источник: распакованный PCM16 клипа либо, у сжатого клипа (CompressedInMemory
// / Streaming), собственный декодер голоса поверх общего .fsnd - сколько угодно
// голосов на один клип, у каждого своя позиция.
//
// Скорость: клип всегда идёт через sinc-Resampler голоса с ratio =
// (частота клипа / частота микса) × pitch × bus->pitch. При ratio 1 отсчёты
// проходят без фильтра (дёшево), задержка одинакова - pitch меняется на лету без
// щелчков. Позиция (CursorFrame, SeekFrame) - в кадрах клипа; CursorFrame - то,
// что слышно сейчас (за вычетом буфера ресемплера).
//
// Thread-model: Render() на audio-thread'е; курсор и состояние ресемплера/
// декодера/огибающей ПРИВАТНЫ для audio-thread'а. Транспорт (Stop/Pause/
// SetLoop/Seek/Restart/SetPitch/фейды) - game-thread, через atomic-команды.
// Render lock-free и без аллокаций (декодер, ресемплер и их буферы создаются в
// конструкторе, ядра ресемплера - заранее, см. Resampler) -> voice можно
// спатиализовать.
class FIRE2D_EXPORT OneShotVoice : public AudioVoice {
public:
    static constexpr float kMinPitch = 0.05f;
    static constexpr float kMaxPitch = 8.0f;

    // outputRate - частота микса; 0 - взять у Audio::Current() (нет движка -
    // частота клипа).
    explicit OneShotVoice(std::shared_ptr<AudioClip> clip, float vol = 1.0f,
                          uint32_t outputRate = 0);
    ~OneShotVoice() override;

    // --- AudioVoice interface (audio-thread) ---
    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override;
    void     Stop() override;                 // сразу

    // Плавно в ноль за fadeOutSeconds, затем стоп (без щелчка у зацикленных
    // звуков). <= 0 - сразу. На паузе или до старта - сразу.
    void Stop(float fadeOutSeconds);

    // --- Transport (game-thread, atomic-команды) ---
    void SetLoop(bool loop) { m_Loop.store(loop, std::memory_order_relaxed); }
    bool IsLoop() const     { return m_Loop.load(std::memory_order_relaxed); }
    void SetPaused(bool p)  { m_Paused.store(p, std::memory_order_relaxed); }
    bool IsPaused() const   { return m_Paused.load(std::memory_order_relaxed); }
    void Restart();                     // seek 0 + снять stopped/ended/фейд (re-Play)
    void SeekFrame(uint64_t frame);     // прыжок (clamp в Render)

    // Pitch (Unity AudioSource.pitch): множитель скорости, 2 - октава вверх и
    // вдвое быстрее. Clamp [kMinPitch, kMaxPitch]. Ядро ресемплера готовится
    // здесь же (game-thread).
    void  SetPitch(float pitch);
    float Pitch() const { return m_Pitch.load(std::memory_order_relaxed); }

    // Нарастание с нуля за seconds при старте и каждом Restart. Ставится до
    // первого Render.
    void SetFadeIn(float seconds) { m_FadeInSeconds.store(seconds, std::memory_order_relaxed); }

    // Слышимая позиция, опубликованная audio-thread'ом (для Time()).
    uint64_t CursorFrame() const { return m_CursorPub.load(std::memory_order_relaxed); }

    // true пока voice не остановлен и (для one-shot) не доиграл.
    bool IsActive() const;

    const AudioClip* Clip() const { return m_Clip.get(); }

private:
    // Стерео-float из клипа от m_Cursor: петля при loop, иначе до конца.
    // Меньше `frames` - клип кончился (не зациклен). wrapBase - абсолютный
    // индекс входа ресемплера первого читаемого кадра (учёт петли в CursorFrame).
    uint32_t ReadClip(float* out, uint32_t frames, bool loop, uint64_t wrapBase);
    uint32_t ReadPcm(float* out, uint32_t frames, uint32_t end);
    uint32_t ReadEncoded(float* out, uint32_t frames, uint32_t end);
    uint32_t RenderResampled(float* out, uint32_t frames, bool loop);
    uint32_t ApplyEnvelope(float* out, uint32_t frames);   // фейды; кадров до конца фейд-аута
    void     ResetSource();
    void     PublishCursor();

    std::shared_ptr<AudioClip> m_Clip;
    double   m_BaseRatio = 1.0;         // частота клипа / частота микса

    // --- AUDIO-THREAD-PRIVATE ---
    uint32_t m_Cursor = 0;              // следующий читаемый кадр клипа

    std::unique_ptr<SoundDecoder> m_Decoder;   // сжатый клип: свой декодер
    std::vector<float>            m_DecBuf;    // кадры декодера в каналах клипа

    std::unique_ptr<Resampler> m_Resampler;
    std::vector<float> m_InBuf;         // вход ресемплера, стерео
    uint32_t m_InFrames     = 0;
    uint32_t m_InPos        = 0;
    uint64_t m_InputFed     = 0;        // настоящих кадров клипа подано с ресета
    int64_t  m_LastWrapAbs  = -1;       // индекс входа последнего прыжка петли
    bool     m_SourceDone   = false;
    double   m_AppliedRatio = 0.0;

    float m_Gain      = 1.0f;           // огибающая фейдов
    float m_GainStep  = 0.0f;
    float m_GainTarget = 1.0f;
    bool  m_FadingOut = false;
    bool  m_Rendered  = false;          // хоть раз отрендерен (фейд-ин применён)

    // --- Команды game-thread -> audio-thread ---
    std::atomic<bool>     m_Loop{false};
    std::atomic<bool>     m_Paused{false};
    std::atomic<bool>     m_Stopped{false};
    std::atomic<bool>     m_Ended{false};       // one-shot доиграл (ставит audio-thread)
    std::atomic<bool>     m_RestartFade{false}; // Restart: огибающую заново
    std::atomic<int64_t>  m_SeekFrame{-1};      // -1 = нет запроса
    std::atomic<float>    m_Pitch{1.0f};
    std::atomic<float>    m_FadeInSeconds{0.0f};
    std::atomic<float>    m_FadeOutRequest{-1.0f};   // < 0 = нет запроса
    std::atomic<uint64_t> m_CursorPub{0};

    uint32_t m_OutputRate = 0;
};

} // namespace Fire2D
