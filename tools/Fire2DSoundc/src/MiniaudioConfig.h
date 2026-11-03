#pragma once

// Конфигурация miniaudio тула - ОДИНАКОВАЯ во всех TU (макросы MA_NO_* меняют
// layout структур), поэтому miniaudio.h подключается только через этот header.

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"   // декларации: включают Vorbis-бэкенд miniaudio

#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE

#include "miniaudio.h"
