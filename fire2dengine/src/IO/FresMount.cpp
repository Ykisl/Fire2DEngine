#include "Fire2D/IO/FresMount.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fres/Fres.h"
#include "Fire2D/IO/Fres/FresAssetEntry.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <optional>

#ifdef __ANDROID__
    #include "Fire2D/Platform/Android.h"
    #include <android/asset_manager.h>
    #include <android_native_app_glue.h>
#endif

namespace fs = std::filesystem;

namespace Fire2D::IO {

namespace {

// Mount paths cross the public API as UTF-8. Avoid a locale-dependent
// round trip when a Windows installation contains non-ASCII directories.
fs::path NativePath(const std::string& text) {
#ifdef _WIN32
    try { return fs::path(std::u8string(text.begin(),text.end())); }
    catch (const fs::filesystem_error&) { return fs::path(text); } // legacy local paths
#else
    return fs::path(text);
#endif
}

std::string PathText(const fs::path& path) {
    const auto text=path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()),text.size()};
}

bool ReadFileToVector(const fs::path& path, std::vector<uint8_t>& out,
                      std::optional<uint64_t> expected = {}) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
#ifdef __ANDROID__
        if (path.is_relative()) {
            if (android_app* app = Platform::GetAndroidApp();
                app && app->activity && app->activity->assetManager) {
                AAsset* asset = AAssetManager_open(app->activity->assetManager,
                                                   path.generic_string().c_str(),
                                                   AASSET_MODE_UNKNOWN);
                if (asset) {
                    const off64_t size = AAsset_getRemainingLength64(asset);
                    if (size < 0 || uint64_t(size) > SIZE_MAX || (expected && *expected != uint64_t(size))) {
                        AAsset_close(asset);
                        return false;
                    }
                    out.resize(static_cast<std::size_t>(size));
                    std::size_t total = 0;
                    while (total < out.size()) {
                        const int count = AAsset_read(asset, out.data() + total,
                                                      out.size() - total);
                        if (count <= 0) break;
                        total += static_cast<std::size_t>(count);
                    }
                    AAsset_close(asset);
                    return total == out.size();
                }
            }
        }
#endif
        return false;
    }
    const auto size = f.tellg();
    if (size < 0 || uint64_t(size) > SIZE_MAX || (expected && *expected != uint64_t(size))) return false;
    f.seekg(0);
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) f.read(reinterpret_cast<char*>(out.data()), size);
    return bool(f);
}

std::string_view ReadStringFromPool(const uint8_t* poolBase,
                                     uint32_t        nameOffset,
                                     uint16_t        nameLen) {
    return std::string_view(reinterpret_cast<const char*>(poolBase) + nameOffset,
                             nameLen);
}

} // namespace

bool FresMount::Open(const std::string& fresPath) {
    // Open requires exclusive ownership, before publishing the mount.
    m_Fpcks.clear();
    m_Lru.clear();
    m_Cache = CacheStats{m_Cache.budgetBytes};
    m_AssetIndex.clear();
    m_Header = {};
    std::vector<uint8_t>{}.swap(m_FresBlob);
    const fs::path path = NativePath(fresPath);
    if (!ReadFileToVector(path, m_FresBlob)) {
        FIRE2D_ERROR(std::string("FresMount: cannot read .fres: ") + fresPath);
        return false;
    }
    m_FresDir = PathText(path.parent_path());

    if (m_FresBlob.size() < sizeof(FresHeader)) {
        FIRE2D_ERROR("FresMount: file too small for header");
        return false;
    }

    std::memcpy(&m_Header, m_FresBlob.data(), sizeof(FresHeader));

    if (std::memcmp(m_Header.magic, kFresBinaryMagic, 4) != 0) {
        FIRE2D_ERROR("FresMount: bad magic");
        return false;
    }
    if (m_Header.version != kFresBinaryVersion) {
        FIRE2D_ERROR(std::string("FresMount: unsupported version ") +
                     std::to_string(m_Header.version));
        return false;
    }

    // Layout check.
    const uint64_t fpckTableOffset  = sizeof(FresHeader);
    const uint64_t fpckTableSize    = uint64_t(m_Header.fpckCount) * sizeof(FresFpckEntry);
    const uint64_t assetTableOffset = fpckTableOffset + fpckTableSize;
    const uint64_t assetTableSize   = uint64_t(m_Header.assetCount) * sizeof(FresAssetEntry);
    if (m_Header.fpckCount>uint64_t(UINT16_MAX)+1 ||
        assetTableOffset + assetTableSize > m_Header.stringPoolOffset ||
        m_Header.stringPoolOffset > m_FresBlob.size() ||
        m_Header.stringPoolSize > m_FresBlob.size()-m_Header.stringPoolOffset) {
        FIRE2D_ERROR("FresMount: header points outside file");
        return false;
    }

    auto validName=[&](const auto& entry) {
        return entry.nameLen && uint64_t(entry.nameOffset)+entry.nameLen<=m_Header.stringPoolSize;
    };
    // FPCK table → slots.
    m_Fpcks.resize(m_Header.fpckCount);
    const uint8_t* poolBase = m_FresBlob.data() + m_Header.stringPoolOffset;
    for (uint32_t i = 0; i < m_Header.fpckCount; ++i) {
        FresFpckEntry fp{};
        std::memcpy(&fp,
                    m_FresBlob.data() + fpckTableOffset + i * sizeof(FresFpckEntry),
                    sizeof(FresFpckEntry));
        if (!validName(fp)) return false;
        m_Fpcks[i].meta = fp;
        m_Fpcks[i].name = std::string(ReadStringFromPool(poolBase, fp.nameOffset, fp.nameLen));
    }

    // Asset index → map.
    m_AssetIndex.reserve(m_Header.assetCount * 2);
    for (uint32_t i = 0; i < m_Header.assetCount; ++i) {
        FresAssetEntry ae{};
        std::memcpy(&ae,
                    m_FresBlob.data() + assetTableOffset + i * sizeof(FresAssetEntry),
                    sizeof(FresAssetEntry));
        if (!validName(ae) || ae.fpckIndex >= m_Header.fpckCount) {
            FIRE2D_ERROR("FresMount: asset references invalid fpckIndex");
            return false;
        }
        std::string key(ReadStringFromPool(poolBase, ae.nameOffset, ae.nameLen));
        if (!m_AssetIndex.emplace(std::move(key), std::make_pair(ae.fpckIndex, ae.entryIndex)).second)
            return false;
    }

    return true;
}

FresMount::CacheStats FresMount::GetCacheStats() const {
    std::lock_guard lock(m_FpckMutex);
    return m_Cache;
}

void FresMount::SetCacheBudget(uint64_t bytes) {
    std::lock_guard lock(m_FpckMutex);
    m_Cache.budgetBytes = bytes;
    TrimLocked(bytes);
}

void FresMount::TrimCache() {
    std::lock_guard lock(m_FpckMutex);
    TrimLocked(0);
}

void FresMount::TrimLocked(uint64_t target) {
    auto pos = m_Lru.end();
    while (m_Cache.residentBytes > target && pos != m_Lru.begin()) {
        auto& slot = m_Fpcks[*--pos];
        if (slot.readers) continue;
        m_Cache.residentBytes -= slot.pack->externalBlob.size();
        --m_Cache.residentPacks;
        ++m_Cache.evictions;
        slot.pack.reset();
        pos = m_Lru.erase(pos);
    }
}

const FpckReader* FresMount::Acquire(uint16_t index) {
    auto& slot = m_Fpcks[index];
    std::lock_guard opening(slot.openMutex);
    {
        std::lock_guard lock(m_FpckMutex);
        if (slot.pack) {
            ++slot.readers;
            if (!slot.pack->externalBlob.empty()) {
                m_Lru.splice(m_Lru.begin(), m_Lru, slot.position);
                ++m_Cache.hits;
            }
            return &slot.pack->reader;
        }
        // Make room before allocating the new blob, even for a one-off
        // read of a pack larger than the entire budget.
        if (slot.meta.flags & static_cast<uint16_t>(FresFpckFlags::External)) {
            const auto budget = m_Cache.budgetBytes;
            TrimLocked(slot.meta.fileSize < budget ? budget - slot.meta.fileSize : 0);
        }
    }

    auto pack = LoadPack(slot);
    if (!pack) return nullptr;

    std::lock_guard lock(m_FpckMutex);
    if (!pack->externalBlob.empty()) {
        m_Lru.push_front(index);
        slot.position = m_Lru.begin();
        m_Cache.residentBytes += pack->externalBlob.size();
        ++m_Cache.residentPacks;
        ++m_Cache.loads;
        if (m_Cache.residentBytes > m_Cache.peakBytes)
            m_Cache.peakBytes = m_Cache.residentBytes;
    }
    slot.pack = std::move(pack);
    slot.readers = 1;
    TrimLocked(m_Cache.budgetBytes);
    return &slot.pack->reader;
}

void FresMount::Release(uint16_t index) {
    std::lock_guard lock(m_FpckMutex);
    if (--m_Fpcks[index].readers == 0) TrimLocked(m_Cache.budgetBytes);
}

std::unique_ptr<FresMount::Pack> FresMount::LoadPack(const FpckSlot& slot) const {
    auto pack = std::make_unique<Pack>();
    std::span<const uint8_t> blob;

    const uint16_t flags = slot.meta.flags;
    if (flags & static_cast<uint16_t>(FresFpckFlags::Inline)) {
        if (slot.meta.fileOffset > m_FresBlob.size() ||
            slot.meta.fileSize > m_FresBlob.size()-slot.meta.fileOffset) {
            FIRE2D_ERROR(std::string("FresMount: inline fpck out of range: ") + slot.name);
            return nullptr;
        }
        blob = std::span<const uint8_t>(m_FresBlob.data() + slot.meta.fileOffset,
                                         slot.meta.fileSize);
    } else if (flags & static_cast<uint16_t>(FresFpckFlags::External)) {
        // External: slot.name = относ. путь к .fpck файлу рядом с .fres.
        const auto relative = NativePath(slot.name);
        if (relative.has_root_path() || slot.name.find('\0')!=slot.name.npos) return nullptr;
        for (const auto& part:relative) if (part=="..") return nullptr;
        const fs::path path = NativePath(m_FresDir) / relative;
        if (!ReadFileToVector(path, pack->externalBlob, slot.meta.fileSize)) {
            FIRE2D_ERROR(std::string("FresMount: cannot read external fpck: ") +
                         PathText(path));
            return nullptr;
        }
        blob = pack->externalBlob;
    } else {
        FIRE2D_ERROR(std::string("FresMount: fpck has neither Inline nor External flag: ") +
                     slot.name);
        return nullptr;
    }

    // CRC integrity check всего .fpck blob'а.
    if (blob.size()!=slot.meta.fileSize) {
        FIRE2D_ERROR(std::string("FresMount: fpck size mismatch: ")+slot.name);
        return nullptr;
    }
    const uint32_t actualCrc = Crc32::Compute(blob.data(), blob.size());
    if (actualCrc != slot.meta.crc32) {
        FIRE2D_ERROR(std::string("FresMount: fpck CRC mismatch: ") + slot.name);
        return nullptr;
    }

    if (!pack->reader.Open(blob)) {
        FIRE2D_ERROR(std::string("FresMount: cannot parse fpck: ") + slot.name);
        return nullptr;
    }
    return pack;
}

bool FresMount::ReadAsset(std::string_view path, std::vector<uint8_t>& out) {
    auto it = m_AssetIndex.find(std::string(path));
    if (it == m_AssetIndex.end()) return false;

    const auto* reader = Acquire(it->second.first);
    if (!reader) return false;
    struct Pin {
        FresMount& mount;
        uint16_t index;
        ~Pin() { mount.Release(index); }
    } pin{*this, it->second.first};

    if (it->second.second>=reader->EntryCount() ||
        reader->EntryName(it->second.second)!=path) return false;
    return reader->ReadEntry(it->second.second, out);
}

bool FresMount::Verify(const std::string& fresPath, std::string& error) {
    FresMount mount;
    error.clear();
    if (!mount.Open(fresPath)) { error="Invalid FRES catalog: "+fresPath; return false; }
    uint64_t checked=0;
    for (size_t i=0;i<mount.m_Fpcks.size();++i) {
        auto& slot=mount.m_Fpcks[i];
        auto pack=mount.LoadPack(slot);
        if (!pack) { error="Missing or damaged pack: "+slot.name; return false; }
        const auto* reader=&pack->reader;
        std::vector<uint8_t> data;
        for (uint32_t j=0;j<reader->EntryCount();++j) {
            const std::string key(reader->EntryName(j));
            auto it=mount.m_AssetIndex.find(key);
            if (it==mount.m_AssetIndex.end() || it->second.first!=i || it->second.second!=j ||
                !reader->ReadEntry(j,data)) {
                error="Invalid asset in "+slot.name+": "+key;
                return false;
            }
            ++checked;
        }
    }
    if (checked!=mount.AssetCount()) {error="FRES asset count mismatch";return false;}
    return true;
}

bool FresMount::Exists(std::string_view path) const {
    return m_AssetIndex.find(std::string(path)) != m_AssetIndex.end();
}

} // namespace Fire2D::IO
