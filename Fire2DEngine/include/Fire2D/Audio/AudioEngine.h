#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioSource.h"

#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <cstdint>

namespace Fire2D {

class AudioBus;
class AudioClip;

// AudioEngine — обёртка над miniaudio-устройством + миксер.
// Один экземпляр живёт в Application, доступен через Audio::Current().
//
// Архитектура:
//   - ma_device открыт в stereo float32, sample rate = 48000 (или что поддерживает OS)
//   - Источники (AudioSource) держатся в shared_ptr списке
//   - Колбэк из audio-thread микширует все источники в выходной буфер
//   - Синхронизация — один std::mutex на список источников (добавление/удаление)
//     Внутренняя thread-safety конкретного источника — его забота.
class FIRE2D_EXPORT AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&)            = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // sampleRate = 0 — взять дефолт системы (обычно 48000).
    bool Init(uint32_t sampleRate = 0);
    void Shutdown();
    bool IsInitialized() const { return m_Initialized; }

    // Добавить источник в микс. Источник автоматически удалится когда
    // его IsFinished() вернёт true.
    void AddSource(std::shared_ptr<AudioSource> src);

    // Убрать источник (если есть) до того как он естественно закончится.
    void RemoveSource(AudioSource* src);

    // Одноразовое воспроизведение клипа — shortcut. Без bus = только master.
    void PlayOneShot(std::shared_ptr<AudioClip> clip, float volume = 1.0f);

    // Play на указанный bus (lazy-create если нужно). bus == nullptr → master.
    void PlayOneShot(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume = 1.0f);
    void PlayOneShot(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume = 1.0f);

    // --- Mixer buses ---------------------------------------------------------
    // Получить или создать bus по имени. Возвращаемый pointer стабилен весь
    // lifetime engine'а (хранится в unique_ptr внутри m_Buses). Имена —
    // произвольный identifier ("SFX", "Music", ...).
    AudioBus* GetOrCreateBus(std::string_view name);

    // Найти существующий bus или nullptr (без создания).
    AudioBus* FindBus(std::string_view name) const;

    void  SetMasterVolume(float v) { m_MasterVolume = v; }
    float MasterVolume() const     { return m_MasterVolume; }

    uint32_t SampleRate() const { return m_SampleRate; }
    uint32_t Channels()   const { return 2; }

    // Колбэк от miniaudio. `output` — interleaved float32 LR.
    // Публичный только чтобы C-колбэк снаружи класса мог вызвать;
    // пользователю вызывать не надо.
    void OnData(float* output, uint32_t frames);

private:

    void* m_DeviceHandle = nullptr; // ma_device — opaque для header-clean (реальная структура в .cpp)
    std::mutex m_Mutex;
    std::vector<std::shared_ptr<AudioSource>> m_Sources;

    // Buses — owned engine'ом. Map хранит unique_ptr, наружу отдаём raw
    // AudioBus* (стабилен пока engine жив). Map изменяется только из
    // game-thread'а; audio-thread держит уже валидный pointer в source->bus
    // и не трогает map.
    mutable std::mutex m_BusMutex;
    std::unordered_map<std::string, std::unique_ptr<AudioBus>> m_Buses;

    uint32_t m_SampleRate   = 0;
    float    m_MasterVolume = 1.0f;
    bool     m_Initialized  = false;
};

// --- Глобальный доступ -----------------------------------------------------
namespace Audio {

FIRE2D_EXPORT AudioEngine* Current();
FIRE2D_EXPORT void         SetCurrent(AudioEngine* engine);

// Shortcut: Audio::PlayOneShot(clip) — воспроизвести через текущий engine.
FIRE2D_EXPORT void PlayOneShot(std::shared_ptr<AudioClip> clip, float volume = 1.0f);

// Audio::Play(clip, bus[*|name]) — short-form через текущий engine.
FIRE2D_EXPORT void Play(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume = 1.0f);
FIRE2D_EXPORT void Play(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume = 1.0f);

// Получить или создать bus на текущем engine'е. nullptr если engine не init.
FIRE2D_EXPORT AudioBus* GetBus(std::string_view name);

} // namespace Audio

} // namespace Fire2D
