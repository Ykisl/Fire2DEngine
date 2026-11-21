#pragma once

#include "Fire2D/Fire2DExport.h"

#include <string>

namespace Fire2D::Graphics {

class PostProcessContext;
class VolumeStack;

// Одна ступень post-process цепочки. Идентичность эффекта - стабильный
// PostEffect* (его возвращает PostProcessStack::Add); имя - только debug-метка,
// НЕ ключ идентичности.
//
// Простой случай (один fullscreen material-pass) покрывает MaterialEffect.
// Multi-pass эффекты (bloom: downsample → blur → composite) наследуются от
// PostEffect и в Render() используют ctx.AcquireTemp() + ctx.Blit() для
// промежуточных проходов, а финальный Blit пишут в ctx.destination().
class FIRE2D_EXPORT PostEffect {
public:
    virtual ~PostEffect() = default;

    // Произвести destination() из source()/sceneColor(). Вызывается стеком
    // во время Execute. MainCamera гарантированно установлена (стек проверяет),
    // поэтому EngineConstants (u_Time/u_InvViewProj/...) валидны в шейдере.
    //
    // КОНТРАКТ: активный эффект ОБЯЗАН записать ctx.destination() (последним
    // Blit'ом). Стек берёт destination() как вход следующей ступени; если эффект
    // ничего не записал, дальше пойдёт непрописанный RT. Multi-pass: пиши
    // промежутки в ctx.AcquireTemp(), финал - в ctx.destination(). Ничего не
    // рисуешь по условию - верни IsActive()==false, не оставайся активным no-op'ом.
    virtual void Render(PostProcessContext& ctx) = 0;

    // Активен ли эффект СЕЙЧАС. Неактивные пропускаются стеком (не занимают
    // ступень ping-pong'а). volumes - объёмы экранной камеры кадра: эффект со
    // своим override'ом объёма (VolumeComponent) выключается вместе с ним, как
    // в Unity (IPostProcessComponent.IsActive):
    //   bool IsActive(const VolumeStack& v) const override {
    //       return m_Enabled && v.Get<Vignette>().IsActive();
    //   }
    // Default - по флагу enabled.
    virtual bool IsActive(const VolumeStack& volumes) const { (void)volumes; return m_Enabled; }

    void SetEnabled(bool e) { m_Enabled = e; }
    bool IsEnabled() const  { return m_Enabled; }

    void               SetName(std::string n) { m_Name = std::move(n); }
    const std::string& Name() const           { return m_Name; }

protected:
    bool        m_Enabled = true;
    std::string m_Name;
};

} // namespace Fire2D::Graphics
