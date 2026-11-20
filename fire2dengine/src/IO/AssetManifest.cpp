#include "Fire2D/IO/AssetManifest.h"

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace Fire2D::IO {

bool AssetManifest::Load(const std::string& uri) {
    // Как остальные загрузки: VFS (.fres), при промахе - файл на диске (dev).
    std::vector<uint8_t> blob;
    if (!AssetManager::ReadAssetBytes(uri, blob)) {
        FIRE2D_ERROR(std::string("Manifest: cannot read ") + uri);
        return false;
    }
    if (blob.size() < sizeof(ManifestHeader)) {
        FIRE2D_ERROR(std::string("Manifest: blob too small ") + uri);
        return false;
    }

    ManifestHeader header{};
    std::memcpy(&header, blob.data(), sizeof(header));

    if (std::memcmp(header.magic, kManifestBinaryMagic, 4) != 0) {
        FIRE2D_ERROR("Manifest: bad magic");
        return false;
    }
    if (header.version != kManifestBinaryVersion) {
        FIRE2D_ERROR(std::string("Manifest: unsupported version ") +
                     std::to_string(header.version));
        return false;
    }

    const uint64_t entriesOff  = sizeof(ManifestHeader);
    const uint64_t entriesSize = uint64_t(header.entryCount) * sizeof(ManifestEntry);
    const uint64_t poolEnd     = header.stringPoolOffset + header.stringPoolSize;
    if (entriesOff + entriesSize > blob.size() || poolEnd > blob.size()) {
        FIRE2D_ERROR("Manifest: header points outside blob");
        return false;
    }

    const char* pool = reinterpret_cast<const char*>(blob.data()) + header.stringPoolOffset;

    // Записи манифеста из .fres - пути внутри бандла: ключ кэша - с fres://,
    // как ассет потом запросит игра (Assets::LoadTexture("fres://...")), иначе
    // preload клал бы в кэш под другим ключом и не ускорял ничего.
    constexpr std::string_view kFres = "fres://";
    const bool inFres = uri.compare(0, kFres.size(), kFres) == 0;
    std::vector<Entry> loaded;
    loaded.reserve(header.entryCount);
    for (uint32_t i = 0; i < header.entryCount; ++i) {
        ManifestEntry raw{};
        std::memcpy(&raw, blob.data() + entriesOff + i * sizeof(ManifestEntry), sizeof(raw));
        if (uint64_t(raw.pathOffset) + raw.pathLen > header.stringPoolSize ||
            uint64_t(raw.groupOffset) + raw.groupLen > header.stringPoolSize) {
            FIRE2D_ERROR("Manifest: entry string outside the pool in " + uri);
            return false;
        }
        Entry e;
        e.type           = raw.type;
        e.priority       = raw.priority;
        e.fontPixelSize  = raw.fontPixelSize;
        e.textureOptions = ManifestTextureOptions(raw.textureFlags);
        const std::string_view path(pool + raw.pathOffset, raw.pathLen);
        e.path = inFres && path.compare(0, kFres.size(), kFres) != 0
                     ? std::string(kFres) + std::string(path) : std::string(path);
        if (raw.groupLen > 0) e.group.assign(pool + raw.groupOffset, raw.groupLen);
        loaded.push_back(std::move(e));
    }
    m_Entries.insert(m_Entries.end(), std::make_move_iterator(loaded.begin()),
                     std::make_move_iterator(loaded.end()));
    return true;
}

AssetManifest& AssetManifest::Add(Entry entry) {
    m_Entries.push_back(std::move(entry));
    return *this;
}

AssetManifest& AssetManifest::Texture(std::string path, const Graphics::TextureOptions& options) {
    Entry e;
    e.type           = ManifestAssetType::Texture;
    e.path           = std::move(path);
    e.textureOptions = options;
    return Add(std::move(e));
}

AssetManifest& AssetManifest::Font(std::string path, float pixelSize) {
    Entry e;
    e.type          = ManifestAssetType::Font;
    e.path          = std::move(path);
    e.fontPixelSize = pixelSize;
    return Add(std::move(e));
}

namespace {
AssetManifest::Entry Simple(ManifestAssetType type, std::string path) {
    AssetManifest::Entry e;
    e.type = type;
    e.path = std::move(path);
    return e;
}
} // namespace

AssetManifest& AssetManifest::Model(std::string path)       { return Add(Simple(ManifestAssetType::Model, std::move(path))); }
AssetManifest& AssetManifest::Shader(std::string path)      { return Add(Simple(ManifestAssetType::Shader, std::move(path))); }
AssetManifest& AssetManifest::Audio(std::string path)       { return Add(Simple(ManifestAssetType::Audio, std::move(path))); }
AssetManifest& AssetManifest::SpriteAtlas(std::string path) { return Add(Simple(ManifestAssetType::SpriteAtlas, std::move(path))); }
AssetManifest& AssetManifest::Sprite(std::string path)      { return Add(Simple(ManifestAssetType::Sprite, std::move(path))); }
AssetManifest& AssetManifest::Raw(std::string path)         { return Add(Simple(ManifestAssetType::Raw, std::move(path))); }

AssetManifest& AssetManifest::Priority(uint16_t priority) {
    if (m_Entries.empty()) FIRE2D_WARN("AssetManifest::Priority: no entry yet");
    else m_Entries.back().priority = priority;
    return *this;
}

AssetManifest& AssetManifest::Group(std::string group) {
    if (m_Entries.empty()) FIRE2D_WARN("AssetManifest::Group: no entry yet");
    else m_Entries.back().group = std::move(group);
    return *this;
}

AssetManifest::PreloadResult AssetManifest::Preload(std::string_view groupFilter) const {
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
        const std::string& path = pe->path;
        bool ok = false;
        switch (pe->type) {
            case ManifestAssetType::Texture:
                ok = static_cast<bool>(mgr->LoadTexture(path, pe->textureOptions));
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

Graphics::TextureOptions ManifestTextureOptions(uint16_t textureFlags) {
    Graphics::TextureOptions o;
    if (textureFlags & kManifestTextureRepeat) {
        o.wrapU = RHI::TextureWrap::Repeat;
        o.wrapV = RHI::TextureWrap::Repeat;
    }
    if (textureFlags & kManifestTextureMipmaps) o.mipmaps = true;
    if (textureFlags & kManifestTextureNearest) {
        o.minFilter = RHI::TextureFilter::Nearest;
        o.magFilter = RHI::TextureFilter::Nearest;
    }
    return o;
}

} // namespace Fire2D::IO
