#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Graphics {

using Math::Mat4;
using Math::Vec2;

// std140 layout движкового UBO. Поля и их offset'ы фиксированы и должны
// точно совпадать с тем, что Fire2DShaderc инжектит в HLSL prefix:
//
//   cbuffer EngineConstants : register(b0) {
//       float4x4 u_ViewProj;
//       float4x4 u_View;
//       float4x4 u_Projection;
//       float2   u_CameraPos;
//       float2   _engine_pad0;
//       float4   u_Time;        // (t/20, t, t*2, t*3)        Unity _Time
//       float4   u_DeltaTime;   // (dt, 1/dt, smoothDt, 1/smoothDt)
//       float4   u_Resolution;  // (w, h, 1/w, 1/h)
//       float4   u_SinTime;     // (sin(t/8), sin(t/4), sin(t/2), sin(t))
//       float4   u_CosTime;     // (cos(t/8), cos(t/4), cos(t/2), cos(t))
//       float4x4 u_InvViewProj; // inverse(ViewProj): clip(NDC) → world
//   };
//
// Любое изменение layout'а ломает совместимость с уже скомпилированными
// .fgs - поднимай Shading::kShaderBinaryVersion в этом случае.
struct EngineConstantsLayout {
    Mat4 u_ViewProj      {};   // offset 0   (64 bytes)
    Mat4 u_View          {};   // offset 64  (64 bytes)
    Mat4 u_Projection    {};   // offset 128 (64 bytes)
    Vec2 u_CameraPos     {};   // offset 192 (8 bytes)
    Vec2 _engine_pad0    {};   // offset 200 (8 bytes)
    Math::Vec4 u_Time       {};   // offset 208 (16 bytes)
    Math::Vec4 u_DeltaTime  {};   // offset 224 (16 bytes)
    Math::Vec4 u_Resolution {};   // offset 240 (16 bytes)
    Math::Vec4 u_SinTime    {};   // offset 256 (16 bytes)
    Math::Vec4 u_CosTime    {};   // offset 272 (16 bytes)
    Mat4 u_InvViewProj   {};   // offset 288 (64 bytes) - screen→world для post-fx
    // total 352 bytes
};

// u_CosTime кончается на 288 (= 18*16, выровнено по 16); std140-выравнивание
// mat4 = 16, поэтому u_InvViewProj ложится на offset 288 БЕЗ вставленного
// паддинга - все прежние offset'ы неизменны, новый размер 352 (кратно 16).
static_assert(sizeof(EngineConstantsLayout) == 352,
              "EngineConstants layout must be exactly 352 bytes for std140");
static_assert(offsetof(EngineConstantsLayout, u_InvViewProj) == 288,
              "u_InvViewProj must append at offset 288 (zero std140 padding)");

// Binding point - то же значение, что Fire2DShaderc записал в шейдер.
inline constexpr uint32_t kEngineConstantsBinding   = 0;
inline constexpr uint32_t kMaterialConstantsBinding = 1;

// Глобальный UBO, ленаво создаётся при первом запросе. Заполняется в
// Shader::Bind() из MainCamera и биндится к kEngineConstantsBinding.
FIRE2D_EXPORT RHI::IBuffer* EngineConstantsUbo();

// Сбрасывает синглтон (для shutdown / device-loss).
FIRE2D_EXPORT void ResetEngineConstantsUbo();

} // namespace Fire2D::Graphics
