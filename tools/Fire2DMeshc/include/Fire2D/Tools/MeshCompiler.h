#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Meshc {
inline constexpr char CacheVersion[] = "mesh-1";
struct CompiledMesh {
    std::vector<uint8_t> bytes;
    std::vector<std::filesystem::path> dependencies;
};

// Compile a source model to a self-contained .fmesh payload in memory.
bool CompileMesh(const std::filesystem::path& source, float scale, CompiledMesh& result, std::string& error);
}
