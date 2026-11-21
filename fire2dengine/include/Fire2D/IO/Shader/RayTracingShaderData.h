#pragma once

#include "Fire2D/IO/Shader/RayTracingBinding.h"
#include "Fire2D/IO/Shader/RayTracingConstant.h"
#include "Fire2D/IO/Shader/RayTracingHitGroup.h"

#include <cstdint>
#include <string>
#include <vector>

// Шейдер трассировки лучей на CPU (Unity RayTracingShader): DXIL-библиотека
// (raygen / miss / closest-hit / any-hit), таблица шейдеров и отражение ресурсов
// space0 (имя -> регистр) и полей cbuffer'ов - движок привязывает всё по имени.
// Его читает IO::ReadRayTracingShaderData и пишет Fire2DShaderc
// (IO::WriteRayTracingShaderData); из него создаётся Graphics::RayTracingShader::Create.

namespace Fire2D::IO {

struct RayTracingShaderData {
    std::string name;
    uint32_t    maxPayloadSize    = 32;
    uint32_t    maxAttributeSize  = 8;
    uint32_t    maxRecursionDepth = 1;

    std::vector<std::string>        rayGeneration;   // индекс = RayTracingDispatchDesc::rayGeneration
    std::vector<std::string>        miss;            // индекс = MissShaderIndex у TraceRay
    std::vector<RayTracingHitGroup> hitGroups;       // индекс = запись таблицы hit-групп

    std::vector<RayTracingBinding>  bindings;        // ресурсы space0
    std::vector<RayTracingConstant> constants;       // поля cbuffer'ов space0

    std::vector<uint8_t>     library;                // DXIL (lib_6_3+); пусто - собрано без DXC
    std::string              sourcePath;
    std::vector<std::string> dependencies;           // .hlsli (hot-reload)
};

} // namespace Fire2D::IO
