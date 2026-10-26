#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// Запечённые настройки проекта (Unity ProjectSettings-аналог). Декларируются
// при сборке, кукер Fire2DSettingsc печёт их в F2PS-блоб, embed'ится в бинарь
// (как kShader_*/kIcon_Default). Per-platform поля резолвятся кукером под
// целевую платформу - рантайм читает плоский набор.
//
// Если проект не подключил свои настройки (fire2d_add_project_settings) -
// действуют code-дефолты: company="DefaultCompany", product="App",
// version="0.1.0".
//
// Фид для persistentDataPath: Application в InitInfrastructure зовёт
// Platform::SetAppIdentity(Company(), Product()).
namespace Fire2D::ProjectSettings {

// Установить запечённый F2PS-блоб. Зовётся static-init'ом из cooked .cpp
// (fire2d_add_project_settings). До вызова / при невалидном блобе - code-дефолты.
FIRE2D_EXPORT void SetBakedBlob(const std::uint8_t* data, std::size_t size);

FIRE2D_EXPORT const std::string& Company();   // companyName (группа persistentDataPath)
FIRE2D_EXPORT const std::string& Product();    // productName (leaf persistentDataPath)
FIRE2D_EXPORT const std::string& Version();    // версия игры/приложения

// Произвольное запечённое поле (расширяемость). fallback - если ключа нет.
FIRE2D_EXPORT std::string Get(std::string_view key, std::string_view fallback = "");

} // namespace Fire2D::ProjectSettings
