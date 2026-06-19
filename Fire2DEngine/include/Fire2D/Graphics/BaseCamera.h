#pragma once

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/CameraClearFlags.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/Math/Math.h"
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
//   * ProjectionType - Orthographic (default - 2D, как было) или Perspective.
//   * ViewSize (Ortho) - сколько мировых единиц помещается по ВЫСОТЕ.
//     Ширина выводится из aspect окна автоматически.
//   * fov/nearClipPlane/farClipPlane (Perspective) - стандартный 3D-фрустум.
//   * position - 2D-позиция (Vec2). Под perspective z-плоскость камеры
//     задаётся `position3D.z` (default 10 единиц вперёд от мира).
//   * forward/up - ориентация для perspective (default смотрит -Z).
//   * SetViewport(w, h) вызывается при ресайзе окна - камера знает aspect.
//
// Применение (2D, как раньше):
//   Camera cam(10.0f);                          // ortho, видит 10 единиц по Y
//   cam.SetViewport(win.Width(), win.Height());
//   cam.position = { 5.0f, 3.0f };
//   shader.SetMat4("u_ViewProj", cam.ViewProjection());
//
// Применение (3D, новое):
//   Camera cam;
//   cam.projectionType = ProjectionType::Perspective;
//   cam.fov     = 60.0f * Mathf::Deg2Rad;
//   cam.nearClipPlane = 0.1f; cam.farClipPlane = 1000.0f;
//   cam.position3D = { 0, 5, 10 };
//   cam.forward    = Normalize(Vec3{ 0, -0.3f, -1 });
class BaseCamera {
public:
    // Unity-style transparency sort (Scene::Render считает depth по ЦЕНТРУ
    // рендерера в world). Метрика camera-relative (как в Unity), НЕ сырой Z:
    //   Default      - Perspective-камера → Perspective; Ortho → Orthographic.
    //   Perspective  - дистанция от позиции камеры |center - camPos| (ближе=поверх).
    //   Orthographic - проекция на направление взгляда dot(center, forward).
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

    // --- Common controls (оба режима) -------------------------------------
    Vec2  position = { 0.0f, 0.0f };
    float rotation = 0.0f; // радианы, вокруг Z
    float zoom     = 1.0f; // > 1 - ближе (объекты крупнее) - только Ortho

    // --- Projection mode --------------------------------------------------
    // Default - Orthographic (legacy 2D-поведение, все существующие demo работают).
    enum class ProjectionType { Orthographic, Perspective };
    ProjectionType projectionType = ProjectionType::Orthographic;

    // --- Clip-плоскости + позиция камеры (оба режима, Unity-parity) -------
    float fov   = 60.0f * 3.14159265f / 180.0f; // fovY в радианах (~60°), перспектива
    // nearClipPlane/farClipPlane - ДИСТАНЦИИ плоскостей клипа от камеры (имена и
    // семантика как в Unity Camera.nearClipPlane/farClipPlane). Perspective:
    // стандартный фрустум. Orthographic: камера отодвинута на position3D.z вдоль
    // -Z, видимы мир-Z ∈ [position3D.z - farClipPlane, position3D.z -
    // nearClipPlane]. Дефолты (0.1/1000, z=10) → видимы мир-Z ∈ [-990, 9.9]
    // (контент у z=0 ок). Z в 2D = ось сортировки слоёв.
    float nearClipPlane = 0.1f;
    float farClipPlane  = 1000.0f;
    // Полная 3D-позиция камеры. Ortho: xy берётся из `position` (Vec2), z - из
    // position3D.z (default 10 = отступ камеры от плоскости z=0, как в Unity).
    Vec3  position3D = { 0.0f, 0.0f, 10.0f };
    // Направление взгляда (single from eye to target). По умолчанию -Z.
    Vec3  forward    = { 0.0f, 0.0f, -1.0f };
    // Вертикаль камеры (для LookAt). По умолчанию +Y.
    Vec3  up         = { 0.0f, 1.0f, 0.0f };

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

    // Override проекционной матрицы (Unity Camera.projectionMatrix /
    // CalculateObliqueMatrix). Когда задан - Projection() возвращает его вместо
    // ortho/perspective-сборки (oblique near-plane для planar-зеркал, кастом-
    // фрустумы). std::nullopt (дефолт) = выключено. InverseViewProjection /
    // RayFromScreen наследуют его автоматически (композят Projection()).
    std::optional<Mat4> projectionOverride;

    BaseCamera() = default;
    explicit BaseCamera(float viewSize) : m_ViewSize(viewSize) {}

    void  SetViewport(uint32_t width, uint32_t height) {
        m_ViewportW = width  > 0 ? width  : 1;
        m_ViewportH = height > 0 ? height : 1;
    }
    void  SetViewSize(float size) { m_ViewSize = size; }
    float ViewSize() const        { return m_ViewSize; }

    uint32_t ViewportWidth()  const { return m_ViewportW; }
    uint32_t ViewportHeight() const { return m_ViewportH; }
    float    Aspect()         const { return (float)m_ViewportW / (float)m_ViewportH; }

    // Projection: ветвится по projectionType. NDC-depth конвенция (GL [-1,1] vs
    // D3D/Vulkan/Metal [0,1]) берётся у backend'а через ClipDepthZeroToOne() -
    // НЕ хардкодится, чтобы 2-й GPU-бэкенд не требовал правок камеры. На GL
    // (ClipDepthZeroToOne()==false) матрицы БАЙТ-идентичны прежним.
    Mat4 Projection() const {
        if (projectionOverride) return *projectionOverride;   // Unity projectionMatrix
        const bool zo = ClipDepthZeroToOne();
        if (projectionType == ProjectionType::Perspective) {
            return Mat4::Perspective(fov, Aspect(), nearClipPlane, farClipPlane, zo);
        }
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        // Unity-parity: камера отодвинута на position3D.z вдоль -Z, near/far -
        // ДИСТАНЦИИ. View-Z контента = worldZ - position3D.z (негативно, в front).
        // Mat4::Ortho (стандартный glOrtho-знак) с положительными zNear/zFar
        // маппит view-Z ∈ [-zFar, -zNear] → NDC. Передаём near/far напрямую
        // (НЕ негируем - иначе диапазон уезжает за NDC и всё клиппится).
        return Mat4::Ortho(-hw, hw, -hh, hh, nearClipPlane, farClipPlane, zo);
    }

    // Инвертированный трансформ камеры: мир → пространство камеры.
    Mat4 View() const {
        if (projectionType == ProjectionType::Perspective) {
            return Mat4::LookAt(position3D, position3D + forward, up);
        }
        const float c = std::cos(-rotation), s = std::sin(-rotation);
        Mat4 r;
        r(0, 0) =  c;            r(0, 1) = s;
        r(1, 0) = -s;            r(1, 1) = c;
        // translation = -R * position  (инверсия T∘R). Z: камера отодвинута на
        // position3D.z (rotation вокруг Z не трогает z) → view-Z = worldZ - z.
        r(3, 0) = -(c * position.x - s * position.y);
        r(3, 1) = -(s * position.x + c * position.y);
        r(3, 2) = -position3D.z;
        return r;
    }

    Mat4 ViewProjection() const { return Projection() * View(); }

    // Инверсия ViewProjection: clip-space (NDC, -1..1) → мир. Нужна пост-фх
    // шейдерам (вода и т.п.), чтобы по экранному UV найти мировую позицию
    // пикселя: world.xy = (InvVP * float4(uv*2-1, 0, 1)).xy.
    //
    // Численная инверсия (оба режима). Ortho-проекция теперь offset-модель
    // (камера на position3D.z + near/far дистанции), и аналитическая форма с
    // z-offset легко даёт знаковые ошибки - Mat4::Inverse надёжнее, а зовётся
    // раз в кадр (не per-pixel) → overhead неважен. В ортографии xy не зависит
    // от z, поэтому post-fx (world.xy на NDC z=0) корректен при любом z-offset.
    Mat4 InverseViewProjection() const {
        return Mat4::Inverse(ViewProjection());
    }

    // --- Мировые границы видимой области ---------------------------------
    // Половинный размер видимого прямоугольника в мировых единицах
    // (с учётом zoom и aspect). По Y = ViewSize/2/zoom, по X - с aspect.
    Vec2 HalfViewSize() const {
        const float hh = m_ViewSize * 0.5f / zoom;
        return { hh * Aspect(), hh };
    }

    // Осевой AABB видимой области вокруг камеры, с учётом rotation.
    // При нулевом повороте совпадает с самим view-прямоугольником;
    // при повороте даёт слегка расширенный прямоугольник, описанный
    // вокруг повернутого view - этого достаточно для culling'а и для
    // логики «держать объект в кадре».
    Rect VisibleWorldBounds() const {
        const Vec2 h = HalfViewSize();
        const float c = std::fabs(std::cos(rotation));
        const float s = std::fabs(std::sin(rotation));
        const float dx = h.x * c + h.y * s;
        const float dy = h.x * s + h.y * c;
        return Rect{ position.x - dx, position.y - dy, 2.0f * dx, 2.0f * dy };
    }

    // 4 угла видимой области в мировых координатах (с учётом rotation).
    // Порядок: bottom-left, bottom-right, top-right, top-left.
    void VisibleWorldCorners(Vec2 out[4]) const {
        const Vec2 h = HalfViewSize();
        const float c = std::cos(rotation);
        const float s = std::sin(rotation);
        const Vec2 local[4] = {
            { -h.x, -h.y }, {  h.x, -h.y }, {  h.x,  h.y }, { -h.x,  h.y }
        };
        for (int i = 0; i < 4; ++i) {
            out[i] = { c * local[i].x - s * local[i].y + position.x,
                       s * local[i].x + c * local[i].y + position.y };
        }
    }

    // Сделать эту камеру главной - движок будет использовать её в
    // основном render-pass'е и автоматически обновлять ей viewport
    // по размеру окна. Ранее активная камера становится неактивной.
    void MakeMain() { SetMainCamera(this); }
    bool IsMain() const { return MainCamera() == this; }

    // TODO: targetTexture (render-to-texture) - появится вместе с
    // ITexture/IFramebuffer, после чего второстепенные камеры смогут
    // рендерить в отдельные текстуры (мини-карта, превью, зеркала).

    // Экранные координаты (пиксели, Y-вниз) → мировые (Vec2 z-plane semantics).
    // Под perspective возвращает точку на ближней плоскости (camera near).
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
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        const float vx = ndcX * hw;
        const float vy = ndcY * hh;
        // Применяем обратный view: R(rotation) * v + position.
        const float c = std::cos(rotation), sn = std::sin(rotation);
        return { c * vx - sn * vy + position.x,
                 sn * vx +  c * vy + position.y };
    }

    // Мировые → экранные (пиксели, Y-вниз). Vec2-плоскостная сокращёнка для
    // 2D ortho-сцен (rotation/zoom вокруг Z). Для perspective / глубины бери
    // Vec3-перегрузку WorldToScreen(Vec3) ниже (Unity WorldToScreenPoint).
    Vec2 WorldToScreen(Vec2 world) const {
        const Vec2 rel = world - position;
        const float c = std::cos(-rotation), sn = std::sin(-rotation);
        const float vx = c * rel.x - sn * rel.y;
        const float vy = sn * rel.x +  c * rel.y;
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        const float ndcX = vx / hw;
        const float ndcY = vy / hh;
        return {        (ndcX + 1.0f) * 0.5f * (float)m_ViewportW,
                 (1.0f - ndcY)        * 0.5f * (float)m_ViewportH };
    }

    // --- Vec3 (полный 3D, Unity ScreenToWorldPoint / WorldToScreenPoint) ----
    // Движок 3D-готов (perspective). Эти версии работают в ОБОИХ режимах и
    // несут глубину; Vec2-перегрузки выше - 2D-плоскостная сокращёнка.

    // Мир (Vec3) → экран: x,y = пиксели (Y-вниз), z = ДИСТАНЦИЯ от камеры в
    // мировых единицах вдоль forward (Unity WorldToScreenPoint.z). Корректно в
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
    // forward. Round-trip с WorldToScreen(Vec3). Корректно в ortho И perspective.
    Vec3 ScreenToWorld(Vec3 screen) const {
        const Ray  r   = RayFromScreen(Vec2{ screen.x, screen.y });
        const Vec3 fwd = Normalize(forward);
        // Позиция камеры в мире: perspective → position3D; ortho → камера
        // отодвинута на position3D.z вдоль -Z над плоскостью (position.xy).
        const Vec3 camOrigin = (projectionType == ProjectionType::Perspective)
            ? position3D
            : Vec3{ position.x, position.y, position3D.z };
        const float denom = Dot(r.direction, fwd);
        // Луч параллелен плоскости камеры (вырожденный случай) → отдаём origin.
        if (std::fabs(denom) < 1e-6f) return r.origin;
        // Точка на луче, чья проекция на forward = screen.z (дистанция от камеры).
        const float t = (screen.z - Dot(r.origin - camOrigin, fwd)) / denom;
        return r.origin + r.direction * t;
    }

    // 3D-ray из экранной точки в мир - под perspective: origin = camera 3D-pos,
    // direction нормализован от camera к точке на дальней плоскости. Под Ortho:
    // origin = ScreenToWorld (точка в z=0 плоскости), direction = forward (-Z
    // по дефолту для воспринимаемого 2D-снаружи; перпендикуляр плоскости).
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
            return { position3D, dir };
        }
        // Ortho: ray в z=0 плоскости + forward direction (perpendicular из камеры).
        const Vec2 worldXY = ScreenToWorld(screen);
        return { Vec3{ worldXY.x, worldXY.y, 0.0f }, forward };
    }

private:
    // NDC-depth конвенция текущего backend'а (GL [-1,1] → false; D3D/Vulkan/
    // Metal [0,1] → true). Null-safe: без активного device (headless-тесты,
    // standalone до Initialize) → false = GL-конвенция, проекция как раньше.
    static bool ClipDepthZeroToOne() {
        const RHI::IRenderDevice* dev = CurrentDevice();
        return dev && dev->ClipSpaceDepthZeroToOne();
    }

    uint32_t m_ViewportW = 1;
    uint32_t m_ViewportH = 1;
    float    m_ViewSize  = 2.0f;
};

} // namespace Fire2D::Graphics
