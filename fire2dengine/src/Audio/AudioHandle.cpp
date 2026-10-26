#include "Fire2D/Audio/AudioHandle.h"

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
void AudioHandle::Pause()   { if (auto v = m_Voice.lock()) v->SetPaused(true); }
void AudioHandle::UnPause() { if (auto v = m_Voice.lock()) v->SetPaused(false); }

void AudioHandle::SetVolume(float volume) {
    if (auto v = m_Voice.lock()) v->volume = volume;
}

void AudioHandle::SetPosition(Math::Vec3 worldPos) {
    if (auto v = m_Voice.lock()) v->spatial.position = worldPos;
}

} // namespace Fire2D
