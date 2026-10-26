#include "Fire2D/Scene/AudioListener.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/ListenerState.h"

namespace Fire2D {

namespace {
    AudioListener* s_Active = nullptr;
}

void AudioListener::MakeActive()        { s_Active = this; }
bool AudioListener::IsActive() const    { return s_Active == this; }
AudioListener* AudioListener::Active()  { return s_Active; }

void AudioListener::OnStart() {
    // Авто-активируем первый listener в сцене (Unity-удобство). Явный MakeActive
    // перебивает.
    if (s_Active == nullptr) s_Active = this;
}

void AudioListener::OnLateUpdate(float dt) {
    if (s_Active != this) return;
    PushState(dt);
}

void AudioListener::PushState(float dt) {
    auto* eng = Audio::Current();
    if (!eng || !gameObject) return;

    const Math::Vec3 pos = gameObject->transform.position();

    ListenerState st;
    st.position = pos;
    st.right    = gameObject->transform.right();
    st.forward  = gameObject->transform.forward();
    st.up       = gameObject->transform.up();
    if (m_HasPrev && dt > 1e-6f) {
        st.velocity = (pos - m_PrevPos) * (1.0f / dt);  // Phase-2 доплер
    }
    st.valid = true;
    eng->SetListener(st);

    m_PrevPos = pos;
    m_HasPrev = true;
}

void AudioListener::Deactivate() {
    if (s_Active != this) return;
    s_Active = nullptr;
    // Вернуть движок к 2D-fallback (нет позиционирования).
    if (auto* eng = Audio::Current()) eng->SetListener(ListenerState::Identity());
}

void AudioListener::OnDisable() { Deactivate(); }
AudioListener::~AudioListener() { Deactivate(); }

} // namespace Fire2D
