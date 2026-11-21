#include "Fire2D/Graphics/TextureFormatSupport.h"

#include "TextureFormatMap.h"

#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

const char* TextureFormatSupportName(TextureFormatSupport support) {
    switch (support) {
        case TextureFormatSupport::Unsupported: return "Unsupported";
        case TextureFormatSupport::Decoded:     return "Decoded";
        case TextureFormatSupport::Native:      return "Native";
    }
    return "Unsupported";
}

TextureFormatSupport GetTextureFormatSupport(IO::TextureFormat format, bool srgb) {
    const RHI::IRenderDevice* device = CurrentDevice();
    const RHI::PixelFormat    native = detail::NativePixelFormat(format, srgb);
    if (!device || native == RHI::PixelFormat::Unknown) return TextureFormatSupport::Unsupported;
    if (device->SupportsTextureFormat(native)) return TextureFormatSupport::Native;
    // Блоки без поддержки устройства распаковываются на CPU (кодек в движке всегда).
    if (IO::IsBlockCompressed(format) &&
        device->SupportsTextureFormat(detail::NativePixelFormat(detail::DecodedTextureFormat(format), srgb)))
        return TextureFormatSupport::Decoded;
    return TextureFormatSupport::Unsupported;
}

TextureFormatSupport GetTextureFormatSupport(const IO::TextureData& data) {
    // sRGB действует только при linear-пайплайне (как у Texture::Create).
    const TextureFormatSupport support =
        GetTextureFormatSupport(data.format, data.srgb && ColorPipeline::LinearEnabled());
    // Блоки нельзя перевернуть на заливке: запечённые под другой порядок строк - на CPU.
    if (support == TextureFormatSupport::Native && IO::IsBlockCompressed(data.format) &&
        data.rowsBottomUp != CurrentDevice()->IsYFlipped())
        return TextureFormatSupport::Decoded;
    return support;
}

bool SupportsTextureFormat(IO::TextureFormat format, bool srgb) {
    return GetTextureFormatSupport(format, srgb) == TextureFormatSupport::Native;
}

bool SupportsTextureFormat(RHI::PixelFormat format) {
    const RHI::IRenderDevice* device = CurrentDevice();
    return device && format != RHI::PixelFormat::Unknown && device->SupportsTextureFormat(format);
}

} // namespace Fire2D::Graphics
