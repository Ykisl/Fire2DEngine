#pragma once

namespace Fire2D {

// Итог одного Scene::Render (одной камеры). Камеры кадра рисуются по очереди:
// сначала камеры с targetTexture, главная - последней, так что после кадра
// Scene::LastRenderStats() описывает главную камеру.
struct RenderStats {
    int activeLights=0, culledLights=0, selectedLights=0, droppedLights=0;
    int rendered      = 0;   // рендереров, переданных в проходы (Render вызван)
    int frustumCulled = 0;   // отсечено пирамидой видимости камеры
};

} // namespace Fire2D
