#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

class Camera;

// Реестр активных камер (зеркало RendererManager). Камеры регистрируются на
// Camera::OnAttach (+ SetActive-cascade через OnHierarchyActivityChanged), так
// что Render::RenderPipeline перечисляет Active() вместо per-frame
// FindComponentsOfType<Camera>()-скана по всем GameObject'ам. Тот же lazy-null +
// Compact() контракт. Pipeline зовёт Compact() в начале RenderTargetCameras.
//
// Порядок: Register = push_back. Камеры, созданные один раз - в instantiate-
// порядке (как прежний скан). Камера, прошедшая SetActive(false)->(true),
// ре-регистрируется в ХВОСТ - для multi-target сцен это меняет порядок
// заполнения target-RT (документированный v1-нюанс; см. CameraManager-тест).
class FIRE2D_EXPORT CameraManager : public ComponentList<Camera> {
public:
    const std::vector<Camera*>& Active() const { return m_Active; }
};

} // namespace Fire2D
