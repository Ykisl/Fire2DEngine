#include "Fire2D/Scene/SpringBone.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/SpringBoneCollider.h"

#include <algorithm>
#include <cmath>

using namespace Fire2D::Math;

namespace Fire2D {

namespace {

// Ломаная по точкам (x по возрастанию); вне диапазона - крайние значения.
float EvaluateCurve(const std::vector<Vec2>& curve, float x) {
    if (curve.empty()) return 1.0f;
    if (x <= curve.front().x) return curve.front().y;
    for (std::size_t i = 1; i < curve.size(); ++i) {
        const Vec2 a = curve[i - 1], b = curve[i];
        if (x <= b.x) return b.x > a.x ? a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x) : b.y;
    }
    return curve.back().y;
}

Quat WorldRotation(const GameObject* go) {
    return go ? go->transform.rotation() : Quat::Identity();
}

} // namespace

bool SpringBone::IsIgnored(const GameObject* bone) const {
    return std::any_of(ignore.begin(), ignore.end(),
                       [bone](const WeakRef<GameObject>& r) { return r == bone; });
}

void SpringBone::Collect(GameObject* bone, int parentJoint, Quat fromJoint, float distance) {
    std::vector<GameObject*> children;
    for (GameObject* c : bone->GetChildren())
        if (c && !IsIgnored(c)) children.push_back(c);

    Joint j;
    j.bone           = bone;
    j.parent         = parentJoint;
    j.restLocal      = bone->transform.localRotation;
    j.restFromParent = parentJoint >= 0 ? (fromJoint * j.restLocal).Normalized() : j.restLocal;
    j.boneDistance   = distance;
    const Vec3 pos = bone->transform.position();
    const Quat inv = bone->transform.rotation().Conjugate();
    bool driven = false;
    if (children.size() == 1) {
        const Vec3 tail = children[0]->transform.position();
        j.tailLocal = inv * (tail - pos);
        j.length    = Length(tail - pos);
        driven      = j.length > 1e-6f;
    } else if (children.empty() && LengthSq(endpoint) > 0.0f) {
        j.tailLocal = endpoint;
        j.length    = Length(endpoint);
        driven      = true;
    }

    int nextJoint = parentJoint;
    Quat nextFrom = parentJoint >= 0 ? (fromJoint * j.restLocal).Normalized() : Quat::Identity();
    if (driven) {
        m_Joints.push_back(j);
        nextJoint = int(m_Joints.size()) - 1;
        nextFrom  = Quat::Identity();
    }
    for (GameObject* c : children)
        Collect(c, nextJoint, nextFrom, distance + Length(c->transform.position() - pos));
}

void SpringBone::OnStart() {
    m_Joints.clear();
    if (gameObject) Collect(gameObject, -1, Quat::Identity(), 0.0f);
    // Положение в цепи (0 у корня .. 1 у дальнего кончика) - для кривых.
    float total = 0.0f;
    for (const Joint& j : m_Joints) total = std::max(total, j.boneDistance + j.length);
    for (Joint& j : m_Joints) {
        const float bonePos = total > 0.0f ? j.boneDistance / total : 0.0f;
        const float tailPos = total > 0.0f ? (j.boneDistance + j.length) / total : 0.0f;
        j.maxAngle = maxAngle * EvaluateCurve(maxAngleCurve, bonePos);
        j.radius   = radius * EvaluateCurve(radiusCurve, tailPos);
    }
    m_Initialized = false;
}

void SpringBone::OnLateUpdate(float dt) {
    if (m_Joints.empty()) return;
    const bool step = dt > 0.0f;
    // Параметры заданы за шаг 1/60 с - пересчёт на длину кадра.
    const float h      = std::min(dt, 0.05f);
    const float steps  = h * 60.0f;
    const float pullK  = 1.0f - std::pow(1.0f - std::clamp(pull, 0.0f, 1.0f), steps);
    const float momK   = std::pow(std::clamp(momentum, 0.0f, 1.0f), steps);
    const float stiff  = std::clamp(stiffness, 0.0f, 1.0f);
    const Vec3  g      = Normalize(gravityDirection) * (gravity * 9.81f * h * h);

    // immobile: частицы переносятся вместе с родителем цепи (перенос + поворот
    // с прошлого шага) на долю immobile - без инерции от движения тела.
    const GameObject* anchor = gameObject ? gameObject->GetParent() : nullptr;
    const Vec3 anchorPos = anchor ? anchor->transform.position() : Vec3{ 0.0f, 0.0f, 0.0f };
    const Quat anchorRot = WorldRotation(anchor);
    if (step && m_Initialized && immobile > 0.0f) {
        const Quat delta = (anchorRot * m_AnchorRotation.Conjugate()).Normalized();
        auto carry = [&](Vec3 p) {
            const Vec3 moved = anchorPos + delta * (p - m_AnchorPosition);
            return p + (moved - p) * immobile;
        };
        for (Joint& j : m_Joints) {
            j.tail     = carry(j.tail);
            j.prevTail = carry(j.prevTail);
        }
    }
    m_AnchorPosition = anchorPos;
    m_AnchorRotation = anchorRot;

    for (Joint& j : m_Joints) {
        GameObject* bone = j.bone.Get();
        if (!bone) continue;   // уничтожена отдельно - вместе с потомками (каскад)
        Transform& t = bone->transform;
        const Vec3 P = t.position();
        const Quat parentRot = WorldRotation(bone->GetParent());
        // Поза - повороты анимации (не симуляции) от начала цепи: каждое звено
        // тянется к своему направлению из анимации, изгибы не складываются.
        j.animRot = ((j.parent >= 0 ? m_Joints[j.parent].animRot : parentRot) * j.restFromParent).Normalized();
        const Vec3 restOffset = j.animRot * j.tailLocal;
        const Vec3 restTail   = P + restOffset;
        if (!m_Initialized) j.tail = j.prevTail = restTail;

        Vec3 tail = j.tail;
        if (step) {
            tail = j.tail + (j.tail - j.prevTail) * momK + g;
            tail += (restTail - tail) * pullK;
            if (stiff > 0.0f) {
                const Vec3  d      = restTail - tail;
                const float len    = Length(d);
                const float maxLen = j.length * (1.0f - stiff) * 2.0f;
                if (len > maxLen) tail += d * ((len - maxLen) / len);
            }
        }

        const Vec3 restDir = Normalize(restOffset);
        Vec3 dir = tail - P;
        dir = LengthSq(dir) < 1e-12f ? restDir : Normalize(dir);
        if (j.maxAngle < 180.0f) {
            const float limit = std::max(0.0f, j.maxAngle) * 0.0174532925f;
            const float angle = std::acos(std::clamp(Dot(dir, restDir), -1.0f, 1.0f));
            if (angle > limit) {
                const Vec3 axis = Cross(restDir, dir);
                dir = LengthSq(axis) > 1e-12f ? Quat::FromAxisAngle(Normalize(axis), limit) * restDir : restDir;
            }
        }
        tail = P + dir * j.length;
        // Выталкивание и возврат длины кости по очереди: возврат длины может
        // снова завести кончик в тело - несколько проходов.
        for (int pass = 0; pass < 4 && !colliders.empty(); ++pass) {
            bool pushed = false;
            for (const WeakRef<SpringBoneCollider>& ref : colliders)
                if (const SpringBoneCollider* c = ref.Get(); c && c->PushOut(tail, j.radius)) {
                    tail   = P + Normalize(tail - P) * j.length;
                    pushed = true;
                }
            if (!pushed) break;
        }

        if (step) {
            j.prevTail = j.tail;
            j.tail     = tail;
        }
        // Поворот кости - от текущего (уже рассчитанного) родителя: минимальный, без скрутки.
        const Quat simRot = (parentRot * j.restLocal).Normalized();
        t.SetRotation((Quat::FromToRotation(simRot * j.tailLocal, tail - P) * simRot).Normalized());
    }
    m_Initialized = true;
}

} // namespace Fire2D
