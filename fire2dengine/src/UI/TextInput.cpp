#include "Fire2D/UI/TextInput.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/UI/Text.h"

#include <algorithm>
#include <utility>

namespace Fire2D::UI {

namespace {

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::size_t PreviousUtf8(std::string_view text, std::size_t position) {
    position = std::min(position, text.size());
    if (position == 0) return 0;
    --position;
    while (position > 0 && (static_cast<unsigned char>(text[position]) & 0xC0) == 0x80)
        --position;
    return position;
}

std::size_t NextUtf8(std::string_view text, std::size_t position) {
    position = std::min(position, text.size());
    if (position == text.size()) return position;
    ++position;
    while (position < text.size() && (static_cast<unsigned char>(text[position]) & 0xC0) == 0x80)
        ++position;
    return position;
}

} // namespace

TextInput::~TextInput() = default;

void TextInput::OnAttach() {
    Refresh();
}

void TextInput::SetText(std::string value) {
    text = std::move(value);
    if (!m_Editing) Refresh();
}

void TextInput::OnSelect() {
    if (!interactable) return;
    m_Editing = true;
    m_EditText = text;
    m_Anchor = selectAllOnFocus ? 0 : m_EditText.size();
    m_Caret = m_EditText.size();
    Refresh();
    if (onFocusChanged) onFocusChanged(true);
}

void TextInput::OnDeselect() {
    Commit(false);
}

void TextInput::OnSubmit() {
    Commit(true);
}

void TextInput::OnCancel() {
    Cancel();
}

void TextInput::OnUpdate(float) {
    if (!m_Editing) {
        Refresh();
        return;
    }

    const bool shift = Input::IsKeyDown(Input::Key::LShift) || Input::IsKeyDown(Input::Key::RShift);
    const bool ctrl = Input::IsKeyDown(Input::Key::LCtrl) || Input::IsKeyDown(Input::Key::RCtrl);
    if (ctrl && Input::IsKeyPressed(Input::Key::A)) {
        m_Anchor = 0;
        m_Caret = m_EditText.size();
    }
    if (Input::IsKeyPressed(Input::Key::Left)) {
        const std::size_t next = !shift && HasSelection() ? SelectionBegin() : PreviousUtf8(m_EditText, m_Caret);
        MoveCaret(next, shift);
    }
    if (Input::IsKeyPressed(Input::Key::Right)) {
        const std::size_t next = !shift && HasSelection() ? SelectionEnd() : NextUtf8(m_EditText, m_Caret);
        MoveCaret(next, shift);
    }
    if (Input::IsKeyPressed(Input::Key::Home)) MoveCaret(0, shift);
    if (Input::IsKeyPressed(Input::Key::End)) MoveCaret(m_EditText.size(), shift);

    if (Input::IsKeyPressed(Input::Key::Backspace)) {
        if (HasSelection()) {
            EraseSelection();
        } else if (m_Caret > 0) {
            const std::size_t previous = PreviousUtf8(m_EditText, m_Caret);
            m_EditText.erase(previous, m_Caret - previous);
            MoveCaret(previous, false);
        }
        Changed();
    }
    if (Input::IsKeyPressed(Input::Key::Delete)) {
        if (HasSelection()) {
            EraseSelection();
        } else if (m_Caret < m_EditText.size()) {
            m_EditText.erase(m_Caret, NextUtf8(m_EditText, m_Caret) - m_Caret);
            MoveCaret(m_Caret, false);
        }
        Changed();
    }

    for (const uint32_t cp : Input::TextInput()) {
        if (cp < 0x20 || cp == 0x7F) continue;
        EraseSelection();
        std::string encoded;
        AppendUtf8(encoded, cp);
        m_EditText.insert(m_Caret, encoded);
        MoveCaret(m_Caret + encoded.size(), false);
        Changed();
    }
    Refresh();
}

void TextInput::MoveCaret(std::size_t position, bool extendSelection) {
    m_Caret = std::min(position, m_EditText.size());
    if (!extendSelection) m_Anchor = m_Caret;
}

bool TextInput::HasSelection() const {
    return m_Anchor != m_Caret;
}

std::size_t TextInput::SelectionBegin() const {
    return std::min(m_Anchor, m_Caret);
}

std::size_t TextInput::SelectionEnd() const {
    return std::max(m_Anchor, m_Caret);
}

void TextInput::EraseSelection() {
    if (!HasSelection()) return;
    const std::size_t begin = SelectionBegin();
    m_EditText.erase(begin, SelectionEnd() - begin);
    MoveCaret(begin, false);
}

void TextInput::Commit(bool submit) {
    if (!m_Editing) return;
    text = m_EditText;
    m_Editing = false;
    Refresh();
    if (onFocusChanged) onFocusChanged(false);
    if (submit) {
        if (onSubmit) onSubmit(text);
    } else {
        if (onEditEnd) onEditEnd(text);
    }
}

void TextInput::Cancel() {
    if (!m_Editing) return;
    m_Editing = false;
    Refresh();
    if (onFocusChanged) onFocusChanged(false);
}

void TextInput::Refresh() {
    if (!label) return;
    if (m_Editing) {
        label->text = m_EditText;
        label->text.insert(m_Caret, "|");
    } else {
        label->text = text.empty() ? placeholder : text;
    }
}

void TextInput::Changed() {
    if (onValueChanged) onValueChanged(m_EditText);
}

} // namespace Fire2D::UI
