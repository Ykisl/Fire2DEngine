#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Ресурс space0 шейдера трассировки (регистр по виду: b / t / u / s).
struct RayTracingBinding {
    // Значения записаны в файле.
    enum class Kind : uint8_t {
        ConstantBuffer        = 0,   // b: cbuffer (в т.ч. $Globals - глобальные переменные)
        Texture               = 1,   // t: Texture2D
        Buffer                = 2,   // t: StructuredBuffer / ByteAddressBuffer
        AccelerationStructure = 3,   // t: RaytracingAccelerationStructure
        StorageTexture        = 4,   // u: RWTexture2D
        Sampler               = 5,   // s: SamplerState
    };

    std::string name;
    Kind        kind = Kind::Texture;
    uint32_t    slot = 0;   // номер регистра
    uint32_t    size = 0;   // ConstantBuffer: байт
};

} // namespace Fire2D::IO
