#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/IRenderDevice.h"   // RHI::VertexLayout

#include <memory>
#include <string_view>

namespace Fire2D::Graphics {

class Shader;

// Движковые встроенные шейдеры (.fgs вкомпилированы в Fire2DEngine как
// kShader_*). Гетеры дают проектному коду готовый built-in без ручного
// `extern kShader_...` + IO::ReadShaderData + Shader::Create.
//
// Возвращают ОБЩИЙ кэшированный экземпляр (weak_ptr-кэш): повторные вызовы
// переиспользуют тот же pipeline, он освобождается когда последний держатель
// (Material/SpriteBatch) умер.
//
// Требуют активный RHI device - вызывать из render-кода (OnInit/OnStart/
// Renderer::Render/batch-init), не из конструкторов GameObject. Пример:
//   auto mat = std::make_shared<Material>(BuiltinShaders::Sprite());
//   mat->SetColor("_Tint", Color::Red());
namespace BuiltinShaders {

// Stable asset references for embedded shaders with a fixed vertex layout.
// A lookup by pointer never constructs other pipelines. Custom-layout SDFText
// is deliberately excluded because its layout cannot be inferred from a URI.
FIRE2D_EXPORT std::string_view UriOf(const std::shared_ptr<Shader>& shader);
FIRE2D_EXPORT std::shared_ptr<Shader> LoadByUri(std::string_view uri);

// texture * vertex-color * _Tint (+ keyword ALPHA_TEST). Тот же шейдер, что
// крутит SpriteBatch/SpriteRenderer.
FIRE2D_EXPORT std::shared_ptr<Shader> Sprite();

// Линии/Debug-overlay/ShapeRenderer: i.color * _Tint * sample(_MainTex).
// _MainTex по умолчанию "white" → color-only для обычных линий.
FIRE2D_EXPORT std::shared_ptr<Shader> Line();

// Финальный проход кадра в backbuffer (Unity URP UberPost + FinalPost): keyword'ы
// _SHARP_UPSCALE, _COLOR_GRADING (экспозиция + LUT), _BLOOM, _LINEAR_TO_SRGB -
// включает движок (RenderHost::PresentFrame, ApplyFinalGrading); без них - копия.
FIRE2D_EXPORT std::shared_ptr<Shader> FinalPost();

// Копия текстуры 1:1 (Unity CoreBlit): Graphics::Blit без своего материала.
FIRE2D_EXPORT std::shared_ptr<Shader> Blit();

// Запекание цветокоррекции и тонмаппера в LUT (Unity LutBuilderHdr) - рисует
// ColorGradingLutRenderer: _LutSize, _ColorFilter, _GradeParams.
FIRE2D_EXPORT std::shared_ptr<Shader> ColorGradingLut();

// Резолв post-fx occluder stencil -> R8 mask: fullscreen quad возвращает
// R=1; движок гейтит per-draw stencil-TEST'ом (см. PostFxMask/OccluderStencil).
FIRE2D_EXPORT std::shared_ptr<Shader> MaskResolve();

// SDF-текст (per-vertex weight для TMP-style bold). Вершинный формат шире
// стандартного Vertex, поэтому layout передаётся явно - UI-слой даёт
// UI::VertexSDFTextLayout(). НЕ кэшируется (layout - параметр).
FIRE2D_EXPORT std::shared_ptr<Shader> SDFText(const RHI::VertexLayout& vertexLayout = {});

// Неосвещённый 3D-шейдер (Unity URP Unlit): _MainTex * цвет вершин * _Tint, без
// света. Vertex layout = VertexLitLayout (модели .fmesh, Primitives::Lit*).
// MeshRenderer (u_Model) и Graphics::DrawMeshInstanced (вариант INSTANCING_ON
// включается сам) - один материал. Opaque; keyword ALPHA_TEST (_Cutoff).
// Отбрасывает тень и попадает в экранный AO встроенными проходами.
FIRE2D_EXPORT std::shared_ptr<Shader> Unlit();

// Per-object refraction/water (transparent bucket). Сэмплит scene-color grab
// `_SceneColor` (снимок opaque-прохода за объектом) с волновым смещением =
// рефракция + опциональное planar-отражение. Требует
// material->SetGrabsSceneColor(true) - движок снимает grab и биндит `_SceneColor`
// сам. Vertex layout = StandardVertexLayout (как Sprite). Вода/стекло/heat-haze.
FIRE2D_EXPORT std::shared_ptr<Shader> Refraction();

// Освещаемый 3D-шейдер: Light-компоненты + ambient сцены (Scene::renderSettings),
// metallic/smoothness (Unity Standard), нормированный Blinn-Phong. Vertex
// layout = VertexLitLayout (pos + normal + uv + color) - модели .fmesh
// (Assets::LoadModel ставит его сам) и Primitives::LitCube/LitSphere/LitPlane.
// Работает и с MeshRenderer (u_Model), и с Graphics::DrawMeshInstanced
// (вариант INSTANCING_ON включается автоматически). Opaque; keyword ALPHA_TEST.
// Properties: _MainTex, _Tint, _Metallic, _Smoothness, _Specular,
// _EmissionColor, _EmissionMap, _Cutoff. Модели: материалы не-PBR (Phong / Lambert).
FIRE2D_EXPORT std::shared_ptr<Shader> SimpleLit();

// PBR-шейдер (Unity URP Lit, metallic workflow): модель LightingPBR (GGX), отражение
// окружения от ambient сцены, карты в раскладке glTF - _MetallicRoughnessMap (G -
// roughness, B - metallic; ORM подходит как есть), _OcclusionMap (R) + _OcclusionStrength
// (только окружающий свет), _EmissionMap. Остальное как у SimpleLit: _MainTex, _Tint,
// _Metallic, _Smoothness, _EmissionColor, _Cutoff (ALPHA_TEST), VertexLit, MeshRenderer и
// instancing. Assets::LoadModel ставит его PBR-материалам (glTF, PBR FBX).
FIRE2D_EXPORT std::shared_ptr<Shader> Lit();

// Отбрасыватель тени (Render::ShadowPass): VertexLit-меш в карту теней,
// ALPHA_TEST - вырез по _MainTex/_Tint/_Cutoff. twoSided - без отсечения
// граней (материалы с cull Off, ShadowCastingMode::TwoSided).
FIRE2D_EXPORT std::shared_ptr<Shader> ShadowCaster(bool twoSided);

// Глубина и нормали камеры (Render::DepthNormalsPass, экранный AO): VertexLit-меш,
// цвет - нормаль в пространстве камеры; ALPHA_TEST и twoSided - как у ShadowCaster.
FIRE2D_EXPORT std::shared_ptr<Shader> DepthNormals(bool twoSided);

// Экранный AO (Graphics::AmbientOcclusionRenderer): GTAO / AO_BLUR / AO_UPSAMPLE.
FIRE2D_EXPORT std::shared_ptr<Shader> AmbientOcclusion();

// Bloom (Graphics::BloomRenderer): keyword'ы BLOOM_PREFILTER / BLOOM_UPSAMPLE.
FIRE2D_EXPORT std::shared_ptr<Shader> Bloom();

// Объёмный туман (Graphics::VolumetricFog): марш лучей / FOG_COMPOSITE - сборка.
FIRE2D_EXPORT std::shared_ptr<Shader> VolumetricFog();

// Элемент блика в объективе (Graphics::LensFlareRenderer).
FIRE2D_EXPORT std::shared_ptr<Shader> LensFlare();

} // namespace BuiltinShaders
} // namespace Fire2D::Graphics
