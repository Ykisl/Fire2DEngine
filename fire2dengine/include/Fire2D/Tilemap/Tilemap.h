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

namespace Fire2D::Graphics { class BaseCamera; }

namespace Fire2D {
using namespace Math;

// Tilemap - grid тайлов с chunked sparse-хранением, chunked batched-рендером.
//
// Сам Tilemap - GameObject (не Component), т.к. он держит per-tilemap state
// (chunks, behavior). Рендерится через дочерний TilemapRenderer-компонент.
// Создавай через Instantiate<Tilemap>(tileset).
//
// Коллизии:
//   Tilemap НЕ регистрирует колайдеры в PhysicsWorld - это было бы неэффективно
//   (миллион мелких колайдеров). Вместо этого предоставляются queries:
//   IsSolid(x, y) и OverlapSolidTiles(rect) - используй их в игровом movement.
//
// События OnEnter/OnExit/OnStay:
//   Tilemap не отслеживает движущиеся объекты автоматически. Игровой код сам
//   вызывает NotifyEnter/NotifyExit/NotifyStay когда объект пересекает клетки.
//   Это даёт полный контроль и не генерит ложные события.
//
// Хранение:
//   Chunk = 32×32 тайла. unordered_map<ChunkCoord, Chunk>. Пустые области
//   не занимают память - можно делать миллионы клеток.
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

    // WorldToGrid - floor-округление.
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
    // Axis-by-axis: сначала X, потом Y - стандартная техника для платформеров.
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
    //
    // oneWayRefBottom - Y нижней грани тела в НАЧАЛЕ move'а (для one-way
    // платформ): контакт one-way тайла эмитится только если тело
    // стартовало выше верха платформы (пришло сверху). Default -FLT_MAX
    // ("пришло не сверху") = one-way пропускаются (Overlap/CCD/drop-through).
    int CollectAABBContacts(Vec2 center, Vec2 halfSize,
                             Contact* out, int maxOut,
                             float oneWayRefBottom = -3.4e38f) const;

    // Capsule (vertical): body rect + 2 cap circles per tile, internal-edge
    // filter для corner contacts, deep-embedding escape (центр cap'а внутри
    // тайла → контакт к ближайшей открытой грани, приоритет UP).
    // oneWayRefBottom - см. CollectAABBContacts.
    int CollectCapsuleContacts(Vec2 center, float radius, float halfHeight,
                                Contact* out, int maxOut,
                                float oneWayRefBottom = -3.4e38f) const;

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
    // Вызывай эти методы когда твой объект входит/выходит/остаётся в клетке -
    // они вызовут соответствующий TileBehavior метод.
    void NotifyEnter(int x, int y, GameObject* other);
    void NotifyExit (int x, int y, GameObject* other);
    void NotifyStay (int x, int y, GameObject* other);

    // --- Lifecycle --------------------------------------------------------
    // OnInit (Awake): добавляет дочерний TilemapRenderer. ЗДЕСЬ, не в ctor -
    // в конструкторе m_Scene ещё nullptr и рендерер не зарегистрировался бы
    // в RendererManager (тайлы молча не рисовались бы). См. Tilemap.cpp.
    void OnInit() override;
    void OnUpdate(float dt) override;   // тикает OnTileUpdate у behavior тех TileDef, у кого WantsTick()
    // Рисует видимые чанки через переданную камеру (frustum-cull) своим atlas-
    // батчем. Вызывается TilemapRenderer::Render в общем sorted-проходе Scene::
    // Render (тайлмап - первоклассный Renderer-компонент). null cam → no-op.
    void DrawChunks(Graphics::BaseCamera* cam);

    // --- Loading ----------------------------------------------------------
    // Простой CSV: ряды \n, клетки ',' разделены. Пустая клетка = пусто или 0.
    // Y=0 - ВЕРХНИЙ ряд в файле (привычно для редакторов), но в world-координатах
    // будет мапиться вниз (Y up): первый ряд окажется наверху карты.
    bool LoadCSV(const std::string& path);

    // Построить из 2D-массива int (y-rows, x-cols). row 0 - верх.
    void LoadFromGrid(const std::vector<std::vector<int>>& grid);

private:
    static constexpr int kChunkSize = 32;

    // Высота solid-поверхности соседа на общей вертикальной грани (world Y);
    // -FLT_MAX если сосед не solid ЛИБО ceiling (его solid не растёт от
    // дна). Для floor-ориентированных фильтров. См. Collect*Contacts.
    float NeighborSurfaceY(int tx, int ty, int side) const;

    // Solid-интервал соседа (tx+side, ty) на общей вертикальной грани
    // (world Y, [outLo, outHi]). Не-solid сосед -> пустой (outLo > outHi).
    // Обобщение NeighborSurfaceY на ceiling/steep формы.
    void NeighborEdgeSolid(int tx, int ty, int side,
                            float& outLo, float& outHi) const;

    // Грань соседа solid на всю высоту клетки?
    bool NeighborEdgeFull(int tx, int ty, int side) const;

    // Покрыта ли ТОЧКА (world x) горизонтальной Y-грани тайла (tx,ty)
    // соседом (tx,ty+sy) именно в этой точке. Для частично-покрытых
    // стыков (steep-пары) binary NeighborCoversYFace недостаточно.
    bool NeighborCoversYAt(int tx, int ty, int sy, float wx) const;

    // Закрывает ли сосед (tx, ty+sy) горизонтальную Y-грань тайла (tx, ty).
    // Грань закрыта только если ПРИМЫКАЮЩИЙ край соседа solid на всю ширину:
    // сверху - box/floor-склон с неотрицательной линией (низ full-width;
    // steep-High там частичный!); снизу - box или ceiling (их верхний край
    // full-width; верх floor-склона - точка вершины).
    bool NeighborCoversYFace(int tx, int ty, int sy) const;

    // Покрыт ли конец surface-сегмента (corner PE на грани side) соседом:
    // solid-интервал соседа на стыке накрывает конец с запасом, ЛИБО конец
    // на той же высоте и поверхность НЕ уходит прочь (box/восходящее
    // продолжение). Пик (оба склона спускаются от стыка) - exposed.
    // ceiling=true - зеркальная логика для ceiling-кромок (вися́чая
    // вершина ▼ exposed, диагонали проверяются вверх).
    bool SlopeEndCovered(int tx, int ty, int side, float endY, float hEnd,
                          bool ceiling = false) const;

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
        // Поддержка отрицательных координат - floor-деление.
        if (v >= 0) { chunk = v / kChunkSize; local = v % kChunkSize; }
        else        { chunk = -((-v - 1) / kChunkSize + 1); local = v - chunk * kChunkSize; }
    }

    std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> m_Chunks;
    Graphics::SpriteBatch m_Batch{ 4096 };
};

} // namespace Fire2D
