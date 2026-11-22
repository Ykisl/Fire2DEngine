#pragma once

#include <iosfwd>
#include <string>
#include <string_view>

namespace Fire2D::Shaderc {

// Общий вход в освещение (как URP: SurfaceData + InputData + UniversalFragmentPBR):
// шейдер описывает поверхность, движок считает свет - ambient с AO, все источники
// с тенями, эмиссию. Новые возможности освещения (AO материала, лайтмапы, тени
// point/spot) приходят во все такие шейдеры правкой этой функции.
//
//   InputData   input   = InitializeInputData(i.positionWS, i.normalWS, i.pos);
//   SurfaceData surface = InitializeSurfaceData();
//   surface.albedo = ...; surface.smoothness = ...;
//   return FragmentLit(input, surface);
//
// Своя модель света на источник - `#pragma lighting Toon` + функция
//   float3 LightingToon(SurfaceData s, Light light, InputData i)
// (как Lighting<Имя> у Unity Surface Shaders); без прагмы - LightingStandard.

// Pass зовёт общий вход (по ссылкам на имена в тексте) или объявил свою модель.
bool NeedsLitSurface(std::string_view passSource);

// Имя модели из `#pragma lighting Name` ("" - нет прагмы). Функция модели -
// "Lighting" + имя.
std::string FindLightingModel(std::string_view passSource);

// Корректное имя модели: [A-Za-z_][A-Za-z0-9_]*.
bool IsValidLightingModelName(std::string_view name);

// SurfaceData / InputData / Init* / LightingStandard / FragmentLit. Нужны уже
// вставленные LightConstants (GetLight, SampleAmbient, Lighting*) и экранный AO.
// model - имя из прагмы ("" - Standard): для своей - объявление её функции
// (определяет её шейдер ниже) и вызов из цикла по источникам.
void AppendLitSurface(std::ostream& o, std::string_view model);

} // namespace Fire2D::Shaderc
