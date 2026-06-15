#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Image/PngDecode.h"
#include "Fire2D/IO/Texture/Texture.h"
#include "Fire2D/IO/Texture/TextureFlags.h"
#include "Fire2D/IO/Texture/TextureHeader.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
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
    return t;
}

std::shared_ptr<Texture> Texture::FromFile(std::string_view path, const TextureOptions& opts) {
    // Читаем bytes с диска (без VFS - это direct disk-path API, для VFS
    // используй Assets::LoadTexture → AssetManager::ReadAssetBytes).
    std::string path_str(path);
    std::ifstream f(path_str, std::ios::binary | std::ios::ate);
    if (!f) {
        FIRE2D_ERROR(("Texture::FromFile: cannot open " + path_str).c_str());
        return nullptr;
    }
    const auto size = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> bytes(static_cast<std::size_t>(size));
    if (size > 0) f.read(reinterpret_cast<char*>(bytes.data()), size);
    return FromMemory(bytes.data(), bytes.size(), opts);
}

std::shared_ptr<Texture> Texture::FromTextureBlob(
    const void* data, size_t size, const TextureOptions& opts)
{
    if (size < sizeof(IO::TextureHeader)) {
        FIRE2D_ERROR("Texture: .ftex blob too small for header");
        return nullptr;
    }
    IO::TextureHeader header{};
    std::memcpy(&header, data, sizeof(header));

    auto pf = header.format == IO::TextureFormat::RGBA8 ? RHI::PixelFormat::RGBA8
            : header.format == IO::TextureFormat::R8    ? RHI::PixelFormat::R8
            : RHI::PixelFormat::Unknown;
    if (pf == RHI::PixelFormat::Unknown) {
        FIRE2D_ERROR("Texture: .ftex has unknown format");
        return nullptr;
    }
    // sRGB-флаг консьюмится ТОЛЬКО при включённом linear-пайплайне и ТОЛЬКО
    // для RGBA8-color (gate flags&SRgb && format==RGBA8 - R8/data остаётся
    // linear; "RGBA8==sRGB" blanket гамма-корраптил бы normal/mask). Toggle
    // OFF (default) → pf не меняется → байт-в-байт старое поведение.
    const bool srgb = (header.flags & static_cast<uint16_t>(IO::TextureFlags::SRgb)) != 0;
    if (pf == RHI::PixelFormat::RGBA8 && srgb && ColorPipeline::LinearEnabled()) {
        pf = RHI::PixelFormat::RGBA8_SRGB;
    }

    const uint32_t bpp = IO::TextureBytesPerPixel(header.format);
    const uint8_t* dataPtr = static_cast<const uint8_t*>(data) + sizeof(header);
    const size_t   dataEnd = sizeof(header) + header.dataSize;
    if (dataEnd > size) {
        FIRE2D_ERROR("Texture: .ftex data out of bounds");
        return nullptr;
    }

    // Собираем mip pointer'ы. Каждый mip = (W/2^i)x(H/2^i)x bpp байт.
    std::vector<const void*> mipPtrs;
    mipPtrs.reserve(header.mipCount);
    size_t cursor = 0;
    uint32_t w = header.width, h = header.height;
    for (uint16_t i = 0; i < header.mipCount; ++i) {
        const size_t mipBytes = size_t(w) * h * bpp;
        if (cursor + mipBytes > header.dataSize) {
            FIRE2D_ERROR("Texture: .ftex mip out of dataSize");
            return nullptr;
        }
        mipPtrs.push_back(dataPtr + cursor);
        cursor += mipBytes;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }

    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Texture: no active render device");
        return nullptr;
    }

    // Per-texture filter override (bits 3-4 of flags). Default/Reserved -
    // keep caller's opts. Nearest/Linear - force both min and mag.
    auto choice = IO::ExtractFilter(header.flags);
    RHI::TextureFilter minF = opts.minFilter;
    RHI::TextureFilter magF = opts.magFilter;
    if (choice == IO::TextureFilterChoice::Nearest) {
        minF = RHI::TextureFilter::Nearest;
        magF = RHI::TextureFilter::Nearest;
    } else if (choice == IO::TextureFilterChoice::Linear) {
        minF = RHI::TextureFilter::Linear;
        magF = RHI::TextureFilter::Linear;
    }

    RHI::TextureDesc d{};
    d.width  = header.width;
    d.height = header.height;
    d.format = pf;
    d.minFilter = minF;
    d.magFilter = magF;
    d.wrapU     = opts.wrapU;
    d.wrapV     = opts.wrapV;
    if (header.mipCount > 1) {
        d.mipData      = mipPtrs.data();
        d.mipDataCount = header.mipCount;
        d.generateMipmaps = false;
    } else {
        d.initialData     = mipPtrs[0];
        d.generateMipmaps = opts.mipmaps;
    }

    auto handle = device->CreateTexture(d);
    if (!handle) return nullptr;

    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_OwnedHandle = std::move(handle);
    // PremulAlpha независим от linear-toggle: текстура premul или нет по факту.
    t->m_Premultiplied =
        (header.flags & static_cast<uint16_t>(IO::TextureFlags::PremulAlpha)) != 0;
    return t;
}

std::shared_ptr<Texture> Texture::FromMemory(const void* data, size_t size, const TextureOptions& opts) {
    // Detect F2DT magic - это pre-baked .ftex, fast-path без decode'а.
    if (size >= sizeof(IO::TextureHeader) &&
        std::memcmp(data, IO::kTextureBinaryMagic, 4) == 0) {
        return FromTextureBlob(data, size, opts);
    }

    // PNG/JPG/TGA/BMP - через canonical DecodePng (всегда flip к GL convention).
    auto img = IO::DecodePng(data, size);
    if (!img.ok()) {
        FIRE2D_ERROR(std::string("Texture::FromMemory decode failed: ") +
                     (img.error ? img.error : "unknown"));
        return nullptr;
    }
    return FromPixels(img.rgba.data(), img.width, img.height,
                      RHI::PixelFormat::RGBA8, opts);
}

// ---- Async decode: worker-safe CPU decode без RHI/GL вызовов --------------

Texture::DecodedTexture Texture::DecodeFromMemory(
    const void* data, size_t size, const TextureOptions& opts)
{
    DecodedTexture out;
    if (!data || size < 4) {
        FIRE2D_ERROR("Texture::DecodeFromMemory: empty buffer");
        return out;
    }

    // F2DT pre-baked: парсим header, копируем mipchain в out.mips.
    if (size >= sizeof(IO::TextureHeader) &&
        std::memcmp(data, IO::kTextureBinaryMagic, 4) == 0) {
        IO::TextureHeader h{};
        std::memcpy(&h, data, sizeof(h));

        if (std::memcmp(h.magic, IO::kTextureBinaryMagic, 4) != 0) return out;

        out.format = h.format == IO::TextureFormat::RGBA8 ? RHI::PixelFormat::RGBA8
                   : h.format == IO::TextureFormat::R8    ? RHI::PixelFormat::R8
                   : RHI::PixelFormat::Unknown;
        if (out.format == RHI::PixelFormat::Unknown) {
            FIRE2D_ERROR("Texture::DecodeFromMemory: F2DT unknown format");
            return out;
        }
        // Тот же gated sRGB-промоут что в FromTextureBlob (см. там).
        // LinearEnabled() - atomic<bool> relaxed-load: worker-safe против
        // runtime SetLinearEnabled с main-thread'а (без data race).
        const bool srgb = (h.flags & static_cast<uint16_t>(IO::TextureFlags::SRgb)) != 0;
        if (out.format == RHI::PixelFormat::RGBA8 && srgb && ColorPipeline::LinearEnabled()) {
            out.format = RHI::PixelFormat::RGBA8_SRGB;
        }
        out.premultiplied =
            (h.flags & static_cast<uint16_t>(IO::TextureFlags::PremulAlpha)) != 0;
        // Per-texture filter (bits 3-4); Default if old/unbaked .ftex.
        out.filter = IO::ExtractFilter(h.flags);
        out.width  = h.width;
        out.height = h.height;

        const uint32_t bpp = IO::TextureBytesPerPixel(h.format);
        const uint8_t* src = static_cast<const uint8_t*>(data) + sizeof(h);
        const size_t   end = sizeof(h) + h.dataSize;
        if (end > size) return out;

        out.mips.reserve(h.mipCount);
        size_t cursor = 0;
        uint32_t w = h.width, hh = h.height;
        for (uint16_t i = 0; i < h.mipCount; ++i) {
            const size_t bytes = size_t(w) * hh * bpp;
            if (cursor + bytes > h.dataSize) return out;
            out.mips.emplace_back(src + cursor, src + cursor + bytes);
            cursor += bytes;
            w  = w  > 1 ? w  / 2 : 1;
            hh = hh > 1 ? hh / 2 : 1;
        }
        out.ok = true;
        return out;
    }

    // PNG/JPG/TGA/BMP - DecodePng thread-safe (manual flip, не global stbi).
    auto img = IO::DecodePng(data, size);
    if (!img.ok()) {
        FIRE2D_ERROR(std::string("Texture::DecodeFromMemory: ") +
                     (img.error ? img.error : "unknown"));
        return out;
    }
    (void)opts;   // PNG decode не зависит от opts (filter/wrap применяются на upload'е)
    out.format = RHI::PixelFormat::RGBA8;
    out.width  = img.width;
    out.height = img.height;
    out.mips.emplace_back(std::move(img.rgba));
    out.ok = true;
    return out;
}

std::shared_ptr<Texture> Texture::CreateFromDecoded(
    const DecodedTexture& decoded, const TextureOptions& opts)
{
    if (!decoded.ok || decoded.mips.empty()) return nullptr;

    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Texture::CreateFromDecoded: no active render device");
        return nullptr;
    }

    // Собираем массив pointer'ов в случае mipchain.
    std::vector<const void*> mipPtrs;
    mipPtrs.reserve(decoded.mips.size());
    for (const auto& m : decoded.mips) mipPtrs.push_back(m.data());

    // Per-texture filter override carried from header through DecodedTexture.
    // Default/Reserved - caller's opts apply (backward compat).
    RHI::TextureFilter minF = opts.minFilter;
    RHI::TextureFilter magF = opts.magFilter;
    if (decoded.filter == IO::TextureFilterChoice::Nearest) {
        minF = RHI::TextureFilter::Nearest;
        magF = RHI::TextureFilter::Nearest;
    } else if (decoded.filter == IO::TextureFilterChoice::Linear) {
        minF = RHI::TextureFilter::Linear;
        magF = RHI::TextureFilter::Linear;
    }

    RHI::TextureDesc d{};
    d.width     = decoded.width;
    d.height    = decoded.height;
    d.format    = decoded.format;
    d.minFilter = minF;
    d.magFilter = magF;
    d.wrapU     = opts.wrapU;
    d.wrapV     = opts.wrapV;
    if (decoded.mips.size() > 1) {
        d.mipData         = mipPtrs.data();
        d.mipDataCount    = static_cast<uint32_t>(decoded.mips.size());
        d.generateMipmaps = false;
    } else {
        d.initialData     = mipPtrs[0];
        d.generateMipmaps = opts.mipmaps;
    }

    auto handle = device->CreateTexture(d);
    if (!handle) return nullptr;

    auto t = std::shared_ptr<Texture>(new Texture());
    t->m_OwnedHandle   = std::move(handle);
    t->m_Premultiplied = decoded.premultiplied;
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
