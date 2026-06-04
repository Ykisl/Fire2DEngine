#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D::Graphics {
using namespace Math;

std::shared_ptr<Shader> Shader::FromSource(
    std::string_view vertexSrc,
    std::string_view fragmentSrc,
    const RHI::VertexLayout& layout,
    const RHI::RenderState& state,
    std::string_view debugName)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Shader::FromSource: no active render device "
                     "(create a Fire2D::Application first)");
        return nullptr;
    }

    const RHI::ShaderFormat fmt = device->PreferredShaderFormat();

    RHI::ShaderDesc vsDesc{};
    vsDesc.stage     = RHI::ShaderStage::Vertex;
    vsDesc.format    = fmt;
    vsDesc.data      = vertexSrc.data();
    vsDesc.size      = vertexSrc.size();
    vsDesc.debugName = debugName;

    RHI::ShaderDesc fsDesc{};
    fsDesc.stage     = RHI::ShaderStage::Fragment;
    fsDesc.format    = fmt;
    fsDesc.data      = fragmentSrc.data();
    fsDesc.size      = fragmentSrc.size();
    fsDesc.debugName = debugName;

    auto vs = device->CreateShader(vsDesc);
    auto fs = device->CreateShader(fsDesc);
    if (!vs || !fs) {
        FIRE2D_ERROR("Shader::FromSource: compile failed");
        return nullptr;
    }

    RHI::PipelineDesc pipe{};
    pipe.vertex       = vs.get();
    pipe.fragment     = fs.get();
    pipe.vertexLayout = layout;
    pipe.primitive    = RHI::PrimitiveType::Triangles;
    pipe.state        = state;
    pipe.debugName    = debugName;

    auto pipeline = device->CreatePipeline(pipe);
    if (!pipeline) {
        FIRE2D_ERROR("Shader::FromSource: pipeline link failed");
        return nullptr;
    }

    auto s = std::shared_ptr<Shader>(new Shader());
    s->m_VS       = std::move(vs);
    s->m_FS       = std::move(fs);
    s->m_Pipeline = std::move(pipeline);
    return s;
}

Shader::~Shader() = default;

void Shader::Bind() {
    auto* d = CurrentDevice();
    if (!d || !m_Pipeline) return;
    d->BindPipeline(m_Pipeline.get());

    // Engine built-in uniforms — заполняются автоматически, если шейдер
    // их объявил. Для неизвестных драйверу имён glGetUniformLocation
    // вернёт -1 и SetUniformXxx будет no-op, так что лишних расходов нет.
    //
    //   uniform mat4 u_ViewProj;    // view * projection главной камеры
    //   uniform mat4 u_View;
    //   uniform mat4 u_Projection;
    //   uniform vec2 u_CameraPos;   // mировая позиция камеры
    if (auto* cam = MainCamera()) {
        d->SetUniformMat4("u_ViewProj",   cam->ViewProjection().Data());
        d->SetUniformMat4("u_View",       cam->View().Data());
        d->SetUniformMat4("u_Projection", cam->Projection().Data());
        d->SetUniform2f ("u_CameraPos",   cam->position.x, cam->position.y);
    }
}

void Shader::SetFloat(const char* name, float v)       { if (auto* d = CurrentDevice()) d->SetUniform1f(name, v); }
void Shader::SetVec2 (const char* name, Vec2  v)       { if (auto* d = CurrentDevice()) d->SetUniform2f(name, v.x, v.y); }
void Shader::SetVec4 (const char* name, Vec4  v)       { if (auto* d = CurrentDevice()) d->SetUniform4f(name, v.x, v.y, v.z, v.w); }
void Shader::SetInt  (const char* name, int   v)       { if (auto* d = CurrentDevice()) d->SetUniform1i(name, v); }
void Shader::SetMat4 (const char* name, const Mat4& m) { if (auto* d = CurrentDevice()) d->SetUniformMat4(name, m.Data()); }

} // namespace Fire2D::Graphics
