#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace Fire2D {
using namespace Math;

// ===========================================================================
// Collider attach / detach — регистрация в PhysicsWorld активной сцены
// ===========================================================================

void Collider::OnAttach() {
    if (gameObject && gameObject->GetScene()) {
        gameObject->GetScene()->GetPhysics().Register(this);
    }
}

Collider::~Collider() {
    if (gameObject && gameObject->GetScene()) {
        gameObject->GetScene()->GetPhysics().Unregister(this);
    }
}

// ===========================================================================
// Регистрация
// ===========================================================================

void PhysicsWorld::Register(Collider* c) {
    if (!c) return;
    // Защита от двойной регистрации.
    if (std::find(m_Colliders.begin(), m_Colliders.end(), c) != m_Colliders.end()) return;
    m_Colliders.push_back(c);
}

void PhysicsWorld::Unregister(Collider* c) {
    m_Colliders.erase(std::remove(m_Colliders.begin(), m_Colliders.end(), c),
                      m_Colliders.end());

    // Удалить все пары, в которых участвовал c — иначе OnTriggerExit
    // выстрелит с dangling-указателем.
    for (auto it = m_LastContacts.begin(); it != m_LastContacts.end(); ) {
        if (it->a == c || it->b == c) it = m_LastContacts.erase(it);
        else                           ++it;
    }
}

// ===========================================================================
// Narrowphase
// ===========================================================================

namespace {

bool CircleCircle(Vec2 ca, float ra, Vec2 cb, float rb) {
    const float dx = ca.x - cb.x, dy = ca.y - cb.y;
    const float rs = ra + rb;
    return dx*dx + dy*dy <= rs*rs;
}

// --- OBB / SAT helpers ------------------------------------------------------

struct OBB {
    Vec2  center;
    Vec2  halfSize;
    Vec2  axisX;   // unit-вектор, (cos,sin)
    Vec2  axisY;   // perpendicular — (-sin,cos)
};

OBB MakeOBB(const BoxCollider* b) {
    OBB o;
    o.center   = b->WorldCenter();
    o.halfSize = b->WorldHalfSize();
    const float r = b->WorldRotation();
    const float c = std::cos(r), s = std::sin(r);
    o.axisX = { c,  s };
    o.axisY = { -s, c };
    return o;
}

// Проекция OBB на ось. Возвращает (min, max) по этой оси.
void ProjectOBB(const OBB& b, Vec2 axis, float& outMin, float& outMax) {
    const float cp = b.center.x * axis.x + b.center.y * axis.y;
    const float r  = std::fabs(b.axisX.x * axis.x + b.axisX.y * axis.y) * b.halfSize.x
                   + std::fabs(b.axisY.x * axis.x + b.axisY.y * axis.y) * b.halfSize.y;
    outMin = cp - r;
    outMax = cp + r;
}

// SAT-тест двух OBB. 4 потенциальных разделяющих оси: axisX/axisY каждого.
bool OBBOBB(const OBB& a, const OBB& b) {
    const Vec2 axes[4] = { a.axisX, a.axisY, b.axisX, b.axisY };
    for (const Vec2& ax : axes) {
        float aMin, aMax, bMin, bMax;
        ProjectOBB(a, ax, aMin, aMax);
        ProjectOBB(b, ax, bMin, bMax);
        if (aMax < bMin || bMax < aMin) return false; // разделяющая ось найдена
    }
    return true;
}

// Circle vs OBB — преобразуем круг в локальный frame box'а и делаем circle-vs-AABB.
bool CircleOBB(Vec2 cc, float cr, const OBB& b) {
    const Vec2 d{ cc.x - b.center.x, cc.y - b.center.y };
    // Локальные координаты — проекции на оси box'а.
    const float lx = d.x * b.axisX.x + d.y * b.axisX.y;
    const float ly = d.x * b.axisY.x + d.y * b.axisY.y;
    // Ближайшая точка локального AABB [-halfSize, halfSize] к (lx, ly).
    float px = lx; if (px < -b.halfSize.x) px = -b.halfSize.x; else if (px > b.halfSize.x) px = b.halfSize.x;
    float py = ly; if (py < -b.halfSize.y) py = -b.halfSize.y; else if (py > b.halfSize.y) py = b.halfSize.y;
    const float dx = lx - px, dy = ly - py;
    return dx*dx + dy*dy <= cr*cr;
}

// AABB-запрос через OBB (для Tilemap::OverlapSolidTiles и Physics::OverlapBox).
// queryBox — axis-aligned rect в мире.
bool OBBRect(const OBB& b, Rect queryBox) {
    // AABB как OBB без поворота.
    OBB q;
    q.center   = queryBox.Center();
    q.halfSize = { queryBox.width * 0.5f, queryBox.height * 0.5f };
    q.axisX    = { 1.0f, 0.0f };
    q.axisY    = { 0.0f, 1.0f };
    return OBBOBB(b, q);
}

bool TestOverlap(Collider* a, Collider* b) {
    auto* ca = dynamic_cast<CircleCollider*>(a);
    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* ba = dynamic_cast<BoxCollider*>(a);
    auto* bb = dynamic_cast<BoxCollider*>(b);

    if (ca && cb) return CircleCircle(ca->WorldCenter(), ca->EffectiveRadius(),
                                       cb->WorldCenter(), cb->EffectiveRadius());
    if (ba && bb) return OBBOBB(MakeOBB(ba), MakeOBB(bb));
    if (ca && bb) return CircleOBB(ca->WorldCenter(), ca->EffectiveRadius(), MakeOBB(bb));
    if (ba && cb) return CircleOBB(cb->WorldCenter(), cb->EffectiveRadius(), MakeOBB(ba));
    return false;
}

} // namespace

// ===========================================================================
// Step — основной тик: broadphase (uniform grid) + narrowphase + события
// ===========================================================================

void PhysicsWorld::SetBroadphaseCellSize(float s) { m_Grid.SetCellSize(s); }

void PhysicsWorld::RebuildGrid() const {
    m_Bounds.clear();
    m_Bounds.reserve(m_Colliders.size());
    for (Collider* c : m_Colliders) m_Bounds.push_back(c->GetBounds());

    m_Grid.Clear();
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) {
        m_Grid.Insert(m_Colliders[i], m_Bounds[i]);
    }
}

void PhysicsWorld::Step() {
    // Почистить мёртвые объекты (могли быть помечены Destroy() но ещё не вычищены).
    for (auto it = m_Colliders.begin(); it != m_Colliders.end(); ) {
        if (!(*it)->gameObject || !(*it)->gameObject->IsAlive()) it = m_Colliders.erase(it);
        else                                                       ++it;
    }

    // Авто-тюнинг cell size раз в ~60 кадров. Делает только когда auto on.
    if (m_AutoSizeCountdown <= 0) {
        // Нужны bounds — посчитаем разово, сохраним в m_Bounds, потом
        // RebuildGrid переиспользует.
        m_Bounds.clear();
        m_Bounds.reserve(m_Colliders.size());
        for (Collider* c : m_Colliders) m_Bounds.push_back(c->GetBounds());
        m_Grid.RecomputeCellSize(m_Bounds);
        m_AutoSizeCountdown = 60;
    } else {
        --m_AutoSizeCountdown;
    }

    RebuildGrid();

    // Индекс collider* → его bounds в локальном массиве (O(1) lookup в narrowphase).
    std::unordered_map<Collider*, std::size_t> idx;
    idx.reserve(m_Colliders.size() * 2);
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) idx.emplace(m_Colliders[i], i);

    // Сначала собираем подтверждённые пересечения в snapshot, и только потом
    // диспатчим события. Без этого вызов Physics::Overlap* из OnTriggerEnter
    // ребилдит m_Grid внутри ForEachPair → invalidate iterator.
    std::vector<PairKey> contacts;
    m_Grid.ForEachPair([&](Collider* a, Collider* b) {
        auto ia = idx.find(a);
        auto ib = idx.find(b);
        if (ia == idx.end() || ib == idx.end()) return;
        if (!m_Bounds[ia->second].Intersects(m_Bounds[ib->second])) return;
        if (!TestOverlap(a, b)) return;
        contacts.push_back(MakePair(a, b));
    });

    std::set<PairKey> current;
    for (const PairKey& key : contacts) {
        current.insert(key);

        const bool isNew = !m_LastContacts.count(key);
        GameObject* goA = key.a->gameObject;
        GameObject* goB = key.b->gameObject;
        if (isNew) {
            if (goA) goA->OnTriggerEnter(key.b);
            if (goB) goB->OnTriggerEnter(key.a);
        } else {
            if (goA) goA->OnTriggerStay(key.b);
            if (goB) goB->OnTriggerStay(key.a);
        }
    }

    // Exit-события — пары, которые были в прошлом кадре, но не в текущем.
    for (const auto& k : m_LastContacts) {
        if (current.count(k)) continue;
        if (k.a->gameObject && k.a->gameObject->IsAlive())
            k.a->gameObject->OnTriggerExit(k.b);
        if (k.b->gameObject && k.b->gameObject->IsAlive())
            k.b->gameObject->OnTriggerExit(k.a);
    }

    m_LastContacts = std::move(current);
}

// ===========================================================================
// Raycast — ray vs circle / AABB
// ===========================================================================

namespace {

// Возвращает t расстояния пересечения, либо -1 если нет.
float RayCircle(Vec2 origin, Vec2 dir, Vec2 c, float r) {
    const Vec2 oc{ origin.x - c.x, origin.y - c.y };
    const float b     = oc.x*dir.x + oc.y*dir.y;
    const float cterm = oc.x*oc.x + oc.y*oc.y - r*r;
    const float disc  = b*b - cterm;
    if (disc < 0.0f) return -1.0f;
    const float sd = std::sqrt(disc);
    float t = -b - sd;
    if (t < 0.0f) t = -b + sd;
    return t;
}

// t пересечения с AABB методом слэбов; -1 если промах.
float RayAABB(Vec2 origin, Vec2 dir, Rect box) {
    float tmin = -std::numeric_limits<float>::infinity();
    float tmax =  std::numeric_limits<float>::infinity();
    const float o[2] = { origin.x, origin.y };
    const float d[2] = { dir.x,    dir.y };
    const float lo[2] = { box.Left(),   box.Bottom() };
    const float hi[2] = { box.Right(),  box.Top()    };

    for (int i = 0; i < 2; ++i) {
        if (std::fabs(d[i]) < 1e-8f) {
            if (o[i] < lo[i] || o[i] > hi[i]) return -1.0f;
        } else {
            const float inv = 1.0f / d[i];
            float t1 = (lo[i] - o[i]) * inv;
            float t2 = (hi[i] - o[i]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return -1.0f;
        }
    }
    return tmin >= 0.0f ? tmin : tmax; // если начало внутри — вернём выход
}

} // namespace

namespace {

// Hit-тест одного коллайдера против луча. Возвращает true и заполняет hit,
// если луч попал с t в [0, maxT]. dir должен быть нормализован.
bool TestRay(Collider* c, Vec2 origin, Vec2 dir, float maxT, RaycastHit& out) {
    float t = -1.0f;
    Vec2  normal{ 0, 0 };

    if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
        t = RayCircle(origin, dir, cc->WorldCenter(), cc->EffectiveRadius());
        if (t < 0.0f || t > maxT) return false;
        const Vec2 p{ origin.x + dir.x*t, origin.y + dir.y*t };
        const Vec2 n{ p.x - cc->WorldCenter().x, p.y - cc->WorldCenter().y };
        const float nl = std::sqrt(n.x*n.x + n.y*n.y);
        normal = nl > 0 ? Vec2{ n.x/nl, n.y/nl } : Vec2{ 0, 1 };
    } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
        // Ray vs OBB — преобразуем луч в локальный frame box'а, там обычный Ray-vs-AABB.
        const OBB obb = MakeOBB(bc);
        const Vec2 od{ origin.x - obb.center.x, origin.y - obb.center.y };
        const Vec2 localO{ od.x * obb.axisX.x + od.y * obb.axisX.y,
                            od.x * obb.axisY.x + od.y * obb.axisY.y };
        const Vec2 localD{ dir.x * obb.axisX.x + dir.y * obb.axisX.y,
                            dir.x * obb.axisY.x + dir.y * obb.axisY.y };
        const Rect localBox{ -obb.halfSize.x, -obb.halfSize.y,
                              obb.halfSize.x * 2.0f, obb.halfSize.y * 2.0f };
        t = RayAABB(localO, localD, localBox);
        if (t < 0.0f || t > maxT) return false;

        // Нормаль в локальных координатах, потом обратно в world.
        const Vec2 localP{ localO.x + localD.x * t, localO.y + localD.y * t };
        Vec2 localN;
        if (std::fabs(localP.x) / obb.halfSize.x > std::fabs(localP.y) / obb.halfSize.y)
            localN = { localP.x > 0 ? 1.0f : -1.0f, 0.0f };
        else
            localN = { 0.0f, localP.y > 0 ? 1.0f : -1.0f };
        // world normal = localN.x * axisX + localN.y * axisY
        normal = { localN.x * obb.axisX.x + localN.y * obb.axisY.x,
                   localN.x * obb.axisX.y + localN.y * obb.axisY.y };
    } else {
        return false;
    }

    out.collider   = c;
    out.gameObject = c->gameObject;
    out.distance   = t;
    out.point      = { origin.x + dir.x*t, origin.y + dir.y*t };
    out.normal     = normal;
    return true;
}

bool NormalizeDir(Vec2 in, Vec2& out) {
    const float l = std::sqrt(in.x*in.x + in.y*in.y);
    if (l < 1e-8f) return false;
    out = { in.x / l, in.y / l };
    return true;
}

} // namespace

RaycastHit PhysicsWorld::RaycastWhere(Vec2 origin, Vec2 direction,
                                       float maxDistance, bool hitTriggers,
                                       const ColliderPredicate& pred) const
{
    Vec2 dir;
    if (!NormalizeDir(direction, dir)) return {};

    RaycastHit best{};
    float bestT = maxDistance;

    for (Collider* c : m_Colliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;

        RaycastHit hit;
        if (TestRay(c, origin, dir, bestT, hit)) {
            best  = hit;
            bestT = hit.distance;
        }
    }

    return best;
}

std::vector<RaycastHit> PhysicsWorld::RaycastAllWhere(Vec2 origin, Vec2 direction,
                                                      float maxDistance, bool hitTriggers,
                                                      const ColliderPredicate& pred) const
{
    std::vector<RaycastHit> hits;
    Vec2 dir;
    if (!NormalizeDir(direction, dir)) return hits;

    for (Collider* c : m_Colliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;

        RaycastHit hit;
        if (TestRay(c, origin, dir, maxDistance, hit))
            hits.push_back(hit);
    }

    std::sort(hits.begin(), hits.end(),
              [](const RaycastHit& a, const RaycastHit& b) {
                  return a.distance < b.distance;
              });
    return hits;
}

RaycastHit PhysicsWorld::Raycast(Vec2 origin, Vec2 direction,
                                 float maxDistance, bool hitTriggers) const
{
    return RaycastWhere(origin, direction, maxDistance, hitTriggers, nullptr);
}

std::vector<RaycastHit> PhysicsWorld::RaycastAll(Vec2 origin, Vec2 direction,
                                                 float maxDistance, bool hitTriggers) const
{
    return RaycastAllWhere(origin, direction, maxDistance, hitTriggers, nullptr);
}

// ===========================================================================
// Overlap-запросы
// ===========================================================================

std::vector<Collider*> PhysicsWorld::OverlapCircle(Vec2 center, float radius) const {
    // Объекты могли двигаться с последнего Step — пересобираем grid под
    // актуальные позиции. Cost = старого O(N) проходку; win — когда query rect
    // покрывает малую часть мира, narrowphase запускается только по candidates.
    RebuildGrid();
    const Rect queryAABB{ center.x - radius, center.y - radius,
                           radius * 2.0f,     radius * 2.0f };
    std::vector<Collider*> candidates;
    m_Grid.Query(queryAABB, candidates);

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
            if (CircleCircle(center, radius, cc->WorldCenter(), cc->EffectiveRadius()))
                result.push_back(c);
        } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
            if (CircleOBB(center, radius, MakeOBB(bc)))
                result.push_back(c);
        }
    }
    return result;
}

std::vector<Collider*> PhysicsWorld::OverlapBox(Vec2 center, Vec2 size) const {
    RebuildGrid();
    const Rect queryBox{ center.x - size.x*0.5f, center.y - size.y*0.5f, size.x, size.y };

    std::vector<Collider*> candidates;
    m_Grid.Query(queryBox, candidates);

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
            // Query — AABB, поэтому обычный CircleAABB годится.
            float px = cc->WorldCenter().x;
            if (px < queryBox.Left())  px = queryBox.Left();
            else if (px > queryBox.Right()) px = queryBox.Right();
            float py = cc->WorldCenter().y;
            if (py < queryBox.Bottom()) py = queryBox.Bottom();
            else if (py > queryBox.Top()) py = queryBox.Top();
            const float dx = cc->WorldCenter().x - px, dy = cc->WorldCenter().y - py;
            const float r  = cc->EffectiveRadius();
            if (dx*dx + dy*dy <= r*r) result.push_back(c);
        } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
            if (OBBRect(MakeOBB(bc), queryBox))
                result.push_back(c);
        }
    }
    return result;
}

// ===========================================================================
// Глобальный доступ
// ===========================================================================

namespace {
    PhysicsWorld* s_Current = nullptr;
}

namespace Physics {

PhysicsWorld* Current()                       { return s_Current; }
void           SetCurrent(PhysicsWorld* world) { s_Current = world; }

RaycastHit Raycast(Vec2 origin, Vec2 direction, float maxDistance, bool hitTriggers) {
    return s_Current ? s_Current->Raycast(origin, direction, maxDistance, hitTriggers)
                     : RaycastHit{};
}

std::vector<RaycastHit> RaycastAll(Vec2 origin, Vec2 direction,
                                    float maxDistance, bool hitTriggers) {
    return s_Current ? s_Current->RaycastAll(origin, direction, maxDistance, hitTriggers)
                     : std::vector<RaycastHit>{};
}

std::vector<Collider*> OverlapCircle(Vec2 center, float radius) {
    return s_Current ? s_Current->OverlapCircle(center, radius) : std::vector<Collider*>{};
}

std::vector<Collider*> OverlapBox(Vec2 center, Vec2 size) {
    return s_Current ? s_Current->OverlapBox(center, size) : std::vector<Collider*>{};
}

} // namespace Physics

} // namespace Fire2D
