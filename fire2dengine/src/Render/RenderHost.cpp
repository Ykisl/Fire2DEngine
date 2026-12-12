#include "RenderHost.h"
#include "Fire2D/Render/CameraOutput.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/PostProcess/ColorGrading.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/IO/Image/PngDecode.h"   // IO::FlipPixelsY (CaptureBackbuffer)
#include "Fire2D/Math/Rect.h"

#include <algorithm>

namespace Fire2D::Render {

RenderHost::RenderHost(std::function<void()> overlay)
    : m_Overlay(std::move(overlay)) {}

RenderHost::~RenderHost() {
    // Устройство ещё активно. Глобальные привязки снимет SetCurrentDevice.
    m_ShadowPass.Invalidate();
    m_Bloom.Invalidate();
    m_GradingLut.Invalidate();
    m_Fog.Invalidate();
    m_LensFlare.Invalidate();
    m_DepthNormals.Invalidate();
    m_AmbientOcclusion.Invalidate();
}

void RenderHost::Render(Scene& scene, RHI::IRenderDevice& device, IGraphicsOutput& output) {
    m_Device = &device;
    m_GraphicsOutput = &output;
    auto ctx = Context(scene, device);
    ctx.screenW        = m_GraphicsOutput->Width();
    ctx.screenH        = m_GraphicsOutput->Height();
    if (m_RenderResolution.IsFixed()) {
        ctx.renderW = m_RenderResolution.width;
        ctx.renderH = m_RenderResolution.height;
    }
    FIRE2D_PROFILE_SCOPE("Render");
    m_Pipeline.Render(ctx);
}

RenderFrameContext RenderHost::Context(Scene& scene, RHI::IRenderDevice& device) {
    RenderFrameContext ctx;
    ctx.device         = &device;
    ctx.scene          = &scene;
    ctx.postStack      = &m_PostStack;
    ctx.postFxMask     = &m_PostFxMask;
    ctx.sceneColorGrab = &m_SceneColorGrab;
    ctx.depthGrab      = &m_DepthGrab;
    ctx.shadowPass     = &m_ShadowPass;
    ctx.bloom          = &m_Bloom;
    ctx.gradingLut     = &m_GradingLut;
    ctx.fog            = &m_Fog;
    ctx.lensFlare      = &m_LensFlare;
    ctx.depthNormals   = &m_DepthNormals;
    ctx.ambientOcclusion = &m_AmbientOcclusion;
    ctx.host           = this;
    return ctx;
}

CameraOutput::CameraOutput() : m_Host(std::make_unique<RenderHost>([]{})) {}
CameraOutput::~CameraOutput() = default;

uint32_t CameraOutput::SampleCount() const {
    return m_Host->m_Written ? m_Host->SceneRT()->Handle()->SampleCount() : 1;
}

bool CameraOutput::IsHDR() const {
    return m_Host->m_Written && m_Host->SceneRTFmt()==RHI::PixelFormat::RGBA16F;
}

const ShadowStats& CameraOutput::Shadows() const { return m_Host->m_ShadowPass.Stats(); }

bool CameraOutput::Render(Scene& scene, Graphics::BaseCamera& camera,
                          Graphics::RenderTexture& target, std::function<void()> beforeWorld,
                          std::function<void()> overlay) {
    auto& host = *m_Host;
    host.m_Written = false;
    auto* device = Graphics::CurrentDevice();
    if (!device || !target.Handle() || !target.AsTexture() || host.m_Destination) return false;
    auto* previous = Graphics::MainCamera();
    auto* debug = Debug::Current();
    const auto width = camera.ViewportWidth(), height = camera.ViewportHeight();
    Graphics::SetMainCamera(&camera);
    camera.SetViewport(target.Width(), target.Height());
    host.m_Device = device;
    host.m_Destination = &target;
    host.m_Overlay = std::move(overlay);
    auto ctx = host.Context(scene, *device);
    ctx.renderW = ctx.screenW = target.Width();
    ctx.renderH = ctx.screenH = target.Height();
    ctx.offscreen = true;
    ctx.beforeWorld = std::move(beforeWorld);
    host.m_Pipeline.RenderView(ctx);
    device->BindRenderTarget(nullptr);
    host.m_Destination = nullptr;
    host.m_Overlay = {};
    camera.SetViewport(width, height);
    Debug::SetCurrent(debug);
    Graphics::SetMainCamera(previous);
    return host.m_Written;
}

void RenderHost::ServicePendingCapture() {
    if (!m_PendingCapture || !m_Device || !m_GraphicsOutput) return;
    // Срабатывает РОВНО перед SwapBuffers: backbuffer (FBO 0) держит финальный
    // презентованный кадр (включая post-fx + OETF). One-shot - забираем callback.
    auto cb = std::move(m_PendingCapture);
    m_PendingCapture = nullptr;
    const uint32_t W = m_GraphicsOutput->Width();
    const uint32_t H = m_GraphicsOutput->Height();
    Graphics::PixelReadback r;
    if (W == 0 || H == 0) { cb(r); return; }   // ok=false
    r.pixels.resize(static_cast<std::size_t>(W) * H * 4);
    m_Device->ReadPixelsRGBA8(0, 0, W, H, r.pixels.data());  // FBO 0 bound на этой точке
    if (m_Device->IsYFlipped()) IO::FlipPixelsY(r.pixels.data(), W, H, 4);
    r.width = W; r.height = H; r.ok = true;
    cb(r);
}

bool RenderHost::EnsureSceneRT(uint32_t w, uint32_t h, RHI::PixelFormat colorFmt,
                               bool hasStencil, uint32_t samples) {
    if (w == 0 || h == 0) return false;
    // Фиксированное внутреннее разрешение с целым масштабом (Integer) - Nearest:
    // present кладёт ровно k x k пикселей на тексель. Fit/Stretch масштабируют на
    // нецелое - там present делает sharp bilinear, ему нужен Linear.
    const bool nearest = m_RenderResolution.IsFixed()
                      && m_RenderResolution.scaling == PresentScaling::Integer;
    if (m_SceneRT && m_SceneRT->Width() == w && m_SceneRT->Height() == h
        && m_SceneRTFmt == colorFmt && m_SceneRTHasStencil == hasStencil
        && m_SceneRTNearest == nearest && m_RequestedSamples == samples) {
        return true;
    }
    // Пересоздаём scene-RT - mask держит ЗАИМСТВОВАННЫЙ stencil RB старого RT,
    // инвалидируем до его уничтожения (иначе dangling RB-handle). Grab - pooled
    // RT размера scene-RT, тоже сбрасываем на resize/смене формата.
    m_PostFxMask.Invalidate();
    m_SceneColorGrab.Invalidate();
    m_DepthGrab.Invalidate();

    Graphics::RenderTextureOptions o;
    o.colorFormat = colorFmt;                      // linear → RGBA8_SRGB; non-linear+post → RGBA8
    o.hasDepth    = true;                          // паритет с backbuffer (depth clear)
    o.hasStencil  = hasStencil;                    // occluder mask пишет stencil-бит в scene-проходе
    o.sampleCount = samples;
    o.filter      = nearest                        // present 1:1 (Linear==Nearest на integer-
                  ? RHI::TextureFilter::Nearest    // aligned), но stage-0 post (рефракция/blur)
                  : RHI::TextureFilter::Linear;    // сэмплит со смещением - Linear интерполирует
    o.debugName   = "EngineSceneRT";
    m_SceneRT = Graphics::RenderTexture::Create(w, h, o);
    if (!m_SceneRT && samples > 1) {
        // A device may support MSAA for RGBA8 but not for this HDR format.
        o.sampleCount = 1;
        m_SceneRT = Graphics::RenderTexture::Create(w, h, o);
    }
    if (m_SceneRT) {
        m_RequestedSamples = samples;
        m_SceneRTFmt        = colorFmt;
        m_SceneRTHasStencil = hasStencil;
        m_SceneRTNearest    = nearest;
    } else {
        FIRE2D_WARN("RenderHost: sceneRT creation failed - fallback на прямой backbuffer");
    }
    return m_SceneRT != nullptr;
}

void RenderHost::PresentFrame(const Graphics::PostProcessResult& result) {
    // Финальный проход - движковый built-in FinalPost (HLSL → Fire2DShaderc →
    // мульти-таргет .fgs); что он делает, решают keyword'ы: _SHARP_UPSCALE,
    // _COLOR_GRADING, _BLOOM, _LINEAR_TO_SRGB. Без них - копия.
    if (!m_PresentMat) {
        auto shader = Graphics::BuiltinShaders::FinalPost();
        if (!shader) {
            FIRE2D_ERROR("RenderHost: built-in FinalPost shader unavailable");
            return;
        }
        m_PresentMat  = std::make_shared<Graphics::Material>(shader);
        m_PresentMesh = Graphics::Primitives::Quad(
            Math::Rect{ -1.0f, -1.0f, 2.0f, 2.0f }, Fire2D::Color::White());
        m_PresentMesh->SetMaterial(m_PresentMat);
    }
    if (!m_PresentMat || !m_PresentMesh || !result.texture) return;
    auto keyword = [this](const char* name, bool on) {
        if (on) m_PresentMat->EnableKeyword(name);
        else    m_PresentMat->DisableKeyword(name);
    };

    // Фиксированное разрешение: кадр ложится в present-rect, вокруг - чёрные
    // поля (backbuffer чистим целиком: окно могло сменить размер).
    const uint32_t winW = m_Destination ? m_Destination->Width() : m_GraphicsOutput->Width();
    const uint32_t winH = m_Destination ? m_Destination->Height() : m_GraphicsOutput->Height();
    if (m_Destination) m_Device->BindRenderTarget(m_Destination->Handle());
    m_PresentViewport = { 0, 0, (int32_t)winW, (int32_t)winH };
    if (m_RenderResolution.IsFixed()) {
        m_PresentViewport = ComputePresentViewport(
            result.texture->Width(), result.texture->Height(), winW, winH,
            m_RenderResolution.scaling);
        m_Device->SetClearColor(Fire2D::Color::Black());
        m_Device->Clear(RHI::ClearFlag_Color);
        if (m_PresentViewport.width <= 0 || m_PresentViewport.height <= 0) return;
        m_Device->SetViewport(m_PresentViewport);
    }

    m_PresentMat->SetTexture("_MainTex", result.texture, 0);
    // linear -> sRGB нужен ТОЛЬКО если сэмпл финальной текстуры linear
    // (result.isLinear) И backbuffer НЕ кодирует аппаратно (GLES3/WebGL2).
    // Non-linear post-цепочка отдаёт уже gamma-space значения → копия 1:1.
    const bool encodedByDevice = m_Destination
        ? m_Destination->AsTexture()->Format()==RHI::PixelFormat::RGBA8_SRGB
        : m_Device->IsFeatureSupported(RHI::DeviceFeature::SrgbBackbuffer);
    keyword("_LINEAR_TO_SRGB", result.isLinear && !encodedByDevice);
    // Fit/Stretch - нецелый масштаб: sharp bilinear (пиксели одного размера и
    // чёткие, переход в один пиксель на стыке). Integer и обычный путь - как есть.
    const bool sharp = m_RenderResolution.IsFixed()
                    && m_RenderResolution.scaling != PresentScaling::Integer;
    keyword("_SHARP_UPSCALE", sharp);
    if (sharp) {
        const float tw = (float)result.texture->Width();
        const float th = (float)result.texture->Height();
        m_PresentMat->SetVec4("_SharpTexel", { tw, th,
                                               std::max(1.0f, (float)m_PresentViewport.width  / tw),
                                               std::max(1.0f, (float)m_PresentViewport.height / th) });
    }
    // Финальная обработка HDR-кадра камеры (экспозиция + LUT, bloom) - только для
    // линейного кадра; иначе проход остаётся копией.
    Graphics::ApplyFinalGrading(*m_PresentMat, result.isLinear ? result.volumes : nullptr,
                                result.isLinear ? result.bloom : nullptr,
                                result.isLinear ? result.lut : nullptr);
    m_PresentMesh->Draw();
    if (m_Destination) {
        m_Destination->Resolve();
        m_Written = true;
    }
    if (m_RenderResolution.IsFixed())
        m_Device->SetViewport({ 0, 0, (int32_t)winW, (int32_t)winH });
}

} // namespace Fire2D::Render
