#include "Fire2D/Graphics/Blit.h"

#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

std::shared_ptr<Mesh> FullscreenQuad() {
    static std::weak_ptr<Mesh> cache;
    if (auto m = cache.lock()) return m;
    // clip-space [-1,1], bottom-up UV (Primitives-конвенция) - совпадает с тем,
    // как passthrough-шейдер сэмплит RT (та же логика, что PostBlitter).
    // Primitives::Quad отдаёт unique_ptr → неявно поднимаем в shared_ptr.
    std::shared_ptr<Mesh> m = Primitives::Quad(Math::Rect{ -1.0f, -1.0f, 2.0f, 2.0f },
                                               Fire2D::Color::White());
    cache = m;
    return m;
}

namespace {

// Passthrough copy-материал: built-in LinearPresent с OETF off = 1:1 сэмпл
// _MainTex без цвето-преобразований. weak_ptr-кэш (как FullscreenQuad).
std::shared_ptr<Material> CopyMaterial() {
    static std::weak_ptr<Material> cache;
    if (auto m = cache.lock()) return m;
    auto m = std::make_shared<Material>(BuiltinShaders::LinearPresent());
    m->SetFloat("_ApplyOETF", 0.0f);   // plain copy (без linear->sRGB)
    cache = m;
    return m;
}

} // namespace

void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst, Material& mat) {
    auto* d = CurrentDevice();
    if (!d || !src) return;
    auto quad = FullscreenQuad();
    if (!quad) return;
    d->BindRenderTarget(dst.Handle());      // auto-viewport = RT size
    mat.SetTexture("_MainTex", src, 0);      // slot из reflection; unit vestigial
    quad->Draw(mat);                         // passthrough VS -> fullscreen
    dst.Resolve();                           // MSAA resolve; no-op для samples=1
}

void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst) {
    auto mat = CopyMaterial();
    if (!mat) return;
    Blit(src, dst, *mat);
}

void Blit(RenderTexture& src, RenderTexture& dst) {
    if (&src == &dst) {
        FIRE2D_WARN("Graphics::Blit: src == dst (read-while-write на одном color "
                    "attachment - UB); пропущено");
        return;
    }
    Blit(src.AsTexture(), dst);
}

void Blit(RenderTexture& src, RenderTexture& dst, Material& mat) {
    if (&src == &dst) {
        FIRE2D_WARN("Graphics::Blit: src == dst (read-while-write на одном color "
                    "attachment - UB); пропущено");
        return;
    }
    Blit(src.AsTexture(), dst, mat);
}

} // namespace Fire2D::Graphics
