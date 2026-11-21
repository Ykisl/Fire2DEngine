#pragma once

#include "Fire2D/IO/Sound/AudioClipData.h"

#include <cstdint>
#include <memory>

namespace Fire2D {

// Потоковый декодер потока кодека звука (IO::AudioClipData): выдаёт interleaved float32 в родных
// каналах и частоте звука. Внутренний (src/), общий для всех способов
// загрузки: DecompressOnLoad вычитывает его целиком при загрузке,
// CompressedInMemory/Streaming держат по декодеру на голос.
//
// Поток не копируется - его владелец (AudioClip / данные загрузки) обязан
// пережить декодер. Create аллоцирует (stb_vorbis, буфер кадра QOA) - звать
// НЕ из audio-thread'а; Read/Seek не аллоцируют.
class SoundDecoder {
public:
    virtual ~SoundDecoder() = default;

    // До `frames` кадров в `out`. Меньше - дошли до конца потока.
    virtual uint32_t Read(float* out, uint32_t frames) = 0;

    // Встать на кадр (clamp в [0, FrameCount()]). false - кодек не смог.
    virtual bool Seek(uint64_t frame) = 0;

    uint32_t Channels()   const { return m_Channels; }
    uint32_t SampleRate() const { return m_SampleRate; }
    uint64_t FrameCount() const { return m_FrameCount; }

    // nullptr - поток битый / не совпадает с полями данных (причина - в лог).
    static std::unique_ptr<SoundDecoder> Create(const IO::AudioClipData& data);

protected:
    uint32_t m_Channels   = 0;
    uint32_t m_SampleRate = 0;
    uint64_t m_FrameCount = 0;
};

} // namespace Fire2D
