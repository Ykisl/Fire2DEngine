#pragma once

// Живые наборы действий и ожидающие переназначения: движок обновляет их раз
// в кадр (detail::UpdateActions) - сначала переназначения, потом наборы.
// Пока переназначение ждёт (и в кадре, где оно поймало нажатие), наборы
// молчат: нажатие для переназначения не срабатывает как действие.

namespace Fire2D::Input {

class InputActionMap;
class InputRebind;

void RegisterActionMap(InputActionMap* map);
void UnregisterActionMap(InputActionMap* map);
void RegisterRebind(InputRebind* rebind);
void UnregisterRebind(InputRebind* rebind);

// Ввод сейчас забирает переназначение (наборы действий не обновляются).
bool IsInputCapturedByRebind();

} // namespace Fire2D::Input
