#pragma once

#include "Fire2D/Fire2DExport.h"

#include <memory>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace Fire2D {

// Как звук держится в памяти (Unity AudioClipLoadType). Запекается в .fsnd
// (Fire2DSoundc: `.meta` load / по длительности); исходник без запекания -
// всегда DecompressOnLoad.
//
// DecompressOnLoad   - PCM16 в RAM, распакован при загрузке (в частоту микса).
//                      Ноль CPU при игре. Короткие частые SFX.
// CompressedInMemory - в RAM сжатый .fsnd (QOA ~5:1, Vorbis ~10:1); каждый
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

// AudioClip - звук (Unity AudioClip). Источник - запечённый .fsnd
// (Fire2DSoundc) либо, для dev-итерации без запекания, исходный WAV/OGG/MP3/
// FLAC (декод через miniaudio). Неизменяем после загрузки: один клип играют
// сколько угодно голосов одновременно.
//
// Каналы сохраняются как есть: моно остаётся моно (половина памяти; голос
// разводит его в оба уха, а 3D-спатиализация всё равно сводит в моно).
// Частота: DecompressOnLoad приводится к targetSampleRate sinc-ресемплером
// при загрузке; сжатые клипы и клипы с другой частотой (FromPCM, загружен до
// старта AudioEngine) голос ресемплирует на лету.
class FIRE2D_EXPORT AudioClip {
public:
    // PCM16 interleaved (`channels` каналов) - только у DecompressOnLoad;
    // у сжатых клипов пусто (данные - в EncodedBlob()).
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

    // Сжатый .fsnd целиком (CompressedInMemory / Streaming), иначе nullptr.
    bool IsCompressed() const { return m_Encoded != nullptr; }
    const std::vector<uint8_t>* EncodedBlob() const { return m_Encoded.get(); }

    // Загрузить с диска (.fsnd или исходник). targetSampleRate = 0 - частота файла.
    static std::shared_ptr<AudioClip> FromFile(const std::string& path,
                                               uint32_t targetSampleRate = 0);

    // Blob в памяти: .fsnd (по magic) либо WAV/OGG/MP3/FLAC. Сжатый .fsnd
    // копируется внутрь клипа. Потокобезопасно (asset-воркеры).
    static std::shared_ptr<AudioClip> FromMemory(const void* data, std::size_t size,
                                                 uint32_t targetSampleRate = 0);

    // То же, но забирает буфер: сжатый .fsnd остаётся в нём без копии (так
    // грузит AssetManager).
    static std::shared_ptr<AudioClip> FromBytes(std::vector<uint8_t> bytes,
                                                uint32_t targetSampleRate = 0);

    // Клип из float-буфера ([-1, 1], interleaved). channels: 1 | 2.
    static std::shared_ptr<AudioClip> FromPCM(const std::vector<float>& pcm,
                                              uint32_t sampleRate,
                                              uint32_t channels);

    // Процедурные helpers для тест-звуков без файлов (моно).
    static std::shared_ptr<AudioClip> MakeSineBeep(float frequencyHz,
                                                   float durationSec,
                                                   uint32_t sampleRate = 48000);

private:
    static std::shared_ptr<AudioClip> FromFsnd(const void* data, std::size_t size,
                                               std::vector<uint8_t>* owned,
                                               uint32_t targetSampleRate);

    std::shared_ptr<const std::vector<uint8_t>> m_Encoded;
};

} // namespace Fire2D
