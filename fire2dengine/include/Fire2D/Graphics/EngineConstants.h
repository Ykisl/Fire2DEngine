#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Graphics {

class BaseCamera;

using Math::Mat4;
using Math::Vec2;
using Math::Vec3;
using Math::Vec4;

// std140 layout движкового UBO. Поля и их offset'ы фиксированы и должны
// точно совпадать с тем, что Fire2DShaderc инжектит в HLSL prefix:
//
//   cbuffer EngineConstants : register(b0) {
//       float4x4 u_ViewProj;
//       float4x4 u_View;
//       float4x4 u_Projection;
//       float3   u_CameraPos;   // мировая позиция камеры (Unity _WorldSpaceCameraPos)
//       float    u_ReceiveShadows;   // per-draw: 1 - принимать тени, 0 - нет (Renderer.receiveShadows)
//       float4   u_Time;        // (t/20, t, t*2, t*3)        Unity _Time
//       float4   u_DeltaTime;   // (dt, 1/dt, smoothDt, 1/smoothDt)
//       float4   u_Resolution;  // (w, h, 1/w, 1/h)
//       float4   u_SinTime;     // (sin(t/8), sin(t/4), sin(t/2), sin(t))
//       float4   u_CosTime;     // (cos(t/8), cos(t/4), cos(t/2), cos(t))
//       float4x4 u_InvViewProj;     // inverse(ViewProj): clip(NDC) → world
//       float4   u_CameraForward;   // xyz=forward, w=pad (Unity-like 3D pipeline)
//       float4   u_CameraUp;        // xyz=up, w=pad
//       float4   u_NearFarFovAspect;// x=near, y=far, z=fovY (rad), w=aspect
//       float4x4 u_Model;           // per-draw MODEL (MeshRenderer); identity иначе
//   };
//
// Любое изменение layout'а ломает совместимость с уже скомпилированными
// .fgs - поднимай IO::kShaderBinaryVersion (IO/Shader/ShaderSerialization.h) в этом случае.
struct EngineConstantsLayout {
    Mat4 u_ViewProj           {};   // offset 0   (64 bytes)
    Mat4 u_View               {};   // offset 64  (64 bytes)
    Mat4 u_Projection         {};   // offset 128 (64 bytes)
    Vec3  u_CameraPos         {};   // offset 192 (12 bytes) - мировая позиция камеры
    float u_ReceiveShadows    = 1;  // offset 204 (4 bytes) - per-draw Renderer.receiveShadows
    Vec4 u_Time               {};   // offset 208 (16 bytes)
    Vec4 u_DeltaTime          {};   // offset 224 (16 bytes)
    Vec4 u_Resolution         {};   // offset 240 (16 bytes)
    Vec4 u_SinTime            {};   // offset 256 (16 bytes)
    Vec4 u_CosTime            {};   // offset 272 (16 bytes)
    Mat4 u_InvViewProj        {};   // offset 288 (64 bytes) - screen→world для post-fx
    Vec4 u_CameraForward      {};   // offset 352 (16 bytes) - 3D-camera forward.xyz
    Vec4 u_CameraUp           {};   // offset 368 (16 bytes) - 3D-camera up.xyz
    Vec4 u_NearFarFovAspect   {};   // offset 384 (16 bytes) - (near, far, fovY, aspect)
    Mat4 u_Model              {};   // offset 400 (64 bytes) - per-draw MODEL (Unity UNITY_MATRIX_M)
    // total 464 bytes
};

static_assert(sizeof(EngineConstantsLayout) == 464,
              "EngineConstants layout must be exactly 464 bytes for std140");
static_assert(offsetof(EngineConstantsLayout, u_InvViewProj) == 288,
              "u_InvViewProj must be at offset 288 (zero std140 padding)");
static_assert(offsetof(EngineConstantsLayout, u_CameraForward) == 352,
              "u_CameraForward must append at offset 352");
static_assert(offsetof(EngineConstantsLayout, u_CameraUp) == 368,
              "u_CameraUp must be at offset 368");
static_assert(offsetof(EngineConstantsLayout, u_NearFarFovAspect) == 384,
              "u_NearFarFovAspect must be at offset 384");
static_assert(offsetof(EngineConstantsLayout, u_Model) == 400,
              "u_Model must append at offset 400");

// Binding point - то же значение, что Fire2DShaderc записал в шейдер.
inline constexpr uint32_t kEngineConstantsBinding   = 0;
inline constexpr uint32_t kMaterialConstantsBinding = 1;

// Глобальный UBO, ленаво создаётся при первом запросе. Заполняется в
// Shader::Bind() из MainCamera и биндится к kEngineConstantsBinding.
FIRE2D_EXPORT RHI::IBuffer* EngineConstantsUbo();

// Встроенные значения кадра для камеры: матрицы, позиция/оси камеры, время,
// размер вьюпорта; u_Model - единичная. Shader::Bind и шейдеры трассировки.
FIRE2D_EXPORT EngineConstantsLayout MakeEngineConstants(const BaseCamera& camera);

// Сбрасывает синглтон (для shutdown / device-loss).
FIRE2D_EXPORT void ResetEngineConstantsUbo();

} // namespace Fire2D::Graphics
