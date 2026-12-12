#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {
inline constexpr char CacheVersion[] = "shader-1";
// Compile a raster shader to its .fgs payload, retaining include dependencies.
bool CompileShader(const std::filesystem::path& source, std::vector<uint8_t>& bytes, std::string& error);
}
