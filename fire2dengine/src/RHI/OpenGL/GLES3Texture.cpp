#include "RHI/OpenGL/GLES3Texture.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <vector>

namespace Fire2D::RHI {

GLES3Texture::~GLES3Texture() {
    if (m_Handle) glDeleteTextures(1, &m_Handle);
}

bool GLES3Texture::UploadHalfRows(uint32_t mip,uint32_t first,uint32_t count,const void* pixels) {
    if (!m_Handle || !pixels || !count || m_Format!=PixelFormat::RGBA16F ||
        mip>=std::bit_width(std::max(m_Width,m_Height))) return false;
    const auto w=std::max(1u,m_Width>>mip),h=std::max(1u,m_Height>>mip);
    if (first>=h || count>h-first) return false;
    const size_t stride=size_t(w)*8;
    std::vector<uint8_t> flipped(stride*count);
    for (uint32_t row=0;row<count;++row)
        std::memcpy(flipped.data()+(count-row-1)*stride,static_cast<const uint8_t*>(pixels)+row*stride,stride);
    glBindTexture(GL_TEXTURE_2D,m_Handle);
    glTexSubImage2D(GL_TEXTURE_2D,mip,0,h-first-count,w,count,m_GLFormat,m_GLType,flipped.data());
    return glGetError()==GL_NO_ERROR;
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
