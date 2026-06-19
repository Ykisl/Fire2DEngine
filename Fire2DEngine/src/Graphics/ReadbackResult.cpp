#include "Fire2D/Graphics/ReadbackResult.h"

#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/TextureTypes.h"

namespace Fire2D::Graphics {

std::shared_ptr<Texture> PixelReadback::ToTexture() const {
    if (!ok || pixels.empty() || width == 0 || height == 0) return nullptr;
    // Пиксели уже top-down (engine-convention) - FromPixels именно это и ждёт.
    return Texture::FromPixels(pixels.data(), width, height,
                               RHI::PixelFormat::RGBA8);
}

} // namespace Fire2D::Graphics
