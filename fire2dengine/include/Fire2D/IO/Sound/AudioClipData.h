#pragma once

#include "Fire2D/IO/Sound/SoundCodec.h"
#include "Fire2D/IO/Sound/SoundLoadType.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Звук на CPU - то, что хранит звуковой ассет, без аудио-устройства (Unity: данные
// AudioClip): кодек и его поток в родном виде, каналы, частота, длина, петля,
// способ загрузки. Её читает IO::ReadAudioClipData (запечённый ассет), выдаёт
// IO::CookSound / ReadAudioClipOrSource (исходник wav/ogg/mp3/flac); из неё
// создаётся Fire2D::AudioClip::Create. Строится на любом потоке.

namespace Fire2D::IO {

struct AudioClipData {
    SoundCodec    codec      = SoundCodec::Pcm16;
    SoundLoadType loadType   = SoundLoadType::DecompressOnLoad;
    uint32_t      channels   = 0;   // 1 | 2
    uint32_t      sampleRate = 0;   // Гц потока (клип приводит к устройству)
    uint64_t      frameCount = 0;   // кадр = сэмпл на каждый канал
    // Петля [loopStart, loopEnd) в кадрах: зацикленный голос прыгает с loopEnd
    // на loopStart (интро + петля). hasLoop == false - петля = весь звук.
    bool          hasLoop    = false;
    uint64_t      loopStart  = 0;
    uint64_t      loopEnd    = 0;

    // Поток кодека (PCM16 LE / целый .qoa / целый .ogg) - с payloadOffset в
    // storage. ReadAudioClipData забирает буфер файла без копии.
    std::vector<uint8_t> storage;
    std::size_t          payloadOffset = 0;
    std::size_t          payloadSize   = 0;

    std::span<const uint8_t> Payload() const { return { storage.data() + payloadOffset, payloadSize }; }

    void SetPayload(std::vector<uint8_t> bytes) {
        storage       = std::move(bytes);
        payloadOffset = 0;
        payloadSize   = storage.size();
    }

    double LengthSeconds() const { return sampleRate ? double(frameCount) / sampleRate : 0.0; }

    // Каналы / частота / длина / петля / поток в допустимых пределах. false - причина в error.
    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const char* why) {
            if (error) *error = why;
            return false;
        };
        if (codec > SoundCodec::Vorbis)              return fail("unknown codec");
        if (loadType > SoundLoadType::Streaming)     return fail("unknown load type");
        if (channels != 1 && channels != 2)          return fail("channels must be 1 or 2");
        if (sampleRate == 0 || sampleRate > 384000)  return fail("bad sample rate");
        if (frameCount == 0)                         return fail("empty sound");
        if (payloadOffset > storage.size() || payloadSize > storage.size() - payloadOffset)
                                                     return fail("payload out of bounds");
        if (codec == SoundCodec::Pcm16 && payloadSize != frameCount * channels * 2ull)
                                                     return fail("pcm16 payload size mismatch");
        if (hasLoop && !(loopStart < loopEnd && loopEnd <= frameCount))
                                                     return fail("bad loop region");
        return true;
    }
};

} // namespace Fire2D::IO
