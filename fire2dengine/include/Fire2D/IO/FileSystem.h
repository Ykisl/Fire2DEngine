#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/IMount.h"

#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// Виртуальная файловая система. Singleton. Mount'ы ищутся по порядку (первый
// успешный read побеждает): MountFres и Mount(...) добавляют в конец,
// Mount(..., front = true) - в начало (dev-overlay поверх паков). Backend'ы:
// FresMount (.fres), DirMount (папка на диске), свой IMount.
//
// Потокобезопасно: чтение (ReadAsset/Exists, в т.ч. из worker'ов
// AsyncManifestLoader) под shared-локом, Mount/Unmount - под эксклюзивным.
//
// URL scheme: ассеты адресуются строкой формата "fres://<path>". Префикс
// "fres://" опционален - без него путь считается за path внутри активного
// mount'а. Любой mount получает только path (без префикса).
class FIRE2D_EXPORT FileSystem {
public:
    static FileSystem& Instance();

    // Загрузить .fres bundle. Возвращает false если файл не существует
    // или формат повреждён.
    bool MountFres(const std::string& fresPath);

    // Добавить готовый mount (DirMount, свой IMount). front = true - наивысший
    // приоритет: его ассеты перекрывают одноимённые ключи уже смонтированных
    // паков (dev-overlay); иначе - в конец, как MountFres. Владеет FileSystem;
    // возвращённый указатель - ключ для Unmount. nullptr, если mount пуст.
    IMount* Mount(std::unique_ptr<IMount> mount, bool front = false);

    // Снять один mount (указатель из Mount). false - такого нет.
    bool Unmount(const IMount* mount);

    // Удалить все mount'ы (типично - при выходе из приложения).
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

    mutable std::shared_mutex            m_Mutex;
    std::vector<std::unique_ptr<IMount>> m_Mounts;
};

} // namespace Fire2D::IO
