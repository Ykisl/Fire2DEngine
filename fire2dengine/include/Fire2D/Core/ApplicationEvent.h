#pragma once

namespace Fire2D {

enum class ApplicationEvent { Pause, Resume, FocusGained, FocusLost, LowMemory };

namespace detail {

// Состояние меняется до вызова игрового кода. PAUSE + STOP и повторное
// создание поверхности не должны давать дублирующие уведомления.
struct ApplicationLifecycle {
    bool paused = false;
    bool focused = false;

    bool Accept(ApplicationEvent event) {
        switch (event) {
            case ApplicationEvent::Pause:
            case ApplicationEvent::Resume:
                return Change(paused, event == ApplicationEvent::Pause);
            case ApplicationEvent::FocusGained:
            case ApplicationEvent::FocusLost:
                return Change(focused, event == ApplicationEvent::FocusGained);
            case ApplicationEvent::LowMemory:
                return true;
        }
        return false;
    }

    template<class Listener>
    static void Notify(Listener& listener, ApplicationEvent event) {
        switch (event) {
            case ApplicationEvent::Pause:       listener.OnApplicationPause(true); break;
            case ApplicationEvent::Resume:      listener.OnApplicationPause(false); break;
            case ApplicationEvent::FocusGained: listener.OnApplicationFocus(true); break;
            case ApplicationEvent::FocusLost:   listener.OnApplicationFocus(false); break;
            case ApplicationEvent::LowMemory:   listener.OnLowMemory(); break;
        }
    }

private:
    static bool Change(bool& state, bool value) {
        if (state == value) return false;
        state = value;
        return true;
    }
};

} // namespace detail
} // namespace Fire2D
