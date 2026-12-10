#pragma once

namespace Fire2D::RHI {

// Какой графический бэкенд работает под капотом. Возвращается из
// IRenderDevice::API(); по мере появления Vulkan/Metal/PICA сюда добавляются
// новые значения.
enum class GraphicsAPI {
    OpenGLES3,   // WebGL2 + OpenGL ES 3.0 (native WGL/GLX или ANGLE)
    Direct3D12,  // Windows 10+
};

// Функция загрузки указателей на GL/Vulkan процедуры. Передаётся в
// IRenderDevice::Initialize() - конкретная реализация (GLAD и window backend)
// зависит от платформы.
using ProcLoaderFn = void* (*)(const char* name);

} // namespace Fire2D::RHI
