#pragma once

namespace Fire2D {

// Automatic keeps the small uniform path for up to 16 visible lights.
// Reference evaluates the same packed lights in one screen-sized tile.
enum class LightingPath { Automatic, Forward, ForwardPlus, Reference };
inline constexpr int kForwardPlusLimit = 512;

// Итог одного Scene::Render (одной камеры). Камеры кадра рисуются по очереди:
// сначала камеры с targetTexture, главная - последней, так что после кадра
// Scene::LastRenderStats() описывает главную камеру.
struct RenderStats {
    int tileCount=0, tileSize=0, tileLightReferences=0, maxLightsPerTile=0;
    int activeLights=0, culledLights=0, selectedLights=0, droppedLights=0;
    int rendered      = 0;   // рендереров, переданных в проходы (Render вызван)
    int frustumCulled = 0;   // отсечено пирамидой видимости камеры
};

} // namespace Fire2D
