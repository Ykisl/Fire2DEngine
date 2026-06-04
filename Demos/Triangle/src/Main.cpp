// Демо «Классический треугольник» с Material.

#include <Fire2D/Fire2D.h>
#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr const char* kVertexSrc = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
uniform mat4 u_ViewProj;
out vec4 v_Color;
void main() {
    v_Color = a_Color;
    gl_Position = u_ViewProj * vec4(a_Pos, 0.0, 1.0);
}
)";

constexpr const char* kFragmentSrc = R"(#version 300 es
precision mediump float;
in  vec4 v_Color;
uniform vec4 u_Tint;
out vec4 o_Color;
void main() {
    o_Color = v_Color * u_Tint;
}
)";

} // namespace

class TriangleRenderer : public GameObject {
public:
    void OnStart() override {
        m_Camera.SetViewSize(2.0f);
        m_Camera.MakeMain();

        auto shader = Graphics::Shader::FromSource(
            kVertexSrc, kFragmentSrc,
            Graphics::StandardVertex2DLayout(),
            {}, "triangle");

        m_Material = std::make_shared<Graphics::Material>(shader);
        m_Material->SetVec4("u_Tint", { 1.0f, 1.0f, 1.0f, 1.0f });

        m_Mesh = Graphics::Primitives::Triangle(
            { -0.6f, -0.5f }, { 1.0f, 0.2f, 0.2f, 1.0f },
            {  0.6f, -0.5f }, { 0.2f, 1.0f, 0.2f, 1.0f },
            {  0.0f,  0.6f }, { 0.2f, 0.4f, 1.0f, 1.0f });
        m_Mesh->SetMaterial(m_Material);
    }

    void OnUpdate(float dt) override {
        m_Time += dt;
        const float pulse = 0.3f + 0.7f * (0.5f + 0.5f * std::sin(m_Time * 2.0f));
        m_Material->SetVec4("u_Tint", { pulse, pulse, pulse, 1.0f });
    }

    void OnRender() override {
        m_Mesh->Draw();
    }

private:
    Graphics::Camera2D                   m_Camera;
    std::shared_ptr<Graphics::Material>  m_Material;
    std::unique_ptr<Graphics::Mesh>      m_Mesh;
    float                                m_Time = 0.0f;
};

class TriangleDemo : public Application {
public:
    TriangleDemo() : Application(WindowDesc{ "Fire2D — Triangle", 1280, 720 }) {}
    void OnInit() override { Instantiate<TriangleRenderer>(); }
};

int main(int, char**) {
    TriangleDemo demo;
    demo.Run();
    return 0;
}
