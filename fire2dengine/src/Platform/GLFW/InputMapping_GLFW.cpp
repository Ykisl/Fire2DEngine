#include "InputMapping_GLFW.h"

#include <GLFW/glfw3.h>

namespace Fire2D::Platform {

Input::Key MapGlfwKey(int key) {
    using Input::Key;
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
        return (Key)((int)Key::A + (key - GLFW_KEY_A));
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        return (Key)((int)Key::Num0 + (key - GLFW_KEY_0));
    if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
        return (Key)((int)Key::F1 + (key - GLFW_KEY_F1));
    switch (key) {
        case GLFW_KEY_SPACE:        return Key::Space;
        case GLFW_KEY_ENTER:        return Key::Enter;
        case GLFW_KEY_ESCAPE:       return Key::Escape;
        case GLFW_KEY_TAB:          return Key::Tab;
        case GLFW_KEY_BACKSPACE:    return Key::Backspace;
        case GLFW_KEY_DELETE:       return Key::Delete;
        case GLFW_KEY_INSERT:       return Key::Insert;
        case GLFW_KEY_HOME:         return Key::Home;
        case GLFW_KEY_END:          return Key::End;
        case GLFW_KEY_PAGE_UP:      return Key::PageUp;
        case GLFW_KEY_PAGE_DOWN:    return Key::PageDown;
        case GLFW_KEY_UP:           return Key::Up;
        case GLFW_KEY_DOWN:         return Key::Down;
        case GLFW_KEY_LEFT:         return Key::Left;
        case GLFW_KEY_RIGHT:        return Key::Right;
        case GLFW_KEY_LEFT_SHIFT:   return Key::LShift;
        case GLFW_KEY_RIGHT_SHIFT:  return Key::RShift;
        case GLFW_KEY_LEFT_CONTROL: return Key::LCtrl;
        case GLFW_KEY_RIGHT_CONTROL:return Key::RCtrl;
        case GLFW_KEY_LEFT_ALT:     return Key::LAlt;
        case GLFW_KEY_RIGHT_ALT:    return Key::RAlt;
        case GLFW_KEY_LEFT_SUPER:   return Key::LSuper;
        case GLFW_KEY_RIGHT_SUPER:  return Key::RSuper;
        case GLFW_KEY_MINUS:        return Key::Minus;
        case GLFW_KEY_EQUAL:        return Key::Equals;
        case GLFW_KEY_LEFT_BRACKET: return Key::LBracket;
        case GLFW_KEY_RIGHT_BRACKET:return Key::RBracket;
        case GLFW_KEY_BACKSLASH:    return Key::Backslash;
        case GLFW_KEY_SEMICOLON:    return Key::Semicolon;
        case GLFW_KEY_APOSTROPHE:   return Key::Apostrophe;
        case GLFW_KEY_COMMA:        return Key::Comma;
        case GLFW_KEY_PERIOD:       return Key::Period;
        case GLFW_KEY_SLASH:        return Key::Slash;
        case GLFW_KEY_GRAVE_ACCENT: return Key::GraveAccent;
    }
    return Key::Unknown;
}

Input::MouseButton MapGlfwMouseButton(int button) {
    using Input::MouseButton;
    switch (button) {
        case GLFW_MOUSE_BUTTON_LEFT:   return MouseButton::Left;
        case GLFW_MOUSE_BUTTON_RIGHT:  return MouseButton::Right;
        case GLFW_MOUSE_BUTTON_MIDDLE: return MouseButton::Middle;
        case GLFW_MOUSE_BUTTON_4:      return MouseButton::X1;
        case GLFW_MOUSE_BUTTON_5:      return MouseButton::X2;
        default:                       return MouseButton::Count;
    }
}

} // namespace Fire2D::Platform
