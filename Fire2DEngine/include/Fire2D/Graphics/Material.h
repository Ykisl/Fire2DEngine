#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstdint>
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
    explicit Material(std::shared_ptr<Shader> shader);

    Shader*                 GetShader() const    { return m_Shader.get(); }
    std::shared_ptr<Shader> GetShaderPtr() const { return m_Shader; }

    // Сеттеры uniform'ов — значения сохраняются и применяются на Apply().
    // Повторный вызов по тому же имени перезаписывает.
    void SetFloat (std::string name, float v)        { m_Floats[std::move(name)] = v; }
    void SetVec2  (std::string name, Vec2  v)        { m_Vec2s [std::move(name)] = v; }
    void SetVec3  (std::string name, Vec3  v)        { m_Vec3s [std::move(name)] = v; }
    void SetVec4  (std::string name, Vec4  v)        { m_Vec4s [std::move(name)] = v; }
    void SetInt   (std::string name, int   v)        { m_Ints  [std::move(name)] = v; }
    void SetMat4  (std::string name, const Mat4& m)  { m_Mat4s [std::move(name)] = m; }

    // Удобные алиасы для семантически выделенных типов.
    // Color имеет implicit-конверт в Vec4 (RGBA), Matrix = Mat4, Bool = Int 0/1.
    // Семантический color-setter: линеаризует в render-space при включённом
    // linear-пайплайне (uniform tint - операнд multiply с linear-текстурой).
    // SetVec4 (raw) НЕ конвертит - иначе double-convert. Toggle OFF → no-op.
    void SetColor (std::string name, Fire2D::Color c) { SetVec4(std::move(name), ColorPipeline::ToRender(c)); }
    void SetMatrix(std::string name, const Mat4& m)   { SetMat4(std::move(name), m); }
    void SetBool  (std::string name, bool  v)         { SetInt (std::move(name), v ? 1 : 0); }

    // Привязать текстуру к sampler-uniform'у. Юнит — номер текстурного
    // слота (0..N); если несколько текстур конфликтуют, явно задайте разные.
    // Apply() биндит текстуру к юниту и пишет в sampler-uniform его номер.
    void SetTexture(std::string name, std::shared_ptr<Texture> tex, int unit = 0);

    // Управление multi_compile-keyword'ами. Если keyword не объявлен в
    // .shader-файле, вызов — no-op (бит не существует). Состояние
    // запоминается и применяется в Apply() через выбор variant'а.
    void EnableKeyword (std::string_view name);
    void DisableKeyword(std::string_view name);
    bool IsKeywordEnabled(std::string_view name) const;

    // Сколько pass'ов у шейдера. Для single-pass = 1.
    uint32_t PassCount() const;

    // Применить конкретный pass: биндит соответствующий pipeline + engine
    // built-ins + material UBO + текстуры. Между двумя ApplyPass'ами должен
    // идти draw-call (иначе предыдущий pass перетирается).
    void ApplyPass(uint32_t passIdx);

    // Shortcut: один pass (idx=0). Для multi-pass нужно явно вызывать
    // ApplyPass(i) с draw между ними — обычно это делает Mesh::Draw сам.
    void Apply() { ApplyPass(0); }

private:
    std::shared_ptr<Shader> m_Shader;

    // Хранилище значений — общее для UBO и legacy путей.
    std::unordered_map<std::string, float> m_Floats;
    std::unordered_map<std::string, Vec2>  m_Vec2s;
    std::unordered_map<std::string, Vec3>  m_Vec3s;
    std::unordered_map<std::string, Vec4>  m_Vec4s;
    std::unordered_map<std::string, int>   m_Ints;
    std::unordered_map<std::string, Mat4>  m_Mat4s;

    struct TextureBinding {
        std::string              uniformName;
        std::shared_ptr<Texture> texture;
        int                      unit;   // legacy: ручной slot; UBO: ресолвится из Shader::Samplers
    };
    std::vector<TextureBinding> m_Textures;

    // UBO-путь (только если Shader::UsesUbo()). Создаётся в конструкторе
    // и переиспользуется между кадрами; данные обновляются в Apply().
    std::vector<uint8_t>            m_MaterialCpuBuffer;
    std::unique_ptr<RHI::IBuffer>   m_MaterialUbo;

    // Какие multi_compile keyword'ы активны в этом Material'е. Сообщается
    // Shader::Bind() для выбора корректного variant pipeline'а.
    uint64_t                        m_KeywordMask = 0;
};

} // namespace Fire2D::Graphics
