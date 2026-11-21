#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Биты FsndHeader::flags (поля AudioClipData).
//
// HasLoop - loopStart/loopEnd заданы: зацикленный голос прыгает с loopEnd на
//           loopStart (интро + петля). Без флага петля = весь клип.
enum class SoundFlags : uint16_t {
    None    = 0,
    HasLoop = 1u << 0,
};

} // namespace Fire2D::IO
