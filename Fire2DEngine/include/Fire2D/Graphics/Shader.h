#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include <memory>
#include <string_view>

namespace Fire2D::Graphics {
using namespace Math;

// Высокоуровневая обёртка: vertex + fragment шейдеры + pipeline в одной
// сущности. Скрывает RHI-бойлерплейт и текущее устройство — прикладной
// код работает с цельной «программой» без ссылок на device.
class FIRE2D_EXPORT Shader {
public:
    // Создать из исходников. Формат выбирается автоматически по
    // PreferredShaderFormat() активного устройства (Application::SetDevice).
    // Возвращает shared_ptr — типичный случай: один шейдер используется
    // многими мешами/материалами одновременно.
    //
    // RenderState агрегирует blend + cull + depth + stencil — то, что в
    // .shader-файле живёт прямо в pass-блоке. Передаётся целиком, так что
    // расширение списка стадий не ломает сигнатуру.
    static std::shared_ptr<Shader> FromSource(
        std::string_view vertexSrc,
        std::string_view fragmentSrc,
        const RHI::VertexLayout& layout,
        const RHI::RenderState& state = {},
        std::string_view debugName = {});

    Shader(const Shader&)            = delete;
    Shader& operator=(const Shader&) = delete;
    ~Shader();

    // Делает этот шейдер активным. После Bind() можно вызывать Set*().
    void Bind();

    void SetFloat(const char* name, float v);
    void SetVec2 (const char* name, Vec2 v);
    void SetVec4 (const char* name, Vec4 v);
    void SetInt  (const char* name, int v);
    void SetMat4 (const char* name, const Mat4& m);

    RHI::IPipeline* Pipeline() const { return m_Pipeline.get(); }

private:
    Shader() = default;

    std::unique_ptr<RHI::IShader>   m_VS;
    std::unique_ptr<RHI::IShader>   m_FS;
    std::unique_ptr<RHI::IPipeline> m_Pipeline;
};

} // namespace Fire2D::Graphics
