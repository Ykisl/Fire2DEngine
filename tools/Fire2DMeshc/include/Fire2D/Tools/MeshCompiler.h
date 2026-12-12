#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Meshc {
inline constexpr char CacheVersion[] = "mesh-2";

// Static FBX hierarchy in parent-first order. Ranges index the compiled
// submeshes, so sharing a material does not merge separate editor objects.
// World poses are rigid: scale and shear remain baked in the payload.
struct NodeRange {
    uint32_t slot, first, count;
};
struct CompiledNode {
    std::string name;
    int parent=-1;
    float position[3]{};
    float rotation[4]{0,0,0,1};
    std::vector<NodeRange> ranges;
};
struct CompiledMesh {
    std::vector<uint8_t> bytes;
    std::vector<CompiledNode> nodes;
    std::vector<std::filesystem::path> dependencies;
};

// Compile a source model to a self-contained .fmesh payload in memory.
bool CompileMesh(const std::filesystem::path& source, float scale, CompiledMesh& result, std::string& error);
}
