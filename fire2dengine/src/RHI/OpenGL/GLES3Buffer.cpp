#include "RHI/OpenGL/GLES3Buffer.h"

namespace Fire2D::RHI {

GLES3Buffer::~GLES3Buffer() {
    if (m_Handle) glDeleteBuffers(1, &m_Handle);
}

void GLES3Buffer::Update(const void* data, size_t size, size_t offset) {
    if (!m_Handle || !data || size == 0) return;
    glBindBuffer(m_Target, m_Handle);
    glBufferSubData(m_Target, (GLintptr)offset, (GLsizeiptr)size, data);
}

} // namespace Fire2D::RHI
