#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D {

// Общий контракт world-space трансформации.
//
// Реализуется как обычным Transform на GameObject'е, так и RectTransform
// для UI. Позволяет писать код, который работает с любой системой координат
// (мировой Sprite или UI-канвас).
//
// Hierarchy (parent/child) НЕ часть этого интерфейса — она живёт на уровне
// GameObject. RectTransform лазит в GameObject::GetParent()->GetComponent<RectTransform>()
// чтобы найти свой "родительский rect".
class FIRE2D_EXPORT ITransform {
public:
    virtual ~ITransform() = default;

    virtual Math::Vec2 position() const = 0;
    virtual float      rotation() const = 0;
    virtual Math::Vec2 scale()    const = 0;

    virtual void SetPosition(Math::Vec2 world) = 0;
    virtual void SetRotation(float world)      = 0;

    // Размер в world-units. Для обычного Transform смысла не имеет — { 0, 0 }.
    // Для RectTransform — текущий размер прямоугольника после resolve anchors.
    virtual Math::Vec2 size() const { return { 0.0f, 0.0f }; }
};

} // namespace Fire2D
