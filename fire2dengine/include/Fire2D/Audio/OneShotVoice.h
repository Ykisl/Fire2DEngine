#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioVoice.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace Fire2D {

class AudioClip;

// Voice, проигрывающий AudioClip (in-RAM PCM). По умолчанию one-shot (играет
// раз и завершается); умеет loop/pause/seek - служит И fire-and-forget
// one-shot'ам (Audio::PlayOneShot / PlayClipAtPoint), И primary-голосу
// AudioSource-компонента.
//
// Thread-model: Render() на audio-thread'е читает/двигает m_Cursor, который
// ПРИВАТЕН для audio-thread'а (game-thread его не пишет). Транспорт
// (Stop/Pause/SetLoop/Seek/Restart) - game-thread, через atomic-команды; курсор
// меняет только Render по этим флагам. Это чинит torn-write старого Stop()
// (писал m_Cursor из game-thread'а параллельно Render). Render lock-free
// (memcpy из decoded PCM) -> voice можно спатиализовать.
class FIRE2D_EXPORT OneShotVoice : public AudioVoice {
public:
    explicit OneShotVoice(std::shared_ptr<AudioClip> clip, float vol = 1.0f);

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
    void PublishCursor() { m_CursorPub.store(m_Cursor, std::memory_order_relaxed); }

    std::shared_ptr<AudioClip> m_Clip;
    uint32_t m_Cursor = 0;              // AUDIO-THREAD-PRIVATE (только Render)

    std::atomic<bool>     m_Loop{false};
    std::atomic<bool>     m_Paused{false};
    std::atomic<bool>     m_Stopped{false};
    std::atomic<bool>     m_Ended{false};   // one-shot доиграл (ставит audio-thread)
    std::atomic<int64_t>  m_SeekFrame{-1};  // -1 = нет запроса
    std::atomic<uint64_t> m_CursorPub{0};
};

} // namespace Fire2D
