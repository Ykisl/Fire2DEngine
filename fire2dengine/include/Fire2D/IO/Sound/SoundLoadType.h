#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Как рантайм держит звук в памяти (Unity AudioClipLoadType). Значение
// запекается в .fsnd тулом (по `.meta` или по длительности) и становится
// AudioClip::loadType.
//
// DecompressOnLoad   - декод целиком при загрузке в PCM16. Ноль CPU при игре;
//                      RAM = длина * каналы * 2 байта. Короткие частые SFX.
// CompressedInMemory - в RAM лежит сжатый payload, каждый голос декодирует
//                      свою копию на лету. Средние клипы (эмбиент, реплики).
// Streaming          - в RAM ничего лишнего: голос декодирует впереди себя
//                      на рабочем потоке. Музыка и длинные дорожки.
enum class SoundLoadType : uint8_t {
    DecompressOnLoad   = 0,
    CompressedInMemory = 1,
    Streaming          = 2,
};

} // namespace Fire2D::IO
