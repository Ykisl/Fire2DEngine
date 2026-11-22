#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/HDRColor.h"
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

// Material - шейдер + кэш uniform'ов + (в будущем) текстуры и
// render state. Несколько мешей могут шарить один Material (тогда они
// рисуются одним «краской» - одинаковый шейдер и одинаковые значения).
//
// Порядок в Apply():
//   1. Shader::Bind() - уже подтягивает engine-built-ins (u_ViewProj и т.п.).
//   2. Накатываются кэшированные пользовательские uniform'ы.
// Поэтому пользовательские значения могут переопределить built-in'ы, если
// имя совпадает (что обычно не нужно - built-ins специально именуются u_*).
class FIRE2D_EXPORT Material {
public:
    explicit Material(std::shared_ptr<Shader> shader);

    Shader*                 GetShader() const    { return m_Shader.get(); }
    std::shared_ptr<Shader> GetShaderPtr() const { return m_Shader; }

    // Сеттеры uniform'ов - значения сохраняются и применяются на Apply().
    // Повторный вызов по тому же имени перезаписывает.
    void SetFloat (std::string name, float v)        { m_Floats[std::move(name)] = v; }
    void SetVec2  (std::string name, Vec2  v)        { m_Vec2s [std::move(name)] = v; }
    void SetVec3  (std::string name, Vec3  v)        { m_Vec3s [std::move(name)] = v; }
    void SetVec4  (std::string name, Vec4  v)        { m_Vec4s [std::move(name)] = v; }
    void SetMat4  (std::string name, const Mat4& m)  { m_Mat4s [std::move(name)] = m; }

    // Удобные алиасы для семантически выделенных типов.
    // Color имеет implicit-конверт в Vec4 (RGBA), Matrix = Mat4.
    // Семантический color-setter: линеаризует в render-space при включённом
    // linear-пайплайне (uniform tint - операнд multiply с linear-текстурой).
    // SetVec4 (raw) НЕ конвертит - иначе double-convert. Toggle OFF → no-op.
    void SetColor (std::string name, Fire2D::Color c) { SetVec4(std::move(name), ColorPipeline::ToRender(c)); }
    // HDR-цвет (эмиссия ярче 1): ToRender(color) * 2^intensity.
    void SetColor (std::string name, const Fire2D::HDRColor& c) { SetVec4(std::move(name), c.ToRender()); }
    void SetMatrix(std::string name, const Mat4& m)   { SetMat4(std::move(name), m); }

    // Чтение значений (Unity Material.GetFloat / GetColor / GetTexture): то, что
    // задано сеттерами, иначе дефолт property шейдера. Нет такого - fallback / null.
    // Цвета - как хранятся (render-space после SetColor).
    bool  HasFloat(const std::string& name) const { return m_Floats.count(name) != 0; }
    bool  HasVec4 (const std::string& name) const { return m_Vec4s.count(name) != 0; }
    float GetFloat(const std::string& name, float fallback = 0.0f) const {
        auto it = m_Floats.find(name);
        return it != m_Floats.end() ? it->second : fallback;
    }
    Vec4  GetVec4(const std::string& name, Vec4 fallback = { 0, 0, 0, 0 }) const {
        auto it = m_Vec4s.find(name);
        return it != m_Vec4s.end() ? it->second : fallback;
    }
    std::shared_ptr<Texture> GetTexture(const std::string& name) const;

    // Привязать текстуру к sampler-uniform'у. Юнит - номер текстурного
    // слота (0..N); если несколько текстур конфликтуют, явно задайте разные.
    // Apply() биндит текстуру к юниту и пишет в sampler-uniform его номер.
    void SetTexture(std::string name, std::shared_ptr<Texture> tex, int unit = 0);

    // Управление multi_compile-keyword'ами. Если keyword не объявлен в
    // .shader-файле, вызов - no-op (бит не существует). Состояние
    // запоминается и применяется в Apply() через выбор variant'а.
    void EnableKeyword (std::string_view name);
    void DisableKeyword(std::string_view name);
    bool IsKeywordEnabled(std::string_view name) const;

    // Post-fx occluder-флаг (render-state метаданные, НЕ uniform/reflection/
    // texture - нулевой UBO-эффект). Если true, Mesh::Draw оборачивает draw
    // этого материала per-draw stencil-write override'ом (occluder-бит) - так
    // кастом-меш с собственным шейдером/vertex-layout'ом исключается из post-
    // эффекта без правки его шейдера. Идиома (раз на setup): tileMat->SetPostFxOccluder(true).
    // NB: метит ВСЮ растеризованную площадь меша (fixed-function, без alpha-
    // теста) - для непрозрачной геометрии.
    void SetPostFxOccluder(bool v) { m_PostFxOccluder = v; }
    bool IsPostFxOccluder() const  { return m_PostFxOccluder; }

    // Refraction / scene-color grab (Unity GrabPass / _CameraOpaqueTexture). Если
    // true - движок снимает scene-color после opaque-прохода в `_SceneColor` и
    // биндит его этому материалу (для рефракции/отражения). Принудительно гоняет
    // сцену через offscreen-RT (как post-fx). Opt-in: ставь ТОЛЬКО на refraction/
    // water-материалах (иначе лишний RT round-trip). Чистый bool, не UBO/reflection.
    // v1: путь SpriteRenderer.material (grab триггерится скан-ом SpriteRenderer'ов
    // и биндится в SpriteBatch). Mesh::Draw-материалы grab пока НЕ получают.
    void SetGrabsSceneColor(bool v) { m_GrabsSceneColor = v; }
    bool GrabsSceneColor() const    { return m_GrabsSceneColor; }

    // Unity-style render queue. Scene::Render партиционирует объекты по
    // renderQueue: <2500 = Opaque (front-to-back, ztest+zwrite), >=2500 =
    // Transparent (back-to-front, ztest-only).
    //
    // Дефолт -1 = "БРАТЬ ИЗ ШЕЙДЕРА" (Unity material.renderQueue=-1): RenderQueue()
    // возвращает queue из `tags { "Queue" = ... }` шейдера (Sprite/Line/SDF =
    // Transparent, Mesh/Standard = Geometry, нет тега → Geometry). Явный
    // SetRenderQueue(q>=0) перебивает на инстанс; SetRenderQueue(-1) - вернуть к
    // шейдеру. Геометрия без material (legacy/Tilemap fallback) - см. Renderer.
    void SetRenderQueue(int q) { m_RenderQueue = q; }
    int  RenderQueue() const {
        return m_RenderQueue >= 0 ? m_RenderQueue
                                  : (m_Shader ? m_Shader->RenderQueue() : 2000);
    }

    // Сколько pass'ов у шейдера. Для single-pass = 1.
    uint32_t PassCount() const;
    // Pass рисуется обычной отрисовкой объекта (LightMode Forward / без тега).
    // ShadowCaster / DepthNormals рисуют только проходы движка.
    bool IsForwardPass(uint32_t passIdx) const { return !m_Shader || m_Shader->IsForwardPass(passIdx); }
    // Первый pass с этим LightMode; -1 - нет (движок берёт встроенный).
    int FindPass(ShaderLightMode mode) const { return m_Shader ? m_Shader->FindPass(mode) : -1; }

    // Применить конкретный pass: биндит соответствующий pipeline + engine
    // built-ins + material UBO + текстуры. Между двумя ApplyPass'ами должен
    // идти draw-call (иначе предыдущий pass перетирается).
    void ApplyPass(uint32_t passIdx);
    // То же + дополнительные keyword-биты поверх своих (движковые варианты на
    // один draw: DrawMeshInstanced включает INSTANCING_ON, не трогая материал).
    void ApplyPass(uint32_t passIdx, uint64_t extraKeywordMask);

    // Shortcut: первый Forward-pass. Для multi-pass нужно явно вызывать
    // ApplyPass(i) с draw между ними - обычно это делает Mesh::Draw сам.
    void Apply() {
        const int p = FindPass(ShaderLightMode::Forward);
        ApplyPass(p >= 0 ? uint32_t(p) : 0u);
    }

private:
    std::shared_ptr<Shader> m_Shader;

    // Хранилище значений property → MaterialConstants UBO (по offset из reflection).
    std::unordered_map<std::string, float> m_Floats;
    std::unordered_map<std::string, Vec2>  m_Vec2s;
    std::unordered_map<std::string, Vec3>  m_Vec3s;
    std::unordered_map<std::string, Vec4>  m_Vec4s;
    std::unordered_map<std::string, Mat4>  m_Mat4s;

    struct TextureBinding {
        std::string              uniformName;
        std::shared_ptr<Texture> texture;
        int                      unit;   // вестигиальный: slot ресолвится из Shader::Samplers (reflection)
        // Значение по умолчанию из properties (не задано SetTexture): глобальная
        // текстура с тем же именем (SetGlobalTexture; движок ведёт _CameraDepthTexture,
        // _SceneColor) его перекрывает.
        bool                     isDefault = false;
    };
    std::vector<TextureBinding> m_Textures;

    // MaterialConstants UBO. Создаётся в конструкторе
    // и переиспользуется между кадрами; данные обновляются в Apply().
    std::vector<uint8_t>            m_MaterialCpuBuffer;
    std::unique_ptr<RHI::IBuffer>   m_MaterialUbo;

    // Какие multi_compile keyword'ы активны в этом Material'е. Сообщается
    // Shader::Bind() для выбора корректного variant pipeline'а.
    uint64_t                        m_KeywordMask = 0;

    // Post-fx occluder render-state метка (см. SetPostFxOccluder). Чистый bool,
    // не участвует в UBO/reflection - читается только Mesh::Draw.
    bool                            m_PostFxOccluder = false;

    // Scene-color grab opt-in (см. SetGrabsSceneColor). Чистый bool - читается
    // ТОЛЬКО Scene::NeedsSceneColorGrab() (pre-Render скан Application'а) для
    // решения "снимать ли scene-color". НЕ влияет на renderQueue-партиционирование.
    bool                            m_GrabsSceneColor = false;

    // Unity-style render queue override (см. SetRenderQueue/RenderQueue).
    // -1 = "из шейдера" (Unity material.renderQueue=-1 дефолт); >=0 = явный
    // override на инстанс. Чистое int-поле, не участвует в UBO.
    int                             m_RenderQueue = -1;
};

} // namespace Fire2D::Graphics
