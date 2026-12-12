#pragma once

#include "Renderer.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Sprite.h"

#include <memory>
#include <utility>

namespace Fire2D::Graphics { class Material; struct Sprite; }

namespace Fire2D {
using namespace Math;

// Компонент-рендерер спрайта. Аналог SpriteRenderer в Unity.
// sprite == nullptr или sprite->texture == nullptr - объект не рисуется.
class FIRE2D_EXPORT SpriteRenderer : public Renderer {
public:
    std::shared_ptr<Sprite> sprite;
    Color color = Color::White();

    // Unity-style flipX/flipY: меняют UV при отрисовке, не модифицируя ассет.
    bool flipX = false;
    bool flipY = false;

    // Размер quad'а в мировых единицах до масштаба Transform.
    Vec2 size = { 1.0f, 1.0f };

    // material наследуется от Renderer. null → встроенный Sprite-шейдер.
    // Движок сам задаёт _MainTex из sprite->texture при каждой отрисовке.

    // Post-fx occluder: спрайт исключается из fullscreen post-эффекта.
    bool excludeFromPostFx = false;
    // Per-pixel occluder mask для встроенного Sprite-шейдера.
    bool occluderAlphaTest = false;

    // 0 = настоящая world-space 3D-геометрия; >0 = screen-space fake divide
    // для поворотов X/Y под ортографической камерой.
    float perspectiveStrength = 0.0f;

    void SetSprite(std::shared_ptr<Sprite> value) { sprite = std::move(value); }
    void SetSprite(const Sprite& value) { sprite = std::make_shared<Sprite>(value); }

    // Создаёт отдельный Sprite для процедурной или загруженной напрямую текстуры.
    void SetTexture(std::shared_ptr<Graphics::Texture> value) {
        if (!value) {
            sprite.reset();
            return;
        }
        auto next = std::make_shared<Sprite>();
        next->texture = std::move(value);
        next->pixelSize = {
            static_cast<float>(next->texture->Width()),
            static_cast<float>(next->texture->Height()),
        };
        sprite = std::move(next);
    }

    void Render(Graphics::RenderContext& ctx) override;
    std::optional<Math::Bounds> WorldBounds() const override;

    // Projected sprite geometry uses the same BL, BR, TR, TL vertices as SpriteBatch.
    // Returns false if the renderer has no drawable sprite.
    bool WorldCorners(Math::Vec3 (&corners)[4]) const;

private:
    Graphics::Sprite MakeSprite(float alpha) const;
};

} // namespace Fire2D
