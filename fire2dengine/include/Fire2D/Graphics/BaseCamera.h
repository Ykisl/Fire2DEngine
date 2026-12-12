#pragma once

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/CameraClearFlags.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/Graphics/Volume/VolumeStack.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/Math/Quat.h"
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>

namespace Fire2D::Graphics {
using namespace Math;

class RenderTexture;   // fwd - targetTexture (полный тип не нужен в заголовке)

// Unity-like 3D-backed camera. Поддерживает оба режима проекции: ortho (2D)
// + perspective (3D / voxel-модуль). Это LOW-LEVEL класс (view/projection/
// viewport-математика), используется и standalone (SpriteBatch/LineBatch
// читают MainCamera; InstancingDemo/RenderTests держат его напрямую), и как
// база Scene-компонента `Fire2D::Camera` (Scene/Camera.h).
//
// Нейминг: low-level класс - `Graphics::BaseCamera`; единый публичный
// Camera-тип для игрового кода - Scene-компонент `Fire2D::Camera`
// (AddComponent<Camera>()). Разные имена => нет коллизии под
// `using namespace Fire2D + Fire2D::Graphics`.
//
// Модель:
//   * Поза - одна на оба режима, как у Transform: позиция (Vec3) + поворот
//     (Quat). Identity смотрит вдоль -Z, верх +Y (RH, Transform::forward());
//     2D-поворот - вокруг Z (Rotation2D). Standalone-камера хранит позу сама
//     (дефолт - (0, 0, 10)), компонент Fire2D::Camera берёт её из transform
//     своего GameObject'а.
//   * ProjectionType - Orthographic (default, 2D) или Perspective.
//   * ViewSize (Ortho) - сколько мировых единиц помещается по ВЫСОТЕ.
//     Ширина выводится из aspect окна автоматически.
//   * fov/nearClipPlane/farClipPlane (Perspective) - стандартный 3D-фрустум.
//   * SetViewport(w, h) вызывается при ресайзе окна - камера знает aspect.
//
// Применение (2D):
//   BaseCamera cam(10.0f);                      // ortho, видит 10 единиц по Y
//   cam.SetViewport(win.Width(), win.Height());
//   cam.SetPosition({ 5.0f, 3.0f });
//
// Применение (3D):
//   BaseCamera cam;
//   cam.SetPerspective(60.0f).SetPosition({ 0, 5, 10 }).LookAt({ 0, 0, 0 });
class BaseCamera {
public:
    // Unity-style transparency sort (Scene::Render считает depth по ЦЕНТРУ
    // рендерера в world). Метрика camera-relative (как в Unity), НЕ сырой Z:
    //   Default      - Perspective-камера → Perspective; Ortho → Orthographic.
    //   Perspective  - дистанция от позиции камеры |center - camPos| (ближе=поверх).
    //   Orthographic - проекция на направление взгляда dot(center, Forward()).
    //   CustomAxis   - проекция на ось dot(center.xy, transparencySortAxis);
    //                  типично (0,1) для top-down (больше Y = ближе → поверх).
    // Sorting Layer + Order in Layer (на Renderer) перебивают depth.
    enum class TransparencySortMode { Default, Perspective, Orthographic, CustomAxis };
    TransparencySortMode transparencySortMode = TransparencySortMode::Default;
    Vec2                 transparencySortAxis = { 0.0f, 1.0f }; // XY-плоскость (CustomAxis)

    // --- Видимость: Unity Camera.cullingMask ------------------------------
    // Набор видимых рендер-слоёв: бит i выставлен => Renderer с renderLayer==i
    // рисуется этой камерой. Дефолт Everything() = ВСЕ слои => фильтр no-op
    // (byte-identical). Scene::Render читает это с MainCamera (== рендеримая
    // камера, инвариант RenderPipeline) и скипает рендереры вне маски через
    // cullingMask.Includes(renderLayer):
    //   cam->cullingMask = ~RenderLayerMask::GetMask({ "UI" });   // всё кроме UI
    RenderLayerMask cullingMask = RenderLayerMask::Everything();

    // Отсечение по пирамиде видимости: рендерер, чей WorldBounds() целиком вне
    // ViewFrustum(), не рисуется этой камерой (Scene::Render). Рендереры без
    // границ (WorldBounds() == nullopt: UI, immediate-mode) не отсекаются.
    // false - рисовать всё (A/B для отладки, своя проекция с неточными границами).
    bool frustumCulling = true;

    float zoom = 1.0f; // > 1 - ближе (объекты крупнее) - только Ortho
    float viewSize = 2.0f;

    // --- Projection mode --------------------------------------------------
    // Default - Orthographic (2D).
    enum class ProjectionType { Orthographic, Perspective };
    ProjectionType projectionType = ProjectionType::Orthographic;

    // --- Clip-плоскости ----------------------------------------------------
    float fov   = 60.0f * 3.14159265f / 180.0f; // fovY в радианах (~60°), перспектива
    // Perspective: nearClipPlane/farClipPlane - ДИСТАНЦИИ плоскостей клипа от
    // камеры (имена и семантика как в Unity Camera). Orthographic: видна глубина
    // [z камеры - farClipPlane, z камеры + farClipPlane] - симметрично вокруг
    // камеры, nearClipPlane не участвует: 2D-камере не нужен отступ по z, она
    // видит контент на своей плоскости. Z в 2D = ось сортировки слоёв.
    float nearClipPlane = 0.1f;
    float farClipPlane  = 1000.0f;

    // --- Render-to-texture (Unity Camera.targetTexture) -------------------
    // null (дефолт) = камера рисует в backbuffer/sceneRT как раньше. Non-null =
    // вид этой камеры рендерится В RT (зеркала / мини-карта / порталы / 3D-в-UI).
    // shared_ptr: камера СО-владеет RT, поэтому он жив пока камера на него
    // смотрит (нет dangle). Сбрось в null чтобы отпустить. Для 3D/opaque-target'а
    // создавай через RenderTexture::CreateForCamera (нужен depth). Движок рисует
    // target-камеры в начале кадра (Application::RenderCameraTargets) - их RT
    // готовы к сэмплу в основном проходе того же кадра. Какие слои видит target-
    // камера - задаётся cullingMask (выше): напр. минимап исключает "UI", чтобы
    // не отрендерить свой же дисплей. Лимит: target-камера без post-fx / grab.
    std::shared_ptr<RenderTexture> targetTexture;

    // Unity Camera.clearFlags + Camera.backgroundColor. Интерпретируется
    // RenderPipeline::ApplyCameraClear для ОБЕИХ камер - экранной и target
    // (render-to-texture) - ЕДИНАЯ политика, единственный источник фона (нет
    // отдельного Scene-поля; Unity-parity).
    //   ЭКРАННАЯ камера: фон = backgroundColor MainCamera'ы. Нет камеры → Black.
    //   TARGET камера: фон = её backgroundColor (дефолт opaque Black). Для
    //     ПРОЗРАЧНОГО композит-target'а - SolidColor + backgroundColor = {r,g,b,0}.
    CameraClearFlags clearFlags      = CameraClearFlags::SolidColor;
    Fire2D::Color    backgroundColor = Fire2D::Color::Black();

    // Unity Camera.depthTextureMode. Запрашивает заполнение `_CameraDepthTexture`
    // - снимок opaque-depth (после Pass1) в sampleable depth-текстуру, доступную
    // И transparent-материалам (soft particles, вода), И post-fx (fog/outline/
    // DoF). None (дефолт) = не генерится (нулевая цена - byte-identical).
    // RenderPipeline форсит scene→RT с depth+stencil когда != None и делает
    // DepthGrab в m_OnAfterOpaque. Линеаризация в шейдере - LinearEyeDepth/
    // Linear01Depth (Fire2DShaderc инжектит из u_NearFarFovAspect; формула
    // backend-независима - window-depth не зависит от clip-convention).
    // v1: только Depth. Расширяемо до DepthNormals/MotionVectors (Unity).
    enum class DepthTextureMode { None, Depth };
    DepthTextureMode depthTextureMode = DepthTextureMode::None;

    // HDR-кадр (Unity Camera.allowHDR): сцена рисуется в RGBA16F - яркость
    // выше 1 (эмиссия, сильный свет) доживает до bloom и тонмаппера, а не
    // обрезается. Нужен linear-пайплайн и float-цели устройства
    // (DeviceFeature::ColorRenderableFloat), иначе - обычный 8-битный кадр.
    // Пока - у экранной (главной) камеры.
    bool allowHDR = false;

    // Permit 4x coverage sampling for mesh scenes. Target cameras use their RT's sample count.
    bool allowMSAA = true;

    // Объёмы (Volume) каких рендер-слоёв смешивает камера (Unity
    // Camera.volumeLayerMask): Volume::layer должен входить в маску.
    RenderLayerMask volumeLayerMask = RenderLayerMask::Everything();

    // Смешанные объёмы кадра (Unity VolumeStack камеры): AO, туман, bloom,
    // тонмаппер, цветокоррекция и свои override'ы. RenderPipeline обновляет его
    // перед кадром экранной камеры по её позиции (VolumeManager::Evaluate);
    // игра читает - Get<T>(). Target-камеры (targetTexture) объёмов не смешивают.
    VolumeStack volumeStack;

    // Override проекционной матрицы (Unity Camera.projectionMatrix /
    // CalculateObliqueMatrix). Когда задан - Projection() возвращает его вместо
    // ortho/perspective-сборки (oblique near-plane для planar-зеркал, кастом-
    // фрустумы). std::nullopt (дефолт) = выключено. InverseViewProjection /
    // RayFromScreen наследуют его автоматически (композят Projection()).
    std::optional<Mat4> projectionOverride;

    // Override матрицы вида (Unity Camera.worldToCameraMatrix): мир -> камера.
    // Задан - View() возвращает его вместо сборки из позы; Position() (u_CameraPos,
    // сортировка, затухание огней) по-прежнему из позы - выставь её согласованно
    // (у зеркальной камеры - отражённую позицию). Зеркальная матрица (det < 0)
    // разворачивает обход граней - RenderPipeline сам включает invertCulling.
    std::optional<Mat4> worldToCameraOverride;

    BaseCamera() = default;
    explicit BaseCamera(float size) : viewSize(size) {}
    virtual ~BaseCamera() = default;

    // --- Поза: где камера и куда смотрит ----------------------------------
    // Одна на оба режима, как у Transform. Компонент Fire2D::Camera читает и
    // пишет её через transform своего GameObject'а (двигать можно и объект, и
    // эти методы). Методы-сеттеры возвращают камеру - цепочка:
    //   cam.SetPosition({ 0, 5, 10 }).LookAt({ 0, 0, 0 });
    Vec3 Position() const { return GetPosePosition(); }
    Quat Rotation() const { return GetPoseRotation(); }

    BaseCamera& SetPosition(Vec3 world) { SetPosePosition(world); return *this; }
    // Только xy, z не трогается (как Transform::SetPosition(Vec2)).
    BaseCamera& SetPosition(Vec2 xy) {
        const Vec3 p = Position();
        SetPosePosition(Vec3{ xy.x, xy.y, p.z });
        return *this;
    }
    BaseCamera& SetRotation(Quat world) { SetPoseRotation(world); return *this; }

    // 2D-поворот вокруг Z, радианы (как ITransform::Rotation2D).
    float Rotation2D() const {
        const Quat q = Rotation();
        return std::atan2(2.0f * (q.w * q.z + q.x * q.y),
                          1.0f - 2.0f * (q.y * q.y + q.z * q.z));
    }
    BaseCamera& SetRotation2D(float radians) {
        return SetRotation(Quat::FromAxisAngle(Vec3{ 0.0f, 0.0f, 1.0f }, radians));
    }

    // Оси камеры в мире (RH: вперёд -Z, вправо +X, вверх +Y при Identity).
    Vec3 Forward() const { return Rotation() * Vec3{ 0.0f, 0.0f, -1.0f }; }
    Vec3 Right()   const { return Rotation() * Vec3{ 1.0f, 0.0f,  0.0f }; }
    Vec3 Up()      const { return Rotation() * Vec3{ 0.0f, 1.0f,  0.0f }; }

    // Повернуть взгляд на точку мира: вперёд - на target, верх - worldUp,
    // выпрямленный перпендикулярно взгляду (Quat::LookRotation). target в
    // позиции камеры - без изменений.
    BaseCamera& LookAt(Vec3 target, Vec3 worldUp = { 0.0f, 1.0f, 0.0f }) {
        const Vec3 f = target - Position();
        if (Length(f) < 1e-6f) return *this;
        return SetRotation(Quat::LookRotation(f, worldUp));
    }

    // --- Быстрая настройка проекции ---------------------------------------
    // Компонент Scene/Camera добавляет фабрики Camera::CreateOrthographic /
    // CreatePerspective (новый GameObject + камера + MakeMain одной строкой).

    // 2D: ортографическая проекция; по ВЫСОТЕ видно viewSize мировых единиц,
    // ширина - из aspect окна. (Unity orthographicSize - половина высоты, здесь
    // полная.)
    BaseCamera& SetOrthographic(float size) {
        projectionType = ProjectionType::Orthographic;
        viewSize       = size;
        return *this;
    }

    // 3D: перспектива. fovDegrees - вертикальный угол обзора в ГРАДУСАХ (Unity
    // fieldOfView; поле fov - в радианах), nearClip/farClip - дистанции
    // плоскостей клипа от камеры.
    BaseCamera& SetPerspective(float fovDegrees, float nearClip = 0.1f, float farClip = 1000.0f) {
        projectionType = ProjectionType::Perspective;
        fov            = fovDegrees * Deg2Rad;
        nearClipPlane  = nearClip;
        farClipPlane   = farClip;
        return *this;
    }

    // Угол обзора perspective-камеры в градусах (поле fov - в радианах).
    float       FieldOfView() const          { return fov * Rad2Deg; }
    BaseCamera& SetFieldOfView(float degrees) { fov = degrees * Deg2Rad; return *this; }

    void  SetViewport(uint32_t width, uint32_t height) {
        m_ViewportW = width  > 0 ? width  : 1;
        m_ViewportH = height > 0 ? height : 1;
    }
    void  SetViewSize(float size) { viewSize = size; }
    float ViewSize() const        { return viewSize; }

    uint32_t ViewportWidth()  const { return m_ViewportW; }
    uint32_t ViewportHeight() const { return m_ViewportH; }
    float    Aspect()         const { return (float)m_ViewportW / (float)m_ViewportH; }

    // Projection: ветвится по projectionType. NDC-depth конвенция (GL [-1,1] vs
    // D3D/Vulkan/Metal [0,1]) берётся у backend'а через ClipDepthZeroToOne() -
    // НЕ хардкодится, чтобы 2-й GPU-бэкенд не требовал правок камеры.
    Mat4 Projection() const {
        if (projectionOverride) return *projectionOverride;   // Unity projectionMatrix
        return BaseProjection();
    }

    // Проекция с ближней плоскостью, заменённой на clipPlane (пространство
    // камеры, видимая сторона - dot(plane, p) > 0): Unity
    // Camera.CalculateObliqueMatrix, метод Lengyel'а. Дальняя плоскость
    // проходит через угол исходной пирамиды. Плоское отражение: всё под
    // зеркалом отсекается самой проекцией. NDC-конвенция глубины - бэкенда.
    // Камера должна быть по невидимую сторону плоскости (dot(plane, 0) < 0).
    Mat4 CalculateObliqueMatrix(Math::Vec4 clipPlane) const {
        Mat4 p = BaseProjection();
        const bool zo = ClipDepthZeroToOne();
        const Mat4 inv = Mat4::Inverse(p);
        const auto sgn = [](float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); };
        const Math::Vec4 q = inv * Math::Vec4{ sgn(clipPlane.x), sgn(clipPlane.y), 1.0f, 1.0f };
        const float cq = clipPlane.x * q.x + clipPlane.y * q.y + clipPlane.z * q.z + clipPlane.w * q.w;
        if (std::abs(cq) < 1e-12f) return p;
        // Строка 2 (z клипа): GL - a*C - строка 3 (near: z = -w), D3D - a*C (near: z = 0).
        const float a = (zo ? 1.0f : 2.0f) / cq;
        const float c[4] = { clipPlane.x * a, clipPlane.y * a, clipPlane.z * a, clipPlane.w * a };
        for (int col = 0; col < 4; ++col) p(col, 2) = zo ? c[col] : c[col] - p(col, 3);
        return p;
    }

    // Матрица вида зеркальная (det 3x3 < 0): обход граней перевёрнут.
    bool IsMirrored() const {
        const Mat4 v = View();
        const float det = v(0, 0) * (v(1, 1) * v(2, 2) - v(2, 1) * v(1, 2))
                        - v(1, 0) * (v(0, 1) * v(2, 2) - v(2, 1) * v(0, 2))
                        + v(2, 0) * (v(0, 1) * v(1, 2) - v(1, 1) * v(0, 2));
        return det < 0.0f;
    }

    // Проекция из параметров камеры (без projectionOverride).
    Mat4 BaseProjection() const {
        const bool zo = ClipDepthZeroToOne();
        if (projectionType == ProjectionType::Perspective) {
            return Mat4::Perspective(fov, Aspect(), nearClipPlane, farClipPlane, zo);
        }
        const Vec2 h = HalfViewSize();
        // Глубина симметрично вокруг камеры: view-Z ∈ [-farClipPlane, farClipPlane]
        // (Mat4::Ortho маппит view-Z ∈ [-zFar, -zNear] → NDC; zNear = -far).
        return Mat4::Ortho(-h.x, h.x, -h.y, h.y, -farClipPlane, farClipPlane, zo);
    }

    // Инвертированный трансформ камеры: мир → пространство камеры. Одна формула
    // на оба режима: базис поворота (right, up, -forward) + позиция. Для
    // Identity / поворота вокруг Z совпадает с прежней 2D-сборкой, для
    // perspective - с Mat4::LookAt(pos, pos + Forward(), Up()).
    Mat4 View() const {
        if (worldToCameraOverride) return *worldToCameraOverride;   // Unity worldToCameraMatrix
        const Quat q = Rotation();
        const Vec3 p = Position();
        const Vec3 s = q * Vec3{ 1.0f, 0.0f,  0.0f };
        const Vec3 u = q * Vec3{ 0.0f, 1.0f,  0.0f };
        const Vec3 f = q * Vec3{ 0.0f, 0.0f, -1.0f };
        Mat4 r;
        r(0, 0) =  s.x; r(1, 0) =  s.y; r(2, 0) =  s.z;
        r(0, 1) =  u.x; r(1, 1) =  u.y; r(2, 1) =  u.z;
        r(0, 2) = -f.x; r(1, 2) = -f.y; r(2, 2) = -f.z;
        r(3, 0) = -Dot(s, p);
        r(3, 1) = -Dot(u, p);
        r(3, 2) =  Dot(f, p);
        return r;
    }

    Mat4 ViewProjection() const { return Projection() * View(); }

    // Пирамида видимости из ViewProjection (с projectionOverride тоже) в той же
    // NDC-конвенции глубины, что и Projection().
    Math::Frustum ViewFrustum() const {
        return Math::Frustum::FromMatrix(ViewProjection(), ClipDepthZeroToOne());
    }

    // Инверсия ViewProjection: clip-space (NDC, -1..1) → мир. Нужна пост-фх
    // шейдерам (вода и т.п.), чтобы по экранному UV найти мировую позицию
    // пикселя: world.xy = (InvVP * float4(uv*2-1, 0, 1)).xy. Численная инверсия
    // (оба режима), зовётся раз в кадр (не per-pixel).
    Mat4 InverseViewProjection() const {
        return Mat4::Inverse(ViewProjection());
    }

    // --- Мировые границы видимой области ---------------------------------
    // Половинный размер видимого прямоугольника в мировых единицах
    // (с учётом zoom и aspect). По Y = ViewSize/2/zoom, по X - с aspect.
    Vec2 HalfViewSize() const {
        const float hh = viewSize * 0.5f / zoom;
        return { hh * Aspect(), hh };
    }

    // Осевой AABB видимой области вокруг камеры (2D, плоскость XY), с учётом
    // 2D-поворота. При нулевом повороте совпадает с самим view-прямоугольником;
    // при повороте даёт слегка расширенный прямоугольник, описанный вокруг
    // повернутого view - этого достаточно для culling'а и для логики «держать
    // объект в кадре».
    Rect VisibleWorldBounds() const {
        const Vec2 h = HalfViewSize();
        const Vec3 p = Position();
        const float rot = Rotation2D();
        const float c = std::fabs(std::cos(rot));
        const float s = std::fabs(std::sin(rot));
        const float dx = h.x * c + h.y * s;
        const float dy = h.x * s + h.y * c;
        return Rect{ p.x - dx, p.y - dy, 2.0f * dx, 2.0f * dy };
    }

    // 4 угла видимой области в мировых координатах (2D, с учётом поворота).
    // Порядок: bottom-left, bottom-right, top-right, top-left.
    void VisibleWorldCorners(Vec2 out[4]) const {
        const Vec2 h = HalfViewSize();
        const Vec3 p = Position();
        const float rot = Rotation2D();
        const float c = std::cos(rot);
        const float s = std::sin(rot);
        const Vec2 local[4] = {
            { -h.x, -h.y }, {  h.x, -h.y }, {  h.x,  h.y }, { -h.x,  h.y }
        };
        for (int i = 0; i < 4; ++i) {
            out[i] = { c * local[i].x - s * local[i].y + p.x,
                       s * local[i].x + c * local[i].y + p.y };
        }
    }

    // Сделать эту камеру главной - движок будет использовать её в
    // основном render-pass'е и автоматически обновлять ей viewport
    // по размеру окна. Ранее активная камера становится неактивной.
    void MakeMain() { SetMainCamera(this); }
    bool IsMain() const { return MainCamera() == this; }

    // Экранные координаты (пиксели, Y-вниз) → мировые (Vec2 z-plane semantics).
    // Ortho: точка плоскости камеры под курсором (xy). Под perspective - точка
    // на ближней плоскости.
    Vec2 ScreenToWorld(Vec2 screen) const {
        // Нормализуем в NDC (-1..1, Y-вверх).
        const float ndcX =        (screen.x / (float)m_ViewportW) * 2.0f - 1.0f;
        const float ndcY = 1.0f - (screen.y / (float)m_ViewportH) * 2.0f;
        if (projectionType == ProjectionType::Perspective) {
            // Перенесём NDC в мир через InvVP (z=0 = near плоскость в NDC).
            const Mat4 invVP = InverseViewProjection();
            const Vec4 wp = invVP * Vec4{ ndcX, ndcY, 0.0f, 1.0f };
            const float invW = wp.w != 0.0f ? 1.0f / wp.w : 1.0f;
            return { wp.x * invW, wp.y * invW };
        }
        const Vec2 h = HalfViewSize();
        const Vec3 w = Position() + Rotation() * Vec3{ ndcX * h.x, ndcY * h.y, 0.0f };
        return { w.x, w.y };
    }

    // Мировые → экранные (пиксели, Y-вниз). Vec2-плоскостная сокращёнка для
    // 2D: точка на плоскости z=0. Для глубины бери Vec3-перегрузку ниже (Unity
    // WorldToScreenPoint).
    Vec2 WorldToScreen(Vec2 world) const {
        if (projectionType == ProjectionType::Perspective) {
            const Vec3 s = WorldToScreen(Vec3{ world.x, world.y, 0.0f });
            return { s.x, s.y };
        }
        const Vec3 p = Position();
        const Vec3 local = Rotation().Conjugate() * Vec3{ world.x - p.x, world.y - p.y, 0.0f };
        const Vec2 h = HalfViewSize();
        const float ndcX = local.x / h.x;
        const float ndcY = local.y / h.y;
        return {        (ndcX + 1.0f) * 0.5f * (float)m_ViewportW,
                 (1.0f - ndcY)        * 0.5f * (float)m_ViewportH };
    }

    // --- Vec3 (полный 3D, Unity ScreenToWorldPoint / WorldToScreenPoint) ----
    // Работают в ОБОИХ режимах и несут глубину; Vec2-перегрузки выше -
    // 2D-плоскостная сокращёнка.

    // Мир (Vec3) → экран: x,y = пиксели (Y-вниз), z = ДИСТАНЦИЯ от камеры в
    // мировых единицах вдоль Forward() (Unity WorldToScreenPoint.z). Корректно в
    // ortho И perspective (через ViewProjection + View). z < 0 = за камерой.
    Vec3 WorldToScreen(Vec3 world) const {
        const Vec4 wp4  = { world.x, world.y, world.z, 1.0f };
        const Vec4 clip = ViewProjection() * wp4;
        const float invW = clip.w != 0.0f ? 1.0f / clip.w : 1.0f;   // ortho: w == 1
        const float ndcX = clip.x * invW;
        const float ndcY = clip.y * invW;
        // Глубина = дистанция вдоль взгляда. Камера смотрит вдоль -Z в
        // view-пространстве, поэтому точка перед камерой имеет view.z < 0.
        const float dist = -(View() * wp4).z;
        return {        (ndcX + 1.0f) * 0.5f * (float)m_ViewportW,
                 (1.0f - ndcY)        * 0.5f * (float)m_ViewportH,
                 dist };
    }

    // Экран (Vec3) → мир: x,y = пиксели (Y-вниз), z = ДИСТАНЦИЯ от камеры в
    // мировых единицах (Unity ScreenToWorldPoint). Возвращает мировую точку,
    // которая проецируется в (x,y) и лежит на расстоянии z от камеры вдоль
    // Forward(). Round-trip с WorldToScreen(Vec3). Корректно в ortho И perspective.
    Vec3 ScreenToWorld(Vec3 screen) const {
        const Ray  r   = RayFromScreen(Vec2{ screen.x, screen.y });
        const Vec3 fwd = Forward();
        const float denom = Dot(r.direction, fwd);
        // Луч параллелен плоскости камеры (вырожденный случай) → отдаём origin.
        if (std::fabs(denom) < 1e-6f) return r.origin;
        // Точка на луче, чья проекция на Forward() = screen.z (дистанция от камеры).
        const float t = (screen.z - Dot(r.origin - Position(), fwd)) / denom;
        return r.origin + r.direction * t;
    }

    // 3D-ray из экранной точки в мир - под perspective: origin = позиция камеры,
    // direction нормализован от камеры к точке на дальней плоскости. Под Ortho:
    // origin = ScreenToWorld (точка в z=0 плоскости), direction = Forward().
    struct Ray { Vec3 origin; Vec3 direction; };
    Ray RayFromScreen(Vec2 screen) const {
        if (projectionType == ProjectionType::Perspective) {
            // NDC -1..1.
            const float ndcX =        (screen.x / (float)m_ViewportW) * 2.0f - 1.0f;
            const float ndcY = 1.0f - (screen.y / (float)m_ViewportH) * 2.0f;
            const Mat4 invVP = InverseViewProjection();
            // Ближняя/дальняя плоскости в NDC. Far = +1 в обеих конвенциях;
            // near = -1 (GL) или 0 (D3D/Vulkan/Metal [0,1]) - спрашиваем backend.
            const float ndcNear = ClipDepthZeroToOne() ? 0.0f : -1.0f;
            const Vec4 nh = invVP * Vec4{ ndcX, ndcY, ndcNear, 1.0f };
            const Vec4 fh = invVP * Vec4{ ndcX, ndcY,  1.0f,   1.0f };
            const Vec3 nw = { nh.x / nh.w, nh.y / nh.w, nh.z / nh.w };
            const Vec3 fw = { fh.x / fh.w, fh.y / fh.w, fh.z / fh.w };
            const Vec3 dir = Normalize(fw - nw);
            return { Position(), dir };
        }
        // Ortho: ray в z=0 плоскости + направление взгляда.
        const Vec2 worldXY = ScreenToWorld(screen);
        return { Vec3{ worldXY.x, worldXY.y, 0.0f }, Forward() };
    }

protected:
    // Источник позы. Standalone-камера хранит её сама; компонент Fire2D::Camera
    // переопределяет на transform своего GameObject'а.
    virtual Vec3 GetPosePosition() const     { return m_Position; }
    virtual Quat GetPoseRotation() const     { return m_Rotation; }
    virtual void SetPosePosition(Vec3 world) { m_Position = world; }
    virtual void SetPoseRotation(Quat world) { m_Rotation = world; }

private:
    // NDC-depth конвенция текущего backend'а (GL [-1,1] → false; D3D/Vulkan/
    // Metal [0,1] → true). Null-safe: без активного device (headless-тесты,
    // standalone до Initialize) → false = GL-конвенция, проекция как раньше.
    static bool ClipDepthZeroToOne() {
        const RHI::IRenderDevice* dev = CurrentDevice();
        return dev && dev->ClipSpaceDepthZeroToOne();
    }

    Vec3     m_Position  = { 0.0f, 0.0f, 10.0f };   // standalone: в 10 ед. перед плоскостью z=0
    Quat     m_Rotation  = Quat::Identity();
    uint32_t m_ViewportW = 1;
    uint32_t m_ViewportH = 1;
};

} // namespace Fire2D::Graphics
