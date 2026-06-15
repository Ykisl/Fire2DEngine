#include "Fire2D/Graphics/PostProcess/PostBlitter.h"

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

PostBlitter::PostBlitter()  = default;
PostBlitter::~PostBlitter() = default;

void PostBlitter::EnsureQuad() {
    if (m_Quad) return;
    // Fullscreen NDC quad: clip-space [-1,1]. Цвет White - материал post-фх
    // умножает на свой результат (как present-quad). UV raw bottom-up
    // (Primitives-конвенция) - совпадает с тем, как пост-шейдер сэмплит RT.
    m_Quad = Primitives::Quad(Math::Rect{ -1.0f, -1.0f, 2.0f, 2.0f },
                              Fire2D::Color::White());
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
    m_Quad->Draw(mat);                          // passthrough VS → fullscreen
    dst.Resolve();                              // MSAA resolve; no-op для samples=1
}

} // namespace Fire2D::Graphics
