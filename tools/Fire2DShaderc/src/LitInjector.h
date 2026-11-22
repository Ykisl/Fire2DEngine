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
// Модель света: без прагмы - LightingStandard (Lambert + нормированный Blinn-Phong,
// математика SimpleLit); `#pragma lighting PBR` - LightingPBR (GGX, как URP Lit). Своя -
// `#pragma lighting Toon` + функция на источник
//   float3 LightingToon(SurfaceData s, Light light, InputData i)
// (как Lighting<Имя> у Unity Surface Shaders) и, необязательно, непрямой свет
//   float3 LightingToon_GI(SurfaceData s, InputData i)   // без затенения - его множит FragmentLit
// (как Lighting<Имя>_GI у Unity); без неё - LightingStandard_GI. Имена Standard и PBR -
// встроенные (свою функцию с таким именем не объявлять).

// Pass зовёт общий вход (по ссылкам на имена в тексте) или объявил свою модель.
bool NeedsLitSurface(std::string_view passSource);

// Имя модели из `#pragma lighting Name` ("" - нет прагмы). Функция модели -
// "Lighting" + имя.
std::string FindLightingModel(std::string_view passSource);

// Корректное имя модели: [A-Za-z_][A-Za-z0-9_]*.
bool IsValidLightingModelName(std::string_view name);

// SurfaceData / InputData / Init* / встроенные модели (Standard, PBR + BRDFData) /
// FragmentLit. Нужны уже вставленные LightConstants (GetLight, SampleAmbient, Lighting*) и
// экранный AO. model - имя из прагмы ("" - Standard): для своей - объявления её функций
// (определяет шейдер ниже; _GI - если она есть в passSource) и вызовы из FragmentLit.
void AppendLitSurface(std::ostream& o, std::string_view model, std::string_view passSource);

} // namespace Fire2D::Shaderc
