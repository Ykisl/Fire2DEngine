#include "Fire2D/IO/ManifestLoader.h"

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/FileSystem.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace Fire2D::IO {

bool ManifestLoader::Load(const std::string& uri) {
    m_Blob.clear();
    m_Entries.clear();

    if (!FileSystem::Instance().ReadAsset(uri, m_Blob)) {
        FIRE2D_ERROR(std::string("Manifest: cannot read ") + uri);
        return false;
    }
    if (m_Blob.size() < sizeof(ManifestHeader)) {
        FIRE2D_ERROR(std::string("Manifest: blob too small ") + uri);
        return false;
    }

    ManifestHeader header{};
    std::memcpy(&header, m_Blob.data(), sizeof(header));

    if (std::memcmp(header.magic, kManifestBinaryMagic, 4) != 0) {
        FIRE2D_ERROR("Manifest: bad magic");
        return false;
    }
    if (header.version != kManifestBinaryVersion) {
        FIRE2D_ERROR(std::string("Manifest: unsupported version ") +
                     std::to_string(header.version));
        return false;
    }

    const uint64_t entriesOff = sizeof(ManifestHeader);
    const uint64_t entriesSize = uint64_t(header.entryCount) * sizeof(ManifestEntry);
    const uint64_t poolEnd     = header.stringPoolOffset + header.stringPoolSize;
    if (entriesOff + entriesSize > m_Blob.size() || poolEnd > m_Blob.size()) {
        FIRE2D_ERROR("Manifest: header points outside blob");
        return false;
    }

    const char* pool = reinterpret_cast<const char*>(m_Blob.data())
                     + header.stringPoolOffset;

    m_Entries.reserve(header.entryCount);
    for (uint32_t i = 0; i < header.entryCount; ++i) {
        ManifestEntry raw{};
        std::memcpy(&raw,
                    m_Blob.data() + entriesOff + i * sizeof(ManifestEntry),
                    sizeof(raw));

        Entry e;
        e.type          = raw.type;
        e.priority      = raw.priority;
        e.fontPixelSize = raw.fontPixelSize;
        e.path          = std::string_view(pool + raw.pathOffset, raw.pathLen);
        e.group         = raw.groupLen > 0
            ? std::string_view(pool + raw.groupOffset, raw.groupLen)
            : std::string_view();
        m_Entries.push_back(e);
    }

    return true;
}

ManifestLoader::PreloadResult ManifestLoader::Preload(std::string_view groupFilter) {
    PreloadResult r;

    // Собираем подмножество entries, потом sort by priority desc.
    std::vector<const Entry*> chosen;
    chosen.reserve(m_Entries.size());
    for (const auto& e : m_Entries) {
        if (!groupFilter.empty() && e.group != groupFilter) continue;
        chosen.push_back(&e);
    }
    std::stable_sort(chosen.begin(), chosen.end(),
        [](const Entry* a, const Entry* b) { return a->priority > b->priority; });

    r.total = static_cast<uint32_t>(chosen.size());

    auto* mgr = Assets::Current();
    if (!mgr) {
        FIRE2D_ERROR("Manifest::Preload: no current AssetManager");
        r.failed = r.total;
        return r;
    }

    for (const Entry* pe : chosen) {
        const std::string path(pe->path);
        bool ok = false;
        switch (pe->type) {
            case ManifestAssetType::Texture:
                ok = static_cast<bool>(mgr->LoadTexture(path));
                break;
            case ManifestAssetType::Font: {
                const float sz = pe->fontPixelSize > 0 ? pe->fontPixelSize : 64.0f;
                ok = static_cast<bool>(mgr->LoadFont(path, sz));
                break;
            }
            case ManifestAssetType::Audio:
                ok = static_cast<bool>(mgr->LoadAudioClip(path));
                break;
            case ManifestAssetType::Shader:
                ok = static_cast<bool>(mgr->LoadShader(path));
                break;
            case ManifestAssetType::Raw:
                // Raw bytes пока без типизированного loader'а в AssetManager -
                // считаем загруженным если файл читается через VFS.
                {
                    std::vector<uint8_t> bytes;
                    ok = AssetManager::ReadAssetBytes(path, bytes);
                }
                break;
            case ManifestAssetType::SpriteAtlas:
                ok = static_cast<bool>(mgr->LoadSpriteAtlas(path));
                break;
            case ManifestAssetType::Sprite:
                ok = mgr->LoadSprite(path) != nullptr;
                break;
            case ManifestAssetType::Model:
                ok = static_cast<bool>(mgr->LoadModel(path));
                break;
            default:
                FIRE2D_WARN(std::string("Manifest::Preload: unknown asset type for ") + path);
                ok = false;
                break;
        }
        if (ok) ++r.loaded;
        else    ++r.failed;
    }

    return r;
}

} // namespace Fire2D::IO
