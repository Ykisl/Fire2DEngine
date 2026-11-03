#include "Fire2D/Scene/AudioSource.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/OneShotVoice.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstdint>

namespace Fire2D {

void AudioSource::OnStart() {
    if (playOnAwake && clip) Play();
}

void AudioSource::FillSpatial(OneShotVoice& v) const {
    auto& sp = v.spatial;
    sp.spatializeEnabled = true;   // OneShotVoice lock-free (PCM16 или свой декодер)
    sp.spatialBlend = spatialBlend;
    sp.panStereo    = panStereo;
    sp.minDistance  = minDistance;
    sp.maxDistance  = maxDistance;
    sp.rolloffMode  = rolloffMode;
    sp.rolloffCurve = (rolloffMode == AudioRolloffMode::Custom) ? &customRolloff : nullptr;
    if (gameObject) sp.position = gameObject->transform.position();
}

void AudioSource::Play() {
    auto* eng = Audio::Current();
    if (!eng || !clip) return;
    WarnUnsupportedOnce();

    if (m_Voice && m_Voice->Clip() != clip.get()) {
        // Клип сменили после прошлого Play -> старый голос снимаем, ниже новый.
        m_Voice->Stop();
        eng->RemoveSource(m_Voice.get());
        m_Voice.reset();
    }
    if (m_Voice) {
        // Уже есть голос -> рестарт (Unity Play() перезапускает с начала).
        m_Voice->Restart();
        m_Voice->SetPaused(false);
        m_Voice->SetLoop(loop);
        m_Voice->SetPitch(pitch);
        m_Voice->volume = mute ? 0.0f : volume;
        m_Voice->bus    = outputBus;
        FillSpatial(*m_Voice);
        return;
    }

    m_Voice = std::make_shared<OneShotVoice>(clip, mute ? 0.0f : volume, eng->SampleRate());
    m_Voice->SetLoop(loop);
    m_Voice->SetPitch(pitch);
    m_Voice->bus = outputBus;
    FillSpatial(*m_Voice);
    eng->AddSource(m_Voice);
}

void AudioSource::Stop(float fadeOutSeconds) {
    auto* eng = Audio::Current();
    if (m_Voice && fadeOutSeconds > 0.0f) {
        // Догорает сам: в список one-shot'ов (снимется по IsFinished, а на
        // teardown компонента - detach), primary освобождается под новый Play.
        m_Voice->Stop(fadeOutSeconds);
        m_OneShots.push_back(std::move(m_Voice));
        m_Voice.reset();
        return;
    }
    if (m_Voice) {
        m_Voice->Stop();
        if (eng) eng->RemoveSource(m_Voice.get());
        m_Voice.reset();
    }
}

void AudioSource::Pause()   { if (m_Voice) m_Voice->SetPaused(true); }
void AudioSource::UnPause() { if (m_Voice) m_Voice->SetPaused(false); }

AudioHandle AudioSource::PlayOneShot(std::shared_ptr<AudioClip> c, float volumeScale) {
    AudioPlayParams p;
    p.volume = volumeScale;
    return PlayOneShot(std::move(c), p);
}

AudioHandle AudioSource::PlayOneShot(std::shared_ptr<AudioClip> c, const AudioPlayParams& params) {
    auto* eng = Audio::Current();
    if (!eng || !c) return {};
    WarnUnsupportedOnce();
    auto v = eng->CreateVoice(std::move(c), params);
    if (!v) return {};                // лимит экземпляров / кулдаун
    v->volume *= mute ? 0.0f : volume;
    v->SetPitch(v->Pitch() * pitch);
    if (!params.bus) v->bus = outputBus;
    FillSpatial(*v);                 // снимок текущей позы source'а
    std::weak_ptr<OneShotVoice> w = v;
    m_OneShots.push_back(v);          // трекаем -> detach на teardown
    eng->AddSource(std::move(v));
    return AudioHandle(w);
}

bool AudioSource::IsPlaying() const {
    return m_Voice && m_Voice->IsActive() && !m_Voice->IsPaused();
}

void AudioSource::SetTime(float seconds) {
    if (!m_Voice || !clip) return;
    const float s = seconds > 0.0f ? seconds : 0.0f;
    m_Voice->SeekFrame(static_cast<uint64_t>(s * static_cast<float>(clip->sampleRate)));
}

float AudioSource::Time() const {
    if (m_Voice && clip && clip->sampleRate > 0)
        return static_cast<float>(m_Voice->CursorFrame()) / static_cast<float>(clip->sampleRate);
    return 0.0f;
}

void AudioSource::OnLateUpdate(float) {
    // Снять завершившиеся one-shot'ы (engine их уже удалил по IsFinished).
    m_OneShots.erase(
        std::remove_if(m_OneShots.begin(), m_OneShots.end(),
            [](const std::shared_ptr<OneShotVoice>& v) { return !v || v->IsFinished(); }),
        m_OneShots.end());

    // Пушим актуальную позу + spatial в primary-голос.
    if (m_Voice) {
        m_Voice->volume = mute ? 0.0f : volume;
        m_Voice->bus    = outputBus;
        if (m_Voice->Pitch() != pitch) m_Voice->SetPitch(pitch);
        FillSpatial(*m_Voice);
    }
}

void AudioSource::DetachAll() {
    auto* eng = Audio::Current();
    if (m_Voice) {
        m_Voice->Stop();
        if (eng) eng->RemoveSource(m_Voice.get());
        m_Voice.reset();
    }
    for (auto& v : m_OneShots) {
        if (!v) continue;
        v->Stop();
        if (eng) eng->RemoveSource(v.get());
    }
    m_OneShots.clear();
}

void AudioSource::OnDisable()   { DetachAll(); }
AudioSource::~AudioSource()     { DetachAll(); }

void AudioSource::WarnUnsupportedOnce() {
    if (m_Warned) return;
    if (dopplerLevel != 0.0f || spread != 0.0f) {
        FIRE2D_WARN("AudioSource: dopplerLevel/spread are not implemented yet "
                    "and are ignored in this build");
        m_Warned = true;
    }
}

} // namespace Fire2D
