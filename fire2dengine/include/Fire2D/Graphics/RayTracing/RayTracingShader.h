#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/RHI/IBuffer.h"
#include "Fire2D/RHI/IRayTracingPipeline.h"
#include "Fire2D/RHI/SamplerDesc.h"
#include "Fire2D/IO/Shader/RayTracingShaderData.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Graphics {

class BaseCamera;
class RayTracingAccelerationStructure;
class RenderTexture;
class Texture;

// Шейдер трассировки лучей (Unity RayTracingShader): .raytrace -> Fire2DShaderc ->
// .frt (DXIL-библиотека + отражение). Параметры - по имени объявления в HLSL:
//
//   RWTexture2D<float4> _Output;          shader->SetTexture("_Output", rt);     // RenderTexture randomWrite
//   float4 _SkyColor;                     shader->SetColor("_SkyColor", c);
//   Texture2D _Env; SamplerState sampler_LinearRepeat;   SetTexture / сэмплер по имени
//   RaytracingAccelerationStructure ...   shader->SetAccelerationStructure(name, scene);
//
//   shader->Dispatch("Raygen", w, h);     // DispatchRaysIndex().xy - пиксель
//
// Сцена движка (_RaytracingAccelerationStructure, GetHitSurface) приходит из
// RayTracingAccelerationStructure, переданной SetAccelerationStructure (любое
// имя). Сэмплер без SetSampler - по имени, как inline-сэмплеры Unity: point /
// linear / trilinear + clamp / repeat / mirror ("sampler_LinearClamp"), иначе
// линейный с повтором.
//
// Без аппаратной трассировки (GL/GLES, видеокарта без DXR) IsSupported() ==
// false, Dispatch ничего не делает и возвращает false - игра показывает растр.
class FIRE2D_EXPORT RayTracingShader {
public:
    // Из данных шейдера (по пути - Assets::LoadRayTracingShader, встроенный в .exe
    // массив - IO::ReadRayTracingShaderData + Create).
    static std::shared_ptr<RayTracingShader> Create(IO::RayTracingShaderData data);
    explicit RayTracingShader(IO::RayTracingShaderData data);
    ~RayTracingShader();

    const std::string&                    Name()  const { return m_Asset.name; }
    const IO::RayTracingShaderData&       Asset() const { return m_Asset; }
    uint32_t MaxRecursionDepth() const { return m_Asset.maxRecursionDepth; }
    // Устройство умеет трассировку и в .frt есть DXIL-библиотека.
    bool IsSupported() const;

    // Глобальные переменные / поля cbuffer'ов. Нет такого имени - warning (раз).
    void SetFloat (std::string_view name, float v);
    void SetInt   (std::string_view name, int32_t v);
    void SetVector(std::string_view name, Math::Vec4 v);
    void SetColor (std::string_view name, Fire2D::Color c);   // в render-space, как Material::SetColor
    void SetMatrix(std::string_view name, const Math::Mat4& m);

    // Texture2D (чтение) или RWTexture2D (выход: текстура с randomWrite).
    void SetTexture(std::string_view name, std::shared_ptr<Texture> texture);
    void SetTexture(std::string_view name, const std::shared_ptr<RenderTexture>& target);
    // StructuredBuffer / ByteAddressBuffer (BufferUsage::Storage). Буфер живёт у вызывающего.
    void SetBuffer (std::string_view name, RHI::IBuffer* buffer);
    void SetSampler(std::string_view name, const RHI::SamplerDesc& sampler);
    // TLAS + данные сцены для GetHitSurface. Структура живёт у вызывающего.
    void SetAccelerationStructure(std::string_view name, RayTracingAccelerationStructure& scene);

    // width * height * depth вызовов raygen-шейдера rayGeneration ("" - первый).
    // camera - EngineConstants (u_InvViewProj для GenerateCameraRay, u_CameraPos,
    // u_Time ...; null - MainCamera); u_Resolution = (width, height). false - не
    // запущено (нет поддержки / не задан выход / нет такого raygen).
    bool Dispatch(std::string_view rayGeneration, uint32_t width, uint32_t height, uint32_t depth = 1,
                  const BaseCamera* camera = nullptr);

private:
    struct Slot {
        std::shared_ptr<Texture>         texture;
        RHI::IBuffer*                    buffer = nullptr;
        RayTracingAccelerationStructure* scene  = nullptr;
        bool                             hasSampler = false;
        RHI::SamplerDesc                 sampler;
    };

    bool EnsurePipeline();
    Slot* FindSlot(std::string_view name, const char* what);
    const IO::RayTracingConstant* FindConstant(std::string_view name);
    void  WriteConstant(std::string_view name, const void* data, std::size_t size, IO::RayTracingConstant::BaseType type);
    void  WarnOnce(const std::string& message);

    IO::RayTracingShaderData                   m_Asset;
    std::unique_ptr<RHI::IRayTracingPipeline>  m_Pipeline;
    bool                                       m_PipelineTried = false;
    std::vector<Slot>                          m_Slots;              // по m_Asset.bindings
    std::vector<std::vector<uint8_t>>          m_ConstantData;       // по регистру b
    std::vector<std::unique_ptr<RHI::IBuffer>> m_ConstantBuffers;
    std::unique_ptr<RHI::IBuffer>              m_EngineConstants;
    RayTracingAccelerationStructure*           m_Scene = nullptr;    // данные сцены движка (space1)
    std::vector<std::string>                   m_Warned;
};

} // namespace Fire2D::Graphics
