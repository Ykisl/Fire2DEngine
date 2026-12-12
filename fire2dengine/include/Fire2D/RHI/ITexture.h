#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/RHITypes.h"

namespace Fire2D::RHI {

// 2D-текстура в GPU-памяти. Реальная семантика и формат зависят от
// бэкенда (GL/WebGL2 сейчас), но интерфейс одинаков для всех.
class FIRE2D_EXPORT ITexture {
public:
    virtual ~ITexture() = default;

    virtual uint32_t    Width()  const = 0;
    virtual uint32_t    Height() const = 0;
    virtual PixelFormat Format() const = 0;

    // Обновить прямоугольный регион пикселями того же формата, что у
    // текстуры. offsetX+width и offsetY+height не должны выходить за границы.
    virtual void Update(const void* data,
                        uint32_t offsetX, uint32_t offsetY,
                        uint32_t width,   uint32_t height) = 0;

    // Нативный GPU-handle для interop (ImGui::Image, debug tools).
    // OpenGL: GLuint texture ID. Другие бэкенды - свои конвенции.
    virtual uintptr_t NativeHandle() const = 0;

    // Full-width, top-down RGBA16F rows for an unpublished texture. The
    // backend translates the origin and reports staging failures to the caller.
    virtual bool UploadHalfRows(uint32_t, uint32_t, uint32_t,
                                const void*) { return false; }
};

} // namespace Fire2D::RHI
