#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioVoice.h"
#include "Fire2D/Audio/ListenerState.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/AudioPlayParams.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <span>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace Fire2D {

class AudioBus;
class AudioClip;
class OneShotVoice;
struct ISpatializer;

// AudioEngine - обёртка над miniaudio-устройством + миксер.
// Один экземпляр живёт в Application, доступен через Audio::Current().
//
// Архитектура:
//   - ma_device открыт в stereo float32, sample rate = 48000 (или что поддерживает OS)
//   - Источники (AudioVoice) держатся в shared_ptr списке
//   - Колбэк из audio-thread микширует все источники в выходной буфер
//   - Синхронизация - один std::mutex на список источников (добавление/удаление)
//     Внутренняя thread-safety конкретного источника - его забота.
class FIRE2D_EXPORT AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&)            = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // sampleRate = 0 - взять дефолт системы (обычно 48000).
    bool Init(uint32_t sampleRate = 0);

    // Device-less init для headless-тестов: задаёт sample-rate и помечает
    // initialized БЕЗ открытия ma_device. Микс гоняется вручную через OnData.
    bool InitHeadless(uint32_t sampleRate = 48000);

    void Shutdown();
    bool IsInitialized() const { return m_Initialized; }

    // Добавить источник в микс. Источник автоматически удалится когда
    // его IsFinished() вернёт true.
    void AddSource(std::shared_ptr<AudioVoice> src);

    // Убрать источник (если есть) до того как он естественно закончится.
    void RemoveSource(AudioVoice* src);

    // --- Spatial audio (3D/2D) -----------------------------------------------
    // Снимок "ушей" - AudioListener пушит раз в кадр. Читается миксом под
    // m_Mutex (audio-thread держит его весь OnData; отдельный handoff не нужен).
    // Дефолт valid=false -> 3D-доля схлопывается в центр без затухания.
    void SetListener(const ListenerState& state);

    // Сменить спатилайзер (Phase-2 HRTF/surround). nullptr -> дефолтный
    // PanSpatializer. Указатель должен пережить весь engine-микс.
    void SetSpatializer(ISpatializer* spatializer);

    // Число активных voice'ов в миксе (для тестов / профайла).
    std::size_t SourceCount() const;

    // Engine-scoped позиционный one-shot (Unity PlayClipAtPoint): ловит мировую
    // позицию СЕЙЧАС, спавнит самозавершающийся 3D-голос. Переживает эмиттер
    // (звук взрыва на смерти объекта). Движок НЕ глушит его на scene-swap -
    // полный контроль у игры (StopAll). Возвращает AudioHandle для управления
    // ИМЕННО этим звуком (стоп / двигать / громкость).
    AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                float volume = 1.0f, AudioBus* bus = nullptr);

    // Жёстко остановить все голоса (выход в меню и т.п.). Авто-StopAll на
    // scene-swap НЕТ - вызывает игра явно.
    void StopAll();
    void StopAll(AudioBus* bus);   // только голоса, привязанные к этой шине

    // --- Проигрывание с параметрами (pitch, разброс, задержка, фейд, лимиты) --
    // Создать голос по AudioPlayParams, НЕ добавляя в микс (AudioSource и свои
    // эмиттеры донастраивают и добавляют сами через AddSource). nullptr -
    // отклонён лимитом экземпляров (RejectNew) или кулдауном клипа. Game-thread.
    std::shared_ptr<OneShotVoice> CreateVoice(std::shared_ptr<AudioClip> clip,
                                              const AudioPlayParams& params);

    // 2D-звук по параметрам. Невалидный handle - отклонён лимитом/кулдауном.
    AudioHandle Play(std::shared_ptr<AudioClip> clip, const AudioPlayParams& params);

    // Позиционный (3D) звук по параметрам - как PlayClipAtPoint ниже.
    AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                const AudioPlayParams& params);

    // DSP-часы: кадров, смикшированных с запуска (часы звуковой карты,
    // монотонно). Основа задержек и PlayScheduled (AudioPlayParams::startDspTime).
    uint64_t DspFrame() const { return m_DspFrame.load(std::memory_order_acquire); }
    double   DspTime()  const {
        return m_SampleRate ? static_cast<double>(DspFrame()) / m_SampleRate : 0.0;
    }

    // Game-thread, раз в кадр (зовёт Application): достроить ядра ресемплера,
    // которые заказал микс (например, pitch шины ушёл в новый диапазон).
    void Update();

    // Сид разброса AudioPlayParams (volumeRandom/pitchRandom/randomStart) -
    // воспроизводимость в тестах и реплеях.
    void SetRandomSeed(uint64_t seed);

    // Одноразовое воспроизведение клипа - shortcut. Без bus = только master.
    // Возвращает AudioHandle (невладеющий) - можно остановить/изменить звук.
    AudioHandle PlayOneShot(std::shared_ptr<AudioClip> clip, float volume = 1.0f);

    // Play на указанный bus (lazy-create если нужно). bus == nullptr → master.
    AudioHandle PlayOneShot(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume = 1.0f);
    AudioHandle PlayOneShot(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume = 1.0f);

    // --- Mixer buses ---------------------------------------------------------
    // Получить или создать bus по имени. Возвращаемый pointer стабилен весь
    // lifetime engine'а (хранится в unique_ptr внутри m_Buses). Имена -
    // произвольный identifier ("SFX", "Music", ...).
    AudioBus* GetOrCreateBus(std::string_view name);

    // Найти существующий bus или nullptr (без создания).
    AudioBus* FindBus(std::string_view name) const;

    void  SetMasterVolume(float v) { m_MasterVolume = v; }
    float MasterVolume() const     { return m_MasterVolume; }

    uint32_t SampleRate() const { return m_SampleRate; }
    uint32_t Channels()   const { return 2; }

    // Колбэк от miniaudio. `output` - interleaved float32 LR.
    // Публичный только чтобы C-колбэк снаружи класса мог вызвать;
    // пользователю вызывать не надо.
    void OnData(float* output, uint32_t frames);

    // Последние отсчёты итогового микса (Audio::GetOutputData): channel 0 -
    // левый, 1 - правый, -1 - среднее; старые - в начале, не больше
    // kOutputTapFrames. Пишет audio-thread в конце OnData без блокировок.
    void GetOutputData(std::span<float> samples, int channel) const;
    static constexpr uint32_t kOutputTapFrames = 8192;

private:

    void* m_DeviceHandle = nullptr; // ma_device - opaque для header-clean (реальная структура в .cpp)
    mutable std::mutex m_Mutex;
    std::vector<std::shared_ptr<AudioVoice>> m_Sources;

    // Spatial: listener-снимок + активный спатилайзер. Пишутся/читаются под
    // m_Mutex (audio-thread держит его весь микс - отдельный handoff не нужен).
    ListenerState                 m_Listener;
    ISpatializer*                 m_Spatializer = nullptr;     // -> default либо внешний
    std::unique_ptr<ISpatializer> m_DefaultSpatializer;        // PanSpatializer, создан в ctor

    // Buses - owned engine'ом. Map хранит unique_ptr, наружу отдаём raw
    // AudioBus* (стабилен пока engine жив). Map изменяется только из
    // game-thread'а; audio-thread держит уже валидный pointer в source->bus
    // и не трогает map.
    mutable std::mutex m_BusMutex;
    std::unordered_map<std::string, std::unique_ptr<AudioBus>> m_Buses;

    // Лимиты экземпляров / кулдаун - по клипу (game-thread, CreateVoice).
    struct ClipPlayState {
        std::weak_ptr<AudioClip>                 clip;     // ключ - адрес; сверка от повторного адреса
        std::vector<std::weak_ptr<OneShotVoice>> voices;   // живые экземпляры, по порядку старта
        uint64_t lastStart = 0;
        bool     hasStart  = false;
    };
    std::mutex m_PlayMutex;
    std::unordered_map<const AudioClip*, ClipPlayState> m_ClipStates;
    uint64_t m_Rng = 0x9E3779B97F4A7C15ull;
    float Random01();          // [0, 1)
    float RandomSigned();      // [-1, 1)

    std::atomic<uint64_t> m_DspFrame{ 0 };

    // Отвод итогового микса (stereo interleaved) для анализа: кольцо, один
    // писатель (audio-thread), читатель копирует последние кадры.
    std::vector<float>    m_OutputTap = std::vector<float>(size_t(kOutputTapFrames) * 2, 0.0f);
    std::atomic<uint64_t> m_OutputTapWrite{ 0 };   // всего записано кадров

    uint32_t m_SampleRate   = 0;
    float    m_MasterVolume = 1.0f;
    bool     m_Initialized  = false;
};

// --- Глобальный доступ -----------------------------------------------------
namespace Audio {

FIRE2D_EXPORT AudioEngine* Current();
FIRE2D_EXPORT void         SetCurrent(AudioEngine* engine);

// Shortcut: Audio::PlayOneShot(clip) - воспроизвести через текущий engine.
FIRE2D_EXPORT AudioHandle PlayOneShot(std::shared_ptr<AudioClip> clip, float volume = 1.0f);

// Audio::Play(clip, bus[*|name]) - short-form через текущий engine.
FIRE2D_EXPORT AudioHandle Play(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume = 1.0f);
FIRE2D_EXPORT AudioHandle Play(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume = 1.0f);

// Получить или создать bus на текущем engine'е. nullptr если engine не init.
FIRE2D_EXPORT AudioBus* GetBus(std::string_view name);

// Engine-scoped позиционный one-shot (см. AudioEngine::PlayClipAtPoint).
FIRE2D_EXPORT AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                          float volume = 1.0f);

// С параметрами (pitch, разброс, задержка, фейд, лимиты) - см. AudioPlayParams.
FIRE2D_EXPORT AudioHandle Play(std::shared_ptr<AudioClip> clip, const AudioPlayParams& params);
FIRE2D_EXPORT AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                          const AudioPlayParams& params);

// DSP-часы текущего движка, секунды (0 - нет движка). Для startDspTime.
FIRE2D_EXPORT double DspTime();

// Жёсткий стоп всех голосов / голосов одной шины (явный, не авто на scene-swap).
FIRE2D_EXPORT void StopAll();
FIRE2D_EXPORT void StopAll(AudioBus* bus);

} // namespace Audio

} // namespace Fire2D
