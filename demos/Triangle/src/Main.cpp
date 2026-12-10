// Демо «Классический треугольник» с Material.

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/Shader/ShaderSerialization.h>
#ifdef __ANDROID__
    #include <Fire2D/Platform/Android.h>
#endif
#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace Fire2D::Shading {
    // Демо-шейдер встроен в .exe через fire2d_add_shader (--emit-cpp).
    extern const std::uint8_t kShader_Triangle[];
    extern const std::size_t  kShader_Triangle_Size;
}

class TriangleRenderer : public GameObject {
public:
    void OnStart() override {
        m_Camera.SetViewSize(2.0f);
        m_Camera.backgroundColor = { 0.1f, 0.12f, 0.16f, 1.0f };  // фон экрана
        m_Camera.MakeMain();

        // Авторинг шейдера через .shader (HLSL) → Fire2DShaderc → .fgs blob.
        // Тот же путь, что у движковых built-in'ов: IO::ReadShaderData + Shader::Create.
        IO::ShaderData data;
        auto shader = IO::ReadShaderData(Shading::kShader_Triangle, Shading::kShader_Triangle_Size, data)
                          ? Graphics::Shader::Create(data) : nullptr;

        m_Material = std::make_shared<Graphics::Material>(shader);
        m_Material->SetColor("_Tint", Color::White());

        // MeshRenderer-компонент - заменяет legacy OnRender путь.
        auto* mr = AddComponent<MeshRenderer>();
        // unique_ptr<Mesh> → shared_ptr<Mesh> implicit conversion.
        mr->mesh     = Graphics::Primitives::Triangle(
            { -0.6f, -0.5f }, { 1.0f, 0.2f, 0.2f, 1.0f },
            {  0.6f, -0.5f }, { 0.2f, 1.0f, 0.2f, 1.0f },
            {  0.0f,  0.6f }, { 0.2f, 0.4f, 1.0f, 1.0f });
        mr->material = m_Material;
    }

    void OnUpdate(float dt) override {
        m_Time += dt;
        const float pulse = 0.3f + 0.7f * (0.5f + 0.5f * std::sin(m_Time * 2.0f));
        m_Material->SetColor("_Tint", { pulse, pulse, pulse, 1.0f });
    }

private:
    Graphics::BaseCamera                   m_Camera;
    std::shared_ptr<Graphics::Material>  m_Material;
    float                                m_Time = 0.0f;
};

class TriangleDemo : public Application {
public:
    TriangleDemo() : Application(WindowDesc{ "Fire2D - Triangle", 1280, 720 }) {}
    void OnInit() override { Instantiate<TriangleRenderer>(); }
};

#ifdef __ANDROID__
extern "C" void android_main(android_app* app) {
    Fire2D::Platform::SetAndroidApp(app);
    TriangleDemo demo;
    demo.Run();
}
#else
int main(int, char**) {
    TriangleDemo demo;
    demo.Run();
    return 0;
}
#endif
