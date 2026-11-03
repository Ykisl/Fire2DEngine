#pragma once

#include "Fire2D/Fire2DExport.h"

#include <string>

namespace Fire2D {

// Named volume group для mixer'а. Создаётся через AudioEngine::GetOrCreateBus
// (или Audio::GetBus). Каждый AudioVoice опционально привязан к bus'у;
// effective volume в миксе = source.volume × bus.volume × master.
//
// Типичные имена ("SFX", "Music", "Voice", "UI", "Ambient") - convention,
// не hardcoded; используй любые. Bus auto-created на первом запросе.
//
// Lifetime - bus живёт до Shutdown'а engine'а (хранится через unique_ptr
// в AudioEngine). Возвращаемые AudioBus* стабильны весь lifetime engine'а.
class FIRE2D_EXPORT AudioBus {
public:
    explicit AudioBus(std::string name) : m_Name(std::move(name)) {}

    const std::string& Name() const { return m_Name; }

    float Volume() const     { return volume; }
    void  SetVolume(float v) { volume = v; }

    float Pitch() const      { return pitch; }
    void  SetPitch(float p)  { pitch = p; }

    // Прямой доступ - симметрично AudioVoice::volume. Audio-thread читает
    // без блокировки; на современных архитектурах aligned-float не tear'ает
    // (тот же паттерн что и AudioEngine::m_MasterVolume).
    float volume = 1.0f;

    // Множитель скорости всех клипов шины (OneShotVoice: pitch голоса ×
    // pitch шины). Slow-mo одной строкой: Audio::GetBus("SFX")->pitch = timeScale.
    // Голоса других типов (SoundFont, AudioStream) его не трогают.
    float pitch = 1.0f;

private:
    std::string m_Name;
};

} // namespace Fire2D
