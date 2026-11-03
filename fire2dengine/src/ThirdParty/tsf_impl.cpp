// Реализация TinySoundFont + TinyMidiLoader
// https://github.com/schellingb/TinySoundFont — автор Bernhard Schelling, MIT.

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif

// Декларации stb_vorbis до tsf.h включают SF3 (сэмплы саундфонта сжаты Vorbis).
// Реализация stb_vorbis - в Fire2DSoundCodec.
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define TSF_IMPLEMENTATION
#include "tsf.h"

#define TML_IMPLEMENTATION
#include "tml.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
