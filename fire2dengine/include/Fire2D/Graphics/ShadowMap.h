#pragma once

#include "Fire2D/Fire2DExport.h"

#include <memory>

namespace Fire2D::Graphics {

class Texture;

// Карта теней для освещаемых шейдеров - глобальная текстура "_ShadowMap"
// (SetGlobalTexture; объявляет и сэмплит её код, который Fire2DShaderc
// инжектит в GetLight). Глубина со сравнением: атлас каскадов кадра
// (Render::ShadowPass) или пустая карта.
inline constexpr const char* kShadowMapTextureName = "_ShadowMap";

// 1x1, глубина 1.0 со сравнением - "теней нет". Сэмплер карты теней
// (sampler2DShadow / SamplerComparisonState) всегда должен видеть такую
// текстуру, даже когда теней нет: GL/WebGL не терпят обычную текстуру на нём.
// Создаётся лениво - вне прохода рисования (меняет render target).
FIRE2D_EXPORT std::shared_ptr<Texture> EmptyShadowMap();

// Глобальная _ShadowMap = пустая карта, если её ещё нет. Безопасная точка -
// начало кадра (RenderPipeline), до привязки render target'ов.
FIRE2D_EXPORT void EnsureShadowMapBound();

// Отпустить пустую карту и глобальные текстуры (shutdown / потеря устройства).
FIRE2D_EXPORT void ResetShadowMaps();

} // namespace Fire2D::Graphics
