#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Graphics {

using Math::Mat4;

// Phase 2 GPU Instancing (см. CLAUDE.md).
//
// std140 layout per-instance UBO. Layout фиксирован и должен совпадать с
// HLSL-инжекцией HlslInjector'а:
//
//   cbuffer InstanceConstants : register(b2) {
//       column_major float4x4 u_InstanceModels[1024];
//   };
//
// kMaxInstancesPerBatch=1024 mat4 = 65536 bytes - максимум GLES3 (MIN_VALUE
// GL_MAX_UNIFORM_BLOCK_SIZE = 16 KB по спеке, но все реалистичные devices
// дают >=64 KB; типично 64-128 KB). Game-side Graphics::DrawMeshInstanced
// auto-chunks при instances.size() > kMaxInstancesPerBatch.
//
// UBO bindings (consistent across engine):
//   binding=0 EngineConstants    (u_ViewProj, u_Time, ...)
//   binding=1 MaterialConstants  (per-shader properties)
//   binding=2 InstanceConstants  (per-call Mat4 array)
inline constexpr int      kMaxInstancesPerBatch     = 1024;
inline constexpr uint32_t kInstanceConstantsBinding = 2;

struct InstanceConstantsLayout {
    Mat4 u_InstanceModels[kMaxInstancesPerBatch] {};   // 64 байт/каждая
};

static_assert(sizeof(InstanceConstantsLayout) == 1024 * 64,
              "InstanceConstants layout must be exactly 1024*64 = 65536 bytes "
              "(Mat4 = 64 bytes, kMaxInstancesPerBatch = 1024)");

// Глобальный UBO, ленаво создаётся при первом запросе (требует активный
// RHI device). В отличие от EngineConstants, НЕ заполняется автоматически
// каждый кадр - данные пишутся per-call из Graphics::DrawMeshInstanced
// (chunk Mat4'ов из game-side span).
FIRE2D_EXPORT RHI::IBuffer* InstanceConstantsUbo();

// Сбрасывает синглтон (для shutdown / device-loss).
FIRE2D_EXPORT void ResetInstanceConstantsUbo();

} // namespace Fire2D::Graphics
