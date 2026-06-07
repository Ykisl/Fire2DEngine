#include "RHI/OpenGL/GLES3Pipeline.h"
#include "RHI/OpenGL/GLES3Device.h"

namespace Fire2D::RHI {

GLES3Pipeline::~GLES3Pipeline() {
    // Сначала уведомить device — он обнулит m_CurPipeline если он на нас,
    // иначе после glDeleteProgram осталось бы dangling указание на этот
    // pipeline и stale GLuint program в device's state cache.
    if (m_Owner) m_Owner->NotifyPipelineDestroyed(this);
    if (m_VAO)     glDeleteVertexArrays(1, &m_VAO);
    if (m_Program) glDeleteProgram(m_Program);
}

} // namespace Fire2D::RHI
