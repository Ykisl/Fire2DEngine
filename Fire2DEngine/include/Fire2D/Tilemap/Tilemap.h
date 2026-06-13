#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Physics/Contact.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Tilemap/Tileset.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Fire2D {
using namespace Math;

// Tilemap — grid тайлов с chunked sparse-хранением, chunked batched-рендером.
//
// Сам Tilemap — GameObject (не Component), т.к. ему нужен OnRender.
// Создавай через Instantiate<Tilemap>(tileset).
//
// Коллизии:
//   Tilemap НЕ регистрирует колайдеры в PhysicsWorld — это было бы неэффективно
//   (миллион мелких колайдеров). Вместо этого предоставляются queries:
//   IsSolid(x, y) и OverlapSolidTiles(rect) — используй их в игровом movement.
//
// События OnEnter/OnExit/OnStay:
//   Tilemap не отслеживает движущиеся объекты автоматически. Игровой код сам
//   вызывает NotifyEnter/NotifyExit/NotifyStay когда объект пересекает клетки.
//   Это даёт полный контроль и не генерит ложные события.
//
// Хранение:
//   Chunk = 32×32 тайла. unordered_map<ChunkCoord, Chunk>. Пустые области
//   не занимают память — можно делать миллионы клеток.
class FIRE2D_EXPORT Tilemap : public GameObject {
public:
    explicit Tilemap(std::shared_ptr<Tileset> ts);

    std::shared_ptr<Tileset> tileset;

    // --- Доступ к клеткам ---------------------------------------------------
    TileId  GetTile(int x, int y) const;
    void    SetTile(int x, int y, TileId id);
    const   TileDef* DefAt(int x, int y) const;
    bool    IsSolid(int x, int y) const;

    // --- Преобразование координат -----------------------------------------
    // GridToWorld возвращает центр клетки. Клетка (0,0) центрируется в (0.5, 0.5)*tileSize
    // + origin (поле transform.localPosition работает как world offset для Tilemap).
    Vec2    GridToWorld(int x, int y) const;

    // WorldToGrid — floor-округление.
    void    WorldToGrid(Vec2 world, int& outX, int& outY) const;

    // --- Queries ----------------------------------------------------------
    // Все solid-клетки, пересекающие worldRect. Возвращает (x, y) пары.
    std::vector<std::pair<int, int>> OverlapSolidTiles(Rect worldRect) const;

    // --- Collision + movement ---------------------------------------------
    // Результат MoveAABB: куда передвинулся AABB, и о какие оси/стороны ударился.
    struct MoveResult {
        Vec2 position;           // новый центр AABB после resolve
        // Нормаль опоры (поверхность→тело, до вертикализации), валидна при
        // grounded. MoveCapsule отдаёт настоящую нормаль склона/угла;
        // MoveAABB - всегда (0,1) (осевые контакты).
        Vec2 floorNormal { 0.0f, 1.0f };
        bool hitX      = false;  // бортанулся по X (стена)
        bool hitY      = false;  // бортанулся по Y (пол/потолок)
        bool grounded  = false;  // hit снизу (приземление)
        bool ceiling   = false;  // hit сверху (ударился головой)
    };

    // Кинематичное движение AABB с резолвом по solid-тайлам.
    // Axis-by-axis: сначала X, потом Y — стандартная техника для платформеров.
    // Edge-touching (overlap ~ 0) не считается коллизией.
    //
    // Использование:
    //   auto r = map->MoveAABB(transform.position(), {0.45f, 0.45f}, velocity * dt);
    //   transform.SetPosition(r.position);
    //   if (r.hitX) velocity.x = 0;
    //   if (r.hitY) velocity.y = 0;
    //   grounded = r.grounded;
    MoveResult MoveAABB(Vec2 center, Vec2 halfSize, Vec2 delta) const;

    // Кинематичное движение вертикальной capsule. Решает classic AABB-corner-
    // catch проблему: скруглённые концы плавно соскальзывают с углов тайлов,
    // позволяя heroу проходить по uneven terrain без блокировок на 1-px
    // уступах.
    //
    // Геометрия: body = прямоугольник 2*radius × 2*(halfHeight - radius)
    // плюс две полусферы radius'а сверху/снизу. Если halfHeight <= radius -
    // вырождается в круг радиуса halfHeight.
    //
    // Resolve: axis-by-axis (X, then Y) как у MoveAABB, но при контакте
    // с углом тайла применяется diagonal push вдоль contact normal'а - это
    // и есть corner slide. Walls/floors остаются axis-aligned (predictable).
    //
    // hitX/hitY semantics: hitX true только если body-rect упёрся в wall
    // (X-aligned contact). Corner climb через cap не выставляет hitX -
    // game-code видит "продолжаем двигаться по X" и не зануляет velocity.x.
    // grounded ставится если контактный normal направлен вверх (от любого
    // sub-shape).
    // groundSnap > 0 - floor snap при спуске; maxFloorAngle - макс. угол
    // поверхности-пола в радианах (см. PhysicsWorld::SweepCapsule).
    MoveResult MoveCapsule(Vec2 center, float radius, float halfHeight, Vec2 delta,
                           float groundSnap = 0.0f,
                           float maxFloorAngle = 0.78539816f) const;

    // --- Contact generation (для PhysicsWorld-интеграции) -------------------
    // Per-tile contact manifolds против движущихся шейпов. Используются
    // TilemapCollider'ом (ICompositeCollider) и внутренне MoveCapsule.
    //
    // Conventions narrowphase: normal a→b (ОТ шейпа К тайлу), penetration > 0.
    // out[i].a / out[i].b НЕ заполняются (нет Collider'ов на этом уровне) -
    // их проставляет caller (TilemapCollider).
    //
    // Оба генератора фильтруют internal edges (стыки solid-соседей не дают
    // фантомных diagonal/cross-axis normals) - см. реализацию.
    //
    // AABB: per-tile MTV по меньшей оси penetration с neighbor-фильтром оси.
    int CollectAABBContacts(Vec2 center, Vec2 halfSize,
                             Contact* out, int maxOut) const;

    // Capsule (vertical): body rect + 2 cap circles per tile, internal-edge
    // filter для corner contacts, deep-embedding escape (центр cap'а внутри
    // тайла → контакт к ближайшей открытой грани, приоритет UP).
    int CollectCapsuleContacts(Vec2 center, float radius, float halfHeight,
                                Contact* out, int maxOut) const;

    // Выпуклый полигон (world verts, CCW) - per-tile SAT manifold (до 2
    // точек на тайл) против solid-области (box/клин). Для ДИНАМИЧЕСКИХ
    // Box/Polygon тел решателя (Rigidbody2D vs tilemap). Axis-aligned
    // контакты фильтруются по покрытию граней соседями (швы тайлов не дают
    // фантомных боковых push'ей скользящему боксу).
    int CollectConvexContacts(const Vec2* worldVerts, int count,
                               Contact* out, int maxOut) const;

    // Объединённый world-AABB занятых chunk'ов (broadphase bounds для
    // TilemapCollider). Грубый - по границам chunk'ов, не тайлов. Пустая
    // карта → нулевой Rect.
    Rect ComputeUsedBounds() const;

    // --- Raycast (grid-DDA) -------------------------------------------------
    // Луч против solid-тайлов: обход клеток по Amanatides-Woo DDA, в каждой
    // solid-клетке точный тест против её формы (box = слэбы AABB, slope =
    // ray vs выпуклый клин). Первый hit = ближайший (клетки посещаются
    // в порядке вдоль луча). dir обязан быть unit.
    //
    // Луч, стартующий внутри solid-области, возвращает hit на distance=0
    // с normal = -dir (изнутри стены всё перекрыто - LOS semantics).
    struct RayHit {
        bool  hit      = false;
        float distance = 0.0f;
        Vec2  point  { 0.0f, 0.0f };
        Vec2  normal { 0.0f, 1.0f };   // unit, наружу solid'а
        int   tx = 0, ty = 0;          // клетка попадания
    };
    RayHit RaycastGrid(Vec2 origin, Vec2 dir, float maxDistance) const;

    // --- События из игрового кода ----------------------------------------
    // Вызывай эти методы когда твой объект входит/выходит/остаётся в клетке —
    // они вызовут соответствующий TileBehavior метод.
    void NotifyEnter(int x, int y, GameObject* other);
    void NotifyExit (int x, int y, GameObject* other);
    void NotifyStay (int x, int y, GameObject* other);

    // --- Lifecycle --------------------------------------------------------
    void OnUpdate(float dt) override;   // тикает OnTileUpdate у behavior тех TileDef, у кого WantsTick()
    // Tilemap рисуется в OnPreRender — ПОД спрайтами персонажей.
    void OnPreRender() override;

    // --- Loading ----------------------------------------------------------
    // Простой CSV: ряды \n, клетки ',' разделены. Пустая клетка = пусто или 0.
    // Y=0 — ВЕРХНИЙ ряд в файле (привычно для редакторов), но в world-координатах
    // будет мапиться вниз (Y up): первый ряд окажется наверху карты.
    bool LoadCSV(const std::string& path);

    // Построить из 2D-массива int (y-rows, x-cols). row 0 — верх.
    void LoadFromGrid(const std::vector<std::vector<int>>& grid);

private:
    static constexpr int kChunkSize = 32;

    // Высота solid-поверхности соседа на общей вертикальной грани (world Y);
    // -FLT_MAX если сосед не solid. Для surface-aware internal-edge фильтра
    // (стыки box|slope). См. Collect*Contacts.
    float NeighborSurfaceY(int tx, int ty, int side) const;

    // Закрывает ли сосед (tx, ty+sy) горизонтальную Y-грань тайла (tx, ty).
    // Сосед СВЕРХУ (sy=+1) закрывает любым solid'ом (нижний край склона -
    // full-width solid). Сосед СНИЗУ закрывает только box'ом: верх склона -
    // одна точка вершины, грань фактически открыта (потолок "пещеры" под
    // box-тайлом над склоном обязан давать контакты).
    bool NeighborCoversYFace(int tx, int ty, int sy) const;

    // Покрыт ли конец slope-поверхности (corner PE на грани side) соседом:
    // поверхность соседа на стыке выше конца, ЛИБО на той же высоте и НЕ
    // спускается прочь (box/восходящий склон). Пик двух склонов (оба
    // спускаются от стыка) - exposed, corner contact обязателен.
    bool SlopeEndCovered(int tx, int ty, int side, float endY, float hEnd) const;

    struct ChunkCoord {
        int cx, cy;
        bool operator==(const ChunkCoord& o) const { return cx == o.cx && cy == o.cy; }
    };
    struct ChunkCoordHash {
        std::size_t operator()(const ChunkCoord& c) const noexcept {
            const uint64_t v = (static_cast<uint64_t>(static_cast<uint32_t>(c.cx)) << 32)
                             |  static_cast<uint64_t>(static_cast<uint32_t>(c.cy));
            return std::hash<uint64_t>{}(v);
        }
    };

    struct Chunk {
        std::array<TileId, kChunkSize * kChunkSize> tiles{};
        int  filledCount = 0;                    // счётчик не-empty (для fast skip)
    };

    // Возвращает chunk-указатель или nullptr.
    const Chunk* GetChunk(int cx, int cy) const;
    Chunk&       GetOrCreateChunk(int cx, int cy);

    // Индексы: global -> chunk + local
    static void SplitCoord(int v, int& chunk, int& local) {
        // Поддержка отрицательных координат — floor-деление.
        if (v >= 0) { chunk = v / kChunkSize; local = v % kChunkSize; }
        else        { chunk = -((-v - 1) / kChunkSize + 1); local = v - chunk * kChunkSize; }
    }

    std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> m_Chunks;
    Graphics::SpriteBatch m_Batch{ 4096 };
};

} // namespace Fire2D
