#include "Fire2D/IO/DirMount.h"

#include <fstream>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace Fire2D::IO {

namespace {

// Логический path → относительный путь внутри root. false - пустой path или
// попытка выйти за root ("..", абсолютный путь, буква диска).
bool ToSafeRelative(std::string_view path, fs::path& out) {
    if (path.empty()) {
        return false;
    }

    const fs::path rel = fs::path(std::string(path)).lexically_normal();
    if (rel.empty() || rel.has_root_name() || rel.has_root_directory()) {
        return false;
    }
    for (const auto& part : rel) {
        if (part == "..") {
            return false;
        }
    }

    out = rel;
    return true;
}

bool IsRegularFile(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

} // namespace

DirMount::DirMount(fs::path root)
    : DirMount(std::move(root), DefaultFallbackExtensions())
{}

DirMount::DirMount(fs::path root, std::vector<std::string> fallbackExtensions)
    : m_Root(std::move(root))
    , m_FallbackExts(std::move(fallbackExtensions))
{}

const std::vector<std::string>& DirMount::DefaultFallbackExtensions() {
    static const std::vector<std::string> kExts = {
        ".fnt", ".ftex", ".fam", ".fsa", ".fgs", ".fspr", ".fsnd", ".fmesh", ".frt",
        ".png", ".jpg", ".jpeg", ".tga", ".bmp",
    };
    return kExts;
}

fs::path DirMount::Resolve(std::string_view path) const {
    fs::path rel;
    if (!ToSafeRelative(path, rel)) {
        return {};
    }

    const fs::path exact = m_Root / rel;
    if (IsRegularFile(exact)) {
        return exact;
    }

    // Ключ cooked-ассета без расширения: дописываем (не заменяем) - "a.b" →
    // "a.b.ftex", как pack срезает только последнее расширение.
    for (const auto& ext : m_FallbackExts) {
        fs::path candidate = exact;
        candidate += ext;
        if (IsRegularFile(candidate)) {
            return candidate;
        }
    }
    return {};
}

bool DirMount::ReadAsset(std::string_view path, std::vector<uint8_t>& out) {
    const fs::path file = Resolve(path);
    if (file.empty()) {
        return false;
    }

    std::ifstream f(file, std::ios::binary | std::ios::ate);
    if (!f) {
        return false;
    }
    const auto size = f.tellg();
    if (size < 0) {
        return false;
    }
    f.seekg(0);
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        f.read(reinterpret_cast<char*>(out.data()), size);
    }
    return static_cast<bool>(f);
}

bool DirMount::Exists(std::string_view path) const {
    return !Resolve(path).empty();
}

} // namespace Fire2D::IO
