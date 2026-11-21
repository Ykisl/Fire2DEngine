#pragma once

#include "Fire2D/RHI/IRenderDevice.h"
#include "RHI/OpenGL/GLHeaders.h"

#include <string>
#include <vector>

namespace Fire2D::RHI {

class GLES3Pipeline;

class GLES3Device final : public IRenderDevice {
public:
    GLES3Device()  = default;
    ~GLES3Device() override = default;

    bool Initialize(const DeviceInitInfo& info) override;
    void Shutdown() override;

    GraphicsAPI  API() const override { return GraphicsAPI::OpenGLES3; }
    ShaderFormat PreferredShaderFormat() const override { return ShaderFormat::GLSL_ES_300; }
    bool         SupportsShaderFormat(ShaderFormat fmt) const override {
        return fmt == ShaderFormat::GLSL_ES_300;
    }
    // GL native UV (0,0) сэмплит bottom-left pixel. Engine flip'ает rows
    // на upload чтобы сохранить top-down convention для CPU-side pixel data.
    TextureOrigin Origin() const override { return TextureOrigin::BottomLeft; }

    // GLES3/WebGL2 NDC depth ∈ [-1, 1] (glClipControl недоступен). Явный override
    // = дефолт базы, но документирует backend-конвенцию рядом с Origin().
    bool ClipSpaceDepthZeroToOne() const override { return false; }

    // Caps - заполнены в Initialize() по живому GL-контексту, кэшированы.
    uint32_t MaxTextureSize() const override { return m_MaxTextureSize; }
    bool     SupportsTextureFormat(PixelFormat fmt) const override;
    float    MaxAnisotropy() const override { return m_MaxAnisotropy; }
    // Возможности (см. .cpp): float RT - probe'нуто в Initialize живым FBO-тестом
    // (корректно и на desktop GL, и на GLES3/WebGL2 без угадывания по имени
    // расширения); FBO 0 - plain RGBA8 без аппаратного sRGB-энкода (present-pass
    // linear-пайплайна кодирует OETF в шейдере сам); трассировки лучей нет.
    bool     IsFeatureSupported(DeviceFeature feature) const override;
    void     BeginGpuTimer(const char* name) override;
    void     EndGpuTimer() override;
    bool     ReadGpuTimings(std::vector<GpuTiming>& out) override;

    std::unique_ptr<IShader>       CreateShader      (const ShaderDesc&)       override;
    std::unique_ptr<IBuffer>       CreateBuffer      (const BufferDesc&)       override;
    std::unique_ptr<IPipeline>     CreatePipeline    (const PipelineDesc&)     override;
    std::unique_ptr<ITexture>      CreateTexture     (const TextureDesc&)      override;
    std::unique_ptr<IRenderTarget> CreateRenderTarget(const RenderTargetDesc&) override;
    std::unique_ptr<IRenderTarget> CreateRenderTargetSharingDepthStencil(
        const RenderTargetDesc& colorDesc, IRenderTarget* depthStencilSource) override;

    void SetViewport(const Viewport& vp) override;
    void SetClearColor(const Fire2D::Color& c) override;
    void Clear(uint32_t flags) override;
    void SetBlendState(const BlendState& blend) override { ApplyBlendState(blend); }
    void SetStencilState(const StencilState& stencil) override { ApplyStencilState(stencil); }
    void SetDepthState(const DepthState& depth) override { ApplyDepthState(depth); }
    void SetInvertCulling(bool invert) override;
    void BindRenderTarget(IRenderTarget* rt) override;
    void ResolveRenderTarget(IRenderTarget* rt) override;
    void BlitColor(IRenderTarget* src, IRenderTarget* dst) override;
    void BlitDepth(IRenderTarget* src, IRenderTarget* dst) override;
    void ReadPixelsRGBA8(uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out) override;
    bool ReadPixelsFromTarget(IRenderTarget* rt, uint32_t x, uint32_t y,
                              uint32_t w, uint32_t h, void* out) override;

    void BindPipeline(IPipeline* pipeline) override;
    void BindVertexBuffer(IBuffer* buffer) override;
    void BindIndexBuffer(IBuffer* buffer, IndexFormat format) override;
    void BindTexture(uint32_t unit, ITexture* texture) override;
    void BindUniformBuffer(uint32_t binding, IBuffer* buffer) override;
    void Draw       (uint32_t vertexCount, uint32_t firstVertex = 0) override;
    void DrawIndexed(uint32_t indexCount,  uint32_t firstIndex   = 0) override;
    void DrawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
                               uint32_t firstIndex = 0, uint32_t baseInstance = 0) override;
    void SetVertexAttribDivisor(uint32_t location, uint32_t divisor) override;

    void SetUniform1i  (const char* name, int32_t v) override;  // sampler unit binding

    // Вызывается из ~GLES3Pipeline. Чистит кеш bound-state, если он указывал
    // на разрушаемый pipeline - иначе остался бы dangling pointer / stale
    // GLuint program, и следующий BindVertexBuffer/SetUniform мог бы упасть.
    void NotifyPipelineDestroyed(GLES3Pipeline* p);

    // ─── Frame timing (override default chrono::steady_clock) ─────────────
    // На Windows используем DwmGetCompositionTimingInfo - VBLANK-anchored
    // время от DWM композитора, hardware-accurate (тот же источник timing'а
    // что использует DXGI). Это закрывает gap "OpenGL vs DirectX" present
    // timing на Windows: dt становится exactly 1/refresh с sub-microsecond
    // accuracy. На Linux/Mac/Web - fallback на base-class steady_clock.
    double GetTime() const override;
    bool   IsPresentTimeLive() const override { return m_DwmTimeLive; }

private:
    bool   m_Initialized  = false;
    GLenum m_CurPrimitive = GL_TRIANGLES;

    // Device caps (queried once in Initialize).
    uint32_t m_MaxTextureSize       = 2048;
    float    m_MaxAnisotropy        = 1.0f;
    bool     m_HasAnisotropy        = false;
    bool     m_FloatColorRenderable = false;   // RGBA16F как RT (probe в Initialize)
    bool     m_HasBptc              = false;   // BC7 / BC6H (EXT/ARB_texture_compression_bptc)

    GLenum m_IndexType    = GL_UNSIGNED_SHORT;
    GLuint m_CurProgram   = 0;
    GLES3Pipeline* m_CurPipeline = nullptr;
    bool           m_InvertCulling = false;

    // DWM timing state (Windows only - на других платформах поля unused).
    // Mutable потому что lazy-probe в const GetTime().
    mutable bool    m_DwmProbed    = false;
    mutable bool    m_DwmAvailable = false;
    mutable int64_t m_QpcFrequency = 0;
    mutable double  m_LastDwmTime  = 0.0;   // monotonic guard для qpcVBlank
    mutable bool    m_DwmTimeLive  = false; // последний GetTime: vblank vs QPC
    mutable double  m_FreshVblank  = 0.0;   // последняя живая vblank-метка
    mutable double  m_FreshQpc     = 0.0;   // QPC в момент той метки

    GLint UniformLoc(const char* name);

    // Применяют соответствующую стадию RenderState напрямую в GL.
    // Вызываются из BindPipeline() по составным частям, так что добавление
    // новой стадии (например ColorWriteMask) не трогает уже работающий код.
    void ApplyBlendState  (const BlendState&   bs);
    void ApplyCullState   (const CullState&    cs);
    void ApplyDepthState  (const DepthState&   ds);
    void ApplyStencilState(const StencilState& ss);

    // Время на GPU (GLES3DeviceTimers.cpp, EXT_disjoint_timer_query).
    struct GlTimerScope {
        std::string name;
        uint32_t    depth = 0;
        GLuint      begin = 0, end = 0;
    };
    void   InitTimers();
    void   ShutdownTimers();
    GLuint AcquireTimerQuery();
    bool                                    m_HasTimers = false;
    std::vector<GlTimerScope>               m_TimerFrame;     // отрезки текущего кадра
    std::vector<std::vector<GlTimerScope>>  m_TimerPending;   // кадры, которые GPU ещё выполняет
    std::vector<uint32_t>                   m_TimerStack;
    std::vector<GLuint>                     m_TimerPool;
};

} // namespace Fire2D::RHI
