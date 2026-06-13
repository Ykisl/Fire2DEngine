#include "Fire2D/Tilemap/Tilemap.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Physics/CapsuleResolve.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Fire2D {
using namespace Math;

Tilemap::Tilemap(std::shared_ptr<Tileset> ts) : tileset(std::move(ts)) {}

// --- Chunk access ----------------------------------------------------------

const Tilemap::Chunk* Tilemap::GetChunk(int cx, int cy) const {
    auto it = m_Chunks.find(ChunkCoord{ cx, cy });
    return it == m_Chunks.end() ? nullptr : &it->second;
}

Tilemap::Chunk& Tilemap::GetOrCreateChunk(int cx, int cy) {
    return m_Chunks[ChunkCoord{ cx, cy }];
}

// --- Tile access -----------------------------------------------------------

TileId Tilemap::GetTile(int x, int y) const {
    int cx, cy, lx, ly;
    SplitCoord(x, cx, lx);
    SplitCoord(y, cy, ly);
    const Chunk* ch = GetChunk(cx, cy);
    if (!ch) return 0;
    return ch->tiles[ly * kChunkSize + lx];
}

void Tilemap::SetTile(int x, int y, TileId id) {
    int cx, cy, lx, ly;
    SplitCoord(x, cx, lx);
    SplitCoord(y, cy, ly);
    Chunk& ch = GetOrCreateChunk(cx, cy);
    TileId& slot = ch.tiles[ly * kChunkSize + lx];
    if (slot == 0 && id != 0) ++ch.filledCount;
    else if (slot != 0 && id == 0) --ch.filledCount;
    slot = id;
}

const TileDef* Tilemap::DefAt(int x, int y) const {
    if (!tileset) return nullptr;
    TileId id = GetTile(x, y);
    return id == 0 ? nullptr : tileset->Get(id);
}

bool Tilemap::IsSolid(int x, int y) const {
    const TileDef* d = DefAt(x, y);
    return d && d->solid;
}

// --- Coordinate conversion -------------------------------------------------

Vec2 Tilemap::GridToWorld(int x, int y) const {
    const float ts = tileset ? tileset->tileSize : 1.0f;
    const Vec2 origin = transform.position();
    return { origin.x + (x + 0.5f) * ts, origin.y + (y + 0.5f) * ts };
}

void Tilemap::WorldToGrid(Vec2 world, int& outX, int& outY) const {
    const float ts = tileset ? tileset->tileSize : 1.0f;
    const Vec2 origin = transform.position();
    outX = static_cast<int>(std::floor((world.x - origin.x) / ts));
    outY = static_cast<int>(std::floor((world.y - origin.y) / ts));
}

// --- Queries ---------------------------------------------------------------

Tilemap::MoveResult Tilemap::MoveAABB(Vec2 center, Vec2 halfSize, Vec2 delta) const {
    MoveResult r;
    r.position = center;
    if (!tileset) {
        r.position.x += delta.x;
        r.position.y += delta.y;
        return r;
    }

    const float hx      = halfSize.x;
    const float hy      = halfSize.y;
    const float ts_half = tileset->tileSize * 0.5f;
    constexpr float EPS = GeometryEpsilon;

    // --- X phase --------------------------------------------------------
    r.position.x += delta.x;
    {
        const Rect aabb{ r.position.x - hx, r.position.y - hy, hx * 2.0f, hy * 2.0f };
        auto hits = OverlapSolidTiles(aabb);
        for (auto [tx, ty] : hits) {
            const Vec2 tc = GridToWorld(tx, ty);
            const float dx = r.position.x - tc.x;
            const float dy = r.position.y - tc.y;
            const float ox = (hx + ts_half) - std::fabs(dx);
            const float oy = (hy + ts_half) - std::fabs(dy);
            if (ox <= EPS || oy <= EPS) continue;     // edge-touch — не резолвим
            r.position.x += (dx < 0 ? -ox : ox);
            r.hitX = true;
        }
    }

    // --- Y phase --------------------------------------------------------
    r.position.y += delta.y;
    {
        const Rect aabb{ r.position.x - hx, r.position.y - hy, hx * 2.0f, hy * 2.0f };
        auto hits = OverlapSolidTiles(aabb);
        for (auto [tx, ty] : hits) {
            const Vec2 tc = GridToWorld(tx, ty);
            const float dx = r.position.x - tc.x;
            const float dy = r.position.y - tc.y;
            const float ox = (hx + ts_half) - std::fabs(dx);
            const float oy = (hy + ts_half) - std::fabs(dy);
            if (ox <= EPS || oy <= EPS) continue;
            // dy > 0 — игрок ВЫШЕ центра тайла → падает сверху, толкаем вверх.
            // dy < 0 — игрок НИЖЕ центра тайла → ударился головой, толкаем вниз.
            if (dy > 0) { r.position.y += oy; r.grounded = true; }
            else        { r.position.y -= oy; r.ceiling  = true; }
            r.hitY = true;
        }
    }

    return r;
}

// --- Contact generation ------------------------------------------------------
//
// Анти-jitter меры в генераторах (без них шейп дрожит и сползает - проверено
// численно):
//
// a) Internal-edge filtering (Box2D "ghost collisions"). Corner contact
//    легален только если угол "exposed". Если за гранью угла сидит соседний
//    solid тайл - поверхность там непрерывна, и честный corner normal дал бы
//    фантомный диагональный push на ровном полу/стене. Фильтр: solid сосед
//    через X-грань → контакт превращается в вертикальный face contact; через
//    Y-грань → горизонтальный; оба → контакт пропускается (face contacts
//    придут от самих соседей).
//
// b) Surface-aware фильтр вертикальных граней против slope-соседей: грань
//    box-тайла, примыкающая к склону, закрыта соседской solid-областью НИЖЕ
//    высоты склона на стыке. Без этого тело, поднимающееся по склону к
//    плато, ловило бы side-face contact от плато ("стена на вершине склона")
//    и стопорилось. Для box-соседа фильтр эквивалентен старому IsSolid
//    (вся грань закрыта).
//
// c) Deep embedding (центр cap'а внутри тайла - shape switch налету, спавн в
//    стене). Контакт к ближайшей грани, ЗА КОТОРОЙ НЕТ соседнего solid тайла
//    (push в закрытую грань бессмыслен - давал пинг-понг между соседями +
//    проваливание). Приоритет UP при равенстве.
//
// d) Slope-тайлы (TileShape::Slope*): контакт против наклонной поверхности -
//    half-plane (X-clamped к тайлу) с plane normal. Края сегмента: corner
//    contacts только если поверхность НЕ продолжается соседом (включая
//    диагонального соседа на нижней/верхней границе - подножие/вершина).
//    Floor-вертикализация в resolve сделает стояние на склоне стабильным.
//
// Floor-вертикализация (steep-Y contact → push чисто вверх) НЕ здесь - это
// resolve-политика, живёт в caller'ах (MoveCapsule / PhysicsWorld::SweepCapsule).

namespace {

// Геометрия наклонной поверхности slope-тайла в world.
struct SlopeGeom {
    Vec2  p0, p1;    // концы поверхности: p0 = левый край тайла, p1 = правый
    Vec2  n;         // unit plane normal (направлена вверх, наружу solid)
    Vec2  d;         // unit direction p0→p1
    float len;       // длина сегмента
};

SlopeGeom MakeSlopeGeom(Vec2 tc, float tsz, TileShape shape) {
    float hL, hR;
    TileShape_SurfaceHeights(shape, hL, hR);
    const float halfT  = tsz * 0.5f;
    const float left   = tc.x - halfT;
    const float right  = tc.x + halfT;
    const float bottom = tc.y - halfT;
    SlopeGeom g;
    g.p0 = { left,  bottom + hL * tsz };
    g.p1 = { right, bottom + hR * tsz };
    Vec2 dir{ g.p1.x - g.p0.x, g.p1.y - g.p0.y };
    g.len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    g.d   = { dir.x / g.len, dir.y / g.len };
    g.n   = { -g.d.y, g.d.x };   // perp CCW: для слоупов всегда вверх
    return g;
}

// Solid-область тайла как выпуклый CCW-полигон (box = квадрат, slope =
// клин 3-4 вершины). Для raycast'а.
int BuildTileSolidVerts(Vec2 tc, float tsz, TileShape shape, Vec2* out) {
    float hL, hR;
    TileShape_SurfaceHeights(shape, hL, hR);
    const float half = tsz * 0.5f;
    const float L = tc.x - half, R = tc.x + half, B = tc.y - half;
    constexpr float EPS = GeometryEpsilon;
    int n = 0;
    out[n++] = { L, B };
    out[n++] = { R, B };
    if (hR > EPS) out[n++] = { R, B + hR * tsz };
    if (hL > EPS) out[n++] = { L, B + hL * tsz };
    return n;
}

// Ray vs выпуклый CCW-полигон: min positive t по ВХОДНЫМ edge-пересечениям.
// Возвращает t (или -1 если мимо/дальше maxT); outN - outward нормаль
// edge'а попадания (для CCW Y-up: правый перпендикуляр направления edge'а).
//
// Только front-facing edges (dot(n, dir) < 0): луч может только ВХОДИТЬ в
// solid. Back-face фильтр заодно решает старт ровно на поверхности (проба
// вверх от стоящего на склоне тела не ловит ложный t=0 от своей же грани).
//
// При равных t (луч точно через вершину - два edge'а) выигрывает кандидат,
// совпадающий с preferN (нормаль грани, через которую DDA вошёл в клетку):
// без подсказки 45°-луч в угол стены отдавал normal закопанной нижней
// грани вместо лицевой. Без preferN - сильнее противонаправленный лучу.
float RayConvex(Vec2 origin, Vec2 dir, const Vec2* v, int n, float maxT,
                Vec2& outN, const Vec2* preferN = nullptr) {
    float bestT = -1.0f;
    constexpr float kTieEps = 1e-6f;
    auto score = [&](Vec2 cn) {
        float s = -(cn.x * dir.x + cn.y * dir.y);          // больше = лучше
        if (preferN && cn.x * preferN->x + cn.y * preferN->y > 0.9f) s += 10.0f;
        return s;
    };
    for (int i = 0; i < n; ++i) {
        const Vec2 v0 = v[i];
        const Vec2 v1 = v[(i + 1) % n];
        const Vec2 e{ v1.x - v0.x, v1.y - v0.y };
        const float det = dir.x * (-e.y) - dir.y * (-e.x);
        if (std::fabs(det) < 1e-8f) continue;   // параллельно edge'у
        const float len = std::sqrt(e.x * e.x + e.y * e.y);
        if (len <= 1e-8f) continue;
        const Vec2 cn{ e.y / len, -e.x / len };
        if (cn.x * dir.x + cn.y * dir.y >= 0.0f) continue;  // back-facing
        const float invDet = 1.0f / det;
        const float rx = v0.x - origin.x;
        const float ry = v0.y - origin.y;
        const float t = (rx * (-e.y) - ry * (-e.x)) * invDet;
        const float s = (dir.x * ry - dir.y * rx) * invDet;
        if (t < 0.0f || t > maxT) continue;
        if (s < 0.0f || s > 1.0f) continue;
        if (bestT < 0.0f || t < bestT - kTieEps) {
            bestT = t;
            outN  = cn;
        } else if (t <= bestT + kTieEps && score(cn) > score(outN)) {
            bestT = std::min(bestT, t);
            outN  = cn;
        }
    }
    return bestT;
}

} // namespace

// Высота solid-поверхности соседнего тайла на ОБЩЕЙ вертикальной грани
// (world Y). side = сторона тайла (tx,ty), за которой сосед: +1 = справа.
// Не-solid сосед → -FLT_MAX (грань полностью открыта). Box-сосед → его top
// (грань полностью закрыта). Slope-сосед → высота его поверхности на стыке.
float Tilemap::NeighborSurfaceY(int tx, int ty, int side) const {
    const TileDef* d = DefAt(tx + side, ty);
    if (!d || !d->solid) return -FLT_MAX;
    float hL, hR;
    TileShape_SurfaceHeights(d->shape, hL, hR);
    // Сосед справа (side=+1) граничит своим ЛЕВЫМ краем; слева - правым.
    const float h = (side > 0) ? hL : hR;
    const float tsz = tileset ? tileset->tileSize : 1.0f;
    const Vec2 nc = GridToWorld(tx + side, ty);
    return (nc.y - tsz * 0.5f) + h * tsz;
}

bool Tilemap::NeighborCoversYFace(int tx, int ty, int sy) const {
    const TileDef* d = DefAt(tx, ty + sy);
    if (!d || !d->solid) return false;
    // Сосед сверху: его нижний край - full-width solid у ЛЮБОЙ формы.
    if (sy > 0) return true;
    // Сосед снизу: склон касается грани только точкой вершины - открыто.
    return !TileShape_IsSlope(d->shape);
}

bool Tilemap::SlopeEndCovered(int tx, int ty, int side, float endY, float hEnd) const {
    constexpr float EPS = GeometryEpsilon;
    const float nsy = NeighborSurfaceY(tx, ty, side);
    if (nsy > endY + EPS) return true;          // конец закопан под соседом
    if (nsy >= endY - EPS) {
        // Стык на одной высоте: покрыт если сосед продолжает flat/вверх.
        // Спускающийся прочь склон (пик ▲) оставляет вершину exposed -
        // ни один из сегментов не покрывает точку, corner contact обязан
        // прийти отсюда.
        const TileDef* nb = DefAt(tx + side, ty);
        if (nb && TileShape_IsSlope(nb->shape)) {
            float nhL, nhR;
            TileShape_SurfaceHeights(nb->shape, nhL, nhR);
            const float hNear = (side > 0) ? nhL : nhR;
            const float hFar  = (side > 0) ? nhR : nhL;
            return hFar >= hNear - EPS;
        }
        return true;                            // box top - flat continuation
    }
    // Диагональные продолжения: подножие (hEnd=0) продолжается полом
    // снизу-сбоку - но только если поверхность диагонального соседа
    // ДОХОДИТ до угла (его ближняя грань высотой 1; склон, спускающийся
    // прочь, оставляет угол exposed). Вершина (hEnd=1) - стеной
    // сверху-сбоку: низ ЛЮБОГО solid'а full-width, высота не нужна.
    if (hEnd <= EPS) {
        const TileDef* dnb = DefAt(tx + side, ty - 1);
        if (dnb && dnb->solid) {
            float dhL, dhR;
            TileShape_SurfaceHeights(dnb->shape, dhL, dhR);
            const float dhNear = (side > 0) ? dhL : dhR;
            if (dhNear >= 1.0f - EPS) return true;
        }
    }
    if (hEnd >= 1.0f - EPS && IsSolid(tx + side, ty + 1)) return true;
    return false;
}

int Tilemap::CollectAABBContacts(Vec2 center, Vec2 halfSize,
                                  Contact* out, int maxOut) const {
    if (!tileset || maxOut <= 0) return 0;
    const float ts_half = tileset->tileSize * 0.5f;
    constexpr float EPS = GeometryEpsilon;

    const Rect aabb{ center.x - halfSize.x, center.y - halfSize.y,
                     halfSize.x * 2.0f, halfSize.y * 2.0f };
    const float tsz = tileset->tileSize;
    int n = 0;
    for (auto [tx, ty] : OverlapSolidTiles(aabb)) {
        if (n >= maxOut) break;
        const Vec2 tc = GridToWorld(tx, ty);

        // --- Slope-тайл: ОДИН контакт по минимальной оси -------------------
        // Оси-кандидаты: вертикальный "пол" (pen = глубина деепест-угла под
        // поверхностью), вертикальные грани (стены, height-aware фильтр) и
        // bottom-грань (потолок). Минимальная пенетрация = настоящий MTV:
        // подъём по склону выбирает floor (диагональная нормаль душила бы
        // X-фазу axis-separated резолвера - "мягкая стена"), упор в заднюю
        // грань - wall (раньше тело молча телепортировалось на вершину:
        // floor-pen в высоту обрыва была единственным контактом), подлёт
        // снизу под плавающий склон - ceiling. v1: склоны <= 45°.
        const TileDef* def = DefAt(tx, ty);
        if (def && TileShape_IsSlope(def->shape)) {
            const SlopeGeom g = MakeSlopeGeom(tc, tsz, def->shape);
            const float tileLeft   = tc.x - ts_half;
            const float tileRight  = tc.x + ts_half;
            const float tileBottom = tc.y - ts_half;
            // X-overlap с тайлом (за пределами тайла - территория соседа).
            if (center.x + halfSize.x <= tileLeft + EPS ||
                center.x - halfSize.x >= tileRight - EPS) continue;
            float hL, hR;
            TileShape_SurfaceHeights(def->shape, hL, hR);

            // (1) Floor-ось: деепест угол по plane-нормали, X-clamped в тайл.
            Vec2 corner{ center.x - (g.n.x >= 0 ? halfSize.x : -halfSize.x),
                         center.y - halfSize.y };
            corner.x = Clamp(corner.x, tileLeft, tileRight);
            const float slopeK = (g.p1.y - g.p0.y) / (g.p1.x - g.p0.x);
            const float surfY  = g.p0.y + (corner.x - g.p0.x) * slopeK;
            const float vpen   = surfY - corner.y;
            if (vpen <= EPS) continue;   // целиком над поверхностью - мимо
            float   bestPen = vpen;
            Vec2    bestN   { 0.0f, -1.0f };          // a→b: вниз к тайлу
            Vec2    bestPt  { corner.x, surfY };

            const float dx = center.x - tc.x;
            const float dy = center.y - tc.y;

            // (2) Вертикальные грани (высота hSide; exposed выше соседской
            // поверхности на стыке). hSide == 0 (подножие) - грань
            // вырождается в угол, но горизонтальная сепарация в эту сторону
            // всё равно валидна для клина: без неё миллиметровый graze
            // носика в воздухе давал вертикальный телепорт по floor-оси
            // (vpen меряет от низа тела далеко под тайлом). Гейт "низ тела
            // ниже faceTop" для hSide=0 пропускает только straddle угла.
            for (int side = -1; side <= 1; side += 2) {
                const float hSide = (side < 0) ? hL : hR;
                if ((dx >= 0.0f) != (side > 0)) continue;  // тело не с той стороны
                const float faceTop = tileBottom + hSide * tsz;
                if (center.y - halfSize.y >= faceTop - EPS) continue;  // выше грани
                if (NeighborSurfaceY(tx, ty, side) >= faceTop - EPS) continue;
                const float pen_x = (halfSize.x + ts_half) - std::fabs(dx);
                if (pen_x <= EPS || pen_x >= bestPen) continue;
                bestPen = pen_x;
                bestN   = { (float)-side, 0.0f };
                bestPt  = { (side > 0) ? tileRight : tileLeft,
                            Clamp(center.y, tileBottom, faceTop) };
            }

            // (3) Bottom-грань (потолок) - тело снизу, грань открыта.
            if (dy < 0.0f && !NeighborCoversYFace(tx, ty, -1)) {
                const float pen_y = (halfSize.y + ts_half) - std::fabs(dy);
                if (pen_y > EPS && pen_y < bestPen) {
                    bestPen = pen_y;
                    bestN   = { 0.0f, 1.0f };
                    bestPt  = { Clamp(center.x, tileLeft, tileRight), tileBottom };
                }
            }

            Contact& ct = out[n++];
            ct.a = nullptr; ct.b = nullptr;
            ct.normal      = bestN;
            ct.penetration = bestPen;
            ct.point       = bestPt;
            continue;
        }

        const float dx = center.x - tc.x;
        const float dy = center.y - tc.y;
        const float pen_x = (halfSize.x + ts_half) - std::fabs(dx);
        const float pen_y = (halfSize.y + ts_half) - std::fabs(dy);
        if (pen_x <= EPS || pen_y <= EPS) continue;   // edge-touch

        // MTV по меньшей оси + neighbor-фильтр: грань закрыта соседом -
        // берём другую ось; обе закрыты - контакт полностью internal, skip.
        // X-грань: surface-aware (slope-сосед закрывает только НИЖЕ своей
        // поверхности на стыке; box-сосед - всю грань).
        const int sx = (dx >= 0.0f) ? 1 : -1;   // сторона шейпа от тайла по X
        const int sy = (dy >= 0.0f) ? 1 : -1;
        const float cpY   = Clamp(center.y, tc.y - ts_half, tc.y + ts_half);
        const bool openX = cpY > NeighborSurfaceY(tx, ty, sx) + EPS;
        const bool openY = !NeighborCoversYFace(tx, ty, sy);

        bool useX = pen_x <= pen_y;
        if ( useX && !openX && openY) useX = false;
        if (!useX && !openY && openX) useX = true;
        if (!openX && !openY) continue;

        Contact& ct = out[n++];
        ct.a = nullptr;
        ct.b = nullptr;
        if (useX) {
            ct.penetration = pen_x;
            // normal a→b: от шейпа К тайлу = против стороны sx.
            ct.normal = { (float)-sx, 0.0f };
            ct.point  = { tc.x + (float)sx * ts_half, cpY };
        } else {
            ct.penetration = pen_y;
            ct.normal = { 0.0f, (float)-sy };
            ct.point  = { Clamp(center.x, tc.x - ts_half, tc.x + ts_half),
                          tc.y + (float)sy * ts_half };
        }
    }
    return n;
}

int Tilemap::CollectCapsuleContacts(Vec2 center, float radius, float halfHeight,
                                     Contact* out, int maxOut) const {
    if (!tileset || maxOut <= 0) return 0;
    const float ts_half = tileset->tileSize * 0.5f;
    constexpr float EPS = GeometryEpsilon;
    // Effective halfHeight: капсула короче своего радиуса ведёт себя как
    // капсула-круг радиуса radius (Unity semantics). Иначе query-AABB был бы
    // короче реальных cap-кругов - контакты пропускались бы (тело проседает
    // и резко выщёлкивается).
    const float effHH = (halfHeight > radius) ? halfHeight : radius;
    // body rect = вертикальная серединная часть capsule (без caps).
    const float bodyHalfY = effHH - radius;
    // Вырожденная капсула (круг): caps совпадают - второй проход cap-циклов
    // эмитил byte-идентичные дубликаты контактов (съедал бюджет caller'а).
    const int capMax = (bodyHalfY > EPS) ? 1 : -1;
    // Cap-contact порог в ЛИНЕЙНЫХ единицах: dist < radius - EPS. Сравнение
    // dist_sq >= rad_sq - EPS было бы порогом в КВАДРАТНЫХ единицах - при
    // мелких радиусах (< 0.01) полностью отключало контакты.
    const float rThresh   = radius - EPS;
    const float rThreshSq = (rThresh > 0.0f) ? rThresh * rThresh : 0.0f;

    const Rect aabb{ center.x - radius, center.y - effHH,
                     radius * 2.0f, effHH * 2.0f };
    const float tsz = tileset->tileSize;
    int n = 0;
    for (auto [tx, ty] : OverlapSolidTiles(aabb)) {
        const Vec2 tc = GridToWorld(tx, ty);
        const TileDef* def = DefAt(tx, ty);

        // --- Slope-тайл -----------------------------------------------------
        // Solid-область = клин { tileLeft<=x<=tileRight, tileBottom<=y<=surf(x) }.
        // Каждый генератор обязан мерить пенетрацию против ОГРАНИЧЕННОГО клина:
        // unbounded half-plane pen для тела сбоку/снизу от тайла давал фантомы
        // больше radius, которые всегда выигрывали max-pen selection в resolve
        // и катапультировали тело на вершину (вместо стены/потолка).
        if (def && TileShape_IsSlope(def->shape)) {
            const SlopeGeom g = MakeSlopeGeom(tc, tsz, def->shape);
            const float tileLeft   = tc.x - ts_half;
            const float tileRight  = tc.x + ts_half;
            const float tileBottom = tc.y - ts_half;
            float hL, hR;
            TileShape_SurfaceHeights(def->shape, hL, hR);
            const bool bottomOpen = !NeighborCoversYFace(tx, ty, -1);

            // Caps vs наклонная поверхность (сегмент p0..p1).
            for (int capSign = -1; capSign <= capMax && n < maxOut; capSign += 2) {
                const Vec2 C{ center.x, center.y + (float)capSign * bodyHalfY };
                const float t = (C.x - g.p0.x) * g.d.x + (C.y - g.p0.y) * g.d.y;

                if (t < 0.0f || t > g.len) {
                    // Край сегмента. Corner contact только если конец
                    // exposed: сосед не продолжает поверхность (по высоте
                    // на стыке; пик двух склонов - exposed).
                    const bool leftEnd = (t < 0.0f);
                    const int  sxe = leftEnd ? -1 : 1;
                    const float hE = leftEnd ? hL : hR;
                    const Vec2 PE = leftEnd ? g.p0 : g.p1;
                    if (SlopeEndCovered(tx, ty, sxe, PE.y, hE)) continue;

                    const float dxc = C.x - PE.x;
                    const float dyc = C.y - PE.y;
                    const float dist_sq = dxc * dxc + dyc * dyc;
                    if (rThreshSq <= 0.0f || dist_sq >= rThreshSq) continue;
                    const float dist = std::sqrt(dist_sq);
                    Contact& ct = out[n++];
                    ct.a = nullptr; ct.b = nullptr;
                    if (dist > EPS) {
                        ct.normal = { -dxc / dist, -dyc / dist };
                    } else {
                        ct.normal = { -g.n.x, -g.n.y };
                    }
                    ct.penetration = radius - dist;
                    ct.point       = PE;
                } else {
                    // Surface contact: signed distance до плоскости склона.
                    // sd < 0 (центр под плоскостью, анти-tunnel push наверх)
                    // легален ТОЛЬКО когда центр реально внутри клина: X в
                    // тайле и Y не ниже дна. Без гейта тело сбоку/снизу
                    // ловило pen > radius от продолженной плоскости.
                    const float sd = (C.x - g.p0.x) * g.n.x + (C.y - g.p0.y) * g.n.y;
                    if (sd >= rThresh) continue;
                    if (sd < 0.0f &&
                        (C.x < tileLeft  - EPS || C.x > tileRight + EPS ||
                         C.y < tileBottom - EPS)) continue;
                    Contact& ct = out[n++];
                    ct.a = nullptr; ct.b = nullptr;
                    ct.normal      = { -g.n.x, -g.n.y };
                    ct.penetration = radius - sd;
                    ct.point       = { C.x - g.n.x * sd, C.y - g.n.y * sd };
                }
            }

            // Body rect vs slope plane. Контакт легален только когда:
            //   а) деепест-угол rect'а лежит ВНУТРИ тайла по обеим осям
            //      (угол за пределами = rect висит над плато у вершины,
            //      plane-pen там фантомна), и
            //   б) plane-pen - МИНИМАЛЬНАЯ ось сепарации: rect, вошедший
            //      через side/bottom грань, имеет меньшую осевую пенетрацию
            //      там (X-overlap 0.05 при plane-pen 0.2 у полублока High -
            //      вертикализация плана поднимала тело НАД гранью вместо
            //      wall-stop'а); такие случаи обслуживают face-генераторы.
            if (bodyHalfY > EPS && n < maxOut) {
                const Vec2 corner{ center.x - (g.n.x >= 0 ? radius : -radius),
                                   center.y - (g.n.y >= 0 ? bodyHalfY : -bodyHalfY) };
                if (corner.x >= tileLeft   - EPS && corner.x <= tileRight + EPS &&
                    corner.y >= tileBottom - EPS && corner.y <= tileBottom + tsz + EPS) {
                    const float surfProj = g.p0.x * g.n.x + g.p0.y * g.n.y;
                    const float pen = surfProj - (corner.x * g.n.x + corner.y * g.n.y);
                    const float penX = (radius + ts_half) - std::fabs(center.x - tc.x);
                    const float penB = (bodyHalfY + ts_half) - std::fabs(center.y - tc.y);
                    if (pen > EPS && pen <= penX + EPS && pen <= penB + EPS) {
                        Contact& ct = out[n++];
                        ct.a = nullptr; ct.b = nullptr;
                        ct.normal      = { -g.n.x, -g.n.y };
                        ct.penetration = pen;
                        ct.point = corner;
                    }
                }
            }

            // Вертикальные грани (обе стороны, высота hSide). Exposed-часть
            // грани - выше поверхности соседа на стыке (height-aware: сосед-
            // склон закрывает грань лишь до своей высоты; раньше ЛЮБОЙ solid
            // сосед гасил всю грань - дыра в пол-тайла на стыке Low|45 и
            // прохождение сквозь low-side грань standalone High-полублока).
            for (int side = -1; side <= 1 && n < maxOut; side += 2) {
                const float hSide = (side < 0) ? hL : hR;
                if (hSide <= EPS) {
                    // Подножие (нулевая грань): клин остаётся - "носик".
                    // Тонкий носик может проткнуть СЕРЕДИНУ капсулы: caps
                    // выше/ниже угла, body-rect plane-контакт за гейтами,
                    // боковой грани нет - тело проходило насквозь без
                    // единого контакта. Если rect straddl'ит угол по Y -
                    // горизонтальное выталкивание наружу.
                    if (bodyHalfY > EPS && n < maxOut &&
                        !SlopeEndCovered(tx, ty, side, tileBottom, 0.0f) &&
                        center.y - bodyHalfY < tileBottom - EPS &&
                        center.y + bodyHalfY > tileBottom + EPS) {
                        const float footX = (side > 0) ? tileRight : tileLeft;
                        const float pen = (side < 0)
                            ? (center.x + radius) - footX
                            : footX - (center.x - radius);
                        if (pen > EPS) {
                            Contact& ct = out[n++];
                            ct.a = nullptr; ct.b = nullptr;
                            ct.normal      = { (side > 0) ? -1.0f : 1.0f, 0.0f };
                            ct.penetration = pen;
                            ct.point       = { footX, tileBottom };
                        }
                    }
                    continue;
                }
                const float faceX   = (side > 0) ? tileRight : tileLeft;
                const float faceTop = tileBottom + hSide * tsz;
                const float nsy     = NeighborSurfaceY(tx, ty, side);
                if (nsy >= faceTop - EPS) continue;          // закрыта целиком
                const float faceBottom = std::max(tileBottom, nsy);
                for (int capSign = -1; capSign <= capMax && n < maxOut; capSign += 2) {
                    const float capCy = center.y + (float)capSign * bodyHalfY;
                    // Тело снаружи от грани (со стороны соседа).
                    const float dxc = center.x - faceX;
                    if ((side > 0) != (dxc > 0.0f)) continue;
                    const float qy = Clamp(capCy, faceBottom, faceTop);
                    if (qy == capCy) {
                        // Перпендикулярный face contact.
                        const float adx = std::fabs(dxc);
                        if (adx >= rThresh) continue;
                        Contact& ct = out[n++];
                        ct.a = nullptr; ct.b = nullptr;
                        ct.normal      = { (side > 0) ? -1.0f : 1.0f, 0.0f };
                        ct.penetration = radius - adx;
                        ct.point       = { faceX, qy };
                    } else if (capCy < faceBottom && faceBottom <= tileBottom + EPS &&
                               bottomOpen) {
                        // Нижний угол грани (реальный угол тайла, дно
                        // открыто) - radial corner contact. Без него
                        // диагональный подлёт снизу-сбоку клипался в угол.
                        const float dyc = capCy - tileBottom;
                        const float dsq = dxc * dxc + dyc * dyc;
                        if (rThreshSq <= 0.0f || dsq >= rThreshSq) continue;
                        const float dist = std::sqrt(dsq);
                        if (dist <= EPS) continue;
                        Contact& ct = out[n++];
                        ct.a = nullptr; ct.b = nullptr;
                        ct.normal      = { -dxc / dist, -dyc / dist };
                        ct.penetration = radius - dist;
                        ct.point       = { faceX, tileBottom };
                    }
                    // Выше faceTop - вершина поверхности, corner-end
                    // surface-ветки отвечает за неё.
                }
            }

            // Bottom грань (exposed - плавающий склон; сосед-склон снизу
            // касается лишь вершиной - грань открыта).
            if (bottomOpen && n < maxOut) {
                for (int capSign = -1; capSign <= capMax && n < maxOut; capSign += 2) {
                    const float capCy = center.y + (float)capSign * bodyHalfY;
                    if (capCy >= tileBottom) continue;   // тело не снизу
                    const float qx = Clamp(center.x, tileLeft, tileRight);
                    if (qx != center.x) continue;        // угол - side-face ветка
                    const float ady = tileBottom - capCy;
                    if (ady >= rThresh) continue;
                    Contact& ct = out[n++];
                    ct.a = nullptr; ct.b = nullptr;
                    ct.normal      = { 0.0f, 1.0f };     // a→b: вверх к тайлу
                    ct.penetration = radius - ady;
                    ct.point       = { qx, tileBottom };
                }
            }
            continue;   // slope обработан - box-ветки не нужны
        }

        // 1. Body rect contact - axis-aligned MTV по меньшей оси.
        // X-грань - surface-aware: закрыта slope-соседом ниже его поверхности
        // на стыке (иначе "стена на вершине склона" стопорила бы подъём).
        if (bodyHalfY > EPS && n < maxOut) {
            const float dx = center.x - tc.x;
            const float dy = center.y - tc.y;
            const float pen_x = (radius    + ts_half) - std::fabs(dx);
            const float pen_y = (bodyHalfY + ts_half) - std::fabs(dy);
            if (pen_x > EPS && pen_y > EPS) {
                const int sx = (dx >= 0.0f) ? 1 : -1;
                const int sy = (dy >= 0.0f) ? 1 : -1;
                const float cpY = Clamp(center.y, tc.y - ts_half, tc.y + ts_half);
                const bool openX = cpY > NeighborSurfaceY(tx, ty, sx) + EPS;
                const bool openY = !NeighborCoversYFace(tx, ty, sy);

                bool useX = pen_x <= pen_y;
                if ( useX && !openX && openY) useX = false;
                if (!useX && !openY && openX) useX = true;

                if (openX || openY) {
                    Contact& ct = out[n++];
                    ct.a = nullptr; ct.b = nullptr;
                    if (useX) {
                        ct.penetration = pen_x;
                        ct.normal = { (float)-sx, 0.0f };
                        ct.point  = { tc.x + (float)sx * ts_half, cpY };
                    } else {
                        ct.penetration = pen_y;
                        ct.normal = { 0.0f, (float)-sy };
                        ct.point  = { Clamp(center.x, tc.x - ts_half, tc.x + ts_half),
                                      tc.y + (float)sy * ts_half };
                    }
                }
            }
        }

        // 2-3. Cap circles (top: capSign=+1, bottom: capSign=-1)
        for (int capSign = -1; capSign <= capMax && n < maxOut; capSign += 2) {
            const float capCy = center.y + (float)capSign * bodyHalfY;
            const float qx = std::max(tc.x - ts_half,
                                      std::min(center.x, tc.x + ts_half));
            const float qy = std::max(tc.y - ts_half,
                                      std::min(capCy,     tc.y + ts_half));
            const float dxc = center.x - qx;
            const float dyc = capCy    - qy;
            const float dist_sq = dxc * dxc + dyc * dyc;
            if (rThreshSq <= 0.0f || dist_sq >= rThreshSq) continue;

            float nx, ny, depth;
            const float dist = std::sqrt(dist_sq);
            if (dist > EPS) {
                depth = radius - dist;
                nx = dxc / dist;
                ny = dyc / dist;

                // --- Internal-edge filter ---------------------------------
                const bool onXFace = std::fabs(std::fabs(qx - tc.x) - ts_half) < EPS;
                const bool onYFace = std::fabs(std::fabs(qy - tc.y) - ts_half) < EPS;
                if (onXFace && onYFace && std::fabs(nx) > EPS && std::fabs(ny) > EPS) {
                    // Corner = closest point на ОБЕИХ гранях (и X, и Y).
                    // X-покрытие угла - height-aware: сосед закрывает угол
                    // только если его поверхность на стыке доходит до qy
                    // (raw IsSolid считал угол internal при соседе-склоне
                    // с низким краем - тело беззвучно тонуло в угол).
                    const int sideX = (qx > tc.x) ? 1 : -1;
                    const int sideY = (qy > tc.y) ? 1 : -1;
                    const TileDef* nbX = DefAt(tx + sideX, ty);
                    const bool nbXSlope = nbX && nbX->solid &&
                                          TileShape_IsSlope(nbX->shape);
                    const float nsy = NeighborSurfaceY(tx, ty, sideX);
                    const bool coveredX = qy <= nsy + EPS;
                    const bool solidY = NeighborCoversYFace(tx, ty, sideY);
                    const float tileTop = tc.y + ts_half;
                    if (nbXSlope && qy > tc.y && nsy >= tileTop - EPS) {
                        // Вершина склона стыкуется с top'ом тайла -
                        // поверхность продолжается вниз по склону; контакт
                        // по соседской плоскости (плавный переход через
                        // вершину). Вертикальный face дал бы "пол на уровне
                        // tile-top" телу над склоном - вечный подброс.
                        const SlopeGeom ng = MakeSlopeGeom(
                            GridToWorld(tx + sideX, ty), tsz, nbX->shape);
                        const Vec2 C{ center.x, capCy };
                        const float sd = (C.x - ng.p0.x) * ng.n.x
                                       + (C.y - ng.p0.y) * ng.n.y;
                        if (sd >= rThresh) continue;
                        depth = radius - sd;
                        nx = ng.n.x;
                        ny = ng.n.y;
                    } else if (coveredX && solidY) {
                        continue; // полностью internal corner - skip
                    } else if (coveredX) {
                        // Поверхность продолжается сбоку на высоте угла →
                        // face contact по Y.
                        const float vert = (radius + ts_half) - std::fabs(capCy - tc.y);
                        if (vert <= EPS) continue;
                        depth = vert;
                        nx = 0.0f;
                        ny = (capCy >= tc.y) ? 1.0f : -1.0f;
                    } else if (solidY) {
                        // Поверхность продолжается вертикально → face
                        // contact по X (horizontal face pen).
                        const float horz = (radius + ts_half) - std::fabs(center.x - tc.x);
                        if (horz <= EPS) continue;
                        depth = horz;
                        nx = (center.x >= tc.x) ? 1.0f : -1.0f;
                        ny = 0.0f;
                    }
                    // оба пустые - честный exposed corner, normal как есть
                } else if (onXFace && !onYFace) {
                    // Горизонтальный face contact - surface-aware фильтр:
                    // точка закрыта slope-соседом ниже его поверхности на
                    // стыке (иначе "стена на вершине склона"). Box-сосед
                    // закрывает всю грань - его собственная внешняя грань
                    // даст контакт сама.
                    const int sideX = (qx > tc.x) ? 1 : -1;
                    if (qy <= NeighborSurfaceY(tx, ty, sideX) + EPS) continue;
                }
            } else {
                // Deep embedding: центр cap'а внутри тайла. Кандидаты -
                // только открытые грани. Приоритет ЗАВИСИТ ОТ CAP'А: bottom
                // cap (влетели в пол сверху) предпочитает UP, top cap
                // (впрыгнули в платформу снизу) - DOWN. Иначе прыжок снизу
                // в 1-тайловую платформу на высокой скорости выбрасывал
                // тело СКВОЗЬ платформу вверх.
                const float dxx = center.x - tc.x;
                const float dyy = capCy    - tc.y;
                const bool isTopCap = (capSign > 0);
                struct Cand { float d, nx, ny; bool open; };
                // Порядок = приоритет при равных дистанциях (первый wins).
                Cand cands[4];
                const Cand candTop { ts_half - dyy,  0.0f,  1.0f, !IsSolid(tx, ty + 1) };
                const Cand candBot { dyy + ts_half,  0.0f, -1.0f, !NeighborCoversYFace(tx, ty, -1) };
                const Cand candL   { dxx + ts_half, -1.0f,  0.0f, !IsSolid(tx - 1, ty) };
                const Cand candR   { ts_half - dxx,  1.0f,  0.0f, !IsSolid(tx + 1, ty) };
                if (isTopCap) {
                    cands[0] = candBot; cands[1] = candL;
                    cands[2] = candR;   cands[3] = candTop;
                } else {
                    cands[0] = candTop; cands[1] = candL;
                    cands[2] = candR;   cands[3] = candBot;
                }
                float minD = -1.0f;
                nx = 0.0f; ny = isTopCap ? -1.0f : 1.0f;
                for (const auto& c : cands) {
                    if (!c.open) continue;
                    if (minD < 0.0f || c.d < minD) {
                        minD = c.d; nx = c.nx; ny = c.ny;
                    }
                }
                if (minD < 0.0f) {
                    // Замурован со всех сторон - принудительно по направлению
                    // приоритета cap'а.
                    minD = isTopCap ? (dyy + ts_half) : (ts_half - dyy);
                    nx = 0.0f; ny = isTopCap ? -1.0f : 1.0f;
                }
                depth = minD + radius;
            }

            Contact& ct = out[n++];
            ct.a = nullptr; ct.b = nullptr;
            // Contact normal convention a→b (ОТ шейпа К тайлу) - инверсия
            // push-направления (nx, ny указывали от тайла к cap-центру).
            ct.normal      = { -nx, -ny };
            ct.penetration = depth;
            ct.point       = { qx, qy };
        }
    }
    return n;
}

int Tilemap::CollectConvexContacts(const Vec2* worldVerts, int count,
                                    Contact* out, int maxOut) const {
    if (!tileset || maxOut <= 0 || count < 3) return 0;
    const float tsz = tileset->tileSize;
    constexpr float EPS = GeometryEpsilon;

    float minX = worldVerts[0].x, maxX = minX;
    float minY = worldVerts[0].y, maxY = minY;
    Vec2 centroid{ 0.0f, 0.0f };
    for (int i = 0; i < count; ++i) {
        minX = std::min(minX, worldVerts[i].x);
        maxX = std::max(maxX, worldVerts[i].x);
        minY = std::min(minY, worldVerts[i].y);
        maxY = std::max(maxY, worldVerts[i].y);
        centroid.x += worldVerts[i].x;
        centroid.y += worldVerts[i].y;
    }
    centroid.x /= (float)count;
    centroid.y /= (float)count;
    const Rect aabb{ minX, minY, maxX - minX, maxY - minY };

    const detail::PolygonView poly{ worldVerts, count };
    int n = 0;
    for (auto [tx, ty] : OverlapSolidTiles(aabb)) {
        if (n >= maxOut) break;
        const TileDef* def = DefAt(tx, ty);
        if (!def) continue;
        const Vec2 tc = GridToWorld(tx, ty);
        const float tileLeft   = tc.x - tsz * 0.5f;
        const float tileRight  = tc.x + tsz * 0.5f;
        const float tileBottom = tc.y - tsz * 0.5f;
        const float tileTop    = tc.y + tsz * 0.5f;
        float hL, hR;
        TileShape_SurfaceHeights(def->shape, hL, hR);

        // --- Deep embedding: центроид тела ВНУТРИ solid-области -----------
        // PolyPolyContact ориентирует нормаль по центроидам - когда центр
        // тела проскочил центр тайла за шаг интеграции (быстрое падение),
        // нормаль переворачивалась и солвер выталкивал тело СКВОЗЬ пол
        // (либо фильтр шва съедал контакт целиком). Escape-контакт к
        // ближайшей ОТКРЫТОЙ грани (приоритет UP), full-clear пенетрация.
        const float surfAtCx = tileBottom +
            (hL + (hR - hL) * Clamp((centroid.x - tileLeft) / tsz, 0.0f, 1.0f)) * tsz;
        // Границы INCLUSIVE: центроид ровно на шве двух solid-тайлов обязан
        // считаться inside (иначе ни один тайл не брал ответственность, оба
        // X-контакта съедал фильтр швов - тело без контактов проваливалось).
        const bool centroidInside =
            centroid.x >= tileLeft   - EPS && centroid.x <= tileRight + EPS &&
            centroid.y >= tileBottom - EPS && centroid.y <  surfAtCx  - EPS;
        if (centroidInside) {
            if (TileShape_IsSlope(def->shape)) {
                // Склон: escape по нормали поверхности (deepest-vert depth).
                const SlopeGeom g = MakeSlopeGeom(tc, tsz, def->shape);
                const float surfProj = g.p0.x * g.n.x + g.p0.y * g.n.y;
                float pen = 0.0f;
                for (int i = 0; i < count; ++i) {
                    pen = std::max(pen, surfProj -
                        (worldVerts[i].x * g.n.x + worldVerts[i].y * g.n.y));
                }
                Contact& ct = out[n++];
                ct.a = nullptr; ct.b = nullptr;
                ct.normal      = { -g.n.x, -g.n.y };
                ct.penetration = pen;
                ct.point       = centroid;
            } else {
                // Box-тайл: ближайшая открытая грань, full-clear push.
                struct Esc { float pen; Vec2 n; bool open; };
                const Esc cands[4] = {
                    { tileTop - minY,    { 0.0f, -1.0f }, !NeighborCoversYFace(tx, ty, +1) },
                    { maxX - tileLeft,   { 1.0f,  0.0f }, NeighborSurfaceY(tx, ty, -1) < tileTop - EPS },
                    { tileRight - minX,  { -1.0f, 0.0f }, NeighborSurfaceY(tx, ty, +1) < tileTop - EPS },
                    { maxY - tileBottom, { 0.0f,  1.0f }, !NeighborCoversYFace(tx, ty, -1) },
                };
                int bi = 0;
                float bd = FLT_MAX;
                for (int i = 0; i < 4; ++i) {
                    if (!cands[i].open) continue;
                    if (cands[i].pen < bd) { bd = cands[i].pen; bi = i; }
                }
                if (bd == FLT_MAX) { bd = cands[0].pen; bi = 0; }   // замурован: UP
                Contact& ct = out[n++];
                ct.a = nullptr; ct.b = nullptr;
                ct.normal      = cands[bi].n;     // a→b: к тайлу (push = -n)
                ct.penetration = bd;
                ct.point       = centroid;
            }
            continue;
        }

        Vec2 wedge[4];
        const int nv = BuildTileSolidVerts(tc, tsz, def->shape, wedge);
        Contact cs[detail::kMaxContactsPerPair];
        const int k = detail::PolyPolyContact(poly, { wedge, nv }, cs);
        for (int i = 0; i < k && n < maxOut; ++i) {
            // Internal-edge filter: axis-aligned контакт через ПОКРЫТУЮ
            // соседом грань тайла = фантом шва (SAT соседнего тайла под
            // скользящим боксом выбирает X-ось на стыке - бокс спотыкался
            // бы о каждый шов). Normal a→b (полигон→тайл): грань тайла
            // имеет outward = -normal. Контакт у самого НИЗА грани
            // дополнительно покрывается диагональным соседом-полом
            // (подножие склона приварено к полу - аналог SlopeEndCovered
            // capsule-пути; без этого медленный бокс wall-стопился об
            // вертикальную ось SAT на сварке подножия).
            const Vec2 nrm = cs[i].normal;
            auto xFaceCovered = [&](int side) {
                if (cs[i].point.y <= NeighborSurfaceY(tx, ty, side) + EPS)
                    return true;
                if (cs[i].point.y <= tileBottom + EPS) {
                    const TileDef* dnb = DefAt(tx + side, ty - 1);
                    if (dnb && dnb->solid) {
                        float dhL, dhR;
                        TileShape_SurfaceHeights(dnb->shape, dhL, dhR);
                        const float dhNear = (side > 0) ? dhL : dhR;
                        if (dhNear >= 1.0f - EPS) return true;
                    }
                }
                return false;
            };
            if (nrm.x <= -0.95f) {          // правая грань тайла
                if (xFaceCovered(+1)) continue;
            } else if (nrm.x >= 0.95f) {    // левая грань
                if (xFaceCovered(-1)) continue;
            } else if (nrm.y <= -0.95f) {   // верхняя грань (пол под телом)
                if (NeighborCoversYFace(tx, ty, +1)) continue;
            } else if (nrm.y >= 0.95f) {    // нижняя грань (потолок)
                if (NeighborCoversYFace(tx, ty, -1)) continue;
            }
            // Диагональные (поверхность склона / вершины clip'а) - как есть.
            Contact& ct = out[n++];
            ct = cs[i];
            ct.a = nullptr;
            ct.b = nullptr;
        }
    }
    return n;
}

Rect Tilemap::ComputeUsedBounds() const {
    if (m_Chunks.empty() || !tileset) return {};
    const float ts = tileset->tileSize;
    int minCx = INT_MAX, minCy = INT_MAX, maxCx = INT_MIN, maxCy = INT_MIN;
    for (const auto& [cc, chunk] : m_Chunks) {
        if (chunk.filledCount == 0) continue;
        minCx = std::min(minCx, cc.cx); maxCx = std::max(maxCx, cc.cx);
        minCy = std::min(minCy, cc.cy); maxCy = std::max(maxCy, cc.cy);
    }
    if (minCx == INT_MAX) return {};
    const Vec2 origin = transform.position();
    const float x0 = origin.x + (float)(minCx * kChunkSize) * ts;
    const float y0 = origin.y + (float)(minCy * kChunkSize) * ts;
    const float x1 = origin.x + (float)((maxCx + 1) * kChunkSize) * ts;
    const float y1 = origin.y + (float)((maxCy + 1) * kChunkSize) * ts;
    return { x0, y0, x1 - x0, y1 - y0 };
}

Tilemap::RayHit Tilemap::RaycastGrid(Vec2 origin, Vec2 dir, float maxDistance) const {
    RayHit out;
    if (!tileset || maxDistance <= 0.0f) return out;
    const float tsz = tileset->tileSize;
    constexpr float EPS = GeometryEpsilon;

    // Клип луча об bounds занятых chunk'ов (slab-тест). Это одновременно:
    // (а) early-out для лучей мимо карты, (б) конечный бюджет шагов при
    // maxDistance = infinity (default Physics::Raycast! (int)(inf) - UB,
    // на GCC давал maxSteps=4 - карта "исчезала" дальше 4 клеток),
    // (в) защита от multi-billion-cell обхода при огромных дистанциях.
    const Rect bounds = ComputeUsedBounds();
    if (bounds.width <= 0.0f || bounds.height <= 0.0f) return out;
    float tEnter = 0.0f;
    float tExit  = maxDistance;
    {
        const float o[2]  = { origin.x, origin.y };
        const float d[2]  = { dir.x, dir.y };
        const float lo[2] = { bounds.Left(),  bounds.Bottom() };
        const float hi[2] = { bounds.Right(), bounds.Top() };
        for (int i = 0; i < 2; ++i) {
            if (std::fabs(d[i]) < 1e-8f) {
                if (o[i] < lo[i] || o[i] > hi[i]) return out;   // мимо слэба
            } else {
                const float inv = 1.0f / d[i];
                float t1 = (lo[i] - o[i]) * inv;
                float t2 = (hi[i] - o[i]) * inv;
                if (t1 > t2) std::swap(t1, t2);
                if (t1 > tEnter) tEnter = t1;
                if (t2 < tExit)  tExit  = t2;
            }
        }
        if (tEnter > tExit) return out;   // луч не задевает карту
    }
    const float tCap = std::min(maxDistance, tExit + tsz * 0.5f);

    int gx, gy;
    WorldToGrid(origin, gx, gy);

    // Старт внутри solid-области (под поверхностью) - hit на t=0. Точка
    // РОВНО на поверхности (floor snap ставит контакт точно на склон) -
    // blocked только если луч смотрит ВНУТРЬ solid'а: иначе headroom/LOS
    // пробы вверх от стоящего на склоне тела ловили ложный hit (на box'е
    // такая точка floor'ится в пустую клетку выше - поведение совпало).
    if (const TileDef* d0 = DefAt(gx, gy); d0 && d0->solid) {
        const Vec2 tc = GridToWorld(gx, gy);
        float hL, hR;
        TileShape_SurfaceHeights(d0->shape, hL, hR);
        const float L = tc.x - tsz * 0.5f;
        const float B = tc.y - tsz * 0.5f;
        const float surfY = B + (hL + (hR - hL) * ((origin.x - L) / tsz)) * tsz;
        bool inside = false;
        if (origin.y < surfY - EPS) {
            inside = true;
        } else if (origin.y <= surfY + EPS) {
            const SlopeGeom g = MakeSlopeGeom(tc, tsz, d0->shape);
            inside = (dir.x * g.n.x + dir.y * g.n.y) < -EPS;   // в поверхность
        }
        if (inside) {
            out.hit      = true;
            out.distance = 0.0f;
            out.point    = origin;
            out.normal   = { -dir.x, -dir.y };
            out.tx = gx; out.ty = gy;
            return out;
        }
    }

    // Amanatides-Woo DDA. tMax* - t до следующей грани сетки по оси,
    // tDelta* - t на пересечение полной клетки. Старт телепортируется к
    // входу в bounds (минус клетка запаса) - длинный полёт по пустоте до
    // карты не итерируется.
    const float tStart = std::max(0.0f, tEnter - tsz);
    if (tStart > 0.0f) {
        WorldToGrid({ origin.x + dir.x * tStart, origin.y + dir.y * tStart },
                    gx, gy);
    }
    const int stepX = (dir.x > EPS) ? 1 : ((dir.x < -EPS) ? -1 : 0);
    const int stepY = (dir.y > EPS) ? 1 : ((dir.y < -EPS) ? -1 : 0);
    if (stepX == 0 && stepY == 0) return out;
    const Vec2 tc0 = GridToWorld(gx, gy);
    float tMaxX = FLT_MAX, tDeltaX = FLT_MAX;
    float tMaxY = FLT_MAX, tDeltaY = FLT_MAX;
    if (stepX != 0) {
        const float edgeX = tc0.x + (float)stepX * tsz * 0.5f;
        tMaxX   = (edgeX - origin.x) / dir.x;
        tDeltaX = tsz / std::fabs(dir.x);
    }
    if (stepY != 0) {
        const float edgeY = tc0.y + (float)stepY * tsz * 0.5f;
        tMaxY   = (edgeY - origin.y) / dir.y;
        tDeltaY = tsz / std::fabs(dir.y);
    }

    // Бюджет шагов от КЛИПНУТОЙ длины (конечная всегда: tCap <= tExit+tsz/2,
    // tExit ограничен bounds'ами карты).
    const int maxSteps = (int)((tCap - tStart) / tsz + 2.0f) * 2 + 4;
    Vec2 entryN{ 0.0f, 0.0f };          // нормаль грани входа в клетку
    bool hasEntryN = false;
    for (int step = 0; step < maxSteps; ++step) {
        // Точный тест solid-клетки (включая стартовую: origin может быть
        // НАД поверхностью её клина, а луч - попадать в клин).
        if (const TileDef* d = DefAt(gx, gy); d && d->solid) {
            Vec2 verts[4];
            const int nv = BuildTileSolidVerts(GridToWorld(gx, gy), tsz,
                                               d->shape, verts);
            Vec2 n{ 0.0f, 1.0f };
            const float t = RayConvex(origin, dir, verts, nv, tCap, n,
                                      hasEntryN ? &entryN : nullptr);
            if (t >= 0.0f && t <= maxDistance) {
                out.hit      = true;
                out.distance = (t > 0.0f) ? t : 0.0f;   // без -0.0 в логах
                out.point    = { origin.x + dir.x * t, origin.y + dir.y * t };
                out.normal   = n;
                out.tx = gx; out.ty = gy;
                return out;
            }
        }
        // Шаг в следующую клетку вдоль луча. Запоминаем нормаль пересечённой
        // грани сетки - тай-брейк подсказка для corner-попаданий.
        if (tMaxX < tMaxY) {
            if (tMaxX > tCap) break;
            gx += stepX;
            tMaxX += tDeltaX;
            entryN = { (float)-stepX, 0.0f };
            hasEntryN = true;
        } else {
            if (tMaxY > tCap) break;
            gy += stepY;
            tMaxY += tDeltaY;
            entryN = { 0.0f, (float)-stepY };
            hasEntryN = true;
        }
    }
    return out;
}

Tilemap::MoveResult Tilemap::MoveCapsule(Vec2 center, float radius, float halfHeight, Vec2 delta,
                                          float groundSnap, float maxFloorAngle) const {
    MoveResult r;
    r.position = center;
    if (!tileset) {
        r.position.x += delta.x;
        r.position.y += delta.y;
        return r;
    }

    // Угол → cos-порог floor-классификации (см. SweepCapsuleWhere - та же
    // конверсия с anti-флап допуском +0.01 рад в угловом пространстве).
    const float floorNy = Clamp(std::cos(maxFloorAngle + 0.01f), 0.05f, 0.999f);

    // Resolve-семантика (sub-stepping, floor-вертикализация, phase-scoped
    // flags, jam-detection, ground probe) - общая с PhysicsWorld::SweepCapsule,
    // живёт в detail::ResolveCapsuleMove. Здесь только источник контактов.
    const auto res = detail::ResolveCapsuleMove(center, radius, halfHeight, delta,
        [this, radius, halfHeight](Vec2 pos, Contact* out, int maxOut) {
            return CollectCapsuleContacts(pos, radius, halfHeight, out, maxOut);
        }, groundSnap, floorNy);

    r.position    = res.position;
    r.hitX        = res.hitX;
    r.hitY        = res.hitY;
    r.grounded    = res.grounded;
    r.ceiling     = res.ceiling;
    r.floorNormal = res.floorNormal;
    return r;
}

std::vector<std::pair<int, int>> Tilemap::OverlapSolidTiles(Rect worldRect) const {
    std::vector<std::pair<int, int>> result;
    int x0, y0, x1, y1;
    WorldToGrid({ worldRect.x,                    worldRect.y                    }, x0, y0);
    WorldToGrid({ worldRect.x + worldRect.width,  worldRect.y + worldRect.height }, x1, y1);
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (IsSolid(x, y)) result.emplace_back(x, y);
        }
    }
    return result;
}

// --- Events ----------------------------------------------------------------

void Tilemap::NotifyEnter(int x, int y, GameObject* other) {
    if (const TileDef* d = DefAt(x, y); d && d->behavior) d->behavior->OnEnter(*this, x, y, other);
}
void Tilemap::NotifyExit(int x, int y, GameObject* other) {
    if (const TileDef* d = DefAt(x, y); d && d->behavior) d->behavior->OnExit(*this, x, y, other);
}
void Tilemap::NotifyStay(int x, int y, GameObject* other) {
    if (const TileDef* d = DefAt(x, y); d && d->behavior) d->behavior->OnStay(*this, x, y, other);
}

// --- Update ----------------------------------------------------------------

void Tilemap::OnUpdate(float dt) {
    if (!tileset) return;

    // Обходим все занятые клетки и вызываем OnTileUpdate если behavior::WantsTick.
    // Для больших карт — дорого; WantsTick по умолчанию false, так что обычно
    // это пустой обход по чанкам + проверка tileset->Get().
    for (auto& [coord, chunk] : m_Chunks) {
        if (chunk.filledCount == 0) continue;
        for (int ly = 0; ly < kChunkSize; ++ly) {
            for (int lx = 0; lx < kChunkSize; ++lx) {
                TileId id = chunk.tiles[ly * kChunkSize + lx];
                if (!id) continue;
                const TileDef* d = tileset->Get(id);
                if (!d || !d->behavior || !d->behavior->WantsTick()) continue;
                const int gx = coord.cx * kChunkSize + lx;
                const int gy = coord.cy * kChunkSize + ly;
                d->behavior->OnTileUpdate(*this, gx, gy, dt);
            }
        }
    }
}

// --- Render ----------------------------------------------------------------

void Tilemap::OnPreRender() {
    if (!tileset || !tileset->atlas) return;

    // Видимая область камеры — frustum culling по чанкам.
    auto* cam = Graphics::MainCamera();
    if (!cam) return;
    Rect visible = cam->VisibleWorldBounds();

    const float ts = tileset->tileSize;
    const Vec2  origin = transform.position();

    // World-bounds → grid coords → chunk coords.
    int gx0 = static_cast<int>(std::floor((visible.x                  - origin.x) / ts)) - 1;
    int gy0 = static_cast<int>(std::floor((visible.y                  - origin.y) / ts)) - 1;
    int gx1 = static_cast<int>(std::ceil ((visible.x + visible.width  - origin.x) / ts)) + 1;
    int gy1 = static_cast<int>(std::ceil ((visible.y + visible.height - origin.y) / ts)) + 1;

    int cx0, cy0, cx1, cy1, dummy;
    SplitCoord(gx0, cx0, dummy);
    SplitCoord(gy0, cy0, dummy);
    SplitCoord(gx1, cx1, dummy);
    SplitCoord(gy1, cy1, dummy);

    m_Batch.Begin();

    Graphics::Sprite s;
    s.texture  = tileset->atlas;
    s.size     = { ts, ts };
    s.origin   = { 0.5f, 0.5f };
    s.color    = { 1, 1, 1, 1 };
    s.rotation = 0.0f;

    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            const Chunk* ch = GetChunk(cx, cy);
            if (!ch || ch->filledCount == 0) continue;

            for (int ly = 0; ly < kChunkSize; ++ly) {
                for (int lx = 0; lx < kChunkSize; ++lx) {
                    TileId id = ch->tiles[ly * kChunkSize + lx];
                    if (!id) continue;
                    const TileDef* d = tileset->Get(id);
                    if (!d) continue;

                    const int gx = cx * kChunkSize + lx;
                    const int gy = cy * kChunkSize + ly;

                    // Ещё один cull по отдельной клетке (на краях видимости).
                    if (gx < gx0 || gx > gx1 || gy < gy0 || gy > gy1) continue;

                    s.position = { origin.x + (gx + 0.5f) * ts,
                                   origin.y + (gy + 0.5f) * ts };
                    s.uvRect   = d->uvRect;
                    m_Batch.Draw(s);
                }
            }
        }
    }

    m_Batch.End();
}

// --- Loading ---------------------------------------------------------------

void Tilemap::LoadFromGrid(const std::vector<std::vector<int>>& grid) {
    // grid[0] — верх. В world-coordinates (Y up) верхняя строка окажется с большим Y.
    // Переворачиваем: row 0 кладём в y = H-1, ... row H-1 в y = 0.
    const int H = static_cast<int>(grid.size());
    for (int r = 0; r < H; ++r) {
        const auto& row = grid[r];
        const int y = H - 1 - r;
        for (int x = 0; x < static_cast<int>(row.size()); ++x) {
            int v = row[x];
            if (v > 0 && v < 65536) SetTile(x, y, static_cast<TileId>(v));
        }
    }
}

bool Tilemap::LoadCSV(const std::string& path) {
    std::ifstream f(path);
    if (!f) {
        FIRE2D_ERROR(("Tilemap::LoadCSV: can't open " + path).c_str());
        return false;
    }

    std::vector<std::vector<int>> grid;
    std::string line;
    while (std::getline(f, line)) {
        std::vector<int> row;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) {
            int v = 0;
            try { v = cell.empty() ? 0 : std::stoi(cell); } catch (...) { v = 0; }
            row.push_back(v);
        }
        if (!row.empty()) grid.push_back(std::move(row));
    }
    LoadFromGrid(grid);
    return true;
}

} // namespace Fire2D
