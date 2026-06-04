#include "RHI/OpenGL/GLES3Shader.h"

namespace Fire2D::RHI {

GLES3Shader::~GLES3Shader() {
    if (m_Handle) glDeleteShader(m_Handle);
}

} // namespace Fire2D::RHI
