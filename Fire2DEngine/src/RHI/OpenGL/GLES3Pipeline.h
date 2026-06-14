#pragma once

#include "Fire2D/RHI/IPipeline.h"
#include "Fire2D/RHI/PipelineTypes.h"
#include "RHI/OpenGL/GLHeaders.h"
#include <vector>

namespace Fire2D::RHI {

class GLES3Device;

struct GLAttribDesc {
    GLuint    location;
    GLint     components;
    GLenum    type;
    GLboolean normalized;
    GLuint    offset;
};

class GLES3Pipeline final : public IPipeline {
public:
    GLES3Pipeline(GLuint program, GLuint vao,
                  PrimitiveType primitive, GLenum glPrimitive,
                  RenderState state, uint32_t stride,
                  std::vector<GLAttribDesc> attribs)
        : m_Program(program), m_VAO(vao),
          m_Primitive(primitive), m_GLPrimitive(glPrimitive),
          m_State(state), m_Stride(stride),
          m_Attribs(std::move(attribs)) {}

    ~GLES3Pipeline() override;

    // Установка владельца - при разрушении pipeline'а оповестит device,
    // чтобы тот обнулил кешированный m_CurPipeline / m_CurProgram. Без
    // этого мог бы остаться dangling pointer и stale GLuint program.
    void SetOwner(GLES3Device* owner) { m_Owner = owner; }

    PrimitiveType Primitive() const override { return m_Primitive; }

    GLuint             Program()     const { return m_Program; }
    GLuint             VAO()         const { return m_VAO; }
    GLenum             GLPrimitive() const { return m_GLPrimitive; }
    const RenderState& State()       const { return m_State; }
    uint32_t           Stride()      const { return m_Stride; }
    const std::vector<GLAttribDesc>& Attribs() const { return m_Attribs; }

private:
    GLuint        m_Program = 0;
    GLuint        m_VAO     = 0;
    PrimitiveType m_Primitive;
    GLenum        m_GLPrimitive;
    RenderState   m_State;
    uint32_t      m_Stride;
    std::vector<GLAttribDesc> m_Attribs;
    GLES3Device*  m_Owner   = nullptr; // для destructor-notify
};

} // namespace Fire2D::RHI
