#include "RHI/OpenGL/GLES3RenderTarget.h"

namespace Fire2D::RHI {

GLES3RenderTarget::~GLES3RenderTarget() {
    if (m_ColorRb)                 glDeleteRenderbuffers(1, &m_ColorRb);
    if (m_DepthRb && m_OwnsDepthRb) glDeleteRenderbuffers(1, &m_DepthRb);  // borrowed RB не трогаем
    if (m_ResolveFBO)              glDeleteFramebuffers (1, &m_ResolveFBO);
    if (m_FBO)                     glDeleteFramebuffers (1, &m_FBO);
}

} // namespace Fire2D::RHI
