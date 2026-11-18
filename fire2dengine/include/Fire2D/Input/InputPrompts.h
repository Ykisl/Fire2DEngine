#pragma once

// Подсказки управления: человекочитаемые имена контролов и id иконок под
// семейство геймпада. Id иконки - стабильная строка "<набор>/<контрол>":
// игра называет так спрайты своего атласа и показывает нужный по текущей
// схеме ("keyboard/space", "playstation/cross", "xbox/a", "nintendo/b").
//
//   auto* pad = map.CurrentGamepad();
//   for (const InputControl& c : jump.BindingFor(map.CurrentScheme())->parts)
//       icon->SetSprite(*Assets::GetSprite(ControlIconId(c, pad ? pad->Family() : GamepadFamily::Unknown)));

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Input/InputControl.h"

#include <string>

namespace Fire2D::Input {

class Gamepad;

// Клавиша: "Space", "A", "Left Shift", "F5".
FIRE2D_EXPORT const char* KeyName(Key key);

// Имя для подсказки. pad - для подписей его модели ("Cross" / "A" / "B");
// nullptr - подписи Xbox (как у большинства неизвестных геймпадов).
FIRE2D_EXPORT std::string ControlDisplayName(InputControl control, const Gamepad* pad = nullptr);
FIRE2D_EXPORT std::string ControlDisplayName(InputControl control, GamepadFamily family,
                                             GamepadModel model = GamepadModel::Unknown);

// Id иконки. Наборы: keyboard, mouse, playstation, xbox, nintendo
// (Unknown-семейство - xbox). Confirm/Cancel раскрываются в конкретную кнопку.
FIRE2D_EXPORT std::string ControlIconId(InputControl control, GamepadFamily family = GamepadFamily::Unknown,
                                        GamepadModel model = GamepadModel::Unknown);

} // namespace Fire2D::Input
