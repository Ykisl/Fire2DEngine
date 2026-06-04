#include "RHI/OpenGL/GLES3Texture.h"

namespace Fire2D::RHI {

GLES3Texture::~GLES3Texture() {
    if (m_Handle) glDeleteTextures(1, &m_Handle);
}

void GLES3Texture::Update(const void* data, uint32_t x, uint32_t y,
                          uint32_t w, uint32_t h) {
    if (!m_Handle || !data) return;
    glBindTexture(GL_TEXTURE_2D, m_Handle);
    glTexSubImage2D(GL_TEXTURE_2D, 0,
                    (GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h,
                    m_GLFormat, m_GLType, data);
}

} // namespace Fire2D::RHI
