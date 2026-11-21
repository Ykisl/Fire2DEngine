#pragma once

#include "Fire2D/Graphics/PostProcess/PostEffect.h"
#include "Fire2D/Graphics/PostProcess/PostProcessContext.h"
#include "Fire2D/Graphics/Material.h"

#include <memory>

namespace Fire2D::Graphics {

// 90% случаев post-фх: один fullscreen-pass через один Material. Блитит
// source() → destination() через материал. Game-code ставит per-frame
// uniform'ы через effect->material()->SetFloat/SetVec4/SetTexture(...).
class FIRE2D_EXPORT MaterialEffect : public PostEffect {
public:
    explicit MaterialEffect(std::shared_ptr<Material> mat)
        : m_Material(std::move(mat)) {}

    void Render(PostProcessContext& ctx) override {
        if (m_Material) ctx.BlitThrough(*m_Material);
    }

    // Без материала эффект ничего не пишет в destination() - считаем НЕактивным,
    // чтобы стек не отдал ступень ping-pong'а под no-op (иначе вернулся бы
    // непрописанный RT). Покрывает и SetMaterial(nullptr) после Add.
    bool IsActive(const VolumeStack& volumes) const override { (void)volumes; return m_Enabled && m_Material != nullptr; }

    Material*                        material()    const { return m_Material.get(); }
    const std::shared_ptr<Material>& materialPtr() const { return m_Material; }
    void SetMaterial(std::shared_ptr<Material> m)        { m_Material = std::move(m); }

private:
    std::shared_ptr<Material> m_Material;
};

} // namespace Fire2D::Graphics
