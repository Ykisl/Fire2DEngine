#pragma once

#include "Fire2D/RHI/IBuffer.h"
#include "RHI/OpenGL/GLHeaders.h"

namespace Fire2D::RHI {

class GLES3Buffer final : public IBuffer {
public:
    GLES3Buffer(BufferUsage usage, size_t size, GLuint handle, GLenum target)
        : m_Usage(usage), m_Size(size), m_Handle(handle), m_Target(target) {}

    ~GLES3Buffer() override;

    BufferUsage Usage() const override { return m_Usage; }
    size_t      Size()  const override { return m_Size; }

    void Update(const void* data, size_t size, size_t offset = 0) override;

    GLuint Handle() const { return m_Handle; }
    GLenum Target() const { return m_Target; }

private:
    BufferUsage m_Usage;
    size_t      m_Size;
    GLuint      m_Handle;
    GLenum      m_Target;
};

} // namespace Fire2D::RHI
