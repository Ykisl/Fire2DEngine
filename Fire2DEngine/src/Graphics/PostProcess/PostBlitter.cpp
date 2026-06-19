#include "Fire2D/Graphics/PostProcess/PostBlitter.h"

#include "Fire2D/Graphics/Blit.h"            // FullscreenQuad (shared)
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

PostBlitter::PostBlitter()  = default;
PostBlitter::~PostBlitter() = default;

void PostBlitter::EnsureQuad() {
    if (m_Quad) return;
    // Общий fullscreen NDC-quad (clip-space [-1,1], bottom-up UV) - тот же, что
    // у Graphics::Blit. Держим strong-member → шарим инстанс пока жив PostBlitter.
    m_Quad = FullscreenQuad();
}

void PostBlitter::Blit(const std::shared_ptr<Texture>& src,
                       RenderTexture& dst, Material& mat,
                       const std::shared_ptr<Texture>& mask) {
    auto* d = CurrentDevice();
    if (!d) return;
    EnsureQuad();
    if (!m_Quad) return;

    d->BindRenderTarget(dst.Handle());          // auto-viewport = RT size
    mat.SetTexture("_MainTex", src, 0);         // unit vestigial - slot из reflection
    // _PostFxMask по имени, как _MainTex: шейдер без сэмплера _PostFxMask
    // игнорирует биндинг (FindSampler→nullptr → no-op). Биндим ВСЕГДА: при
    // отсутствии маски - явный black (0 = эффект везде). Безусловный bind важен -
    // иначе при транзиентном пропадании маски (был кадр с маской → стал без)
    // материал держал бы текстуру прошлого кадра (stale mask).
    mat.SetTexture("_PostFxMask", mask ? mask : Texture::Black(), 1);
    // _CameraDepthTexture (Unity) для post-fx по глубине (fog/outline/DoF).
    // Глобал ставит RenderPipeline после opaque-grab'а; тот же bind-by-name
    // контракт. Дефолт "far" = White (depth 1.0). unit 2.
    const auto& camDepth = CameraDepthTexture();
    mat.SetTexture("_CameraDepthTexture", camDepth ? camDepth : Texture::White(), 2);
    m_Quad->Draw(mat);                          // passthrough VS → fullscreen
    dst.Resolve();                              // MSAA resolve; no-op для samples=1
}

} // namespace Fire2D::Graphics
