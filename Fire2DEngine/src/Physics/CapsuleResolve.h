#pragma once

// ResolveCapsuleMove - generic kinematic resolve-loop для vertical capsule.
// Internal (не в include/). Используется Tilemap::MoveCapsule и
// PhysicsWorld::SweepCapsule (Sweep.cpp).

#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Contact.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::detail {

// ---------------------------------------------------------------------------
// ResolveCapsuleMove - generic kinematic resolve-loop для vertical capsule
// поверх contact-провайдера. Используется Tilemap::MoveCapsule (контакты от
// tile grid'а) и PhysicsWorld::SweepCapsule (контакты от всех colliders).
//
// CollectFn: int(Vec2 pos, Contact* out, int maxOut) - контакты капсулы
// в позиции pos. Convention narrowphase: normal a→b (ОТ капсулы), pen > 0.
//
// Семантика (отлажена численно, см. Tilemap::MoveCapsule история):
//   - Effective halfHeight = max(halfHeight, radius): капсула короче своего
//     радиуса ведёт себя как капсула-круг (Unity semantics).
//   - Sub-stepping: |delta| нарезается на шаги <= 0.9*radius (до 8) -
//     защита от push-through тонких стен на высокой скорости.
//   - Axis-separated: X-фаза (move + resolve) → Y-фаза. Флаги phase-scoped:
//     hitX только из X-фазы, grounded/ceiling/hitY только из Y-фазы (иначе
//     X-graze угла mid-jump выставлял grounded и убивал прыжок).
//   - Floor-вертикализация: steep-Y contact (|ny| >= cos45°) push'ится чисто
//     вертикально. Для corner contacts - ТОЧНАЯ вертикальная сепарация
//     (sqrt(r² - dx²) по corner-точке), не линеаризация depth/|ny| (она
//     over-push'ила до 41% радиуса при landing на край).
//   - hitX = push почти чисто горизонтальный (|px| >= 0.95) - face contact
//     любого sub-shape (и body, и cap). Диагональные exposed-corner contacts
//     не считаются стеной (corner climb не зануляет velocity.x).
//   - Jam-detection: push противоположный предыдущему (dot < -0.9) = тело
//     зажато (тоннель уже капсулы) - фаза прекращается без вибрации.
//   - Ground probe: если Y-фаза не дала grounded при delta.y <= 0, проверка
//     контакта на probe-окне вниз - стоящее на полу тело остаётся grounded
//     даже при нулевой пенетрации (Unity isGrounded parity).
// ---------------------------------------------------------------------------

struct CapsuleMoveResult {
    Math::Vec2 position    { 0.0f, 0.0f };
    Math::Vec2 normal      { 0.0f, 0.0f };  // primary (deepest) contact, surface→body
    Math::Vec2 floorNormal { 0.0f, 1.0f };  // нормаль опоры (surface→body, ДО
                                            // вертикализации). Валидна при grounded.
    bool hit      = false;
    bool hitX     = false;
    bool hitY     = false;
    bool grounded = false;
    bool ceiling  = false;
};

// groundSnap > 0 включает floor snap (Godot floor_snap_length): если после
// Y-фазы тело не grounded при нисходящем delta, пробуем "прилипнуть" к полу
// в пределах snap-дистанции вниз (спуск по склону без отрыва/дрожи grounded).
// Если пола в пределах snap нет (сошли с обрыва) - позиция не меняется.
// Caller включает только когда тело БЫЛО на полу (иначе прыжки липли бы
// к платформам при пролёте).
//
// floorNy - cos-порог "это пол" (классификация contact normal'а): контакты
// с push-up Y-компонентой >= floorNy вертикализуются + дают grounded;
// круче - raw diagonal push, тело сползает (no grounded, no verticalize).
// Caller'ы конвертируют maxFloorAngle (рад) с anti-флап допуском в угловом
// пространстве: Clamp(cos(angle + 0.01f), 0.05f, 0.999f). Параметры без
// default'ов намеренно - оба значения policy-решения публичного API.
template<typename CollectFn>
CapsuleMoveResult ResolveCapsuleMove(Math::Vec2 center, float radius, float halfHeight,
                                      Math::Vec2 delta, CollectFn&& collect,
                                      float groundSnap,
                                      float floorNy)
{
    using Math::Vec2;
    constexpr float kEps     = Math::GeometryEpsilon;
    const float kFloorNy = floorNy;
    constexpr int   kMaxContacts = 32;
    constexpr int   kMaxIters    = 4;
    constexpr int   kMaxSubsteps = 8;

    CapsuleMoveResult r;
    r.position = center;

    const float effHH     = (halfHeight > radius) ? halfHeight : radius;
    const float bodyHalfY = effHH - radius;

    float bestPen = 0.0f;

    // Одна итерация резолва. axis: 0 = X-фаза, 1 = Y-фаза (флаги phase-scoped).
    // floorOnly - режим snap-пробы: учитываются ТОЛЬКО контакты, дающие
    // чисто вертикальный push вверх (пол). Snap - строго вертикальная
    // операция (Godot floor_snap): в snap-окне может лежать вертикальная
    // грань (стык Low|45), которой реальное тело не касалось - её боковой
    // push телепортировал ходока на 0.9R вперёд за кадр.
    Vec2 lastPush { 0.0f, 0.0f };
    bool jammed = false;
    auto resolveOnce = [&](int axis, bool floorOnly = false) -> bool {
        Contact contacts[kMaxContacts];
        const int n = collect(r.position, contacts, kMaxContacts);
        int   bestIdx = -1;
        float topPen  = kEps;
        for (int i = 0; i < n; ++i) {
            if (contacts[i].penetration <= topPen) continue;
            if (floorOnly) {
                // Пол: push вверх, либо axis-pure (0,1), либо steep-Y
                // с контактом ниже центра (вертикализуемый).
                const float px = -contacts[i].normal.x;
                const float py = -contacts[i].normal.y;
                const bool pureUp  = py > 0.0f && std::fabs(px) <= kEps;
                const bool steepUp = py >= kFloorNy &&
                                     contacts[i].point.y <= r.position.y + kEps;
                if (!pureUp && !steepUp) continue;
            }
            topPen  = contacts[i].penetration;
            bestIdx = i;
        }
        if (bestIdx < 0) return false;

        const Contact& ct = contacts[bestIdx];
        float pushX = -ct.normal.x;
        float pushY = -ct.normal.y;
        float depth = ct.penetration;
        // Raw normal до вертикализации - настоящая нормаль поверхности
        // (для floorNormal: game-код наклоняет спрайт, проецирует velocity).
        const float rawX = pushX;
        const float rawY = pushY;

        // Floor / ceiling вертикализация. Вертикальная дистанция сепарации
        // оценивается ДВУМЯ способами и берётся min - каждая оценка точна
        // для своего типа контакта, и обе - верхние границы для чужого:
        //   exact  = sqrt(r² - dx²) - dyc по corner-точке: точна для CORNER
        //     contact (фиксированная точка); для plane-контакта over-push'ит
        //     (точка контакта скользит по плоскости).
        //   linear = depth/|ny|: точна для PLANE contact (поверхность склона,
        //     face); для глубокого corner over-push'ит (до 41% радиуса при
        //     landing на край уступа).
        // min недотолкнёт в худшем случае - следующая итерация дотолкает.
        // Гейт по стороне контакта: floor-контакт обязан быть НИЖЕ центра
        // капсулы, ceiling - ВЫШЕ. Floor-grade normal с точкой у ГОЛОВЫ
        // (graze поверхности склона головой с открытой стороны) - не пол:
        // без гейта он вертикализовался вверх и ставил grounded телу,
        // висящему в воздухе под плавающим склоном.
        const bool sideOk = (pushY >= 0.0f)
            ? (ct.point.y <= r.position.y + kEps)
            : (ct.point.y >= r.position.y - kEps);
        if (std::fabs(pushY) >= kFloorNy && std::fabs(pushX) > kEps && sideOk) {
            const bool floor = pushY > 0.0f;
            const float linear = depth / std::fabs(pushY);
            float best = linear;
            // Реконструкция cap-центра, контактировавшего с corner-точкой.
            const float capCy = r.position.y + (floor ? -bodyHalfY : bodyHalfY);
            const float dxc   = r.position.x - ct.point.x;
            const float underSq = radius * radius - dxc * dxc;
            if (underSq > kEps * kEps) {
                const float targetDyc = std::sqrt(underSq);
                const float curDyc    = floor ? (capCy - ct.point.y)
                                              : (ct.point.y - capCy);
                const float exact = targetDyc - curDyc;
                if (exact > 0.0f && exact < best) best = exact;
            }
            depth = best;
            pushX = 0.0f;
            pushY = floor ? 1.0f : -1.0f;
        }

        // Jam-detection: push противоположен предыдущему - тело зажато между
        // двумя поверхностями (тоннель/pinch уже капсулы). Прекращаем фазу
        // и помечаем jam - substep-цикл откатит продвижение целиком.
        if (lastPush.x * pushX + lastPush.y * pushY < -0.9f) {
            jammed = true;
            return false;
        }
        lastPush = { pushX, pushY };

        r.position.x += pushX * depth;
        r.position.y += pushY * depth;
        r.hit = true;

        if (ct.penetration > bestPen) {
            bestPen  = ct.penetration;
            r.normal = { pushX, pushY };
        }

        if (axis == 0) {
            // X-фаза: только wall-флаг, и только для face-grade горизонтального
            // push'а (диагональный exposed corner = corner climb, не стена).
            if (std::fabs(pushX) >= 0.95f) r.hitX = true;
        } else {
            // Флаги тоже только при правильной стороне контакта (graze
            // головы об склон не делает тело grounded).
            if (pushY >= kFloorNy && sideOk) {
                r.grounded    = true;
                r.hitY        = true;
                r.floorNormal = { rawX, rawY };
            } else if (pushY <= -kFloorNy && sideOk) {
                r.ceiling = true;
                r.hitY    = true;
            }
        }
        return true;
    };

    // Sub-stepping против tunneling'а: шаг <= 0.9*radius.
    const float deltaLen = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    int nSub = 1;
    if (deltaLen > radius * 0.9f && radius > kEps) {
        nSub = (int)std::ceil(deltaLen / (radius * 0.9f));
        if (nSub > kMaxSubsteps) nSub = kMaxSubsteps;
    }
    const Vec2 subDelta { delta.x / (float)nSub, delta.y / (float)nSub };

    for (int s = 0; s < nSub; ++s) {
        const Vec2 posBeforeSub = r.position;
        jammed = false;
        // X phase
        r.position.x += subDelta.x;
        lastPush = { 0.0f, 0.0f };
        for (int i = 0; i < kMaxIters; ++i) {
            if (!resolveOnce(0)) break;
        }
        // Y phase
        const float yBefore = r.position.y;
        r.position.y += subDelta.y;
        lastPush = { 0.0f, 0.0f };
        for (int i = 0; i < kMaxIters; ++i) {
            if (!resolveOnce(1)) break;
        }
        // Jam (pinch): тело зажато противоположными push'ами (сужающийся
        // клин свод+пол, тоннель/шахта уже капсулы). Откат ВСЕГО substep'а
        // + hitX: раньше X-продвижение не откатывалось - ходок вдавливался
        // в pinch на шаг за кадр, пока накопленная пенетрация не
        // выщёлкивала его СКВОЗЬ геометрию (out of the world).
        if (jammed) {
            r.position = posBeforeSub;
            r.hit  = true;
            r.hitX = true;
            break;
        }
        // Wedged support: спуск ПОЛНОСТЬЮ заблокирован контактами (позиция
        // вернулась к до-deltaY уровню) = тело опёрто, даже если ни один
        // контакт не floor-grade. V-яма из двух too-steep склонов: без
        // этого тело вечно стояло без grounded - неубегаемая яма (прыжок
        // невозможен) + velocity game-кода расходилась до tunneling'а.
        // Достижимо ТОЛЬКО push'ами: без контактов позиция остаётся ниже.
        if (!r.grounded && subDelta.y < -kEps &&
            r.position.y >= yBefore - kEps) {
            r.grounded    = true;
            r.hitY        = true;
            r.floorNormal = { 0.0f, 1.0f };   // net-опора вертикальна
        }
    }

    // Ground probe: стоящее тело (delta вниз или ноль) с нулевой пенетрацией
    // после идеального resolve всё равно grounded - проверка узкого окна вниз.
    // Контакт обязан быть НИЖЕ центра (graze головы - не пол).
    // ВАЖНО: probe идёт ДО snap'а - тело, уже стоящее на поверхности
    // (pen суб-epsilon), не должно snap'аться: телепорт на snap-глубину
    // может найти ДРУГУЮ, более низкую опору (rect-на-плато при стойке
    // cap-на-углу) и warp'нуть тело вниз с grounded=true.
    auto probeGround = [&]() {
        const float probe = std::max(0.005f, radius * 0.05f);
        Contact contacts[kMaxContacts];
        const int n = collect({ r.position.x, r.position.y - probe },
                              contacts, kMaxContacts);
        // Max-pen выбор (как resolveOnce): первый-попавшийся брал marginal
        // контакт пола у подножия склона (порядок обхода тайлов), и
        // floorNormal врала (0,1) телу, реально стоящему на склоне.
        int   bestIdx = -1;
        float topPen  = kEps;
        for (int i = 0; i < n; ++i) {
            if (-contacts[i].normal.y >= kFloorNy &&
                contacts[i].penetration > topPen &&
                contacts[i].point.y <= r.position.y + kEps) {
                topPen  = contacts[i].penetration;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0) {
            r.grounded    = true;
            r.floorNormal = { -contacts[bestIdx].normal.x,
                              -contacts[bestIdx].normal.y };
        } else {
            // Wedged-пара: два too-steep контакта с ПРОТИВОПОЛОЖНЫМИ
            // X-push'ами ниже центра = опора (V-яма круче лимита).
            // Без этого кадры delta.y==0 (после зануления vel game-кодом)
            // флапали grounded 1/0: Y-фазное wedged-правило требует спуска.
            bool pushL = false, pushR = false;
            for (int i = 0; i < n; ++i) {
                if (contacts[i].penetration <= kEps) continue;
                if (contacts[i].point.y > r.position.y + kEps) continue;
                if (-contacts[i].normal.y <= kEps) continue;   // push не вверх
                const float px = -contacts[i].normal.x;
                if (px >  kEps) pushR = true;
                if (px < -kEps) pushL = true;
            }
            if (pushL && pushR) {
                r.grounded    = true;
                r.floorNormal = { 0.0f, 1.0f };
            }
        }
    };
    if (!r.grounded && delta.y <= 0.0f) probeGround();

    // Floor snap: тело сошло с поверхности (спуск по склону: движение
    // горизонтальное, поверхность ушла вниз) - телепорт вниз на snap +
    // floorOnly Y-resolve поднимет на поверхность (контакты-не-полы в
    // snap-окне игнорируются - снап строго вертикальный). Если пола не
    // нашлось (обрыв) - откат ВСЕГО результата (не только позиции: пробные
    // контакты иначе протекали бы в hit/hitY/ceiling/normal).
    if (groundSnap > 0.0f && !r.grounded && delta.y <= 0.0f) {
        const CapsuleMoveResult savedR   = r;
        const float             savedPen = bestPen;
        r.position.y -= groundSnap;
        lastPush = { 0.0f, 0.0f };
        for (int i = 0; i < kMaxIters; ++i) {
            if (!resolveOnce(1, /*floorOnly=*/true)) break;
        }
        // Валидация: floorOnly игнорирует не-полы, поэтому конвергенция
        // могла "встать" внутрь углового/бокового контакта (стык со
        // спуском 0.5: подъём по поверхности упирает cap в exposed-угол).
        // Остаточная пенетрация выше slop'а = места для тела тут нет -
        // откат, тело честно падает до настоящей опоры.
        if (r.grounded) {
            constexpr float kSnapSlop = 0.05f;
            Contact contacts[kMaxContacts];
            const int n = collect(r.position, contacts, kMaxContacts);
            for (int i = 0; i < n; ++i) {
                if (contacts[i].penetration > kSnapSlop) { r.grounded = false; break; }
            }
        }
        if (!r.grounded) { r = savedR; bestPen = savedPen; }
    }

    return r;
}

} // namespace Fire2D::detail
