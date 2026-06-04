#include "Fire2D/Tilemap/Tilemap.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Sprite.h"

#include <algorithm>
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
    constexpr float EPS = 1e-4f;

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
