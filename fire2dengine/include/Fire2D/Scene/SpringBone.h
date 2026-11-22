#pragma once

#include "Fire2D/Core/WeakRef.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/Component.h"

#include <vector>

namespace Fire2D {

class GameObject;
class SpringBoneCollider;

// Вторичная анимация цепочки костей (уши, хвост, волосы, ленты) - модель
// PhysBone VRChat (Advanced) / DynamicBone: значения из Unity-проекта
// переносятся как есть. Компонент - на корневой кости цепи; симулируется она
// сама и её потомки: у кости с одним ребёнком кончик - этот ребёнок, у
// концевой - endpoint, кость с несколькими детьми не поворачивается
// (ветвление), её ветви качаются каждая сама.
//
// Кончик каждой кости - частица. За шаг: инерция (momentum), гравитация,
// притяжение к позе (pull) и жёсткий предел отклонения от неё (stiffness),
// предел угла, столкновения, длина кости. Поза - форма цепи из анимации,
// приложенная к уже рассчитанному родителю: цепь тянется к своей прямой
// форме целиком, изгибы звеньев не накапливаются. Параметры - за шаг 1/60 с
// (поведение не зависит от FPS).
//
//   auto* ear = avatar.FindBone("EarUp_1_L")->AddComponent<SpringBone>();
//   ear->pull = 0.209f; ear->momentum = 0.722f; ear->stiffness = 0.18f; ear->immobile = 0.65f;
//   ear->maxAngle = 180.0f; ear->maxAngleCurve = { { 0, 0.15f }, { 0.011f, 0.27f } };
class FIRE2D_EXPORT SpringBone : public Component {
public:
    float pull      = 0.2f;    // доля пути к позе за шаг (PhysBone Pull)
    float momentum  = 0.5f;    // доля скорости, сохраняемая за шаг (PhysBone Momentum / Spring)
    float stiffness = 0.2f;    // предел отклонения кончика от позы: 2 * (1 - stiffness) длины кости
    float immobile  = 0.0f;    // доля движения родителя цепи (перенос и поворот), которую
                               // частицы повторяют без инерции: 1 - цепь как приклеена
    float gravity   = 0.0f;    // в g (9.81 м/с^2) вдоль gravityDirection
    Math::Vec3 gravityDirection{ 0.0f, -1.0f, 0.0f };
    float maxAngle  = 180.0f;  // предел отклонения кости от позы, градусы; >= 180 - без предела
    float radius    = 0.0f;    // радиус частиц для коллайдеров
    // Множители maxAngle и radius по положению кости в цепи: x - 0 у корня ..
    // 1 у самой дальней кости, y - множитель; между точками - линейно. Пусто - 1.
    std::vector<Math::Vec2> maxAngleCurve, radiusCurve;
    Math::Vec3 endpoint{ 0.0f, 0.0f, 0.0f };   // кончик концевой кости, локально; ноль - концевая не качается
    // Слабые ссылки: уничтоженный коллайдер / поддерево просто перестаёт участвовать.
    std::vector<WeakRef<SpringBoneCollider>> colliders;
    std::vector<WeakRef<GameObject>>         ignore;   // поддеревья вне цепи

    // Сбросить частицы в позу анимации (телепорт, перемотка).
    void ResetSimulation() { m_Initialized = false; }

    void OnStart() override;
    void OnLateUpdate(float dt) override;

private:
    struct Joint {
        WeakRef<GameObject> bone;         // уничтоженная кость (и её потомки) не симулируется
        int         parent = -1;          // звено-предок в цепи; -1 - выше звеньев нет
        Math::Quat  restLocal;            // свой локальный поворот в покое
        Math::Quat  restFromParent;       // поворот от осей звена-предка к своим (через ветвления)
        Math::Vec3  tailLocal{ 0.0f, 0.0f, 0.0f };   // кончик в осях кости, покой
        float       length = 0.0f;
        float       boneDistance = 0.0f;  // от корня цепи вдоль костей (покой)
        float       maxAngle = 180.0f, radius = 0.0f;   // с кривыми
        Math::Vec3  tail{ 0.0f, 0.0f, 0.0f }, prevTail{ 0.0f, 0.0f, 0.0f };
        Math::Quat  animRot;              // поза кадра (рабочее)
    };

    void Collect(GameObject* bone, int parentJoint, Math::Quat fromJoint, float distance);
    bool IsIgnored(const GameObject* bone) const;

    std::vector<Joint> m_Joints;   // родители раньше детей
    bool m_Initialized = false;
    // Поза родителя цепи в прошлом шаге (для immobile).
    Math::Vec3 m_AnchorPosition{ 0.0f, 0.0f, 0.0f };
    Math::Quat m_AnchorRotation;
};

} // namespace Fire2D
