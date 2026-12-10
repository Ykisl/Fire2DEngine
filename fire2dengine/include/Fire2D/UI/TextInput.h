#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/UI/Selectable.h"

#include <cstddef>
#include <functional>
#include <string>

namespace Fire2D::UI {

class Text;

class FIRE2D_EXPORT TextInput : public Selectable {
public:
    ~TextInput() override;

    std::string text;
    std::string placeholder;
    Text* label = nullptr;
    bool selectAllOnFocus = true;

    std::function<void(const std::string&)> onValueChanged;
    std::function<void(const std::string&)> onSubmit;
    std::function<void(const std::string&)> onEditEnd;
    std::function<void(bool)> onFocusChanged;

    void OnAttach() override;
    void OnUpdate(float dt) override;
    void OnSelect() override;
    void OnDeselect() override;
    void OnSubmit() override;
    void OnCancel() override;

    bool IsEditing() const { return m_Editing; }
    std::size_t CaretPosition() const { return m_Caret; }
    void SetText(std::string value);

private:
    void Commit(bool submit);
    void Cancel();
    void Refresh();
    void Changed();
    void MoveCaret(std::size_t position, bool extendSelection);
    void EraseSelection();
    bool HasSelection() const;
    std::size_t SelectionBegin() const;
    std::size_t SelectionEnd() const;

    std::string m_EditText;
    std::size_t m_Anchor = 0;
    std::size_t m_Caret = 0;
    bool m_Editing = false;
};

} // namespace Fire2D::UI
