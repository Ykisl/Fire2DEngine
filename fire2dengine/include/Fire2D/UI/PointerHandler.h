#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D::UI {

// Unity-style интерфейс обработки указателя (мыши/touch). Любой Component
// может его реализовать - EventSystem найдёт через GameObject::GetComponent
// (dynamic_cast match) и будет звать по событиям.
//
// Все методы - virtual + пустые по умолчанию: имплементировать только то,
// что нужно (как IPointerClickHandler vs IPointerEnterHandler в Unity).
class FIRE2D_EXPORT IPointerHandler {
public:
    virtual ~IPointerHandler() = default;

    virtual void OnPointerEnter() {}  // курсор вошёл в rect
    virtual void OnPointerExit()  {}  // вышел
    virtual void OnPointerDown()  {}  // нажата ЛКМ внутри
    virtual void OnPointerUp()    {}  // отпущена (фаерится даже если вышли за rect - на pressTarget)
    virtual void OnPointerClick() {}  // down + up внутри одного rect'а
};

} // namespace Fire2D::UI
