#pragma once

#include "Fire2D/RHI/IBuffer.h"
#include "RHI/OpenGL/GLHeaders.h"

namespace Fire2D::RHI {

class GLES3Buffer final : public IBuffer {
public:
    GLES3Buffer(BufferUsage usage, size_t size, uint32_t stride, GLuint handle, GLenum target)
        : m_Usage(usage), m_Size(size), m_Stride(stride), m_Handle(handle), m_Target(target) {}

    ~GLES3Buffer() override;

    BufferUsage Usage() const override { return m_Usage; }
    size_t      Size()  const override { return m_Size; }
    uint32_t    Stride() const override { return m_Stride; }

    void Update(const void* data, size_t size, size_t offset = 0) override;

    GLuint Handle() const { return m_Handle; }
    GLenum Target() const { return m_Target; }

private:
    BufferUsage m_Usage;
    size_t      m_Size;
    uint32_t    m_Stride;
    GLuint      m_Handle;
    GLenum      m_Target;
};

} // namespace Fire2D::RHI
