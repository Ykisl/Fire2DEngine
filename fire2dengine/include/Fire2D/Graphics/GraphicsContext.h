#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <memory>
#include <span>
#include <string_view>

namespace Fire2D::Graphics {

class BaseCamera; // fwd - low-level камера (см. BaseCamera.h); компонент - Fire2D::Camera
class Mesh;
class Material;
class Texture;

// --- Текущее устройство рендеринга -----------------------------------------
// Application выставляет его в конструкторе и снимает в деструкторе; фабрики
// Graphics-слоя берут устройство отсюда, чтобы прикладной код не передавал
// его каждый раз.
FIRE2D_EXPORT void                SetCurrentDevice(RHI::IRenderDevice* device);
FIRE2D_EXPORT RHI::IRenderDevice* CurrentDevice();
// Возможность текущего устройства (Unity SystemInfo.supportsRayTracing /
// supportsInstancing ...): IsFeatureSupported(RHI::DeviceFeature::RayTracing).
// Нет устройства - false.
FIRE2D_EXPORT bool IsFeatureSupported(RHI::DeviceFeature feature);

// --- Главная камера --------------------------------------------------------
// В сцене может существовать произвольное число BaseCamera. «Главная» -
// та, через которую движок рендерит в главный экран. В будущем
// второстепенные камеры будут получать targetTexture и рендерить в
// render target'ы (мини-карта, превью, отражения - паттерн Unity).
//
// Application автоматически синхронизирует viewport главной камеры с
// размером окна каждый кадр.
FIRE2D_EXPORT void       SetMainCamera(BaseCamera* cam);
FIRE2D_EXPORT BaseCamera*  MainCamera();

// --- Scene-color grab (refraction / `_SceneColor`) -------------------------
// Application регистрирует snapshot opaque-цвета (SceneColorGrab) на время Pass2
// (transparent); SpriteBatch::Flush биндит его custom-материалам по имени
// `_SceneColor` для рефракции/отражения. nullptr вне grab-кадра (шейдер берёт
// дефолт "black"). Engine-driven - игра НЕ ставит вручную.
FIRE2D_EXPORT void SetSceneColorTexture(std::shared_ptr<Texture> tex);
FIRE2D_EXPORT const std::shared_ptr<Texture>& SceneColorTexture();

// --- Camera depth grab (`_CameraDepthTexture`, Unity) ----------------------
// RenderPipeline регистрирует snapshot opaque-DEPTH (DepthGrab) когда у
// MainCamera depthTextureMode != None; SpriteBatch::Flush (transparent-
// материалы) и PostBlitter (post-fx) биндят его по имени `_CameraDepthTexture`
// для soft particles / fog / outline / DoF. nullptr вне depth-кадра (шейдер
// берёт дефолт "far" = white). Engine-driven - игра НЕ ставит вручную.
// Сэмпл даёт RAW depth в .r; линеаризуй LinearEyeDepth/Linear01Depth в шейдере.
FIRE2D_EXPORT void SetCameraDepthTexture(std::shared_ptr<Texture> tex);
FIRE2D_EXPORT const std::shared_ptr<Texture>& CameraDepthTexture();

// --- Frame timing ---------------------------------------------------------
// Application::Frame() выставляет dt текущего кадра, чтобы Shader::Bind
// мог заполнить u_DeltaTime в EngineConstants. SmoothDt - exponential
// moving average (a=0.1), помогает шейдерам, которым нужно «спокойное» dt
// (motion blur, smooth fade).
FIRE2D_EXPORT void  SetFrameDeltaTime(float dt);
FIRE2D_EXPORT float LastDeltaTime();
FIRE2D_EXPORT float SmoothDeltaTime();

// Render-time interpolation alpha ∈ [0, 1). Application::Frame() выставляет
// перед render'ом: alpha = m_FixedAccum / m_FixedStep. SpriteBatch + Camera
// follow используют для lerp(prev, cur, alpha) → плавное движение независимо
// от variance compute-dt vs uniform vsync display rate. См. CLAUDE.md
// "render interpolation".
FIRE2D_EXPORT void  SetRenderAlpha(float alpha);
FIRE2D_EXPORT float RenderAlpha();

// --- Per-draw MODEL matrix (Unity UNITY_MATRIX_M) -------------------------
// Default identity. MeshRenderer ставит TRS объекта перед mesh->Draw, движок
// пишет это в EngineConstants.u_Model в Shader::Bind, MeshRenderer сбрасывает в
// identity после. Batched sprite/line (world-baked верты) u_Model игнорируют -
// их шейдеры на него не ссылаются, и значение всё равно identity между мешами.
FIRE2D_EXPORT void              SetModelMatrix(const Math::Mat4& m);
FIRE2D_EXPORT const Math::Mat4& ModelMatrix();

// --- Per-draw приём теней (Unity Renderer.receiveShadows) ------------------
// Default true. MeshRenderer / SkinnedMeshRenderer ставят своё значение перед
// draw'ом и возвращают true после; движок пишет его в EngineConstants
// (u_ReceiveShadows), GetLight шейдера даёт shadowAttenuation = 1 при false.
FIRE2D_EXPORT void SetReceiveShadows(bool receive);
FIRE2D_EXPORT bool ReceiveShadows();

// --- Глобальные текстуры шейдеров (Unity Shader.SetGlobalTexture) ----------
// Текстура по имени для ВСЕХ материалов: Material::ApplyPass привязывает её к
// sampler'у шейдера с этим именем, если сам материал такую текстуру не задал.
// nullptr - убрать. Движок держит так карту теней (_ShadowMap, см. Shadows.h).
FIRE2D_EXPORT void SetGlobalTexture(std::string_view name, std::shared_ptr<Texture> tex);
FIRE2D_EXPORT std::shared_ptr<Texture> GlobalTexture(std::string_view name);

// --- GPU Instancing -------------------------------------------------------
// Phase 2 (см. CLAUDE.md). Unity-parity static API.
//
// Рисует `instances.size()` копий `mesh` с разными model-матрицами,
// материалом `material` за минимум draw calls. Auto-chunking: при
// instances.size() > kMaxInstancesPerBatch (1024) разбивает на N chunk'ов,
// каждый - один device->DrawIndexedInstanced.
//
// Шейдер должен:
//   • Прочитать SV_INSTANCEID (int id : SV_InstanceID) в VS-входе.
//   • Прочитать model = GetInstanceModel(id) или u_InstanceModels[id]
//     (Fire2DShaderc авто-инжектит cbuffer InstanceConstants при ссылке).
//   • Использовать model в pos: float4 worldPos = mul(model, float4(i.pos, 1));
//
// Backward compat: существующий Mesh::Draw() путь не затронут. У material
// должны быть подходящие render state'ы и vertex layout (Vertex для 3D
// сцен). Используется MainCamera (через EngineConstants UBO как обычно) -
// caller должен убедиться что main camera установлена и в нужном режиме
// (Orthographic/Perspective).
//
// Шейдер с `#pragma multi_compile _ INSTANCING_ON` (built-in SimpleLit) рисуется
// вариантом INSTANCING_ON автоматически - один и тот же материал годится и для
// MeshRenderer (u_Model), и для instancing'а (Unity multi_compile_instancing).
FIRE2D_EXPORT void DrawMeshInstanced(Mesh& mesh, Material& material,
                                      std::span<const Math::Mat4> instances);

// Один сабмеш (Unity Graphics.DrawMeshInstanced(mesh, submeshIndex, ...)).
FIRE2D_EXPORT void DrawMeshInstanced(Mesh& mesh, uint32_t subMeshIndex, Material& material,
                                      std::span<const Math::Mat4> instances);

} // namespace Fire2D::Graphics
