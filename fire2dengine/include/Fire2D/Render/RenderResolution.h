#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/Viewport.h"

#include <cstdint>

namespace Fire2D::Render {

// Как кадр фиксированного внутреннего разрешения ложится в окно
// (Application::SetRenderResolution). Unity Pixel Perfect Camera / Godot
// viewport stretch: сцена рисуется в RT ровно renderW x renderH пикселей,
// present масштабирует её в backbuffer, остаток окна - чёрные поля.
enum class PresentScaling : uint8_t {
    Integer,  // наибольший ЦЕЛЫЙ масштаб, по центру - пиксели одинакового размера
    Fit,      // наибольший масштаб с сохранением пропорций (может быть нецелым)
    Stretch,  // на всё окно, пропорции не сохраняются
};

struct RenderResolution {
    uint32_t       width   = 0;   // 0 x 0 = выключено: сцена в разрешении окна
    uint32_t       height  = 0;
    PresentScaling scaling = PresentScaling::Integer;

    bool IsFixed() const { return width != 0 && height != 0; }
};

// Прямоугольник (в пикселях окна, bottom-left origin как RHI::Viewport), в
// который present кладёт кадр srcW x srcH на окне dstW x dstH. Integer при
// окне меньше кадра падает в Fit (масштаб < 1 лучше, чем обрезка). Пустой
// прямоугольник при нулевых размерах (свёрнутое окно).
FIRE2D_EXPORT RHI::Viewport ComputePresentViewport(uint32_t srcW, uint32_t srcH,
                                                   uint32_t dstW, uint32_t dstH,
                                                   PresentScaling scaling);

} // namespace Fire2D::Render
