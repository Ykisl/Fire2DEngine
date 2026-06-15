#pragma once

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Math/Math.h"
#include <cmath>
#include <cstdint>

namespace Fire2D::Graphics {
using namespace Math;

// Ортографическая 2D-камера. Y-вверх, мир в своих единицах.
//
// Модель:
//   * ViewSize - сколько мировых единиц помещается по ВЫСОТЕ (до учёта zoom).
//     Ширина выводится из aspect окна автоматически.
//   * position/rotation/zoom - стандартные трансформ-поля.
//   * SetViewport(w, h) вызывается при ресайзе окна, чтобы камера знала
//     соотношение сторон.
//
// Применение:
//   Camera2D cam(10.0f);                        // видит 10 единиц по Y
//   cam.SetViewport(win.Width(), win.Height());
//   cam.position = { 5.0f, 3.0f };
//   shader.SetMat4("u_ViewProj", cam.ViewProjection());
class Camera2D {
public:
    // Unity-style controls для Scene::Render sort:
    //   Default    - по transform.position.z (sort along view-Z, sort-axis)
    //   CustomAxis - по dot(pos.XY(), transparencySortAxis); типично (0, 1)
    //                для top-down (объект "ниже" по Y - ближе → рисуется поверх).
    enum class TransparencySortMode { Default, CustomAxis };
    TransparencySortMode transparencySortMode = TransparencySortMode::Default;
    Vec2                 transparencySortAxis = { 0.0f, 1.0f };

    Vec2  position = { 0.0f, 0.0f };
    float rotation = 0.0f; // радианы, вокруг Z
    float zoom     = 1.0f; // > 1 - ближе (объекты крупнее)

    explicit Camera2D(float viewSize = 2.0f) : m_ViewSize(viewSize) {}

    void  SetViewport(uint32_t width, uint32_t height) {
        m_ViewportW = width  > 0 ? width  : 1;
        m_ViewportH = height > 0 ? height : 1;
    }
    void  SetViewSize(float size) { m_ViewSize = size; }
    float ViewSize() const        { return m_ViewSize; }

    uint32_t ViewportWidth()  const { return m_ViewportW; }
    uint32_t ViewportHeight() const { return m_ViewportH; }
    float    Aspect()         const { return (float)m_ViewportW / (float)m_ViewportH; }

    // Ортопроекция: ±halfSize/zoom по Y, ±(halfSize*aspect)/zoom по X.
    Mat4 Projection() const {
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        return Mat4::Ortho(-hw, hw, -hh, hh, -1.0f, 1.0f);
    }

    // Инвертированный трансформ камеры: мир → пространство камеры.
    Mat4 View() const {
        const float c = std::cos(-rotation), s = std::sin(-rotation);
        Mat4 r;
        r(0, 0) =  c;            r(0, 1) = s;
        r(1, 0) = -s;            r(1, 1) = c;
        // translation = -R * position  (инверсия T∘R)
        r(3, 0) = -(c * position.x - s * position.y);
        r(3, 1) = -(s * position.x + c * position.y);
        return r;
    }

    Mat4 ViewProjection() const { return Projection() * View(); }

    // Инверсия ViewProjection: clip-space (NDC, -1..1) → мир. Нужна пост-фх
    // шейдерам (вода и т.п.), чтобы по экранному UV найти мировую позицию
    // пикселя: world.xy = (InvVP * float4(uv*2-1, 0, 1)).xy.
    //
    // Аналитическая (Mat4::Inverse в движке нет, да и не нужен для орто):
    //   InvVP = InvView * InvProj
    //   InvProj  = diag(hw, hh, -1, 1)            (Projection = diag(1/hw,1/hh,-1,1))
    //   InvView  = Translation(position) * RotationZ(rotation)
    // Согласовано 1-в-1 с ScreenToWorld (та же обратная цепочка), численно
    // проверено: VP*InvVP == I. Корректна при position/rotation/zoom/aspect.
    Mat4 InverseViewProjection() const {
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        Mat4 invProj{};
        invProj(0, 0) =  hw;
        invProj(1, 1) =  hh;
        invProj(2, 2) = -1.0f;   // Projection z-scale был -1 → self-inverse
        invProj(3, 3) =  1.0f;
        const Mat4 invView = Mat4::Translation({ position.x, position.y, 0.0f })
                           * Mat4::RotationZ(rotation);
        return invView * invProj;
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

    // Экранные координаты (пиксели, Y-вниз) → мировые.
    Vec2 ScreenToWorld(Vec2 screen) const {
        // Нормализуем в NDC (-1..1, Y-вверх).
        const float ndcX =        (screen.x / (float)m_ViewportW) * 2.0f - 1.0f;
        const float ndcY = 1.0f - (screen.y / (float)m_ViewportH) * 2.0f;
        const float hh = m_ViewSize * 0.5f / zoom;
        const float hw = hh * Aspect();
        const float vx = ndcX * hw;
        const float vy = ndcY * hh;
        // Применяем обратный view: R(rotation) * v + position.
        const float c = std::cos(rotation), sn = std::sin(rotation);
        return { c * vx - sn * vy + position.x,
                 sn * vx +  c * vy + position.y };
    }

    // Мировые → экранные (пиксели, Y-вниз).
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

private:
    uint32_t m_ViewportW = 1;
    uint32_t m_ViewportH = 1;
    float    m_ViewSize  = 2.0f;
};

} // namespace Fire2D::Graphics
