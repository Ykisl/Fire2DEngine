#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Math.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Fire2D::Graphics {
using namespace Math;

// Material — шейдер + кэш uniform'ов + (в будущем) текстуры и
// render state. Несколько мешей могут шарить один Material (тогда они
// рисуются одним «краской» — одинаковый шейдер и одинаковые значения).
//
// Порядок в Apply():
//   1. Shader::Bind() — уже подтягивает engine-built-ins (u_ViewProj и т.п.).
//   2. Накатываются кэшированные пользовательские uniform'ы.
// Поэтому пользовательские значения могут переопределить built-in'ы, если
// имя совпадает (что обычно не нужно — built-ins специально именуются u_*).
class FIRE2D_EXPORT Material {
public:
    explicit Material(std::shared_ptr<Shader> shader) : m_Shader(std::move(shader)) {}

    Shader*                 GetShader() const    { return m_Shader.get(); }
    std::shared_ptr<Shader> GetShaderPtr() const { return m_Shader; }

    // Сеттеры uniform'ов — значения сохраняются и применяются на Apply().
    // Повторный вызов по тому же имени перезаписывает.
    void SetFloat(std::string name, float v)       { m_Floats[std::move(name)] = v; }
    void SetVec2 (std::string name, Vec2 v)        { m_Vec2s [std::move(name)] = v; }
    void SetVec4 (std::string name, Vec4 v)        { m_Vec4s [std::move(name)] = v; }
    void SetInt  (std::string name, int v)         { m_Ints  [std::move(name)] = v; }
    void SetMat4 (std::string name, const Mat4& m) { m_Mat4s [std::move(name)] = m; }

    // Привязать текстуру к sampler-uniform'у. Юнит — номер текстурного
    // слота (0..N); если несколько текстур конфликтуют, явно задайте разные.
    // Apply() биндит текстуру к юниту и пишет в sampler-uniform его номер.
    void SetTexture(std::string name, std::shared_ptr<Texture> tex, int unit = 0);

    // Применить: биндит шейдер (с engine built-ins) и загружает все
    // сохранённые пользовательские uniform'ы.
    void Apply();

private:
    std::shared_ptr<Shader> m_Shader;
    std::unordered_map<std::string, float> m_Floats;
    std::unordered_map<std::string, Vec2>  m_Vec2s;
    std::unordered_map<std::string, Vec4>  m_Vec4s;
    std::unordered_map<std::string, int>   m_Ints;
    std::unordered_map<std::string, Mat4>  m_Mat4s;

    struct TextureBinding {
        std::string              uniformName;
        std::shared_ptr<Texture> texture;
        int                      unit;
    };
    std::vector<TextureBinding> m_Textures;
};

} // namespace Fire2D::Graphics
