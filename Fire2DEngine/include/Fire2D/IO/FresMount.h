#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/FpckReader.h"
#include "Fire2D/IO/Fres/FresFpckEntry.h"
#include "Fire2D/IO/Fres/FresHeader.h"
#include "Fire2D/IO/IMount.h"

#include <cstdint>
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

    // path — путь к .fres на диске. .fres грузится целиком в memory
    // (метаданные + опциональные inline .fpck blob'ы). External .fpck
    // открываются позже относительно директории .fres.
    bool Open(const std::string& fresPath);

    bool ReadAsset(std::string_view path, std::vector<uint8_t>& out) override;
    bool Exists   (std::string_view path) const override;

    uint32_t AssetCount() const { return m_Header.assetCount; }

private:
    struct FpckSlot {
        FresFpckEntry              meta{};
        std::string                name;          // логическое имя или относ. путь
        std::vector<uint8_t>       externalBlob;  // данные если External (lazy-loaded)
        std::unique_ptr<FpckReader> reader;        // open() сделан
    };

    // Lazy открытие slot'а — для inline берёт span на m_FresBlob, для
    // external загружает файл рядом. Verifies CRC всего .fpck blob'а.
    FpckReader* EnsureFpckOpen(uint16_t fpckIndex);

    std::vector<uint8_t>                          m_FresBlob;
    std::string                                    m_FresDir;        // папка .fres
    FresHeader                                     m_Header{};
    std::vector<FpckSlot>                          m_Fpcks;
    // Indexed lookup: asset path → (fpckIndex, entryIndex). Строится один
    // раз при Open. Heterogeneous lookup через string_view доступен через
    // .find(std::string{key}) — для упрощения держим как string keys.
    std::unordered_map<std::string, std::pair<uint16_t, uint32_t>> m_AssetIndex;

    // Mutex защищает EnsureFpckOpen — он мутирует FpckSlot::reader на первое
    // обращение (cold-load). Без mutex'а worker thread'ы AsyncManifestLoader'а
    // могут гонять две инициализации одного fpck'а.
    mutable std::mutex m_FpckMutex;
};

} // namespace Fire2D::IO
