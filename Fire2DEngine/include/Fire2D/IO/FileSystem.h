#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/IMount.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// Виртуальная файловая система. Singleton. Mount'ы добавляются в порядке
// приоритета (первый успешный read побеждает). В v1 поддерживается один
// тип mount'а — FresMount; больше backend'ов добавляются через IMount.
//
// URL scheme: ассеты адресуются строкой формата "fres://<path>". Префикс
// "fres://" опционален — без него путь считается за path внутри активного
// mount'а. Любой mount получает только path (без префикса).
class FIRE2D_EXPORT FileSystem {
public:
    static FileSystem& Instance();

    // Загрузить .fres bundle. Возвращает false если файл не существует
    // или формат повреждён.
    bool MountFres(const std::string& fresPath);

    // Удалить все mount'ы (типично — при выходе из приложения).
    void UnmountAll();

    // Прочитать ассет. URL = "fres://Sprites/Player.png" или
    // "Sprites/Player.png". out заполняется RAW (decompressed) байтами.
    // Возвращает false если path не найден ни в одном mount'е.
    bool ReadAsset(std::string_view uri, std::vector<uint8_t>& out);

    bool Exists(std::string_view uri) const;

    // Зачистка префикса "fres://" если есть. Удобно если код хочет
    // работать с path без знания о schema.
    static std::string_view StripScheme(std::string_view uri);

private:
    FileSystem() = default;
    ~FileSystem() = default;
    FileSystem(const FileSystem&)            = delete;
    FileSystem& operator=(const FileSystem&) = delete;

    std::vector<std::unique_ptr<IMount>> m_Mounts;
};

} // namespace Fire2D::IO
