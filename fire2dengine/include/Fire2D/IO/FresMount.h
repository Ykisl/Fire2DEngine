#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/FpckReader.h"
#include "Fire2D/IO/Fres/FresFpckEntry.h"
#include "Fire2D/IO/Fres/FresHeader.h"
#include "Fire2D/IO/IMount.h"

#include <cstdint>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Fire2D::IO {

// VFS mount, читающий .fres bundle. При Open парсит header + tables +
// global asset index (path → fpckIndex/entryIndex). .fpck blob'ы
// загружаются лениво при первом обращении.
class FIRE2D_EXPORT FresMount : public IMount {
public:
    FresMount() = default;
    ~FresMount() override = default;

    FresMount(const FresMount&)            = delete;
    FresMount& operator=(const FresMount&) = delete;

    // path - путь к .fres на диске. .fres грузится целиком в memory
    // (метаданные + опциональные inline .fpck blob'ы). External .fpck
    // открываются позже относительно директории .fres.
    bool Open(const std::string& fresPath);
    // Offline validation. Uses a private mount and releases each pack before reading the next.
    static bool Verify(const std::string& fresPath, std::string& error);

    bool ReadAsset(std::string_view path, std::vector<uint8_t>& out) override;
    bool Exists   (std::string_view path) const override;

    uint32_t AssetCount() const { return m_Header.assetCount; }

    // Per mount, in stored external FPCK bytes. Inline data lives in the FRES.
    // Active reads can exceed the budget. Zero disables idle retention.
    struct CacheStats {
        uint64_t budgetBytes = 512ull * 1024 * 1024;
        uint64_t residentBytes = 0, peakBytes = 0, residentPacks = 0;
        uint64_t hits = 0, loads = 0, evictions = 0;
    };
    void SetCacheBudget(uint64_t bytes);
    void TrimCache();
    CacheStats GetCacheStats() const;

private:
    struct Pack {
        std::vector<uint8_t> externalBlob;
        FpckReader reader; // borrows externalBlob or the mount's inline bytes
    };
    struct FpckSlot {
        FresFpckEntry meta{};
        std::string name;
        std::mutex openMutex;
        std::unique_ptr<Pack> pack;
        size_t readers = 0;
        std::list<uint16_t>::iterator position;
    };

    std::unique_ptr<Pack> LoadPack(const FpckSlot& slot) const;
    const FpckReader* Acquire(uint16_t index);
    void Release(uint16_t index);
    void TrimLocked(uint64_t target);

    std::vector<uint8_t>                          m_FresBlob;
    std::string                                    m_FresDir;        // папка .fres
    FresHeader                                     m_Header{};
    std::deque<FpckSlot>                          m_Fpcks;
    // Indexed lookup: asset path → (fpckIndex, entryIndex). Строится один
    // раз при Open. Heterogeneous lookup через string_view доступен через
    // .find(std::string{key}) - для упрощения держим как string keys.
    std::unordered_map<std::string, std::pair<uint16_t, uint32_t>> m_AssetIndex;

    // Lock order: openMutex (one slot), then cache mutex. Never hold the
    // cache mutex across file IO, CRC verification or decompression.
    mutable std::mutex m_FpckMutex;
    std::list<uint16_t> m_Lru;
    CacheStats m_Cache;
};

} // namespace Fire2D::IO
