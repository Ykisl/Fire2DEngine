#pragma once

#include "Fire2D/RHI/IShader.h"
#include "RHI/OpenGL/GLHeaders.h"

namespace Fire2D::RHI {

class GLES3Shader final : public IShader {
public:
    GLES3Shader(ShaderStage stage, ShaderFormat format, GLuint handle)
        : m_Stage(stage), m_Format(format), m_Handle(handle) {}

    ~GLES3Shader() override;

    ShaderStage  Stage()  const override { return m_Stage; }
    ShaderFormat Format() const override { return m_Format; }

    GLuint Handle() const { return m_Handle; }

private:
    ShaderStage  m_Stage;
    ShaderFormat m_Format;
    GLuint       m_Handle = 0;
};

} // namespace Fire2D::RHI
