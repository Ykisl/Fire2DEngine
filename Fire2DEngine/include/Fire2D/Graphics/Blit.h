#pragma once

#include "Fire2D/Fire2DExport.h"

#include <memory>

namespace Fire2D::Graphics {

class Texture;
class Material;
class RenderTexture;
class Mesh;

// Кэшированный fullscreen NDC-quad (clip-space [-1,1], bottom-up UV) для blit /
// present / post-fx. weak_ptr-кэш (engine-идиома, как BuiltinShaders): жив пока
// кто-то держит strong-ref, иначе пересоздаётся. На static-destruction уже
// expired - GL-ресурс не освобождается после смерти контекста.
FIRE2D_EXPORT std::shared_ptr<Mesh> FullscreenQuad();

// --- Graphics::Blit (Unity-inspired) -------------------------------------------
// Stateless: caller владеет обоими RT, нет pool'а, нет global active-RT, dst
// всегда явный (Unity legacy Blit(src)->active мы НЕ повторяем). Для цепочек
// эффектов ВНЕ PostProcessStack (downsample/blur/composite). Main-thread /
// GL-context only; НЕ звать во время активного scene render-pass'а.

// Копия src -> dst через built-in passthrough (LinearPresent, OETF off). Биндит
// dst, рисует fullscreen-quad, Resolve'ит dst. Unity ~ Graphics.Blit(src, dst).
FIRE2D_EXPORT void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst);

// Материал-блит: mat сэмплит _MainTex (движок ставит = src), passthrough
// clip-space VS (см. PostFx.hlsli - шейдер НЕ должен ждать u_ViewProj). Unity ~
// Graphics.Blit(src, dst, mat). Multi-pass (`pass {}`) в v1 не разворачивается.
FIRE2D_EXPORT void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst,
                        Material& mat);

// RT->RT сахар (src.AsTexture() под капотом). Если src и dst - один RT
// (read-while-write того же color attachment = UB), ранний выход + warn.
FIRE2D_EXPORT void Blit(RenderTexture& src, RenderTexture& dst);
FIRE2D_EXPORT void Blit(RenderTexture& src, RenderTexture& dst, Material& mat);

} // namespace Fire2D::Graphics
