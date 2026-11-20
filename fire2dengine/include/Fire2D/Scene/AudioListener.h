#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D {

// AudioListener - "уши" сцены (Unity AudioListener). Обычно вешается на главную
// камеру. Один активный listener (как Camera::MakeMain): каждый кадр пушит свою
// мировую позу (position + right/forward/up + velocity) в AudioEngine, откуда
// её читает спатилайзер. Нет активного listener'а -> 3D-звук непозиционирован
// (центр без затухания). Первый созданный listener активируется автоматически.
class FIRE2D_EXPORT AudioListener : public Behaviour {
public:
    // Один на объект (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = AudioListener;

    // Сделать этот listener активным (Unity-parity с Camera::MakeMain).
    void MakeActive();
    bool IsActive() const;
    static AudioListener* Active();

    void OnStart() override;
    void OnLateUpdate(float dt) override;
    void OnDisable() override;   // teardown (вкл. scene-swap): снять active + push Identity
    ~AudioListener() override;

private:
    void PushState(float dt);
    void Deactivate();

    bool       m_HasPrev = false;
    Math::Vec3 m_PrevPos{ 0.0f, 0.0f, 0.0f };
};

} // namespace Fire2D
