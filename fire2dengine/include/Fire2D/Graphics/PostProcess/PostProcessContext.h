#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/TextureTypes.h"

#include <cstdint>
#include <memory>

namespace Fire2D::Graphics {

class Texture;
class Material;
class RenderTexture;
class PostBlitter;
class PostProcessStack;
class VolumeStack;

// Контекст, который стек передаёт каждому эффекту в Render(). Reused value
// type (живёт на стеке Execute, переконфигурируется на каждую ступень - без
// per-frame heap-объекта). Даёт вход предыдущей ступени, НЕИЗМЕННЫЙ цвет
// сцены, назначение и размеры + примитивы blit/temp.
class FIRE2D_EXPORT PostProcessContext {
public:
    // Вход этой ступени: выход предыдущего эффекта (или сцена для ступени 0).
    const std::shared_ptr<Texture>& source() const { return m_Source; }
    // ИСХОДНЫЙ цвет сцены, неизменный на всех ступенях - нужен композитным
    // эффектам (bloom/water-overlay) которые стоят 3-ми+ в цепочке.
    const std::shared_ptr<Texture>& sceneColor() const { return m_SceneColor; }
    // Post-fx occluder mask (R8): 1 = помеченный draw (исключён из эффекта),
    // 0 = обычный. nullptr если маски нет в этом кадре. Blit()/BlitThrough()
    // биндят её автоматически как _PostFxMask - эффекту нужно лишь объявить
    // и сэмплить _PostFxMask в шейдере (см. docs).
    const std::shared_ptr<Texture>& mask() const { return m_Mask; }
    // Куда этот эффект обязан записать финальный результат.
    RenderTexture& destination() const { return *m_Dest; }

    // Объёмы экранной камеры кадра: параметры своих override'ов
    // (ctx.volumes().Get<Vignette>().intensity.value).
    const VolumeStack& volumes() const { return *m_Volumes; }

    uint32_t         width()  const { return m_Width; }
    uint32_t         height() const { return m_Height; }
    RHI::PixelFormat format() const { return m_Format; }   // рабочий формат цепочки

    // Блит src → dst через mat (ставит mat._MainTex=src, рисует fullscreen,
    // сам делает dst.Resolve()). Единственная авторская поверхность вывода -
    // сырой IRenderTarget наружу не торчит.
    void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst, Material& mat);
    // Частый случай: source() → destination().
    void BlitThrough(Material& mat);

    // Pooled scratch RT для multi-pass эффектов (bloom). Авто-возврат в пул
    // в конце Execute. Ключ - (w,h,fmt,samples); fmt=Unknown → рабочий формат
    // стека. Возвращает nullptr при сбое аллокации.
    std::shared_ptr<RenderTexture> AcquireTemp(
        uint32_t w, uint32_t h,
        RHI::PixelFormat fmt = RHI::PixelFormat::Unknown,
        uint32_t samples = 1);

private:
    friend class PostProcessStack;
    PostBlitter*             m_Blitter    = nullptr;
    PostProcessStack*        m_Stack      = nullptr;
    std::shared_ptr<Texture> m_Source;
    std::shared_ptr<Texture> m_SceneColor;
    std::shared_ptr<Texture> m_Mask;        // post-fx occluder mask (R8), может быть null
    RenderTexture*           m_Dest       = nullptr;
    const VolumeStack*       m_Volumes    = nullptr;
    uint32_t                 m_Width      = 0;
    uint32_t                 m_Height     = 0;
    RHI::PixelFormat         m_Format     = RHI::PixelFormat::RGBA8;
};

} // namespace Fire2D::Graphics
