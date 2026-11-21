#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioBus.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/OneShotVoice.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Audio/Spatializer/PanSpatializer.h"
#include "Fire2D/Core/Log.h"

#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace Fire2D {

// miniaudio-колбэк - статическая функция с правильной сигнатурой.
static void MiniaudioCallback(ma_device* device, void* output, const void* /*input*/, ma_uint32 frames) {
    auto* self = static_cast<AudioEngine*>(device->pUserData);
    self->OnData(static_cast<float*>(output), frames);
}

AudioEngine::AudioEngine()
    : m_DefaultSpatializer(std::make_unique<PanSpatializer>()) {
    m_Spatializer = m_DefaultSpatializer.get();
}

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

bool AudioEngine::InitHeadless(uint32_t sampleRate) {
    if (m_Initialized) return true;
    m_SampleRate  = sampleRate;   // m_DeviceHandle остаётся null - устройства нет
    m_Initialized = true;
    FIRE2D_INFO("AudioEngine initialized (headless)");
    return true;
}

void AudioEngine::Shutdown() {
    if (!m_Initialized) return;

    // Headless (InitHeadless) не открывал устройство - m_DeviceHandle null.
    if (m_DeviceHandle) {
        auto* device = static_cast<ma_device*>(m_DeviceHandle);
        ma_device_uninit(device);
        delete device;
        m_DeviceHandle = nullptr;
    }

    {
        std::lock_guard<std::mutex> lk(m_Mutex);
        m_Sources.clear();
    }
    m_Initialized = false;
    FIRE2D_INFO("AudioEngine shut down");
}

void AudioEngine::AddSource(std::shared_ptr<AudioVoice> src) {
    if (!src) return;
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.push_back(std::move(src));
}

void AudioEngine::RemoveSource(AudioVoice* src) {
    if (!src) return;
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.erase(
        std::remove_if(m_Sources.begin(), m_Sources.end(),
            [src](const std::shared_ptr<AudioVoice>& s) { return s.get() == src; }),
        m_Sources.end());
}

void AudioEngine::SetListener(const ListenerState& state) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Listener = state;
}

void AudioEngine::SetSpatializer(ISpatializer* spatializer) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Spatializer = spatializer ? spatializer : m_DefaultSpatializer.get();
}

std::size_t AudioEngine::SourceCount() const {
    std::lock_guard<std::mutex> lk(m_Mutex);
    return m_Sources.size();
}

namespace {
constexpr float kStealFadeSeconds = 0.015f;   // вытесненный экземпляр гаснет без щелчка
}

float AudioEngine::Random01() {
    // xorshift64* - быстрый, воспроизводимый по сиду.
    m_Rng ^= m_Rng >> 12;
    m_Rng ^= m_Rng << 25;
    m_Rng ^= m_Rng >> 27;
    const uint64_t r = m_Rng * 0x2545F4914F6CDD1Dull;
    return static_cast<float>(r >> 40) / static_cast<float>(1u << 24);
}

float AudioEngine::RandomSigned() { return Random01() * 2.0f - 1.0f; }

void AudioEngine::SetRandomSeed(uint64_t seed) {
    std::lock_guard<std::mutex> lk(m_PlayMutex);
    m_Rng = seed ? seed : 0x9E3779B97F4A7C15ull;
}

void AudioEngine::Update() {
    Resampler::BuildRequestedKernels();
}

std::shared_ptr<OneShotVoice> AudioEngine::CreateVoice(std::shared_ptr<AudioClip> clip,
                                                       const AudioPlayParams& p) {
    if (!clip) return nullptr;
    const double   rate = m_SampleRate ? m_SampleRate : (clip->sampleRate ? clip->sampleRate : 48000);
    const uint64_t now  = DspFrame();
    uint64_t start = 0;
    if (p.startDspTime > 0.0) start = static_cast<uint64_t>(std::llround(p.startDspTime * rate));
    else if (p.delay > 0.0f)  start = now + static_cast<uint64_t>(std::llround(p.delay * rate));
    const uint64_t effStart = std::max(start, now);

    std::lock_guard<std::mutex> lk(m_PlayMutex);

    // Состояние клипа: живые экземпляры + последний старт.
    ClipPlayState& st = m_ClipStates[clip.get()];
    if (st.clip.lock() != clip) st = ClipPlayState{};   // новый клип на месте старого адреса
    st.clip = clip;
    st.voices.erase(std::remove_if(st.voices.begin(), st.voices.end(),
                        [](const std::weak_ptr<OneShotVoice>& w) {
                            auto v = w.lock();
                            return !v || v->IsFinished();
                        }),
                    st.voices.end());

    if (p.cooldown > 0.0f && st.hasStart &&
        effStart < st.lastStart + static_cast<uint64_t>(std::llround(p.cooldown * rate)))
        return nullptr;

    if (p.maxInstances > 0 && static_cast<int>(st.voices.size()) >= p.maxInstances) {
        if (p.steal == AudioStealMode::RejectNew) return nullptr;
        while (static_cast<int>(st.voices.size()) >= p.maxInstances) {
            if (auto old = st.voices.front().lock()) old->Stop(kStealFadeSeconds);
            st.voices.erase(st.voices.begin());
        }
    }

    const float volume = std::max(0.0f, p.volume * (1.0f + RandomSigned() * p.volumeRandom));
    const float pitch  = p.pitch * (1.0f + RandomSigned() * p.pitchRandom);
    auto v = std::make_shared<OneShotVoice>(clip, volume, m_SampleRate);
    v->SetPitch(pitch);
    v->SetLoop(p.loop);
    v->SetFadeIn(p.fadeIn);
    v->bus        = p.bus;
    v->startFrame = start;
    if (p.randomStart)
        v->SeekFrame(static_cast<uint64_t>(Random01() * static_cast<float>(clip->LoopEndFrame())));
    else if (p.startTime > 0.0f)
        v->SeekFrame(static_cast<uint64_t>(std::llround(p.startTime * clip->sampleRate)));

    st.voices.push_back(v);
    st.lastStart = effStart;
    st.hasStart  = true;

    // Клипы, которых уже нет, - из таблицы (дёшево и редко).
    if (m_ClipStates.size() > 256) {
        for (auto it = m_ClipStates.begin(); it != m_ClipStates.end(); ) {
            if (it->second.clip.expired()) it = m_ClipStates.erase(it);
            else                           ++it;
        }
    }
    return v;
}

AudioHandle AudioEngine::Play(std::shared_ptr<AudioClip> clip, const AudioPlayParams& params) {
    auto v = CreateVoice(std::move(clip), params);
    if (!v) return {};
    std::weak_ptr<OneShotVoice> w = v;
    AddSource(std::move(v));
    return AudioHandle(w);
}

AudioHandle AudioEngine::PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                         const AudioPlayParams& params) {
    auto v = CreateVoice(std::move(clip), params);
    if (!v) return {};
    auto& sp = v->spatial;
    sp.spatializeEnabled = true;
    sp.spatialBlend      = 1.0f;        // полностью 3D
    sp.position          = worldPos;
    // min/max/rolloff - дефолты VoiceSpatial (1 / 500 / Logarithmic).
    std::weak_ptr<OneShotVoice> w = v;
    AddSource(std::move(v));
    return AudioHandle(w);
}

AudioHandle AudioEngine::PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                                         float volume, AudioBus* bus) {
    AudioPlayParams p;
    p.volume = volume;
    p.bus    = bus;
    return PlayClipAtPoint(std::move(clip), worldPos, p);
}

void AudioEngine::StopAll() {
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.clear();
}

void AudioEngine::StopAll(AudioBus* bus) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    m_Sources.erase(
        std::remove_if(m_Sources.begin(), m_Sources.end(),
            [bus](const std::shared_ptr<AudioVoice>& s) { return s->bus == bus; }),
        m_Sources.end());
}

AudioHandle AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, float volume) {
    AudioPlayParams p;
    p.volume = volume;
    return Play(std::move(clip), p);
}

AudioHandle AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume) {
    AudioPlayParams p;
    p.volume = volume;
    p.bus    = bus;
    return Play(std::move(clip), p);
}

AudioHandle AudioEngine::PlayOneShot(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume) {
    return PlayOneShot(std::move(clip), GetOrCreateBus(busName), volume);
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

    // Снимок listener'а + активный спатилайзер - под уже-held m_Mutex
    // (audio-thread держит его весь микс; отдельный lock-free handoff не нужен).
    const ListenerState listener    = m_Listener;
    const ISpatializer* spatializer = m_Spatializer;
    const uint64_t      blockStart  = m_DspFrame.load(std::memory_order_relaxed);

    // Рендерим и миксуем каждый источник.
    for (auto it = m_Sources.begin(); it != m_Sources.end(); ) {
        auto& src = *it;
        const float busVol = src->bus ? src->bus->volume : 1.0f;
        const float vol    = src->volume * busVol * m_MasterVolume;

        // Запланированный старт: до него голос не рендерится, внутри блока -
        // вступает с точностью до сэмпла.
        uint32_t skip = 0;
        if (src->startFrame > blockStart) {
            const uint64_t wait = src->startFrame - blockStart;
            if (wait >= frames) {
                if (src->IsFinished()) it = m_Sources.erase(it);   // остановлен до старта
                else                    ++it;
                continue;
            }
            skip = static_cast<uint32_t>(wait);
        }

        if (!src->spatial.spatializeEnabled || !spatializer) {
            // --- Legacy scalar-путь (байт-идентично прежнему миксу) ----------
            uint32_t remaining = frames - skip;
            uint32_t outOffset = skip;
            while (remaining > 0) {
                uint32_t chunk    = remaining > kChunk ? kChunk : remaining;
                uint32_t rendered = src->Render(tmp, chunk);
                for (uint32_t i = 0; i < rendered * 2; ++i)
                    output[outOffset * 2 + i] += tmp[i] * vol;
                outOffset += rendered;
                remaining -= rendered;
                if (rendered < chunk) break;
            }
        } else {
            // --- Spatial-путь: blend(2D passthrough, 3D mono-pan) + gain-ramp -
            // Спатилайзер даёт две пары целевых гейнов: 2D (panStereo passthrough
            // по исходным L/R) и 3D (пан+затухание по mono = 0.5*(L+R)).
            float t2L, t2R, t3L, t3R;
            spatializer->ComputeGains(src->spatial, listener, t2L, t2R, t3L, t3R);
            const float blend = std::clamp(src->spatial.spatialBlend, 0.0f, 1.0f);
            const float inv2D = 1.0f - blend;

            VoiceRampState& r = src->ramp;
            if (!r.primed) {
                // Первый блок voice'а - прыжок на target (без фейда из нуля).
                r.g2L = t2L; r.g2R = t2R; r.g3L = t3L; r.g3R = t3R;
                r.primed = true;
            }
            // Шаг рампы рассчитан на ВЕСЬ блок (frames); продвигаем по факт.
            // эмитнутым кадрам - при под-заполнении cur замирает на последнем
            // эмитнутом кадре, не на target (анти-щелчок на EOF, MF3).
            const float inv = frames > 0 ? 1.0f / static_cast<float>(frames) : 0.0f;
            const float d2L = (t2L - r.g2L) * inv;
            const float d2R = (t2R - r.g2R) * inv;
            const float d3L = (t3L - r.g3L) * inv;
            const float d3R = (t3R - r.g3R) * inv;

            uint32_t remaining = frames - skip;
            uint32_t outOffset = skip;
            while (remaining > 0) {
                uint32_t chunk    = remaining > kChunk ? kChunk : remaining;
                uint32_t rendered = src->Render(tmp, chunk);
                for (uint32_t f = 0; f < rendered; ++f) {
                    const float sL   = tmp[f * 2];
                    const float sR   = tmp[f * 2 + 1];
                    const float mono = 0.5f * (sL + sR);
                    const float L = inv2D * r.g2L * sL + blend * r.g3L * mono;
                    const float R = inv2D * r.g2R * sR + blend * r.g3R * mono;
                    const uint32_t o = (outOffset + f) * 2;
                    output[o]     += vol * L;
                    output[o + 1] += vol * R;
                    r.g2L += d2L; r.g2R += d2R; r.g3L += d3L; r.g3R += d3R;
                }
                outOffset += rendered;
                remaining -= rendered;
                if (rendered < chunk) break;
            }
        }

        if (src->IsFinished()) it = m_Sources.erase(it);
        else                    ++it;
    }
    m_DspFrame.store(blockStart + frames, std::memory_order_release);

    // Отвод для анализа (визуализаторы): итоговый микс в кольцо.
    uint64_t w = m_OutputTapWrite.load(std::memory_order_relaxed);
    for (uint32_t f = 0; f < frames; ++f, ++w) {
        const std::size_t at = std::size_t(w % kOutputTapFrames) * 2;
        m_OutputTap[at]     = output[f * 2];
        m_OutputTap[at + 1] = output[f * 2 + 1];
    }
    m_OutputTapWrite.store(w, std::memory_order_release);
}

void AudioEngine::GetOutputData(std::span<float> samples, int channel) const {
    const std::size_t n = std::min<std::size_t>(samples.size(), kOutputTapFrames);
    const uint64_t written = m_OutputTapWrite.load(std::memory_order_acquire);
    for (std::size_t i = 0; i < n; ++i) {
        const uint64_t back = uint64_t(n - i);   // n-й с конца ... последний
        if (back > written) { samples[i] = 0.0f; continue; }
        const std::size_t at = std::size_t((written - back) % kOutputTapFrames) * 2;
        const float l = m_OutputTap[at], r = m_OutputTap[at + 1];
        samples[i] = channel == 0 ? l : channel == 1 ? r : 0.5f * (l + r);
    }
    for (std::size_t i = n; i < samples.size(); ++i) samples[i] = 0.0f;
}

// --- Глобальный доступ ------------------------------------------------------
namespace {
    AudioEngine* s_Current = nullptr;
}

namespace Audio {

AudioEngine* Current()                  { return s_Current; }
void         SetCurrent(AudioEngine* e) { s_Current = e; }

AudioHandle PlayOneShot(std::shared_ptr<AudioClip> clip, float volume) {
    return s_Current ? s_Current->PlayOneShot(std::move(clip), volume) : AudioHandle{};
}

AudioHandle Play(std::shared_ptr<AudioClip> clip, AudioBus* bus, float volume) {
    return s_Current ? s_Current->PlayOneShot(std::move(clip), bus, volume) : AudioHandle{};
}

AudioHandle Play(std::shared_ptr<AudioClip> clip, std::string_view busName, float volume) {
    return s_Current ? s_Current->PlayOneShot(std::move(clip), busName, volume) : AudioHandle{};
}

AudioBus* GetBus(std::string_view name) {
    return s_Current ? s_Current->GetOrCreateBus(name) : nullptr;
}

AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos, float volume) {
    return s_Current ? s_Current->PlayClipAtPoint(std::move(clip), worldPos, volume) : AudioHandle{};
}

AudioHandle Play(std::shared_ptr<AudioClip> clip, const AudioPlayParams& params) {
    return s_Current ? s_Current->Play(std::move(clip), params) : AudioHandle{};
}

AudioHandle PlayClipAtPoint(std::shared_ptr<AudioClip> clip, Math::Vec3 worldPos,
                            const AudioPlayParams& params) {
    return s_Current ? s_Current->PlayClipAtPoint(std::move(clip), worldPos, params) : AudioHandle{};
}

double DspTime() { return s_Current ? s_Current->DspTime() : 0.0; }

void StopAll()              { if (s_Current) s_Current->StopAll(); }
void StopAll(AudioBus* bus) { if (s_Current) s_Current->StopAll(bus); }

} // namespace Audio

} // namespace Fire2D
