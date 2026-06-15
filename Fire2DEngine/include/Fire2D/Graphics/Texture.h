#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Texture/TextureFlags.h"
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
};
// NB: flipY removed by design. Все image-загрузки (PNG/JPG/TGA/BMP) ходят
// через Fire2D::IO::DecodePng - он ВСЕГДА flip'ит в GL canonical (row 0 =
// bottom). Никаких per-call knob'ов. `FromPixels` ожидает pixels уже в
// canonical convention; для top-down pixels'ов используй
// `Fire2D::IO::FlipPixelsY` ДО передачи в FromPixels.

// Высокоуровневая обёртка над RHI::ITexture. Загружает PNG/JPG/BMP/TGA/GIF
// через stb_image (нативно), на web тот же путь сработает если файл
// предзагружен через Emscripten preload/IDBFS.
class FIRE2D_EXPORT Texture {
public:
    using Options = TextureOptions;

    static std::shared_ptr<Texture> FromFile  (std::string_view path,
                                               const TextureOptions& opts = TextureOptions{});
    // Универсальный путь: автоматически распознаёт F2DT-blob (pre-baked
    // .ftex) и обычные форматы (PNG/JPG/TGA/BMP/...). Если magic F2DT -
    // грузит pixels (+mipchain) напрямую, без stb_image-decode.
    static std::shared_ptr<Texture> FromMemory(const void* data, size_t size,
                                               const TextureOptions& opts = TextureOptions{});
    // Explicit: только pre-baked .ftex blob (с F2DT magic). FromMemory
    // вызывает это внутри при detection.
    static std::shared_ptr<Texture> FromTextureBlob(const void* data, size_t size,
                                                     const TextureOptions& opts = TextureOptions{});
    static std::shared_ptr<Texture> FromPixels(const void* pixels,
                                               uint32_t width, uint32_t height,
                                               RHI::PixelFormat format,
                                               const TextureOptions& opts = TextureOptions{});

    // ---- Async (worker thread decode → main thread upload) -----------------
    //
    // DecodedTexture хранит CPU-side pixel data - результат decode'а на
    // worker thread'е. Никакого RHI-handle'а, никаких GL-вызовов внутри:
    // worker может строить его параллельно. Main thread потом передаёт его
    // в CreateFromDecoded() для GL upload'а.

    struct DecodedTexture {
        uint32_t            width    = 0;
        uint32_t            height   = 0;
        RHI::PixelFormat    format   = RHI::PixelFormat::RGBA8;
        bool                premultiplied = false; // RGB уже умножен на alpha
        // Per-texture filter choice extracted from TextureHeader::flags (F2DT path).
        // Default = header has no opinion; CreateFromDecoded uses opts.minFilter/magFilter.
        // PNG path leaves this Default by struct init.
        IO::TextureFilterChoice filter = IO::TextureFilterChoice::Default;
        // Mip levels. Для не-mipchain текстуры - один элемент (mip 0).
        // Каждый mip размером (max(width/2^i,1) * max(height/2^i,1) * bpp).
        std::vector<std::vector<uint8_t>> mips;
        bool                ok       = false; // false если decode failed
    };

    // Worker-safe: parse F2DT blob ИЛИ DecodePng (PNG/JPG/TGA/BMP). Decode
    // всегда возвращает pixels в GL canonical convention (row 0 = bottom).
    // НЕ трогает GL/RHI.
    static DecodedTexture DecodeFromMemory(const void* data, size_t size,
                                            const TextureOptions& opts = TextureOptions{});

    // Main-thread only: создаёт RHI::ITexture, заливает mipchain через
    // glTexImage2D per-level. opts.filter/wrap читаются отсюда (decode их
    // не использует). opts.mipmaps игнорируется если decoded.mips.size() > 1
    // (mipchain уже pre-baked).
    static std::shared_ptr<Texture> CreateFromDecoded(const DecodedTexture& decoded,
                                                       const TextureOptions& opts = TextureOptions{});

    // Встроенные 1×1 заглушки. Используются как property defaults в .shader
    // ("white"/"black"/"gray"/"normal") и как fallback в Material.
    static std::shared_ptr<Texture> White();
    static std::shared_ptr<Texture> Black();
    static std::shared_ptr<Texture> Gray();
    // Нейтральная нормаль (0.5, 0.5, 1, 1) - z-up. Для будущих 2D-нормалок.
    static std::shared_ptr<Texture> Normal();

    // Получить встроенную текстуру по имени из .shader properties (Unity-style:
    // "white" | "black" | "gray" | "normal"). Возвращает White() для unknown.
    static std::shared_ptr<Texture> BuiltinByName(std::string_view name);

    // Создать «view» - Texture, который НЕ владеет RHI-handle'ом, а лишь
    // хранит указатель. Используется RenderTexture::AsTexture(), чтобы
    // отдавать color attachment в Material::SetTexture без двойного владения.
    // anchor - любой shared_ptr, который держит реальный owner живым (RT).
    static std::shared_ptr<Texture> FromBorrowedHandle(
        RHI::ITexture* handle, std::shared_ptr<void> anchor);

    ~Texture();

    uint32_t         Width()  const { auto* h = Handle(); return h ? h->Width()  : 0; }
    uint32_t         Height() const { auto* h = Handle(); return h ? h->Height() : 0; }
    RHI::PixelFormat Format() const { auto* h = Handle(); return h ? h->Format() : RHI::PixelFormat::Unknown; }
    // true если RGB premultiplied на alpha (флаг PremulAlpha из .ftex). Renderer
    // (SpriteBatch) выбирает premul-blend (srcColor=One) вместо straight-alpha.
    bool IsPremultiplied() const { return m_Premultiplied; }
    // Нативный GPU-handle для interop с внешними API'ями.
    // OpenGL: возвращает GLuint texture ID, cast'нутый в uintptr_t.
    // Учти device->Origin() / IsYFlipped() при передаче в API с другой
    // UV convention'ой.
    uintptr_t        NativeHandle() const { auto* h = Handle(); return h ? h->NativeHandle() : 0; }
    RHI::ITexture*   Handle() const {
        return m_OwnedHandle ? m_OwnedHandle.get() : m_BorrowedHandle;
    }

private:
    Texture() = default;
    // Один из двух: либо мы владеем handle'ом (обычный case), либо смотрим
    // в чужой (RenderTexture view). Anchor продлевает жизнь real-owner'а.
    std::unique_ptr<RHI::ITexture> m_OwnedHandle;
    RHI::ITexture*                 m_BorrowedHandle = nullptr;
    std::shared_ptr<void>          m_LifetimeAnchor;
    bool                           m_Premultiplied  = false;
};

} // namespace Fire2D::Graphics
