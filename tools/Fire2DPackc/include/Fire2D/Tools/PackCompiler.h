#pragma once
#include "Fire2D/IO/Fpck/Fpck.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Fire2D::IO::Pack {
struct AssetFile {
    std::string          relPath;   // forward-slash normalized: "Sprites/Player.png"
    std::string          sourcePath; // относительный путь ДО strip'а (для сообщений)
    std::vector<uint8_t> rawData;
};

// Entry собранный для записи в .fpck blob.
struct StagedEntry {
    std::string          name;
    std::vector<uint8_t> dataBlob;   // compressed or raw
    FpckCodec            codec;
    uint32_t             rawSize;
    uint32_t             crc32;
};

StagedEntry StageEntry(AssetFile file,bool forceRaw);
std::vector<uint8_t> BuildFpck(const std::vector<StagedEntry>& staged);
std::vector<uint8_t> BuildFres(const std::vector<StagedEntry>& staged,const std::vector<uint8_t>& fpck,
                               const std::string& name,bool inlinePack);
}
