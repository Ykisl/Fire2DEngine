#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/ITexture.h"
#include <cstdint>
#include <memory>
#include <string_view>

namespace Fire2D::Graphics {

// Опции создания текстуры. Вынесены в namespace (а не во вложенный класс),
// чтобы обходить ограничение gcc на default-member-initializers в nested
// default-аргументах функций.
struct TextureOptions {
    RHI::TextureFilter minFilter = RHI::TextureFilter::Linear;
    RHI::TextureFilter magFilter = RHI::TextureFilter::Linear;
    RHI::TextureWrap   wrapU     = RHI::TextureWrap::ClampToEdge;
    RHI::TextureWrap   wrapV     = RHI::TextureWrap::ClampToEdge;
    bool               mipmaps   = false;
    // stb по умолчанию отдаёт изображение с origin в верхнем-левом углу.
    // Для Y-up 2D-движка и GL удобнее нижнем-левом — flipY по умолчанию on.
    bool               flipY     = true;
};

// Высокоуровневая обёртка над RHI::ITexture. Загружает PNG/JPG/BMP/TGA/GIF
// через stb_image (нативно), на web тот же путь сработает если файл
// предзагружен через Emscripten preload/IDBFS.
class FIRE2D_EXPORT Texture {
public:
    using Options = TextureOptions;

    static std::shared_ptr<Texture> FromFile  (std::string_view path,
                                               const TextureOptions& opts = TextureOptions{});
    static std::shared_ptr<Texture> FromMemory(const void* data, size_t size,
                                               const TextureOptions& opts = TextureOptions{});
    static std::shared_ptr<Texture> FromPixels(const void* pixels,
                                               uint32_t width, uint32_t height,
                                               RHI::PixelFormat format,
                                               const TextureOptions& opts = TextureOptions{});

    // Белая 1×1 заглушка — используется как fallback, например для
    // Material, которому нужна текстура, но у разработчика её ещё нет.
    static std::shared_ptr<Texture> White();

    ~Texture();

    uint32_t         Width()  const { return m_Handle ? m_Handle->Width()  : 0; }
    uint32_t         Height() const { return m_Handle ? m_Handle->Height() : 0; }
    RHI::PixelFormat Format() const { return m_Handle ? m_Handle->Format() : RHI::PixelFormat::Unknown; }
    RHI::ITexture*   Handle() const { return m_Handle.get(); }

private:
    Texture() = default;
    std::unique_ptr<RHI::ITexture> m_Handle;
};

} // namespace Fire2D::Graphics
