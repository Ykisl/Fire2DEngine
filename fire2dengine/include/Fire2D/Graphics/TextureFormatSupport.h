#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Texture/TextureData.h"
#include "Fire2D/IO/Texture/TextureFormat.h"
#include "Fire2D/RHI/TextureTypes.h"

#include <cstdint>

// Как текущее устройство примет текстуру данного формата (Unity
// SystemInfo.SupportsTextureFormat): для выбора набора ассетов, предупреждения
// в настройках графики, диагностики "почему текстуры грузятся долго".
//
//   if (!Graphics::SupportsTextureFormat(IO::TextureFormat::BC7))
//       FIRE2D_WARN("BC7 is decoded on the CPU - slower loading, 4x video memory");
//   switch (Graphics::GetTextureFormatSupport(data)) { ... }     // конкретная текстура
//
// Ответ - по живому устройству и драйверу (D3D12 - BC7/BC6H всегда, GL - расширение
// BPTC, web - по браузеру); до создания устройства (OnPreInit) и без него - Unsupported.

namespace Fire2D::Graphics {

enum class TextureFormatSupport : uint8_t {
    Unsupported,   // не загрузится: неизвестный формат или нет устройства
    Decoded,       // загрузится распаковкой на CPU: дольше, в видеопамяти - несжатая
    Native,        // устройство читает как есть (блоки заливаются без распаковки)
};

// "Unsupported" / "Decoded" / "Native" - для логов.
FIRE2D_EXPORT const char* TextureFormatSupportName(TextureFormatSupport support);

// Формат данных текстуры; srgb - цвет в sRGB (BC7_SRGB / RGBA8_SRGB у устройства).
FIRE2D_EXPORT TextureFormatSupport GetTextureFormatSupport(IO::TextureFormat format, bool srgb = false);

// Конкретные данные: формат, sRGB (при linear-пайплайне) и порядок строк блоков -
// блоки, запечённые под другой бэкенд (rowsBottomUp не как у устройства),
// распаковываются на CPU. Ровно это решение принимает Texture::Create.
FIRE2D_EXPORT TextureFormatSupport GetTextureFormatSupport(const IO::TextureData& data);

// GetTextureFormatSupport(format, srgb) == Native.
FIRE2D_EXPORT bool SupportsTextureFormat(IO::TextureFormat format, bool srgb = false);

// Формат устройства (RHI): можно ли создать и сэмплить текстуру этого формата.
FIRE2D_EXPORT bool SupportsTextureFormat(RHI::PixelFormat format);

} // namespace Fire2D::Graphics
