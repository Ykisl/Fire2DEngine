#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Sound/AudioClipData.h"

#include <memory>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace Fire2D {

// Как звук держится в памяти (Unity AudioClipLoadType). Запекается в ассет
// (Fire2DSoundc: `.meta` load / по длительности); исходник без запекания -
// всегда DecompressOnLoad.
//
// DecompressOnLoad   - PCM16 в RAM, распакован при загрузке (в частоту микса).
//                      Ноль CPU при игре. Короткие частые SFX.
// CompressedInMemory - в RAM сжатый поток (QOA ~5:1, Vorbis ~10:1); каждый
//                      голос декодирует свою копию на лету (в родной частоте,
//                      ресемплинг - голосом). Эмбиент, реплики.
// Streaming          - музыка и длинные дорожки. v1: как CompressedInMemory
//                      (сжатый payload в RAM, декод голосом); чтение с диска
//                      кусками - следующий шаг, ассеты перекукивать не придётся.
enum class AudioClipLoadType : uint8_t {
    DecompressOnLoad   = 0,
    CompressedInMemory = 1,
    Streaming          = 2,
};

// AudioClip - звук (Unity AudioClip). О файлах не знает: создаётся из данных
// (IO::AudioClipData - запечённый ассет, исходник через IO::ReadAudioClipOrSource,
// IO::CookSound) или из PCM. Загрузка по пути - Assets::LoadAudioClip.
// Неизменяем после создания: один клип играют сколько угодно голосов одновременно.
//
// Каналы сохраняются как есть: моно остаётся моно (половина памяти; голос
// разводит его в оба уха, а 3D-спатиализация всё равно сводит в моно).
// Частота: DecompressOnLoad приводится к targetSampleRate sinc-ресемплером
// при загрузке; сжатые клипы и клипы с другой частотой (FromPCM, загружен до
// старта AudioEngine) голос ресемплирует на лету.
class FIRE2D_EXPORT AudioClip {
public:
    // PCM16 interleaved (`channels` каналов) - только у DecompressOnLoad;
    // у сжатых клипов пусто (поток - в CompressedData()).
    std::vector<int16_t> samples;
    uint32_t sampleRate = 0;
    uint32_t channels   = 2;        // 1 | 2
    uint32_t frames     = 0;        // длина в кадрах

    // Петля (кадры): зацикленный голос с loopEnd прыгает на loopStart (интро
    // + петля). loopEnd = 0 - петля до конца клипа. Без зацикливания клип
    // играет целиком.
    uint32_t loopStart  = 0;
    uint32_t loopEnd    = 0;

    AudioClipLoadType loadType = AudioClipLoadType::DecompressOnLoad;

    uint32_t LoopEndFrame() const { return loopEnd ? loopEnd : frames; }
    float    Length() const {          // секунды
        return sampleRate ? static_cast<float>(frames) / static_cast<float>(sampleRate) : 0.0f;
    }

    // Сжатые данные (CompressedInMemory / Streaming): кодек + поток; каждый голос
    // декодирует их сам. nullptr - клип распакован (samples).
    bool IsCompressed() const { return m_Compressed != nullptr; }
    const IO::AudioClipData* CompressedData() const { return m_Compressed.get(); }

    // Из данных звука - главный путь. DecompressOnLoad распаковывается в PCM16
    // (частота - targetSampleRate, 0 - как в данных), сжатые клипы забирают данные
    // целиком (передай std::move - поток без копии). nullptr - данные битые
    // (причина в логе). Потокобезопасно (asset-воркеры).
    static std::shared_ptr<AudioClip> Create(IO::AudioClipData data, uint32_t targetSampleRate = 0);

    // Клип из float-буфера ([-1, 1], interleaved). channels: 1 | 2.
    static std::shared_ptr<AudioClip> FromPCM(const std::vector<float>& pcm,
                                              uint32_t sampleRate,
                                              uint32_t channels);

    // Процедурные helpers для тест-звуков без файлов (моно).
    static std::shared_ptr<AudioClip> MakeSineBeep(float frequencyHz,
                                                   float durationSec,
                                                   uint32_t sampleRate = 48000);

private:
    std::shared_ptr<const IO::AudioClipData> m_Compressed;
};

} // namespace Fire2D
