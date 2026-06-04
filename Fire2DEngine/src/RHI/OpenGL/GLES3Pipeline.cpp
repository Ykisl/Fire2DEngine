#include "RHI/OpenGL/GLES3Pipeline.h"

namespace Fire2D::RHI {

GLES3Pipeline::~GLES3Pipeline() {
    if (m_VAO)     glDeleteVertexArrays(1, &m_VAO);
    if (m_Program) glDeleteProgram(m_Program);
}

} // namespace Fire2D::RHI
