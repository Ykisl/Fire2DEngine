#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"

#include <stb_image.h>

#include <cstring>
#include <string>
#include <vector>

namespace Fire2D::Graphics {

Texture::~Texture() = default;

// Байтов на пиксель. Возвращает 0 если формат неизвестен/нестандартен.
static uint32_t BytesPerPixel(RHI::PixelFormat f) {
    switch (f) {
        case RHI::PixelFormat::R8:      return 1;
        case RHI::PixelFormat::RG8:     return 2;
        case RHI::PixelFormat::RGB8:    return 3;
        case RHI::PixelFormat::RGBA8:   return 4;
        case RHI::PixelFormat::RGBA16F: return 8;
        case RHI::PixelFormat::RGBA32F: return 16;
        default:                         return 0;
    }
}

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

    // flipY: развернуть строки перед загрузкой. Согласованно с Texture::FromFile,
    // которая делает то же через stbi_set_flip_vertically_on_load.
    std::vector<uint8_t> flippedBuffer;
    const void* finalPixels = pixels;
    if (opts.flipY && pixels) {
        const uint32_t bpp = BytesPerPixel(format);
        if (bpp > 0) {
            const size_t rowBytes = size_t(width) * bpp;
            flippedBuffer.resize(rowBytes * height);
            const uint8_t* src = static_cast<const uint8_t*>(pixels);
            for (uint32_t y = 0; y < height; ++y) {
                std::memcpy(flippedBuffer.data() + (size_t(height) - 1 - y) * rowBytes,
                            src + size_t(y) * rowBytes,
                            rowBytes);
            }
            finalPixels = flippedBuffer.data();
        }
        // Для неизвестных форматов — тихо пропускаем flip (лучше без него, чем порча данных).
    }

    RHI::TextureDesc d{};
    d.width  = width;
    d.height = height;
    d.format = format;
    d.minFilter = opts.minFilter;
    d.magFilter = opts.magFilter;
    d.wrapU     = opts.wrapU;
    d.wrapV     = opts.wrapV;
    d.generateMipmaps = opts.mipmaps;
    d.initialData = finalPixels;

    auto handle = device->CreateTexture(d);
    if (!handle) return nullptr;

    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_OwnedHandle = std::move(handle);
    return t;
}

static std::shared_ptr<Texture> LoadFromStbResult(
    stbi_uc* pixels, int w, int h, const TextureOptions& opts)
{
    if (!pixels || w <= 0 || h <= 0) {
        FIRE2D_ERROR(std::string("stb_image: ") + stbi_failure_reason());
        if (pixels) stbi_image_free(pixels);
        return nullptr;
    }
    auto tex = Texture::FromPixels(pixels, (uint32_t)w, (uint32_t)h,
                                   RHI::PixelFormat::RGBA8, opts);
    stbi_image_free(pixels);
    return tex;
}

std::shared_ptr<Texture> Texture::FromFile(std::string_view path, const TextureOptions& opts) {
    stbi_set_flip_vertically_on_load(opts.flipY ? 1 : 0);
    int w = 0, h = 0, channels = 0;
    std::string path_str(path);
    stbi_uc* pixels = stbi_load(path_str.c_str(), &w, &h, &channels, 4); // всегда RGBA8
    return LoadFromStbResult(pixels, w, h, opts);
}

std::shared_ptr<Texture> Texture::FromMemory(const void* data, size_t size, const TextureOptions& opts) {
    stbi_set_flip_vertically_on_load(opts.flipY ? 1 : 0);
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(
        (const stbi_uc*)data, (int)size, &w, &h, &channels, 4);
    return LoadFromStbResult(pixels, w, h, opts);
}

namespace {

// Создать 1×1 RGBA8 текстуру с заданным цветом, кешировать через weak_ptr.
// Вся «жирная часть» — путь через FromPixels — одинаковая, поэтому фабрики
// различаются только пакованным RGBA-словом.
std::shared_ptr<Texture> Make1x1(uint32_t rgba) {
    TextureOptions opts{};
    opts.flipY = false;
    return Texture::FromPixels(&rgba, 1, 1, RHI::PixelFormat::RGBA8, opts);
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
    // (0.5, 0.5, 1, 1) — нейтральная нормаль в tangent-space (z up).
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
