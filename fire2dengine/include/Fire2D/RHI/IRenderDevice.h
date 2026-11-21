#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/RHI/BlendState.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/DeviceFeature.h"
#include "Fire2D/RHI/GpuTiming.h"
#include "Fire2D/RHI/DeviceInitInfo.h"
#include "Fire2D/RHI/StencilState.h"
#include "Fire2D/RHI/RHITypes.h"
#include "Fire2D/RHI/TextureOrigin.h"
#include "Fire2D/RHI/IShader.h"
#include "Fire2D/RHI/IBuffer.h"
#include "Fire2D/RHI/IPipeline.h"
#include "Fire2D/RHI/ITexture.h"
#include "Fire2D/RHI/IRenderTarget.h"
#include "Fire2D/RHI/IAccelerationStructure.h"
#include "Fire2D/RHI/IRayTracingPipeline.h"
#include "Fire2D/RHI/RayTracingDispatchDesc.h"
#include "Fire2D/RHI/RayTracingPipelineDesc.h"
#include "Fire2D/RHI/RayTracingTypes.h"

#include <chrono>
#include <memory>
#include <vector>

namespace Fire2D::RHI {

// Абстрактное устройство рендеринга. Все вызовы графического API скрыты
// за этим интерфейсом - верхний код не знает, какой бэкенд работает
// (GLES3/WebGL2 сейчас; в будущем SPIR-V/WebGPU/PICA и т.п.).
class FIRE2D_EXPORT IRenderDevice {
public:
    virtual ~IRenderDevice() = default;

    // --- Lifecycle --------------------------------------------------------
    virtual bool Initialize(const DeviceInitInfo& info) = 0;
    virtual void Shutdown() = 0;

    // true - кадр показывает само устройство (swapchain: D3D12, будущий Vulkan):
    // Application зовёт Present вместо Window::SwapBuffers. GL - false: кадр
    // показывает окно (glfwSwapBuffers), Present - no-op.
    virtual bool OwnsSwapchain() const { return false; }
    // Показать кадр и начать следующий. vsync - ждать вертикальную развёртку.
    virtual void Present(bool vsync) { (void)vsync; }

    // --- Capabilities -----------------------------------------------------
    // Возможность устройства (DeviceFeature: instancing, MSAA, float RT, sRGB
    // backbuffer, трассировка лучей, ...). Отвечает каждый бэкенд по живому
    // устройству, поэтому метод чистый; Count и неизвестное - false.
    virtual bool IsFeatureSupported(DeviceFeature feature) const = 0;

    virtual GraphicsAPI  API() const = 0;
    virtual ShaderFormat PreferredShaderFormat() const = 0;
    virtual bool         SupportsShaderFormat(ShaderFormat fmt) const = 0;

    // Texture sampling origin convention для bound texture в shader'е (см.
    // TextureOrigin.h). Затрагивает interop с native API'ями (custom GL
    // passes, third-party UI, readback в PNG, editor previews) - caller
    // должен компенсировать V-coord если semantics его API расходится.
    //
    // - GLES3 / WebGL2: BottomLeft
    // - Vulkan / Metal / D3D / 3DS PICA200: TopLeft
    virtual TextureOrigin Origin() const = 0;

    // Convenience: true если origin = BottomLeft (Y-flipped относительно
    // top-down engine convention pixel data).
    bool IsYFlipped() const { return Origin() == TextureOrigin::BottomLeft; }

    // Convention NDC-глубины clip-пространства этого backend'а:
    //   false (ДЕФОЛТ) - GL/GLES: NDC depth ∈ [-1, 1] (glClipControl в GLES3
    //     нет, поэтому GL всегда [-1,1]).
    //   true            - D3D / Vulkan / Metal: NDC depth ∈ [0, 1].
    // Зеркало Origin()/IsYFlipped(): проекционные матрицы и unprojection камеры
    // (BaseCamera::Projection/RayFromScreen) спрашивают это, а не хардкодят GL -
    // 2-й GPU-бэкенд не требует правок камеры/Math. Дефолт консервативный (как
    // MaxTextureSize и пр.), чтобы заглушки/будущие backend'ы работали без
    // переопределения; GL-путь при false БАЙТ-идентичен прежнему.
    virtual bool ClipSpaceDepthZeroToOne() const { return false; }

    // Device limits / format support - заполняются backend'ом при Initialize
    // (контекст уже текущий). Дефолты консервативные, чтобы будущие backend'ы
    // и тестовые заглушки работали без переопределения.

    // Макс. сторона 2D-текстуры (GL_MAX_TEXTURE_SIZE). Cooker может cap'нуть
    // ассеты под минимум целевых устройств; runtime может clamp'нуть/
    // продиагностировать oversize вместо молчаливой чёрной текстуры.
    virtual uint32_t MaxTextureSize() const { return 2048; }

    // Можно ли создать и сэмплить текстуру этого формата на данном устройстве.
    // Несжатые форматы - всегда; блочно сжатые (BC7 / BC6H) - по устройству
    // (GL - расширение BPTC). Без поддержки загрузчик текстур распаковывает
    // блоки на CPU. Ответ закэширован при инициализации - можно с любого потока.
    virtual bool SupportsTextureFormat(PixelFormat fmt) const { return !IsBlockCompressed(fmt); }

    // Макс. степень анизотропной фильтрации (1.0 = не поддерживается).
    // GLES3: GL_EXT_texture_filter_anisotropic (почти везде present).
    virtual float MaxAnisotropy() const { return 1.0f; }

    // --- Resource creation ------------------------------------------------
    virtual std::unique_ptr<IShader>       CreateShader      (const ShaderDesc&       desc) = 0;
    virtual std::unique_ptr<IBuffer>       CreateBuffer      (const BufferDesc&       desc) = 0;
    virtual std::unique_ptr<IPipeline>     CreatePipeline    (const PipelineDesc&     desc) = 0;
    virtual std::unique_ptr<ITexture>      CreateTexture     (const TextureDesc&      desc) = 0;
    virtual std::unique_ptr<IRenderTarget> CreateRenderTarget(const RenderTargetDesc& desc) = 0;

    // Создать color-only RT, который РАЗДЕЛЯЕТ depth/stencil буфер другого RT
    // (не владеет им). Нужно для post-fx occluder mask: scene-RT пишет stencil
    // во время scene-прохода, а маска резолвится в отдельный R8 RT, чей FBO
    // должен ВИДЕТЬ тот же stencil (stencil-test резолв-квадом). colorDesc даёт
    // формат/размер color-attachment'а (обычно R8); width/height ДОЛЖНЫ
    // совпадать с depthStencilSource. Возвращённый RT НЕ удаляет заимствованный
    // renderbuffer в деструкторе. Default nullptr - backend без поддержки
    // (caller трактует nullptr как "маски нет" → эффект применяется везде).
    virtual std::unique_ptr<IRenderTarget> CreateRenderTargetSharingDepthStencil(
        const RenderTargetDesc& colorDesc, IRenderTarget* depthStencilSource) {
        (void)colorDesc; (void)depthStencilSource; return nullptr;
    }

    // --- Render state -----------------------------------------------------
    virtual void SetViewport(const Viewport& vp) = 0;
    virtual void SetClearColor(const Fire2D::Color& color) = 0;
    virtual void Clear(uint32_t flags) = 0;

    // Переопределить blend-state поверх текущего pipeline'а (вне его baked
    // RenderState). Сбрасывается следующим BindPipeline. Нужно для per-draw
    // выбора blend без отдельного pipeline'а - напр. premultiplied-alpha
    // текстуры в SpriteBatch (srcColor=One). Default no-op для backend'ов,
    // которые не реализуют (premul просто не сработает - best-effort).
    virtual void SetBlendState(const BlendState& blend) { (void)blend; }
    // Переопределить stencil-state поверх текущего pipeline'а (вне его baked
    // RenderState), как SetBlendState. Сбрасывается следующим BindPipeline.
    // Нужно для per-draw stencil-маркировки без отдельного pipeline'а - напр.
    // post-fx occluder mask (помеченные draw'ы пишут stencil-бит, fixed-function,
    // едет на ЛЮБОМ шейдере/vertex-layout'е). Default no-op для backend'ов,
    // которые не реализуют (маска просто не сформируется - best-effort).
    virtual void SetStencilState(const StencilState& stencil) { (void)stencil; }
    // Переопределить depth-state поверх текущего pipeline'а (вне его baked
    // RenderState), как SetBlendState/SetStencilState. Сбрасывается следующим
    // BindPipeline. Нужно для 3-bucket pass'ов в Scene::Render (opaque ztest+
    // zwrite, transparent ztest-only, UI off) без отдельных pipeline'ов на
    // каждый материал. Default no-op для backend'ов, которые не реализуют.
    virtual void SetDepthState(const DepthState& depth) { (void)depth; }

    // Развернуть лицевую сторону граней для всех следующих отрисовок (Unity
    // GL.invertCulling): зеркальная камера (отражение) переворачивает обход
    // треугольников - без этого Cull Back отсёк бы лицевые грани. Не
    // сбрасывается BindPipeline'ом - держится до следующего вызова.
    virtual void SetInvertCulling(bool invert) { (void)invert; }
    // Сделать render target активным. nullptr - отрисовка идёт в backbuffer
    // (window default framebuffer). Auto-устанавливает viewport под размер RT;
    // для backbuffer'а пользователь сам вызывает SetViewport.
    virtual void BindRenderTarget(IRenderTarget* rt) = 0;

    // Для MSAA RT - резолвит multisample color в обычную texture (которую
    // отдаёт ColorTexture()). Для не-MSAA - no-op. Вызывать после того, как
    // вся отрисовка в RT завершена, перед использованием ColorTexture()
    // в шейдере.
    virtual void ResolveRenderTarget(IRenderTarget* rt) = 0;

    // Копирует COLOR-attachment из src в dst (FBO->FBO blit). depth/stencil НЕ
    // трогает. Нужно для scene-color grab (refraction/_SceneColor): снимок
    // opaque-цвета между bucket'ами без шейдера. Ориентация сохраняется (для GL
    // - bottom-up как у framebuffer'а). Default no-op - backend без blit'а просто
    // не даёт grab (caller трактует как "scene-color нет" → флэт-тинт).
    virtual void BlitColor(IRenderTarget* src, IRenderTarget* dst) { (void)src; (void)dst; }

    // Копирует DEPTH из src в dst (glBlitFramebuffer GL_DEPTH_BUFFER_BIT,
    // NEAREST). Для DepthGrab -> _CameraDepthTexture: снимок opaque-depth в
    // sampleable depth-текстуру между Pass1/Pass2. ТРЕБОВАНИЯ GL: совпадающие
    // depth-форматы (оба Depth24Stencil8) и РАЗМЕРЫ (scaling depth-blit запрещён).
    // Default no-op - backend без depth-blit'а не даёт depth (шейдер берёт "far").
    virtual void BlitDepth(IRenderTarget* src, IRenderTarget* dst) { (void)src; (void)dst; }

    // --- Readback ---------------------------------------------------------
    // Читает прямоугольник пикселей color-attachment'а ТЕКУЩЕГО bound
    // framebuffer (RT через BindRenderTarget, либо backbuffer) в out как RGBA8
    // (4 байта/пиксель, w*h*4 байт). Координаты в пикселях, origin = bottom-left
    // (GL-конвенция; см. Origin() - для top-down используй IO::FlipPixelsY).
    // Для render-тестов, скриншотов, editor-preview. Default no-op (out не
    // трогается) - backend'ы без readback безопасны; caller сам зануляет буфер.
    virtual void ReadPixelsRGBA8(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                 void* out) {
        (void)x; (void)y; (void)w; (void)h; (void)out;
    }

    // Читает COLOR attachment ПРОИЗВОЛЬНОГО render target'а (не обязательно
    // bound), RGBA8, origin = bottom-left (как ReadPixelsRGBA8; нормализуй по
    // IsYFlipped()). Для MSAA-RT берёт РЕЗОЛВ-буфер (caller должен предварительно
    // ResolveRenderTarget) - на multisample-FBO glReadPixels был бы invalid.
    // Восстанавливает прежний FBO-binding. Возвращает false для float-форматов
    // (RGBA16F/RGBA32F: glReadPixels RGBA/UNSIGNED_BYTE на float-FBO в GLES3/
    // WebGL2 не гарантирован) и при неуспехе/no-readback backend'е (default).
    // out - w*h*4 байт. Main-thread / GL-context.
    virtual bool ReadPixelsFromTarget(IRenderTarget* rt, uint32_t x, uint32_t y,
                                      uint32_t w, uint32_t h, void* out) {
        (void)rt; (void)x; (void)y; (void)w; (void)h; (void)out;
        return false;
    }

    // --- Draw -------------------------------------------------------------
    virtual void BindPipeline(IPipeline* pipeline) = 0;
    virtual void BindVertexBuffer(IBuffer* buffer) = 0;
    virtual void BindIndexBuffer(IBuffer* buffer, IndexFormat format) = 0;
    // Привязывает текстуру к указанному текстурному юниту (0..N).
    // В шейдере sampler2D получает значение юнита через SetUniform1i.
    virtual void BindTexture(uint32_t unit, ITexture* texture) = 0;
    // Привязывает uniform buffer к указанному binding point'у. Соответствует
    // `layout(binding = N) uniform Block {...};` в GLSL ES 3.0 / Vulkan.
    // Все uniform'ы (engine built-ins + material properties) идут этим путём.
    virtual void BindUniformBuffer(uint32_t binding, IBuffer* buffer) = 0;

    virtual void Draw       (uint32_t vertexCount, uint32_t firstVertex = 0) = 0;
    virtual void DrawIndexed(uint32_t indexCount,  uint32_t firstIndex = 0) = 0;

    // --- GPU Instancing ---------------------------------------------------
    // Phase 2 (см. CLAUDE.md). instanceCount копий геометрии за один draw call:
    // VS получает SV_INSTANCEID (gl_InstanceID), читает per-instance Mat4 из
    // InstanceConstants UBO (binding=2). Backward-compat: default no-op,
    // backend'ы без поддержки instancing-а просто игнорируют. На GLES3.0
    // glDrawElementsInstanced - core (без extension probing).
    virtual void DrawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
                                       uint32_t firstIndex   = 0,
                                       uint32_t baseInstance = 0) {
        (void)indexCount; (void)instanceCount; (void)firstIndex; (void)baseInstance;
    }

    // Per-vertex-attribute divisor для potential per-instance vertex attribs
    // (location-based instancing, альтернатива UBO-based в InstanceConstants).
    // divisor=0 - per-vertex (default), >=1 - per-instance (новое значение
    // каждые N инстансов). На GLES3.0 glVertexAttribDivisor - core. Default
    // no-op для backend'ов без поддержки.
    virtual void SetVertexAttribDivisor(uint32_t location, uint32_t divisor) {
        (void)location; (void)divisor;
    }

    // --- Sampler unit binding --------------------------------------------
    // Ассоциирует sampler-uniform с текстурным юнитом по имени (glUniform1i).
    // GLSL ES 3.0 не поддерживает layout(binding=N) для sampler'ов, поэтому это
    // единственный per-name uniform вне UBO. Действует на текущий pipeline.
    virtual void SetUniform1i(const char* name, int32_t v) = 0;

    // --- Ray tracing (DXR; Vulkan RT - задел) ------------------------------
    // Аппаратная трассировка лучей: ускоряющие структуры, конвейер из
    // raygen/miss/hit-шейдеров, таблица шейдеров, DispatchRays. Есть ли -
    // IsFeatureSupported(DeviceFeature::RayTracing); бэкенды без неё (GL/GLES,
    // видеокарта без DXR): создание возвращает nullptr, остальное - no-op.
    // Команды пишутся в поток кадра по порядку вызовов, как отрисовки: Build до
    // DispatchRays, DispatchRays до сэмпла его выхода.

    // BLAS строится сразу из текущего содержимого буферов (дальше от них не
    // зависит - буферы можно менять/удалять). Изменилась геометрия - новый BLAS.
    virtual std::unique_ptr<IAccelerationStructure> CreateBottomLevelAS(const BottomLevelASDesc& desc) {
        (void)desc; return nullptr;
    }
    // TLAS: пустой до BuildTopLevelAS.
    virtual std::unique_ptr<IAccelerationStructure> CreateTopLevelAS(const TopLevelASDesc& desc) {
        (void)desc; return nullptr;
    }
    // Собрать TLAS из экземпляров (каждый кадр, когда объекты двигаются).
    // Больше maxInstances - буферы растут. С AllowUpdate и тем же числом
    // экземпляров - быстрое обновление вместо полной сборки.
    virtual void BuildTopLevelAS(IAccelerationStructure* tlas, std::span<const RayTracingInstance> instances) {
        (void)tlas; (void)instances;
    }
    virtual std::unique_ptr<IRayTracingPipeline> CreateRayTracingPipeline(const RayTracingPipelineDesc& desc) {
        (void)desc; return nullptr;
    }
    // Запустить лучи. Выход - storage-текстуры (u); после вызова их можно
    // сэмплить в отрисовках того же кадра.
    virtual void DispatchRays(const RayTracingDispatchDesc& desc) { (void)desc; }

    // --- Frame timing -----------------------------------------------------
    // Monotonic time источник для frame pacing (Application::Frame использует
    // для measure dt). По умолчанию - std::chrono::steady_clock (CPU
    // high-res, эквивалентно glfwGetTime по качеству). Backend'ы с accurate
    // present timestamp API переопределяют, возвращая display-anchored время
    // последнего презентованного кадра:
    //   - D3D11/12: IDXGISwapChain::GetFrameStatistics() → SyncQPCTime
    //   - Vulkan: VK_KHR_present_wait + present ID
    //   - GL on Linux: glXGetSyncValuesOML (UST/MSC)
    //   - Metal: CADisplayLink callback timestamp
    // На текущем GLES3 backend'е на Windows нет native API → fallback на
    // steady_clock (тот же качества что glfwGetTime swap-to-swap).
    virtual double GetTime() const {
        return std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count();
    }

    // Есть ли у GetTime() display-anchored метки вообще - IsFeatureSupported(
    // DeviceFeature::AccuratePresentTime) (GLES3 на Windows - через DWM).

    // Диагностика: true если ПОСЛЕДНИЙ вызов GetTime() вернул display-
    // anchored метку (vblank fresh), false - CPU-clock fallback (compositor
    // idle / API недоступен). В отличие от AccuratePresentTime (статичная
    // возможность) - живой статус, может флапать в runtime (fullscreen
    // independent flip усыпляет DWM). Для полевой телеметрии.
    virtual bool IsPresentTimeLive() const { return false; }

    // --- Время на GPU (DeviceFeature::GpuTimestamps) -------------------------
    // Отрезки кадра: BeginGpuTimer("Shadows") ... EndGpuTimer(), вложенные -
    // можно. GPU выполняет кадр позже CPU: ReadGpuTimings (раз в кадр, после
    // Present / SwapBuffers) отдаёт отрезки последнего ГОТОВОГО кадра, false -
    // нового кадра нет. Без поддержки - no-op и false. Имя копируется.
    virtual void BeginGpuTimer(const char* name) = 0;
    virtual void EndGpuTimer() = 0;
    virtual bool ReadGpuTimings(std::vector<GpuTiming>& out) = 0;
};

// Устройство нужного бэкенда; nullptr - бэкенд не собран (FIRE2D_RHI_BACKENDS)
// или не поддерживается платформой. Initialize - отдельно (может не удаться:
// нет драйвера / железа - caller пробует следующий бэкенд).
FIRE2D_EXPORT std::unique_ptr<IRenderDevice> CreateDevice(GraphicsAPI api);

} // namespace Fire2D::RHI
