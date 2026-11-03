#include "Fire2D/Audio/AudioHandle.h"

#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/OneShotVoice.h"

namespace Fire2D {

bool AudioHandle::IsValid() const {
    auto v = m_Voice.lock();
    return v && !v->IsFinished();
}

bool AudioHandle::IsPlaying() const {
    auto v = m_Voice.lock();
    return v && v->IsActive() && !v->IsPaused();
}

void AudioHandle::Stop()    { if (auto v = m_Voice.lock()) v->Stop(); }
void AudioHandle::Stop(float fadeOutSeconds) { if (auto v = m_Voice.lock()) v->Stop(fadeOutSeconds); }
void AudioHandle::Pause()   { if (auto v = m_Voice.lock()) v->SetPaused(true); }
void AudioHandle::UnPause() { if (auto v = m_Voice.lock()) v->SetPaused(false); }

void AudioHandle::SetVolume(float volume) {
    if (auto v = m_Voice.lock()) v->volume = volume;
}

float AudioHandle::Volume() const {
    auto v = m_Voice.lock();
    return v ? v->volume : 0.0f;
}

void AudioHandle::SetPosition(Math::Vec3 worldPos) {
    if (auto v = m_Voice.lock()) v->spatial.position = worldPos;
}

void AudioHandle::SetPitch(float pitch) { if (auto v = m_Voice.lock()) v->SetPitch(pitch); }

float AudioHandle::Pitch() const {
    auto v = m_Voice.lock();
    return v ? v->Pitch() : 1.0f;
}

void AudioHandle::SetLoop(bool loop) { if (auto v = m_Voice.lock()) v->SetLoop(loop); }

bool AudioHandle::IsLoop() const {
    auto v = m_Voice.lock();
    return v && v->IsLoop();
}

void AudioHandle::SetTime(float seconds) {
    auto v = m_Voice.lock();
    if (!v || !v->Clip()) return;
    const float s = seconds > 0.0f ? seconds : 0.0f;
    v->SeekFrame(static_cast<uint64_t>(s * static_cast<float>(v->Clip()->sampleRate)));
}

float AudioHandle::Time() const {
    auto v = m_Voice.lock();
    if (!v || !v->Clip() || v->Clip()->sampleRate == 0) return 0.0f;
    return static_cast<float>(v->CursorFrame()) / static_cast<float>(v->Clip()->sampleRate);
}

} // namespace Fire2D
