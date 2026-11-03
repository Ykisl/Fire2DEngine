#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Кодек payload'а в .fsnd blob'е. Payload каждого кодека - самодостаточный
// поток в его родном формате (декодер получает его как есть):
//
// Pcm16  - interleaved int16 little-endian, без сжатия. Короткие UI-клики:
//          декод бесплатный, размер 1:1.
// Qoa    - Quite OK Audio (полный .qoa-файл: 8 B header + кадры по 5120
//          сэмплов). ~5:1 (3.2 бита/сэмпл), декод очень дешёвый, seek по кадрам
//          (каждый кадр несёт LMS-состояние). Дефолт для SFX/эмбиента/голоса.
// Vorbis - Ogg Vorbis (полный .ogg-файл). ~10:1, декод через stb_vorbis.
//          Музыка; v1 - упаковка .ogg-исходника без перекодирования.
enum class SoundCodec : uint8_t {
    Pcm16  = 0,
    Qoa    = 1,
    Vorbis = 2,
};

} // namespace Fire2D::IO
