#pragma once

#include "Fire2D/RHI/ITexture.h"
#include "RHI/OpenGL/GLHeaders.h"

namespace Fire2D::RHI {

class GLES3Texture final : public ITexture {
public:
    GLES3Texture(GLuint handle, uint32_t w, uint32_t h, PixelFormat fmt,
                 GLenum glFormat, GLenum glType)
        : m_Handle(handle), m_Width(w), m_Height(h), m_Format(fmt),
          m_GLFormat(glFormat), m_GLType(glType) {}

    ~GLES3Texture() override;

    uint32_t    Width()  const override { return m_Width;  }
    uint32_t    Height() const override { return m_Height; }
    PixelFormat Format() const override { return m_Format; }

    void Update(const void* data, uint32_t x, uint32_t y,
                uint32_t w, uint32_t h) override;

    bool UploadHalfRows(uint32_t mip,uint32_t first,uint32_t count,const void* pixels) override;
    uintptr_t NativeHandle() const override { return static_cast<uintptr_t>(m_Handle); }

    GLuint Handle() const { return m_Handle; }

private:
    GLuint      m_Handle = 0;
    uint32_t    m_Width  = 0;
    uint32_t    m_Height = 0;
    PixelFormat m_Format;
    GLenum      m_GLFormat;
    GLenum      m_GLType;
};

} // namespace Fire2D::RHI
