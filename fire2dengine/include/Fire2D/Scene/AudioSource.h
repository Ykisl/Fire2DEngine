#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Audio/AudioRolloffMode.h"
#include "Fire2D/Audio/RolloffCurve.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/AudioPlayParams.h"

#include <memory>
#include <vector>

namespace Fire2D {

class AudioClip;
class AudioBus;
class OneShotVoice;

// AudioSource - Unity-parity компонент-эмиттер. Играет AudioClip (любой load type) с
// 2D/3D-пространственностью. Привязан к GameObject -> глохнет со сценой (через
// OnDisable). Для звуков, переживающих эмиттер (взрыв на смерти объекта), -
// engine-scoped Audio::PlayClipAtPoint.
//
// Каждый кадр (OnLateUpdate) пушит свою мировую позицию + spatial-параметры в
// свой voice; спатилайзер считает пан/затухание в миксе.
class FIRE2D_EXPORT AudioSource : public Behaviour {
public:
    // --- Источник ---
    std::shared_ptr<AudioClip> clip;
    AudioBus*  outputBus = nullptr;       // null = master

    // --- Воспроизведение ---
    bool   playOnAwake = true;            // Play() в OnStart, если есть clip
    bool   loop        = false;
    bool   mute        = false;
    float  volume      = 1.0f;            // 0..1

    // --- Пространственность ---
    float  spatialBlend = 0.0f;           // 0 = 2D, 1 = 3D
    float  panStereo    = 0.0f;           // -1..1 (2D-доля)
    float  minDistance  = 1.0f;
    float  maxDistance  = 500.0f;
    AudioRolloffMode rolloffMode = AudioRolloffMode::Logarithmic;
    RolloffCurve     customRolloff;       // если rolloffMode == Custom

    // Скорость/высота (Unity pitch): 2 - октава вверх и вдвое быстрее. Можно
    // менять каждый кадр (обороты мотора); итог = pitch × pitch шины.
    float  pitch        = 1.0f;

    // --- Phase-2 (пока инертны, warn-once при != дефолт) ---
    float  dopplerLevel = 0.0f;           // диверг. от Unity(1): 0=off до Phase-2
    float  spread       = 0.0f;           // 0..360

    // --- API (Unity) ---
    void  Play();
    void  Stop(float fadeOutSeconds = 0.0f);   // > 0 - плавно в ноль (без щелчка)
    void  Pause();
    void  UnPause();
    AudioHandle PlayOneShot(std::shared_ptr<AudioClip> c, float volumeScale = 1.0f);
    // С параметрами (разброс, задержка, лимиты...). Громкость и pitch
    // умножаются на поля компонента; шина - params.bus, иначе outputBus.
    AudioHandle PlayOneShot(std::shared_ptr<AudioClip> c, const AudioPlayParams& params);
    bool  IsPlaying() const;
    void  SetTime(float seconds);
    float Time() const;

    // --- Lifecycle ---
    void OnStart() override;
    void OnLateUpdate(float dt) override;
    void OnDisable() override;             // teardown (вкл. scene-swap): detach voices
    ~AudioSource() override;

private:
    void FillSpatial(OneShotVoice& v) const;  // spatial-параметры из текущего состояния
    void DetachAll();                          // stop + RemoveSource всех голосов
    void WarnUnsupportedOnce();                // doppler/spread != дефолт -> warn-once

    std::shared_ptr<OneShotVoice>              m_Voice;     // primary
    std::vector<std::shared_ptr<OneShotVoice>> m_OneShots;  // PlayOneShot extra (трекаем -> detach)
    bool m_Warned = false;
};

} // namespace Fire2D
