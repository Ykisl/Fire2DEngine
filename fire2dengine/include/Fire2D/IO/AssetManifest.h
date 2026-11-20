#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Manifest/Manifest.h"
#include "Fire2D/IO/Manifest/ManifestAssetType.h"
#include "Fire2D/IO/Manifest/ManifestEntry.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// Список ассетов для предзагрузки - синхронной (Preload) или фоновой
// (IO::AsyncManifestLoader). Источник - запечённый .manifest (.fam, Load) или
// код: список собирается из тех же данных, по которым ассеты потом возьмёт
// сцена, и с теми же TextureOptions (кэш AssetManager - по пути, параметры
// решает первая загрузка). Можно смешивать: Load добавляет записи файла к уже
// собранным.
//
//   IO::AssetManifest m;
//   m.Model("fres://Models/Ship")
//    .Texture("fres://Models/Tex/hull", hullOptions)
//    .Audio("fres://Music/Stage1").Group("music")
//    .Font("fres://Fonts/Hud", 32.0f).Priority(10);
//   loader.Begin(m, {}, {});      // фоном, или m.Preload() - сразу
//
// path записи - ключ ассета, ровно как его запросит игра ("fres://...").
class FIRE2D_EXPORT AssetManifest {
public:
    struct Entry {
        ManifestAssetType        type = ManifestAssetType::Unknown;
        std::string              path;
        std::string              group;               // пусто - без группы
        uint16_t                 priority      = 0;   // выше - раньше
        float                    fontPixelSize = 0.0f;   // Font: 0 - 64
        Graphics::TextureOptions textureOptions;          // Texture
    };

    // Result preload'a: сколько успешно загрузилось / упало.
    struct PreloadResult {
        uint32_t loaded = 0;
        uint32_t failed = 0;
        uint32_t total  = 0;
    };

    // Добавить записи .fam (Fire2DManifestc): VFS (fres://), при промахе - файл на
    // диске. Пути записей манифеста из .fres ("fres://main") - с префиксом fres://
    // (как их запросит игра), с диска - как записаны. false - файла нет или он
    // битый (записи не добавляются).
    bool Load(const std::string& uri);

    // --- Сборка в коде (возвращают *this - цепочкой) ------------------------
    AssetManifest& Add(Entry entry);
    AssetManifest& Texture(std::string path, const Graphics::TextureOptions& options = {});
    AssetManifest& Model(std::string path);        // + её внешние текстуры - своими Texture
    AssetManifest& Shader(std::string path);
    AssetManifest& Audio(std::string path);
    AssetManifest& Font(std::string path, float pixelSize = 0.0f);
    AssetManifest& SpriteAtlas(std::string path);
    AssetManifest& Sprite(std::string path);
    AssetManifest& Raw(std::string path);
    // Приоритет / группа ПОСЛЕДНЕЙ добавленной записи.
    AssetManifest& Priority(uint16_t priority);
    AssetManifest& Group(std::string group);

    // Sync preload всех (groupFilter empty) или filtered-by-group entries.
    // Sorting по priority desc - высокий priority грузится первым.
    // Вызывает соответствующий Assets::Load* для каждого entry. Результат -
    // counts; детали ошибок уходят в FIRE2D_WARN.
    PreloadResult Preload(std::string_view groupFilter = {}) const;

    std::span<const Entry> Entries()    const { return m_Entries; }
    std::size_t            EntryCount() const { return m_Entries.size(); }
    void                   Clear()            { m_Entries.clear(); }

private:
    std::vector<Entry> m_Entries;
};

// Параметры текстуры по флагам записи .fam (ManifestTextureFlags).
FIRE2D_EXPORT Graphics::TextureOptions ManifestTextureOptions(uint16_t textureFlags);

} // namespace Fire2D::IO
