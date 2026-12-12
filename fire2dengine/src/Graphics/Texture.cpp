#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"
#include "TextureDecode.h"
#include "TextureFormatMap.h"

#include <string>
#include <utility>
#include <vector>

namespace Fire2D::Graphics {

Texture::~Texture() = default;

std::shared_ptr<Texture> Texture::FromPixels(
    const void* pixels, uint32_t width, uint32_t height,
    RHI::PixelFormat format, const TextureOptions& opts)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Texture::FromPixels: no active render device");
        return nullptr;
    }
    if (width == 0 || height == 0) {
        FIRE2D_ERROR("Texture::FromPixels: zero dimensions");
        return nullptr;
    }
    // Контракт: pixels в **engine top-down convention** (row 0 = top of image,
    // PNG-natural). RHI слой (GLES3Device::CreateTexture) flip'ает на upload
    // для GL backend'а. Если у тебя bottom-up буфер (редкий случай) - вызови
    // `Fire2D::IO::FlipPixelsY` перед передачей сюда.

    RHI::TextureDesc d{};
    d.width  = width;
    d.height = height;
    d.format = format;
    d.minFilter = opts.minFilter;
    d.magFilter = opts.magFilter;
    d.wrapU     = opts.wrapU;
    d.wrapV     = opts.wrapV;
    d.generateMipmaps = opts.mipmaps;
    d.initialData = pixels;

    auto handle = device->CreateTexture(d);
    if (!handle) return nullptr;

    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_OwnedHandle = std::move(handle);
    t->m_NearestFiltered = opts.magFilter == RHI::TextureFilter::Nearest;
    return t;
}

bool Texture::PrepareData(IO::TextureData& data) {
    if (!data.IsValid()) {
        FIRE2D_ERROR("Texture::PrepareData: invalid texture data");
        return false;
    }
    IO::TextureData decoded;
    if (detail::DecodeForDevice(data, decoded)) data = std::move(decoded);
    return true;
}

std::shared_ptr<Texture> Texture::Create(const IO::TextureData& data, const TextureOptions& opts) {
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Texture::Create: no active render device");
        return nullptr;
    }
    if (!data.IsValid()) {
        FIRE2D_ERROR("Texture::Create: invalid texture data");
        return nullptr;
    }
    // Блоки, которые устройство не читает, - распаковка здесь (PrepareData на
    // фоновом потоке делает её заранее, тогда тут уже ничего).
    IO::TextureData decoded;
    const IO::TextureData& src = detail::DecodeForDevice(data, decoded) ? decoded : data;

    // sRGB - только при linear-пайплайне (иначе цвет читается как есть).
    const RHI::PixelFormat format =
        detail::NativePixelFormat(src.format, src.srgb && ColorPipeline::LinearEnabled());
    if (!device->SupportsTextureFormat(format)) {
        FIRE2D_ERROR(std::string("Texture::Create: the device cannot sample ") + IO::TextureFormatName(src.format));
        return nullptr;
    }

    // Запечённый фильтр сильнее opts; Default - решают opts.
    RHI::TextureFilter minF = opts.minFilter, magF = opts.magFilter;
    if (src.filter == IO::TextureFilterChoice::Nearest) minF = magF = RHI::TextureFilter::Nearest;
    if (src.filter == IO::TextureFilterChoice::Linear)  minF = magF = RHI::TextureFilter::Linear;

    std::vector<const void*> levels(src.mipCount);
    for (uint32_t i = 0; i < src.mipCount; ++i) levels[i] = src.Level(i).data();

    RHI::TextureDesc d{};
    d.width     = src.width;
    d.height    = src.height;
    d.format    = format;
    d.minFilter = minF;
    d.magFilter = magF;
    d.wrapU     = opts.wrapU;
    d.wrapV     = opts.wrapV;
    if (src.mipCount > 1) {
        d.mipData         = levels.data();
        d.mipDataCount    = src.mipCount;
        d.generateMipmaps = false;
    } else {
        d.initialData     = levels[0];
        d.generateMipmaps = opts.mipmaps && !RHI::IsBlockCompressed(format);   // мипы блоков - только запечённые
    }

    auto handle = device->CreateTexture(d);
    if (!handle) return nullptr;
    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_OwnedHandle   = std::move(handle);
    // Integrate panoramas before releasing the CPU data. Never read a texture
    // back from the GPU or run this in the render loop.
    if (opts.environmentSource && (src.format==IO::TextureFormat::RGBA16F || src.format==IO::TextureFormat::BC6H ||
        (src.width==2*src.height && (src.format==IO::TextureFormat::RGBA8 || src.format==IO::TextureFormat::BC7))))
        t->m_Probe=std::make_unique<DiffuseProbe>(DiffuseProbe::Project(src));
    t->m_Premultiplied = src.premultiplied;   // независим от linear-пайплайна
    t->m_NearestFiltered = magF == RHI::TextureFilter::Nearest;
    return t;
}

namespace {

// Создать 1×1 RGBA8 текстуру с заданным цветом, кешировать через weak_ptr.
// Вся «жирная часть» - путь через FromPixels - одинаковая, поэтому фабрики
// различаются только пакованным RGBA-словом.
std::shared_ptr<Texture> Make1x1(uint32_t rgba) {
    // 1×1 - flip symmetric, opts default'а хватает.
    return Texture::FromPixels(&rgba, 1, 1, RHI::PixelFormat::RGBA8, TextureOptions{});
}

std::shared_ptr<Texture> CachedSolid(uint32_t rgba, std::weak_ptr<Texture>& cache) {
    if (auto cached = cache.lock()) return cached;
    auto tex = Make1x1(rgba);
    cache = tex;
    return tex;
}

} // namespace

std::shared_ptr<Texture> Texture::White() {
    static std::weak_ptr<Texture> s_Cached;
    return CachedSolid(0xFFFFFFFFu, s_Cached);          // (1,1,1,1)
}

std::shared_ptr<Texture> Texture::Black() {
    static std::weak_ptr<Texture> s_Cached;
    return CachedSolid(0xFF000000u, s_Cached);          // (0,0,0,1)
}

std::shared_ptr<Texture> Texture::Gray() {
    static std::weak_ptr<Texture> s_Cached;
    return CachedSolid(0xFF808080u, s_Cached);          // (0.5,0.5,0.5,1)
}

std::shared_ptr<Texture> Texture::Normal() {
    static std::weak_ptr<Texture> s_Cached;
    // (0.5, 0.5, 1, 1) - нейтральная нормаль в tangent-space (z up).
    return CachedSolid(0xFFFF8080u, s_Cached);
}

std::shared_ptr<Texture> Texture::FromBorrowedHandle(
    RHI::ITexture* handle, std::shared_ptr<void> anchor)
{
    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_BorrowedHandle = handle;
    t->m_LifetimeAnchor = std::move(anchor);
    return t;
}

std::shared_ptr<Texture> Texture::BuiltinByName(std::string_view name) {
    if (name == "white"  || name.empty()) return White();
    if (name == "black")                   return Black();
    if (name == "gray"   || name == "grey") return Gray();
    if (name == "normal" || name == "bump") return Normal();
    return White();   // unknown → белая 1×1 (нейтрально умножается)
}

} // namespace Fire2D::Graphics
