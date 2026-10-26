#pragma once

namespace Fire2D::Graphics {

// Unity Camera.clearFlags parity. Per-camera background-fill СТРАТЕГИЯ, которую
// интерпретирует RenderPipeline::ApplyCameraClear (НЕ сырой clear-цвет в device -
// Skybox это DRAW). Пайплайн мапит каждое значение в device->Clear(...) и/или
// фоновый draw:
//
//   Skybox     - фон рисуется (cubemap/материал), не glClear. v1: НЕ РЕАЛИЗОВАН -
//                схлопывается в SolidColor в единственной точке интерпретации.
//                Будущий skybox-draw встаёт туда (depth очищен, color пропущен,
//                небо рисуется на дальней плоскости) - fill-in, не рефактор.
//   SolidColor - clear color + depth в фон (ДЕФОЛТ). Цвет = backgroundColor
//                камеры (экранной MainCamera или target) - единый источник фона.
//   Depth      - чистит ТОЛЬКО depth; color остаётся как был. Для двух камер,
//                делящих один target-RT (camera-stacking композит). На ЭКРАННОЙ
//                камере в движковый sceneRT депт всё равно чистится принудительно
//                (forceDepthClear - см. ApplyCameraClear, чтобы не воскресить
//                masked-depth-clear баг).
//   Nothing    - не чистит ни color, ни depth; буфер сохраняется (feedback/
//                аккумуляция, или user-owned target-RT который caller не трогает).
//                ВАЖНО: ПРОЗРАЧНЫЙ композит-RT = SolidColor + backgroundColor.a=0,
//                НЕ Nothing (Nothing = старое содержимое, а не clear-в-прозрачность).
//
// Порядок как в Unity (Skybox первым). Дефолт Fire2D - SolidColor (см.
// BaseCamera::clearFlags инициализатор).
enum class CameraClearFlags {
    Skybox,
    SolidColor,
    Depth,
    Nothing,
};

} // namespace Fire2D::Graphics
