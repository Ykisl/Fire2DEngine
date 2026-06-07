#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Manifest/Manifest.h"
#include "Fire2D/IO/Manifest/ManifestAssetType.h"
#include "Fire2D/IO/Manifest/ManifestEntry.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// Runtime-обёртка над .manifest blob'ом. Грузит F2DM из VFS, даёт доступ
// к entries и умеет sync-preload'нуть все/группу ассетов в AssetManager-кэш.
//
// Пример:
//   IO::ManifestLoader m;
//   if (m.Load("fres://main_scene")) {
//       m.Preload();                  // все entries
//       // или: m.Preload("gameplay"); // только эту группу
//   }
//   // Дальше Assets::LoadTexture/LoadFont возвращают из кэша мгновенно.
class FIRE2D_EXPORT ManifestLoader {
public:
    // Одна resolved-запись. path/group — string_view'ы на m_Blob string pool
    // (валидны пока живёт ManifestLoader).
    struct Entry {
        ManifestAssetType type     = ManifestAssetType::Unknown;
        std::string_view  path;
        std::string_view  group;
        uint16_t          priority      = 0;
        float             fontPixelSize = 0.0f;
    };

    // Result preload'a: сколько успешно загрузилось / упало.
    struct PreloadResult {
        uint32_t loaded = 0;
        uint32_t failed = 0;
        uint32_t total  = 0;
    };

    // Загрузить .manifest blob через FileSystem (поддерживает fres:// URI).
    bool Load(const std::string& uri);

    // Sync preload всех (groupFilter empty) или filtered-by-group entries.
    // Sorting по priority desc — высокий priority грузится первым.
    // Вызывает соответствующий Assets::Load* для каждого entry. Результат —
    // counts; детали ошибок уходят в FIRE2D_WARN.
    PreloadResult Preload(std::string_view groupFilter = {});

    std::span<const Entry> Entries() const { return m_Entries; }
    std::size_t             EntryCount() const { return m_Entries.size(); }

private:
    std::vector<uint8_t> m_Blob;
    std::vector<Entry>   m_Entries;
};

} // namespace Fire2D::IO
