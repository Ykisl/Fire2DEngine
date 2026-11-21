#pragma once

#include "Fire2D/IO/Sound/SoundCodec.h"
#include "Fire2D/IO/Sound/SoundLoadType.h"

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Заголовок запечённого звука (.fsnd). За ним (с payloadOffset) - поток кодека.
// Читает и пишет - AudioClipSerialization.h.
// Кадр = один сэмпл на каждый канал; все счётчики - в кадрах.
struct FsndHeader {
    char          magic[4];       // 'F2SN'
    uint16_t      version;        // == kFsndBinaryVersion
    uint16_t      flags;          // SoundFlags bitset
    SoundCodec    codec;
    SoundLoadType loadType;
    uint8_t       channels;       // 1 | 2
    uint8_t       reserved0;
    uint32_t      sampleRate;     // Гц payload'а (рантайм приводит к устройству)
    uint64_t      frameCount;
    uint64_t      loopStart;      // кадры, при SoundFlags::HasLoop
    uint64_t      loopEnd;        // кадры, исключительно; <= frameCount
    uint32_t      reserved1;
    uint32_t      reserved2;
    uint64_t      payloadOffset;  // от начала blob'а
    uint64_t      payloadSize;
};
static_assert(sizeof(FsndHeader) == 64, "FsndHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
