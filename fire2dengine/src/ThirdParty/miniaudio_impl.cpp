// Реализация miniaudio — single-header audio library.
// https://miniaud.io — автор David Reid, MIT/Public Domain.

#define MINIAUDIO_IMPLEMENTATION

// На Windows MinGW GCC может ругаться на strict-aliasing в warnings — отключим локально.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

#include "miniaudio.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
