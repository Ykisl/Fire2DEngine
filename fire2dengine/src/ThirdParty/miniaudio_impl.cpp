// Реализация miniaudio — single-header audio library.
// https://miniaud.io — автор David Reid, MIT/Public Domain.

// Vorbis-бэкенд miniaudio включается, только если декларации stb_vorbis видны
// ДО реализации (MA_HAS_VORBIS) - иначе .ogg не декодируется вовсе. Реализация
// stb_vorbis живёт в Fire2DSoundCodec.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION

// На Windows MinGW GCC может ругаться на strict-aliasing в warnings — отключим локально.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif

#include "miniaudio.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
