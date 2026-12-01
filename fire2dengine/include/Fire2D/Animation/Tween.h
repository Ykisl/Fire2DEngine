#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Animation/SequenceHandle.h"
#include "Fire2D/Animation/TweenHandle.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec2.h"

#include <memory>

namespace Fire2D {
class AudioBus;
class AudioHandle;
class AudioVoice;
class GameObject;
namespace UI { class Image; class RectTransform; }
class SpriteRenderer;
}

namespace Fire2D::Animation::Tween {

using Fire2D::UI::Image;
using Fire2D::UI::RectTransform;

// Factory functions для типичных tween'ов. Все возвращают chainable
// TweenHandle - .SetEase/.SetLoops/.OnComplete/etc.
//
// Owner для lifetime: factories с GameObject/Component автоматически
// SetOwner - tween auto-killed если объект destroyed. Для ValueTo
// owner = nullptr; вызывающий сам отвечает за lifetime ссылочной
// переменной (capture by reference).

// Transform.
FIRE2D_EXPORT TweenHandle Move    (GameObject& go, Math::Vec2 target,    float duration);
FIRE2D_EXPORT TweenHandle Scale   (GameObject& go, Math::Vec2 targetXY,  float duration);
FIRE2D_EXPORT TweenHandle Rotate  (GameObject& go, float      targetRad, float duration);

// UI Image. Параметр quotably `Fire2D::Color` - внутри namespace ::Tween
// функция Color() прячет одноимённую struct, поэтому qualify обязательно.
FIRE2D_EXPORT TweenHandle Color   (Image& img,     Fire2D::Color targetRGBA, float duration);
FIRE2D_EXPORT TweenHandle Fade    (Image& img,     float         targetA,    float duration);

// SpriteRenderer.
FIRE2D_EXPORT TweenHandle ColorSR (SpriteRenderer& sr, Fire2D::Color targetRGBA, float duration);
FIRE2D_EXPORT TweenHandle FadeSR  (SpriteRenderer& sr, float         targetA,    float duration);

// UI (RectTransform - для Canvas-элементов; Move/Scale на обычном Transform
// игнорируются Canvas'ом).
FIRE2D_EXPORT TweenHandle RectMove (RectTransform& rt, Math::Vec2 anchoredTarget, float duration);
FIRE2D_EXPORT TweenHandle RectScale(RectTransform& rt, Math::Vec2 targetXY,       float duration);
FIRE2D_EXPORT TweenHandle RectSize (RectTransform& rt, Math::Vec2 sizeDeltaTarget,float duration);

// Generic float-to (без owner; вызывающий гарантирует lifetime).
FIRE2D_EXPORT TweenHandle ValueTo (float& value, float target, float duration);

// --- Audio ---
//
// Volume: громкость конкретного звука. AudioHandle (от Audio::Play /
// PlayOneShot / PlayClipAtPoint) - не держит голос; доигравший/остановленный
// голос -> apply no-op, tween естественно завершится по duration. Перегрузка
// с shared_ptr<AudioVoice> - для своих голосов (SoundFont, AudioStream, ...).
//
// Идиомы (bgm = Audio::Play(track, "Music"); bgm.SetLoop(true);):
//   // Fade-in новой музыки:
//   bgm.SetVolume(0.0f);
//   Tween::Volume(bgm, 1.0f, 2.0f).SetEase(Easing::InOutSine);
//
//   // Fade-out перед сменой сцены:
//   Tween::Volume(bgm, 0.0f, 1.0f).OnComplete([bgm]() mutable { bgm.Stop(); });
//
//   // Ducking - приглушить BGM на время диалога:
//   Tween::Volume(bgm, 0.3f, 0.4f);    // duck
//   // ... диалог ...
//   Tween::Volume(bgm, 1.0f, 0.4f);    // restore
//
//   // Crossfade двух треков:
//   Tween::Volume(oldBgm, 0.0f, 1.5f).OnComplete([oldBgm]() mutable { oldBgm.Stop(); });
//   AudioHandle newBgm = Audio::Play(next, "Music", 0.0f);
//   Tween::Volume(newBgm, 1.0f, 1.5f);
FIRE2D_EXPORT TweenHandle Volume(const AudioHandle& sound,
                                  float targetVolume, float duration);
FIRE2D_EXPORT TweenHandle Volume(std::shared_ptr<AudioVoice> src,
                                  float targetVolume, float duration);

// Pitch: высота/скорость конкретного звука (обороты мотора, разгон, slow-mo
// одного эффекта). Доигравший голос -> apply no-op.
//   Tween::Pitch(engine, 1.8f, 2.0f).SetEase(Easing::InOutSine);
FIRE2D_EXPORT TweenHandle Pitch(const AudioHandle& sound,
                                 float targetPitch, float duration);

// MasterVolume - global volume через Audio::Current()->SetMasterVolume.
// Если Audio::Current() == nullptr - apply no-op (tween естественно завершится).
//
// Идиома: fade-to-silence на смерти / pause-menu / scene transition.
//   Tween::MasterVolume(0.0f, 0.6f).OnComplete([]{ /* show game over */ });
FIRE2D_EXPORT TweenHandle MasterVolume(float targetVolume, float duration);

// BusVolume - fade конкретного mixer bus'а. Bus берётся pointer'ом (через
// Audio::GetBus("Music")). nullptr - apply no-op. Bus живёт весь lifetime
// engine'а, так что dangling-проблем нет.
//
// Идиома: pause-menu приглушает только music+sfx, оставляя UI на полной:
//   Tween::BusVolume(Audio::GetBus("Music"), 0.2f, 0.4f);
//   Tween::BusVolume(Audio::GetBus("SFX"),   0.3f, 0.4f);
FIRE2D_EXPORT TweenHandle BusVolume(AudioBus* bus, float targetVolume, float duration);

} // namespace Fire2D::Animation::Tween

namespace Fire2D::Animation {

// Создаёт новую пустую Sequence - затем .Append()/.Insert()/etc для
// конструирования timeline'а. Сабмитится в TweenManager сразу;
// тикается автоматически. Children из других Tween:: factory'ев
// принудительно детачатся из manager'а через Append/Insert.
//
// Пример:
//   Sequence()
//       .Append(Tween::Move(go, p1, 0.5f).SetEase(Easing::OutQuad))
//       .AppendInterval(0.2f)
//       .Append(Tween::Color(img, red, 0.3f))
//       .Insert(0.0f, Tween::Fade(other, 0.0f, 1.0f))   // parallel
//       .SetLoops(-1, TweenLoopType::Restart)
//       .OnComplete([]{ FIRE2D_INFO("done"); });
FIRE2D_EXPORT SequenceHandle Sequence();

} // namespace Fire2D::Animation
