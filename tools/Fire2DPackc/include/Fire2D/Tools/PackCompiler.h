#pragma once
#include "Fire2D/IO/Fpck/Fpck.h"
#include <cstdint>
#include <span>
#include <cstddef>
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

// Plan using the final compressed sizes, before reading any staged payloads.
struct EntrySpec {
    std::string name;
    uint64_t storedSize;
    std::string group;     // filename stem
    std::string affinity;  // sort shared resources by consuming scene set
};
struct PackPart {
    std::string name;
    std::vector<std::size_t> indices;
    uint64_t size;
    bool oversized=false;
};
struct PackPlan {
    uint64_t inlineSize=0;
    bool external=false;
    std::vector<PackPart> parts;
};
PackPlan PlanPacks(const std::vector<EntrySpec>& entries,uint64_t inlineLimit,uint64_t packLimit);
struct PackIndex {
    std::string name;
    uint64_t size;
    uint32_t crc32;
    std::vector<std::string> paths; // in local FPCK table order
};
std::vector<uint8_t> BuildFresIndex(const std::vector<PackIndex>& packs,
                                    std::span<const uint8_t> inlinePack={});

StagedEntry StageEntry(AssetFile file,bool forceRaw);
std::vector<uint8_t> BuildFpck(const std::vector<StagedEntry>& staged);
std::vector<uint8_t> BuildFres(const std::vector<StagedEntry>& staged,const std::vector<uint8_t>& fpck,
                               const std::string& name,bool inlinePack);
}
