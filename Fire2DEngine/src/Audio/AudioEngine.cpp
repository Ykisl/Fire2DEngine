#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioBus.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Core/Log.h"

#include "miniaudio.h"

#include <algorithm>
#include <cstring>

namespace Fire2D {

// miniaudio-колбэк - статическая функция с правильной сигнатурой.
static void MiniaudioCallback(ma_device* device, void* output, const void* /*input*/, ma_uint32 frames) {
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    self->OnData(static_cast<float*>(output), frames);
}

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() { Shutdown(); }

bool AudioEngine::Init(uint32_t sampleRate) {
    if (m_Initialized) return true;

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format   = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate        = sampleRate;
    cfg.dataCallback      = &MiniaudioCallback;
    cfg.pUserData         = this;
    // noPreSilencedOutputBuffer - miniaudio обнулит буфер сам в начале колбэка,
    // если мы оставим стандарт. Нам удобнее микшировать в обнулённый - не трогаем.

    auto* device = new ma_device{};
    if (ma_device_init(nullptr, &cfg, device) != MA_SUCCESS) {
        FIRE2D_ERROR("AudioEngine: ma_device_init failed");
        delete device;
        return false;
    }

    if (ma_device_start(device) != MA_SUCCESS) {
        FIRE2D_ERROR("AudioEngine: ma_device_start failed");
        ma_device_uninit(device);
        delete device;
        return false;
    }

    m_DeviceHandle = device;
    m_SampleRate   = device->sampleRate;
    m_Initialized  = true;

    FIRE2D_INFO("AudioEngine initialized");
    return true;
}

void AudioEngine::Shutdown() {
    if (!m_Initialized) return;

    auto* device = static_cast<ma_device*>(m_DeviceHandle);
    ma_device_uninit(device);
    delete device;
    m_DeviceHandle = nullptr;

    {
        std::lock_guard<std::mutex> lk(m_Mutex);
        m_Sources.clear();
    }
    m_Initialized = false;
    FIRE2D_INFO("AudioEngine shut down");
}

void AudioEngine::AddSource(std::shared_ptr<AudioSource> src) {
    if (!src) return;
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.push_back(std::move(src));
}

void AudioEngine::RemoveSource(AudioSource* src) {
    if (!src) return;
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.erase(
        std::remove_if(m_Sources.begin(), m_Sources.end(),
            [src](const std::shared_ptr<AudioSource>& s) { return s.get() == src; }),
        m_Sources.end());
}

void AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, float volume) {
    if (!clip) return;
    auto src = std::make_shared<OneShotSource>(clip, volume);
    AddSource(src);
}

void AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume) {
    if (!clip) return;
    auto src = std::make_shared<OneShotSource>(clip, volume);
    src->bus = bus;
    AddSource(src);
}

void AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume) {
    PlayOneShot(std::move(clip), GetOrCreateBus(busName), volume);
}

AudioBus* AudioEngine::GetOrCreateBus(std::string_view name) {
    std::lock_guard<std::mutex> lk(m_BusMutex);
    auto it = m_Buses.find(std::string{ name });
    if (it != m_Buses.end()) return it->second.get();
    std::string key{ name };
    auto bus = std::make_unique<AudioBus>(key);
    AudioBus* raw = bus.get();
    m_Buses.emplace(std::move(key), std::move(bus));
    return raw;
}

AudioBus* AudioEngine::FindBus(std::string_view name) const {
    std::lock_guard<std::mutex> lk(m_BusMutex);
    auto it = m_Buses.find(std::string{ name });
    return it != m_Buses.end() ? it->second.get() : nullptr;
}

void AudioEngine::OnData(float* output, uint32_t frames) {
    // Обнулим выход.
    std::memset(output, 0, sizeof(float) * frames * 2);

    // Локальный буфер для рендера источника (stereo).
    // 4096 frames * 2 = 8192 float = 32 KB на стеке - в пределах нормы.
    // Если буфер больше 4096 - делаем chunk-render (miniaudio обычно < 1024).
    constexpr uint32_t kChunk = 4096;
    float tmp[kChunk * 2];

    std::lock_guard<std::mutex> lk(m_Mutex);

    // Рендерим и миксуем каждый источник.
    for (auto it = m_Sources.begin(); it != m_Sources.end(); ) {
        auto& src = *it;
        uint32_t remaining = frames;
        uint32_t outOffset = 0;

        while (remaining > 0) {
            uint32_t chunk = remaining > kChunk ? kChunk : remaining;
            uint32_t rendered = src->Render(tmp, chunk);

            const float busVol = src->bus ? src->bus->volume : 1.0f;
            const float vol    = src->volume * busVol * m_MasterVolume;
            for (uint32_t i = 0; i < rendered * 2; ++i)
                output[outOffset * 2 + i] += tmp[i] * vol;

            outOffset += rendered;
            remaining -= rendered;

            if (rendered < chunk) break; // источник закончился
        }

        if (src->IsFinished()) it = m_Sources.erase(it);
        else                    ++it;
    }
}

// --- Глобальный доступ ------------------------------------------------------
namespace {
    AudioEngine* s_Current = nullptr;
}

namespace Audio {

AudioEngine* Current()                 { return s_Current; }
void         SetCurrent(AudioEngine* e) { s_Current = e; }

void PlayOneShot(std::shared_ptr<AudioClip> clip, float volume) {
    if (s_Current) s_Current->PlayOneShot(std::move(clip), volume);
}

void Play(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume) {
    if (s_Current) s_Current->PlayOneShot(std::move(clip), bus, volume);
}

void Play(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume) {
    if (s_Current) s_Current->PlayOneShot(std::move(clip), busName, volume);
}

AudioBus* GetBus(std::string_view name) {
    return s_Current ? s_Current->GetOrCreateBus(name) : nullptr;
}

} // namespace Audio

} // namespace Fire2D
