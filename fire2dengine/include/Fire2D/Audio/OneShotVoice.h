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
// завершается); умеет loop/pause/seek - служит И fire-and-forget one-shot'ам
// (Audio::PlayOneShot / PlayClipAtPoint), И primary-голосу AudioSource-
// компонента. Зацикленный голос уважает петлю клипа (loopStart/loopEnd: интро
// играет один раз).
//
// Источник: распакованный PCM16 клипа либо, у сжатого клипа (CompressedInMemory
// / Streaming), собственный декодер голоса поверх общего .fsnd - сколько угодно
// голосов на один клип, у каждого своя позиция.
//
// Частота: клип с частотой микса читается напрямую; с другой (сжатый клип в
// родной частоте, FromPCM, загружен до старта AudioEngine) - через sinc-
// Resampler голоса. Позиция (CursorFrame, SeekFrame) - всегда в кадрах клипа.
//
// Thread-model: Render() на audio-thread'е читает/двигает m_Cursor, который
// ПРИВАТЕН для audio-thread'а (game-thread его не пишет). Транспорт
// (Stop/Pause/SetLoop/Seek/Restart) - game-thread, через atomic-команды; курсор
// меняет только Render по этим флагам. Render lock-free и без аллокаций
// (декодер, ресемплер и их буферы создаются в конструкторе - его зовут из
// game-thread'а) -> voice можно спатиализовать.
class FIRE2D_EXPORT OneShotVoice : public AudioVoice {
public:
    // outputRate - частота микса; 0 - взять у Audio::Current() (нет движка -
    // частота клипа, без ресемплинга).
    explicit OneShotVoice(std::shared_ptr<AudioClip> clip, float vol = 1.0f,
                          uint32_t outputRate = 0);
    ~OneShotVoice() override;

    // --- AudioVoice interface (audio-thread) ---
    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override;
    void     Stop() override;

    // --- Transport (game-thread, atomic-команды) ---
    void SetLoop(bool loop) { m_Loop.store(loop, std::memory_order_relaxed); }
    bool IsLoop() const     { return m_Loop.load(std::memory_order_relaxed); }
    void SetPaused(bool p)  { m_Paused.store(p, std::memory_order_relaxed); }
    bool IsPaused() const   { return m_Paused.load(std::memory_order_relaxed); }
    void Restart();                     // seek 0 + снять stopped/ended (re-Play)
    void SeekFrame(uint64_t frame);     // прыжок (clamp в Render)

    // Текущая позиция, опубликованная audio-thread'ом (для CurrentTime).
    uint64_t CursorFrame() const { return m_CursorPub.load(std::memory_order_relaxed); }

    // true пока voice не остановлен и (для one-shot) не доиграл.
    bool IsActive() const;

    const AudioClip* Clip() const { return m_Clip.get(); }

private:
    // Стерео-float из клипа от m_Cursor: петля при loop, иначе до конца.
    // Меньше `frames` - клип кончился (не зациклен).
    uint32_t ReadClip(float* out, uint32_t frames, bool loop);
    uint32_t ReadPcm(float* out, uint32_t frames, uint32_t end);
    uint32_t ReadEncoded(float* out, uint32_t frames, uint32_t end);
    uint32_t RenderResampled(float* out, uint32_t frames, bool loop);
    void     ResetResampler();
    void     PublishCursor() { m_CursorPub.store(m_Cursor, std::memory_order_relaxed); }

    std::shared_ptr<AudioClip> m_Clip;
    uint32_t m_Cursor = 0;              // AUDIO-THREAD-PRIVATE (только Render)

    // Сжатый клип: свой декодер (позиция = m_Cursor). AUDIO-THREAD-PRIVATE.
    std::unique_ptr<SoundDecoder> m_Decoder;
    std::vector<float> m_DecBuf;        // кадры декодера в каналах клипа

    // Ресемплинг (клип и микс с разной частотой). AUDIO-THREAD-PRIVATE.
    std::unique_ptr<Resampler> m_Resampler;
    std::vector<float> m_InBuf;         // вход ресемплера, стерео
    uint32_t m_InFrames   = 0;
    uint32_t m_InPos      = 0;
    uint32_t m_TailFrames = 0;          // тишина на дочистку ядра после конца
    bool     m_SourceDone = false;

    std::atomic<bool>     m_Loop{false};
    std::atomic<bool>     m_Paused{false};
    std::atomic<bool>     m_Stopped{false};
    std::atomic<bool>     m_Ended{false};   // one-shot доиграл (ставит audio-thread)
    std::atomic<int64_t>  m_SeekFrame{-1};  // -1 = нет запроса
    std::atomic<uint64_t> m_CursorPub{0};
};

} // namespace Fire2D
