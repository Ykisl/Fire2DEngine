#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/PostProcess/PostEffect.h"
#include "Fire2D/Graphics/PostProcess/MaterialEffect.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/RHI/TextureTypes.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Fire2D::Graphics {

class Texture;
class Material;
class PostBlitter;
class VolumeStack;

// Результат прогона цепочки: финальная текстура + ДАЁТ ЛИ её сэмпл linear-
// значения (для выбора OETF на present, из данных а не из допущения).
//
// isLinear=true  → сэмпл линейный, present кодирует OETF (linear→sRGB), если
//                  backbuffer не sRGB аппаратно. Это и RGBA8_SRGB (GPU авто-
//                  декодит на сэмпле!), и RGBA16F linear-цепочка.
// isLinear=false → сэмпл уже sRGB-valued (gamma-space, display-ready), present
//                  копирует 1:1 без OETF. Это non-linear пайплайн (RGBA8 store
//                  без линеаризации).
struct PostProcessResult {
    PostProcessResult() = default;
    PostProcessResult(std::shared_ptr<Texture> tex, bool linear)
        : texture(std::move(tex)), isLinear(linear) {}

    std::shared_ptr<Texture> texture;
    bool                     isLinear = false;
    // Финальная обработка на выводе кадра (RenderPipeline ставит у экранной
    // камеры при linear-пайплайне): её объёмы (Tonemapping, ColorAdjustments,
    // Bloom), ореол BloomRenderer'а и LUT ColorGradingLutRenderer'а.
    const VolumeStack*       volumes = nullptr;
    std::shared_ptr<Texture> bloom;
    std::shared_ptr<Texture> lut;
};

// Упорядоченный, именованный стек post-process эффектов. Владеет двумя
// ping-pong RT (A/B), temp-пулом и внутренним PostBlitter'ом. Free-standing
// объект - Application держит один экземпляр по умолчанию, но это оставляет
// per-camera/volume стеки как не-ломающее расширение в будущем.
//
// Цвет-инвариант: интермедиаты держат LINEAR цвет (RGBA16F при linear-ON,
// иначе RGBA8). sRGB-кодирование происходит РОВНО один раз - на present.
class FIRE2D_EXPORT PostProcessStack {
public:
    PostProcessStack();
    ~PostProcessStack();

    PostProcessStack(const PostProcessStack&)            = delete;
    PostProcessStack& operator=(const PostProcessStack&) = delete;

    // --- Авторинг (идентичность = возвращаемый указатель; имя - debug-метка) ---
    // Обёртка одного материала. Возвращает MaterialEffect* для per-frame uniform'ов.
    MaterialEffect* Add(std::shared_ptr<Material> mat, std::string name = {});
    // Кастомный (multi-pass) эффект. Возвращает его же указатель.
    PostEffect*     Add(std::shared_ptr<PostEffect> effect);
    void            Remove(PostEffect* e);
    PostEffect*     Find(std::string_view name) const;   // debug/inspector
    void            Clear();

    // --- Порядок (по идентичности-указателю, переживает реордеринги) ---
    void MoveBefore(PostEffect* e, PostEffect* before);
    void MoveAfter (PostEffect* e, PostEffect* after);
    void ToFront(PostEffect* e);
    void ToBack (PostEffect* e);

    // --- Запросы ---
    // Есть ли хоть один IsActive(volumes) - гейт RT-пути.
    bool        HasActiveEffects(const VolumeStack& volumes) const;
    std::size_t ActiveCount(const VolumeStack& volumes) const;
    std::size_t Size() const { return m_Effects.size(); }
    // Эффект по индексу в порядке цепочки (для инспектора/тестов). nullptr вне диапазона.
    PostEffect* EffectAt(std::size_t index) const {
        return index < m_Effects.size() ? m_Effects[index].get() : nullptr;
    }

    // Прогнать цепочку. sceneTex - read-only первый source И ctx.sceneColor()
    // на каждой ступени. sceneIsLinear - даёт ли сэмпл sceneTex linear-значения
    // (true под linear-пайплайном: RGBA8_SRGB авто-декодится; false под non-
    // linear: RGBA8 хранит gamma-space). Цепочка сохраняет цвет-пространство,
    // поэтому isLinear результата == sceneIsLinear.
    // Возвращает финальную текстуру + её linear-флаг для present.
    // КОНТРАКТ: возвращённая текстура алиасит внутренний буфер - валидна
    // только до следующего Execute(); потреблять немедленно, не кэшировать.
    // volumes - объёмы экранной камеры (ctx.volumes(), IsActive(volumes)).
    // maskTex (опц.) - post-fx occluder mask (R8), доступна каждому эффекту
    // через ctx.mask() и авто-биндится Blit/BlitThrough как _PostFxMask. nullptr
    // → маски нет (эффекты применяются везде, дефолтное поведение).
    // builtins - эффекты движка (туман объёмов) ПЕРЕД эффектами стека, в том же
    // ping-pong'е; неактивные пропускаются так же.
    PostProcessResult Execute(const std::shared_ptr<Texture>& sceneTex,
                              uint32_t w, uint32_t h,
                              RHI::PixelFormat workingFmt,
                              bool sceneIsLinear,
                              const VolumeStack& volumes,
                              const std::shared_ptr<Texture>& maskTex = nullptr,
                              std::span<PostEffect* const> builtins = {});

    // Pooled scratch RT - вызывается из PostProcessContext::AcquireTemp.
    std::shared_ptr<RenderTexture> AcquireTemp(uint32_t w, uint32_t h,
                                               RHI::PixelFormat fmt, uint32_t samples);

    // --- Pure scheduling (единственный источник истины для Execute И теста) ---
    // Для активной ступени k (0..N-1): индекс ping-pong буфера-назначения (0/1).
    static int DestBufferIndex(int activeStageIndex) { return activeStageIndex % 2; }
    // Индекс буфера с финальным результатом; -1 если активных нет.
    static int FinalBufferIndex(int activeEffectCount) {
        return activeEffectCount <= 0 ? -1 : (activeEffectCount - 1) % 2;
    }

private:
    std::shared_ptr<PostEffect> ExtractNode(PostEffect* e);   // вынуть из m_Effects
    RenderTexture* EnsureBuffer(int index, uint32_t w, uint32_t h, RHI::PixelFormat fmt);
    void           InvalidateBuffers(uint32_t w, uint32_t h, RHI::PixelFormat fmt);

    std::vector<std::shared_ptr<PostEffect>> m_Effects;

    // Ping-pong A/B - лениво по нужде (1 активный эффект = только A).
    std::shared_ptr<RenderTexture> m_BufferA;
    std::shared_ptr<RenderTexture> m_BufferB;
    uint32_t         m_W   = 0;
    uint32_t         m_H   = 0;
    RHI::PixelFormat m_Fmt = RHI::PixelFormat::RGBA8;

    // Temp-пул для multi-pass эффектов. inUse сбрасывается в конце Execute;
    // весь пул чистится при смене (w,h,fmt) интермедиатов.
    struct TempEntry {
        std::shared_ptr<RenderTexture> rt;
        uint32_t         w = 0, h = 0;
        RHI::PixelFormat fmt = RHI::PixelFormat::RGBA8;
        uint32_t         samples = 1;
        bool             inUse = false;
    };
    std::vector<TempEntry> m_Temps;

    std::unique_ptr<PostBlitter> m_Blitter;

    // Дросселя для edge-case warning'ов (иначе спам каждый кадр). Сбрасываются
    // когда условие исчезает - каждый эпизод логируется один раз.
    bool m_WarnedNoCamera  = false;
    bool m_WarnedAllocFail = false;
};

} // namespace Fire2D::Graphics
