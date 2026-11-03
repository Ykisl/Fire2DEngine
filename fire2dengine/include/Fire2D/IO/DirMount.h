#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/IMount.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// VFS mount папки на диске: "fres://<path>" → <root>/<path>. Dev-overlay
// поверх .fres: например, редактор кладёт свежий экспорт уровня во временную
// папку и монтирует её ПЕРЕД паком игры (FileSystem::Mount(..., front = true)) -
// игра видит правки без пересборки .fres.
//
// Ключи cooked-ассетов в .fres хранятся БЕЗ расширения (fire2d_add_pack
// STRIP_EXT: "tiles_atlas" для tiles_atlas.ftex). Если файла с точным путём
// нет, DirMount по порядку пробует дописать расширения из списка: сначала
// cooked (.ftex, .fsa, ...), потом исходные картинки (.png, ...) - так
// "fres://tiles_atlas" находит и запечённый .ftex, и сырой tiles_atlas.png
// (Texture::FromMemory декодирует оба).
//
// Пути с ".." за пределы root и абсолютные отвергаются - mount не выходит за
// свою папку. Читает с диска на каждый запрос (без кэша): правки видны сразу.
class FIRE2D_EXPORT DirMount : public IMount {
public:
    explicit DirMount(std::filesystem::path root);
    DirMount(std::filesystem::path root, std::vector<std::string> fallbackExtensions);

    // По умолчанию: STRIP_EXT fire2d_add_pack (.fnt .ftex .fam .fsa .fgs .fspr
    // .fsnd), затем исходные картинки (.png .jpg .jpeg .tga .bmp).
    static const std::vector<std::string>& DefaultFallbackExtensions();

    bool ReadAsset(std::string_view path, std::vector<uint8_t>& out) override;
    bool Exists   (std::string_view path) const override;

    const std::filesystem::path& Root() const { return m_Root; }

private:
    // Файл на диске для логического path; пустой путь - не найден или path
    // пытается выйти за root.
    std::filesystem::path Resolve(std::string_view path) const;

    std::filesystem::path    m_Root;
    std::vector<std::string> m_FallbackExts;
};

} // namespace Fire2D::IO
