// Реализация miniaudio для Fire2DSoundc - только декодеры (без устройства,
// энкодеров и движка). Конфигурация - MiniaudioConfig.h (общая с main.cpp);
// реализация stb_vorbis - в Fire2DSoundCodec.

#define MINIAUDIO_IMPLEMENTATION

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

#include "MiniaudioConfig.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
