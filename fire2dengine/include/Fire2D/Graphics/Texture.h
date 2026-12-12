#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/DiffuseProbe.h"
#include "Fire2D/IO/Texture/TextureData.h"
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
    bool               environmentSource = true; // disabled for derived lookup textures
};
// Пиксели движка - строки сверху вниз (как PNG); бэкенд с началом снизу (GL)
// переворачивает их при заливке сам. Буфер снизу вверх - IO::FlipPixelsY заранее.

// Текстура на устройстве (Unity Texture2D). О файлах не знает: создаётся из
// данных (IO::TextureData - запечённый ассет, картинка, процедурные пиксели) или
// из пикселей формата устройства. Загрузка по пути - Assets::LoadTexture.
class FIRE2D_EXPORT Texture {
public:
    using Options = TextureOptions;

    // Из данных ассета - главный путь. Формат, который устройство не читает
    // (BC7 / BC6H без поддержки, блоки под другой порядок строк), распаковывается
    // на CPU, как в Unity; запечённый фильтр (data.filter) сильнее opts. Главный поток.
    //   auto tex = Texture::Create(data, opts);
    static std::shared_ptr<Texture> Create(const IO::TextureData& data,
                                           const TextureOptions& opts = TextureOptions{});

    // Подготовить данные к текущему устройству заранее, на любом потоке (фоновая
    // загрузка): распаковать то, что устройство не читает. После этого Create
    // заливает как есть. false - данные битые.
    static bool PrepareData(IO::TextureData& data);

    // Пиксели формата устройства (RGBA16F, RGBA32F, R8 ...), один уровень (+ мипы
    // по opts.mipmaps), строки сверху вниз.
    static std::shared_ptr<Texture> FromPixels(const void* pixels,
                                               uint32_t width, uint32_t height,
                                               RHI::PixelFormat format,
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
    // true если RGB premultiplied на alpha (TextureData::premultiplied). Renderer
    // (SpriteBatch) выбирает premul-blend (srcColor=One) вместо straight-alpha.
    const DiffuseProbe* EnvironmentProbe() const { return m_Probe.get(); }
    bool IsPremultiplied() const { return m_Premultiplied; }
    bool IsNearestFiltered() const { return m_NearestFiltered; }
    // Нативный GPU-handle для interop с внешними API'ями.
    // OpenGL: возвращает GLuint texture ID, cast'нутый в uintptr_t.
    // Учти device->Origin() / IsYFlipped() при передаче в API с другой
    // UV convention'ой.
    uintptr_t        NativeHandle() const { auto* h = Handle(); return h ? h->NativeHandle() : 0; }
    RHI::ITexture*   Handle() const {
        return m_OwnedHandle ? m_OwnedHandle.get() : m_BorrowedHandle;
    }

private:
    friend struct PreparedEnvironment;
    Texture() = default;
    // Один из двух: либо мы владеем handle'ом (обычный case), либо смотрим
    // в чужой (RenderTexture view). Anchor продлевает жизнь real-owner'а.
    std::unique_ptr<DiffuseProbe> m_Probe;
    std::unique_ptr<RHI::ITexture> m_OwnedHandle;
    RHI::ITexture*                 m_BorrowedHandle = nullptr;
    std::shared_ptr<void>          m_LifetimeAnchor;
    bool                           m_Premultiplied  = false;
    bool                           m_NearestFiltered = false;
};

} // namespace Fire2D::Graphics
