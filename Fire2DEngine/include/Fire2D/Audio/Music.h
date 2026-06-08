#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioSource.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Fire2D {

// Music — streaming-источник для длинной фоновой музыки (3-5 мин трека).
// В отличие от AudioClip, который декодит весь файл в RAM (~30 МБ для 5
// минут 48kHz stereo float), Music держит закодированные bytes и декодит
// по chunk'ам прямо в audio callback'е через miniaudio ma_decoder.
//
// Использование:
//   auto music = Assets::LoadMusic("fres://song.ogg");
//   Audio::Current()->AddSource(music);
//   music->Play();
//   music->SetLoop(true);
//
// Position query (для rhythm-game синхронизации):
//   double t = music->CurrentTime();   // секунды от начала текущего playthrough'а
//
// Thread safety:
//   - Render() вызывается из audio-thread'а.
//   - Play/Pause/Stop/Seek/SetLoop — из game-thread'а.
//   - Внутренний mutex защищает ma_decoder между ними. Хват короткий
//     (только в Render и в control-методах); RT-impact ничтожен.
class FIRE2D_EXPORT Music : public AudioSource {
public:
    // Загрузить из in-memory blob'а (типично от Assets::LoadMusic через VFS).
    // Bytes ХРАНЯТСЯ внутри Music — decoder читает их on-demand. Caller
    // может отпустить свой буфер сразу после возврата.
    //
    // targetSampleRate = 0 → берёт sample-rate из текущего AudioEngine (для
    // sample-accurate смикширования без resamping на лету).
    static std::shared_ptr<Music> FromMemory(const void* data, std::size_t size,
                                              uint32_t targetSampleRate = 0);

    // Загрузить с диска (direct streaming через ma_decoder_init_file).
    // Файл держится open'ным всю жизнь Music — не удаляй с диска до Stop.
    static std::shared_ptr<Music> FromFile(const std::string& path,
                                            uint32_t targetSampleRate = 0);

    ~Music() override;

    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;

    // --- AudioSource interface (вызывается из audio-thread'а) -------------
    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override { return m_Stopped.load(); }
    void     Stop() override;

    // --- Playback control (game-thread, lock-protected) -------------------
    void Play();    // Начать / возобновить воспроизведение
    void Pause();   // Пауза (Render возвращает silence; декодер не двигается)
    bool IsPlaying() const { return m_Playing.load(); }

    void SetLoop(bool loop) { m_Loop.store(loop); }
    bool IsLoop() const     { return m_Loop.load(); }

    // --- Position queries (для синхронизации с визуалом / нотами) ---------
    // CurrentTime / CurrentFrame — позиция в текущем playthrough'е. После
    // wrap'а лупа сбрасывается в 0.
    double   CurrentTime() const;
    uint64_t CurrentFrame() const { return m_Cursor.load(); }

    // Duration в секундах. 0.0 если decoder не знает (streaming MP3 без TLEN).
    double   Duration() const;
    uint64_t TotalFrames() const { return m_TotalFrames; }

    uint32_t SampleRate() const { return m_SampleRate; }

    // Seek к указанной позиции (секунды). Можно звать во время play/pause.
    void Seek(double seconds);

private:
    Music() = default;

    void* m_DecoderHandle = nullptr;        // ma_decoder*, opaque для clean header
    std::vector<uint8_t> m_OwnedBytes;      // pinned для FromMemory variant'а

    mutable std::mutex m_DecoderMutex;      // защищает ma_decoder ops

    std::atomic<bool>     m_Playing{false};
    std::atomic<bool>     m_Stopped{false};
    std::atomic<bool>     m_Loop{false};
    std::atomic<uint64_t> m_Cursor{0};
    uint64_t              m_TotalFrames = 0;
    uint32_t              m_SampleRate  = 0;
};

} // namespace Fire2D
