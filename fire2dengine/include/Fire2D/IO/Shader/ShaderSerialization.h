#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Shader/ShaderData.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Запечённый шейдерный ассет (.fgs) <-> IO::ShaderData. Единственное место,
// которое знает раскладку файла: движок читает, Fire2DShaderc пишет (реализация -
// src/IO/Shader/ShaderSerialization.cpp, собирается и в движок, и в тул).
//
//   IO::ShaderData shader;
//   if (!IO::ReadShaderData(bytes.data(), bytes.size(), shader, &error)) ...
//   std::vector<uint8_t> file = IO::WriteShaderData(shader);
//
// Файл - поток байт little-endian, без выравнивания:
//
//   Header:
//     Magic       : "F2DSHADR"                          8 bytes
//     Version     : u32                                 4 bytes
//
//   ShaderName    : Str
//
//   Properties: Count u32 + for each:
//     Name, DisplayName : Str
//     Type        : u8 (ShaderProperty::Type)
//     RangeMin, RangeMax : f32 (только Range)
//     Default     : Float/Range - f32; Color/Vector - 4 x f32;
//                   Texture2D - Str + u8 hasOptions [+ u8 filter, u8 wrap, u8 mipmaps]
//
//   SubShaders: Count u32 + for each:
//     Tags   : Count u32 + { Key Str, Value Str }
//     Passes : Count u32 + for each:
//       Name         : Str
//       RenderState  : u8 blend [+ 4 x u8 factor + 2 x u8 op] + u8 cull
//                      + u8 hasZWrite [+ u8] + u8 hasZTest [+ u8 compare]
//                      + u8 hasStencil [+ u8 ref, read, write + u8 compare, pass, fail, zfail]
//                      (коды - Layout/SerializedRenderState.h)
//       MaterialUbo  : u32 size + Count u32 + { Name Str, Type u8, Offset u32, Size u32 }
//       Samplers     : Count u32 + { Name Str, Unit u32 }
//       VertexLayout : u32 stride + Count u32 + { Location u32, Format u8, Offset u32 }
//                      (Layout/SerializedVertexFormat.h)
//       Keywords     : Count u32 + Str (бит = индекс; "_" не пишутся)
//       Variants     : Count u32 + { KeywordMask u64, TargetCount u32 +
//                      { Target u8 (ShaderBinaryTarget), Vertex u32 + байты, Fragment u32 + байты } }
//
//   Fallback      : Str (пустая - нет)
//   SourcePath    : Str + Dependencies: Count u32 + Str (hot-reload)
//
// Str : u32 длина + байты UTF-8 (без завершающего нуля)

namespace Fire2D::IO {

inline constexpr char     kShaderBinaryMagic[8] = { 'F','2','D','S','H','A','D','R' };
// v2: добавлен per-pass массив keyword'ов (mapping bit → name) перед списком
//     variants. Variants теперь - все 2^N комбинаций (cartesian product групп).
// v3: полная сериализация StencilState (ref/mask/ops), не только present-bit.
// v4: EngineConstants UBO расширен полем u_Time (vec4 в Unity-стиле).
//     Все .fgs v3 валидируют шейдеры с другим cbuffer layout - не
//     совместимы с runtime'ом, нужно переcompile'ить.
// v5: + u_DeltaTime, u_Resolution, u_SinTime, u_CosTime - расширенный набор
//     built-in переменных. Layout EngineConstants теперь 288 байт.
// v6: per-pass vertex layout (auto-reflected из SPIR-V). Runtime больше не
//     требует передавать StandardVertexLayout вручную.
// v7: метаданные для hot-reload - source .shader path и список зависимых
//     .hlsli файлов (абсолютные пути на build-машине). Записываются в конце
//     файла после fallback'а.
// v8: per-Texture2D-property options (Filter/Wrap/Mips) - для control'а как
//     default-текстура загружается через Assets::LoadTexture.
// v9: + u_InvViewProj (float4x4) в EngineConstants - inverse(ViewProj) для
//     screen→world в post-fx шейдерах. Layout EngineConstants теперь 352 байта.
//     Все v8 .fgs объявляют старый 288-байтный cbuffer против 352-байтного
//     backing-буфера → невалидны, пересобрать ассеты (Fire2DShaderc).
// v10: + u_CameraForward / u_CameraUp / u_NearFarFovAspect в EngineConstants
//     для Unity-like 3D-pipeline (Phase 1: perspective-камера, 3D-pos сцен).
//     Layout EngineConstants теперь 400 байт (offset 352/368/384). Также
//     встроенные Sprite/Line шейдеры теперь читают vec3 a_Pos вместо vec2 -
//     SpriteBatch/LineBatch перешли на StandardVertexLayout.
// v11: унификация Vertex2D + Vertex3D -> единый Graphics::Vertex (Vec3 pos +
//     Vec2 uv + Color). Встроенные fullscreen-NDC шейдеры (LinearPresent,
//     MaskResolve) перешли с float2 на float3 a_Pos - vertex-layout reflection
//     этих .fgs изменился (stride 32->36). EngineConstants НЕ менялся (400 б).
//     SDF_Text по-прежнему float2 (отдельный VertexSDFText с weight). Все v10
//     .fgs/.fres - перекукить (Fire2DShaderc; in-tree rebuild регенерит сам).
// v12: u_Model (per-draw MODEL matrix, Unity UNITY_MATRIX_M) appended to
//     EngineConstants (offset 400, 400->464 байт) - MeshRenderer теперь уважает
//     transform объекта. Batched sprite/line (world-baked verts) пишут identity.
//     Все .fgs/.fres - перекукить (in-tree rebuild регенерит сам).
// v13: цель DXIL (Direct3D 12, Shader Model 6.0, DXC) у каждого variant'а -
//     контейнер DXBC с подписью и входной сигнатурой (ISG1), по которой
//     D3D12-бэкенд строит input layout. Все .fgs/.fres - перекукить.
// v14: теги pass'а (`tags { "LightMode" = "ShadowCaster" }`) после имени pass'а -
//     свой проход тени / глубины-нормалей у шейдера. Все .fgs/.fres - перекукить.
inline constexpr uint32_t kShaderBinaryVersion  = 14;

// Байты начинаются с магии запечённого шейдера.
inline bool IsSerializedShader(const void* data, std::size_t size) {
    return data && size >= 8 && std::memcmp(data, kShaderBinaryMagic, 8) == 0;
}

// false - не .fgs / другая версия / обрезан / неизвестный код (причина в error).
FIRE2D_EXPORT bool ReadShaderData(const void* data, std::size_t size, ShaderData& out,
                                  std::string* error = nullptr);

FIRE2D_EXPORT std::vector<uint8_t> WriteShaderData(const ShaderData& data);

} // namespace Fire2D::IO
