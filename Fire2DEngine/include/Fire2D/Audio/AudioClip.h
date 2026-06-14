#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioSource.h"

#include <memory>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace Fire2D {

// AudioClip - декодированный PCM в памяти. Используется для коротких SFX.
// Декодинг WAV/OGG/MP3/FLAC через miniaudio ma_decoder. Всегда нормализован
// до stereo float32 в целевой sample-rate движка (передаётся в FromFile).
//
// Для длинной фоновой музыки лучше использовать streaming (TODO), но для
// звуков < 30 сек в памяти - нормально.
class FIRE2D_EXPORT AudioClip {
public:
    std::vector<float> samples; // interleaved stereo LR
    uint32_t sampleRate = 0;
    uint32_t frames     = 0;    // число стерео-кадров (samples.size() / 2)

    // Загрузить и декодировать в память. targetSampleRate = 0 - родной SR файла.
    static std::shared_ptr<AudioClip> FromFile(const std::string& path,
                                               uint32_t targetSampleRate = 0);

    // Декодировать из in-memory blob'а (содержимое WAV/OGG/MP3/FLAC файла).
    // Идентичный результат с FromFile, но без обращения к диску - используется
    // VFS-loader'ом когда ассет лежит в .fres bundle.
    static std::shared_ptr<AudioClip> FromMemory(const void* data, std::size_t size,
                                                 uint32_t targetSampleRate = 0);

    // Сгенерировать клип из буфера float. Длина = samples.size() / channels.
    static std::shared_ptr<AudioClip> FromPCM(std::vector<float> pcm,
                                              uint32_t sampleRate,
                                              uint32_t channels);

    // Процедурные helpers для тест-звуков без файлов.
    static std::shared_ptr<AudioClip> MakeSineBeep(float frequencyHz,
                                                   float durationSec,
                                                   uint32_t sampleRate = 48000);
};

// Источник, проигрывающий AudioClip один раз (и завершающийся).
class FIRE2D_EXPORT OneShotSource : public AudioSource {
public:
    OneShotSource(std::shared_ptr<AudioClip> clip, float vol = 1.0f);

    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override { return m_Cursor >= (m_Clip ? m_Clip->frames : 0); }
    void     Stop() override;

private:
    std::shared_ptr<AudioClip> m_Clip;
    uint32_t m_Cursor = 0;
};

} // namespace Fire2D
