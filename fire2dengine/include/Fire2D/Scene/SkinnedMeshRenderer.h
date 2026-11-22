#pragma once

#include "Fire2D/Core/WeakRef.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Scene/Renderer.h"

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace Fire2D::Graphics {
class Mesh;
class Model;
}

namespace Fire2D {

class GameObject;

// Рендерер скинированного меша (Unity SkinnedMeshRenderer): вершины следуют
// за костями - объектами сцены (bones[i] двигает вершины с весом кости i), и
// шейпкеями (SetBlendShapeWeight). Скиннинг на CPU, раз за кадр, в Dynamic-
// буфер; результат - обычный Mesh (SkinnedMesh()), его же берёт трассировка.
//
//   auto model = Assets::LoadModel("fres://Avatar");          // .fmesh со скелетом
//   auto* go   = Instantiate<GameObject>();
//   auto* smr  = go->AddComponent<SkinnedMeshRenderer>();
//   smr->SetModel(*model);                                    // меш, материалы, кости
//   smr->FindBone("Head")->transform.localRotation = Quat::Euler(0, 30, 0);
//   smr->SetBlendShapeWeight(smr->sharedMesh->GetBlendShapeIndex("Blink"), 100.0f);
//
// Вершины считаются в пространстве объекта рендерера (кости обычно его
// потомки - их создаёт SetModel), рисуются с u_Model = мир объекта, как у
// MeshRenderer. Материалы - как у MeshRenderer: materials[i] на сабмеш i,
// иначе общий material; сабмеши рисуются по очереди материала (непрозрачные,
// затем полупрозрачные), очередь рендерера - наименьшая. Меш без костей и
// шейпкеев рисуется как есть.
class FIRE2D_EXPORT SkinnedMeshRenderer : public Renderer {
public:
    std::shared_ptr<Graphics::Mesh> sharedMesh;
    std::vector<std::shared_ptr<Graphics::Material>> materials;   // по сабмешам
    // Кость i = bindpose i меша. Пусто (null или уничтоженный объект) - кость стоит в
    // позе привязки. Слабые ссылки: кость можно уничтожить отдельно от рендерера.
    std::vector<WeakRef<GameObject>> bones;
    WeakRef<GameObject>              rootBone;

    // sharedMesh + materials модели; у модели со скелетом - объекты-кости в позе
    // покоя дочерними объектами рендерера (прежние кости SetModel удаляются).
    // Возвращает первую корневую кость (null - скелета нет).
    GameObject* SetModel(const Graphics::Model& model);
    // Кость по имени объекта, null - нет.
    GameObject* FindBone(std::string_view name) const;

    // Вес шейпкея, 0..100 (Unity): 100 - полная форма, больше - с перебором.
    float GetBlendShapeWeight(int index) const;
    void  SetBlendShapeWeight(int index, float weight);
    // По имени шейпкея; false - нет такого.
    bool  SetBlendShapeWeight(std::string_view name, float weight);

    Graphics::Material* MaterialFor(uint32_t subMeshIndex) const;

    // Мир объекта рендерера (u_Model): TRS transform'а.
    Math::Mat4 LocalToWorldMatrix() const;

    // Меш в позе этого кадра (скиннинг - при первом обращении за кадр;
    // Time::FrameCount). Без костей и шейпкеев - сам sharedMesh.
    std::shared_ptr<Graphics::Mesh> SkinnedMesh() const;
    // Пересчитать сейчас, не дожидаясь нового кадра (тулы, тесты).
    void UpdateSkinnedMesh() const;

    // Мировой AABB позы кадра (Unity Renderer.bounds).
    Math::Bounds Bounds() const;
    std::optional<Math::Bounds> WorldBounds() const override { return Bounds(); }

    int  RenderQueue() const override;
    void Render(Graphics::RenderContext& ctx) override;
    void RenderShadowCaster(float renderAlpha) override;
    bool CanCastShadows() const override;
    void RenderDepthNormals(float renderAlpha) override;
    bool CanRenderDepthNormals() const override;

private:
    std::vector<std::shared_ptr<Graphics::Material>> m_ShadowCasters;   // по сабмешам
    std::vector<std::shared_ptr<Graphics::Material>> m_DepthNormals;    // по сабмешам
    bool NeedsSkinning() const;

    std::vector<float>       m_BlendShapeWeights;
    std::vector<uint32_t>    m_DrawOrder;
    std::vector<WeakRef<GameObject>> m_CreatedBones;   // кости, созданные SetModel

    // Кэш позы кадра (меняется из const-методов: это кэш, не состояние).
    mutable std::shared_ptr<Graphics::Mesh> m_Skinned;
    mutable const Graphics::Mesh*           m_SkinnedFrom = nullptr;
    mutable const void*                     m_SkinnedIndices = nullptr;
    mutable uint64_t                        m_SkinnedFrame = ~0ull;
    mutable std::vector<Graphics::VertexLit> m_Morphed, m_Output;
    mutable std::vector<Math::Mat4>          m_SkinMatrices;
};

} // namespace Fire2D
