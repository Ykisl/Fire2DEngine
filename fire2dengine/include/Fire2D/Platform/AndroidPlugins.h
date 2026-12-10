#pragma once

#include "Fire2D/Fire2DExport.h"

#ifdef __ANDROID__
#include <functional>
#include <string>
#include <string_view>

namespace Fire2D {
class Application;
}

namespace Fire2D::Platform {

using AndroidPluginMessageHandler = std::function<void(const std::string&)>;

// Игровой handler для сообщений Java plugin'а. Выполняется через главный Frame.
FIRE2D_EXPORT void SetAndroidPluginMessageHandler(std::string id,
                                                  AndroidPluginMessageHandler handler);
FIRE2D_EXPORT void ClearAndroidPluginMessageHandler(std::string_view id);

// true = сообщение поставлено в Java main-thread очередь. Данные plugin'а можно
// кодировать JSON'ом; движок не знает его типы и протокол.
FIRE2D_EXPORT bool SendAndroidPluginMessage(std::string_view id, std::string_view message);

namespace detail {
FIRE2D_EXPORT void SetAndroidApplication(Application* application);
}

} // namespace Fire2D::Platform
#endif
