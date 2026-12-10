#include "Fire2D/IO/FresMount.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fres/Fres.h"
#include "Fire2D/IO/Fres/FresAssetEntry.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef __ANDROID__
    #include "Fire2D/Platform/Android.h"
    #include <android/asset_manager.h>
    #include <android_native_app_glue.h>
#endif

namespace fs = std::filesystem;

namespace Fire2D::IO {

namespace {

bool ReadFileToVector(const fs::path& path, std::vector<uint8_t>& out) {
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
    if (size < 0) return false;
    f.seekg(0);
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) f.read(reinterpret_cast<char*>(out.data()), size);
    return f.good() || f.eof();
}

std::string_view ReadStringFromPool(const uint8_t* poolBase,
                                     uint32_t        nameOffset,
                                     uint16_t        nameLen) {
    return std::string_view(reinterpret_cast<const char*>(poolBase) + nameOffset,
                             nameLen);
}

} // namespace

bool FresMount::Open(const std::string& fresPath) {
    const fs::path path = fresPath;
    if (!ReadFileToVector(path, m_FresBlob)) {
        FIRE2D_ERROR(std::string("FresMount: cannot read .fres: ") + fresPath);
        return false;
    }
    m_FresDir = path.parent_path().generic_string();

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
    const uint64_t poolEnd          = m_Header.stringPoolOffset + m_Header.stringPoolSize;
    if (assetTableOffset + assetTableSize > m_FresBlob.size() ||
        poolEnd > m_FresBlob.size()) {
        FIRE2D_ERROR("FresMount: header points outside file");
        return false;
    }

    // FPCK table → slots.
    m_Fpcks.clear();
    m_Fpcks.resize(m_Header.fpckCount);
    const uint8_t* poolBase = m_FresBlob.data() + m_Header.stringPoolOffset;
    for (uint32_t i = 0; i < m_Header.fpckCount; ++i) {
        FresFpckEntry fp{};
        std::memcpy(&fp,
                    m_FresBlob.data() + fpckTableOffset + i * sizeof(FresFpckEntry),
                    sizeof(FresFpckEntry));
        m_Fpcks[i].meta = fp;
        m_Fpcks[i].name = std::string(ReadStringFromPool(poolBase, fp.nameOffset, fp.nameLen));
    }

    // Asset index → map.
    m_AssetIndex.clear();
    m_AssetIndex.reserve(m_Header.assetCount * 2);
    for (uint32_t i = 0; i < m_Header.assetCount; ++i) {
        FresAssetEntry ae{};
        std::memcpy(&ae,
                    m_FresBlob.data() + assetTableOffset + i * sizeof(FresAssetEntry),
                    sizeof(FresAssetEntry));
        if (ae.fpckIndex >= m_Header.fpckCount) {
            FIRE2D_ERROR("FresMount: asset references invalid fpckIndex");
            return false;
        }
        std::string key(ReadStringFromPool(poolBase, ae.nameOffset, ae.nameLen));
        m_AssetIndex.emplace(std::move(key),
                              std::make_pair(ae.fpckIndex, ae.entryIndex));
    }

    return true;
}

FpckReader* FresMount::EnsureFpckOpen(uint16_t fpckIndex) {
    if (fpckIndex >= m_Fpcks.size()) return nullptr;
    // Mutex hold весь cold-load - worker thread'ы AsyncManifestLoader'а
    // не должны race'ить на одном fpck'е. Cold-load редкий (один раз на
    // .fpck), contention низкий.
    std::lock_guard lk(m_FpckMutex);
    FpckSlot& slot = m_Fpcks[fpckIndex];
    if (slot.reader) return slot.reader.get();

    std::span<const uint8_t> blob;

    const uint16_t flags = slot.meta.flags;
    if (flags & static_cast<uint16_t>(FresFpckFlags::Inline)) {
        const uint64_t end = slot.meta.fileOffset + slot.meta.fileSize;
        if (end > m_FresBlob.size()) {
            FIRE2D_ERROR(std::string("FresMount: inline fpck out of range: ") + slot.name);
            return nullptr;
        }
        blob = std::span<const uint8_t>(m_FresBlob.data() + slot.meta.fileOffset,
                                         slot.meta.fileSize);
    } else if (flags & static_cast<uint16_t>(FresFpckFlags::External)) {
        // External: slot.name = относ. путь к .fpck файлу рядом с .fres.
        const fs::path path = fs::path(m_FresDir) / slot.name;
        if (!ReadFileToVector(path, slot.externalBlob)) {
            FIRE2D_ERROR(std::string("FresMount: cannot read external fpck: ") +
                         path.generic_string());
            return nullptr;
        }
        blob = std::span<const uint8_t>(slot.externalBlob.data(),
                                         slot.externalBlob.size());
    } else {
        FIRE2D_ERROR(std::string("FresMount: fpck has neither Inline nor External flag: ") +
                     slot.name);
        return nullptr;
    }

    // CRC integrity check всего .fpck blob'а.
    const uint32_t actualCrc = Crc32::Compute(blob.data(), blob.size());
    if (actualCrc != slot.meta.crc32) {
        FIRE2D_ERROR(std::string("FresMount: fpck CRC mismatch: ") + slot.name);
        return nullptr;
    }

    auto reader = std::make_unique<FpckReader>();
    if (!reader->Open(blob)) {
        FIRE2D_ERROR(std::string("FresMount: cannot parse fpck: ") + slot.name);
        return nullptr;
    }
    slot.reader = std::move(reader);
    return slot.reader.get();
}

bool FresMount::ReadAsset(std::string_view path, std::vector<uint8_t>& out) {
    auto it = m_AssetIndex.find(std::string(path));
    if (it == m_AssetIndex.end()) return false;

    FpckReader* reader = EnsureFpckOpen(it->second.first);
    if (!reader) return false;
    return reader->ReadEntry(it->second.second, out);
}

bool FresMount::Exists(std::string_view path) const {
    return m_AssetIndex.find(std::string(path)) != m_AssetIndex.end();
}

} // namespace Fire2D::IO
