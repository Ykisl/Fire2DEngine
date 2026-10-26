#pragma once

namespace Fire2D::RHI {

// Какой графический бэкенд работает под капотом. Возвращается из
// IRenderDevice::API(). Сейчас только один; по мере появления Vulkan/Metal/
// D3D/PICA сюда добавляются новые значения.
enum class GraphicsAPI {
    OpenGLES3, // WebGL2 + OpenGL ES 3.0
};

// Функция загрузки указателей на GL/Vulkan процедуры. Передаётся в
// IRenderDevice::Initialize() - конкретная реализация (GLAD/GLFW/EGL)
// зависит от платформы.
using ProcLoaderFn = void* (*)(const char* name);

} // namespace Fire2D::RHI
