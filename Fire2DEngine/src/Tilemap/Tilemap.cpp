#include "Fire2D/Tilemap/Tilemap.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Physics/CapsuleResolve.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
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
// b) Deep embedding (центр cap'а внутри тайла - shape switch налету, спавн в
//    стене). Контакт к ближайшей грани, ЗА КОТОРОЙ НЕТ соседнего solid тайла
//    (push в закрытую грань бессмыслен - давал пинг-понг между соседями +
//    проваливание). Приоритет UP при равенстве.
//
// Floor-вертикализация (steep-Y contact → push чисто вверх) НЕ здесь - это
// resolve-политика, живёт в caller'ах (MoveCapsule / PhysicsWorld::SweepCapsule).

int Tilemap::CollectAABBContacts(Vec2 center, Vec2 halfSize,
                                  Contact* out, int maxOut) const {
    if (!tileset || maxOut <= 0) return 0;
    const float ts_half = tileset->tileSize * 0.5f;
    constexpr float EPS = GeometryEpsilon;

    const Rect aabb{ center.x - halfSize.x, center.y - halfSize.y,
                     halfSize.x * 2.0f, halfSize.y * 2.0f };
    int n = 0;
    for (auto [tx, ty] : OverlapSolidTiles(aabb)) {
        if (n >= maxOut) break;
        const Vec2 tc = GridToWorld(tx, ty);
        const float dx = center.x - tc.x;
        const float dy = center.y - tc.y;
        const float pen_x = (halfSize.x + ts_half) - std::fabs(dx);
        const float pen_y = (halfSize.y + ts_half) - std::fabs(dy);
        if (pen_x <= EPS || pen_y <= EPS) continue;   // edge-touch

        // MTV по меньшей оси + neighbor-фильтр: если за гранью выбранной оси
        // сидит solid сосед (внутренняя грань), берём другую ось; если и там
        // сосед - контакт полностью internal, skip.
        const int sx = (dx >= 0.0f) ? 1 : -1;   // сторона шейпа от тайла по X
        const int sy = (dy >= 0.0f) ? 1 : -1;
        const bool openX = !IsSolid(tx + sx, ty);
        const bool openY = !IsSolid(tx, ty + sy);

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
            ct.point  = { tc.x + (float)sx * ts_half,
                          Clamp(center.y, tc.y - ts_half, tc.y + ts_half) };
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
    // Cap-contact порог в ЛИНЕЙНЫХ единицах: dist < radius - EPS. Сравнение
    // dist_sq >= rad_sq - EPS было бы порогом в КВАДРАТНЫХ единицах - при
    // мелких радиусах (< 0.01) полностью отключало контакты.
    const float rThresh   = radius - EPS;
    const float rThreshSq = (rThresh > 0.0f) ? rThresh * rThresh : 0.0f;

    const Rect aabb{ center.x - radius, center.y - effHH,
                     radius * 2.0f, effHH * 2.0f };
    int n = 0;
    for (auto [tx, ty] : OverlapSolidTiles(aabb)) {
        const Vec2 tc = GridToWorld(tx, ty);

        // 1. Body rect contact - axis-aligned MTV по меньшей оси.
        if (bodyHalfY > EPS && n < maxOut) {
            const float dx = center.x - tc.x;
            const float dy = center.y - tc.y;
            const float pen_x = (radius    + ts_half) - std::fabs(dx);
            const float pen_y = (bodyHalfY + ts_half) - std::fabs(dy);
            if (pen_x > EPS && pen_y > EPS) {
                Contact& ct = out[n++];
                ct.a = nullptr; ct.b = nullptr;
                if (pen_x <= pen_y) {
                    const int sx = (dx >= 0.0f) ? 1 : -1;
                    ct.penetration = pen_x;
                    ct.normal = { (float)-sx, 0.0f };
                    ct.point  = { tc.x + (float)sx * ts_half,
                                  Clamp(center.y, tc.y - ts_half, tc.y + ts_half) };
                } else {
                    const int sy = (dy >= 0.0f) ? 1 : -1;
                    ct.penetration = pen_y;
                    ct.normal = { 0.0f, (float)-sy };
                    ct.point  = { Clamp(center.x, tc.x - ts_half, tc.x + ts_half),
                                  tc.y + (float)sy * ts_half };
                }
            }
        }

        // 2-3. Cap circles (top: capSign=+1, bottom: capSign=-1)
        for (int capSign = -1; capSign <= 1 && n < maxOut; capSign += 2) {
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

                // --- Internal-edge filter (corner contacts only) --------
                // Corner = closest point на ОБЕИХ гранях (и X, и Y).
                const bool onXFace = std::fabs(std::fabs(qx - tc.x) - ts_half) < EPS;
                const bool onYFace = std::fabs(std::fabs(qy - tc.y) - ts_half) < EPS;
                if (onXFace && onYFace && std::fabs(nx) > EPS && std::fabs(ny) > EPS) {
                    const int sideX = (qx > tc.x) ? 1 : -1;
                    const int sideY = (qy > tc.y) ? 1 : -1;
                    const bool solidX = IsSolid(tx + sideX, ty);
                    const bool solidY = IsSolid(tx, ty + sideY);
                    if (solidX && solidY) {
                        continue; // полностью internal corner - skip
                    } else if (solidX) {
                        // Поверхность продолжается горизонтально → face
                        // contact по Y (vertical face pen).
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
                const Cand candBot { dyy + ts_half,  0.0f, -1.0f, !IsSolid(tx, ty - 1) };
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

Tilemap::MoveResult Tilemap::MoveCapsule(Vec2 center, float radius, float halfHeight, Vec2 delta) const {
    MoveResult r;
    r.position = center;
    if (!tileset) {
        r.position.x += delta.x;
        r.position.y += delta.y;
        return r;
    }

    // Resolve-семантика (sub-stepping, floor-вертикализация, phase-scoped
    // flags, jam-detection, ground probe) - общая с PhysicsWorld::SweepCapsule,
    // живёт в detail::ResolveCapsuleMove. Здесь только источник контактов.
    const auto res = detail::ResolveCapsuleMove(center, radius, halfHeight, delta,
        [this, radius, halfHeight](Vec2 pos, Contact* out, int maxOut) {
            return CollectCapsuleContacts(pos, radius, halfHeight, out, maxOut);
        });

    r.position = res.position;
    r.hitX     = res.hitX;
    r.hitY     = res.hitY;
    r.grounded = res.grounded;
    r.ceiling  = res.ceiling;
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
