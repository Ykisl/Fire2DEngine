// AssetManager: шейдеры трассировки лучей (.frt).

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Shader/RayTracingShaderSerialization.h"

namespace Fire2D {

std::shared_ptr<Graphics::RayTracingShader> AssetManager::LoadRayTracingShader(const std::string& path) {
    if (auto it = m_RayTracingShaders.find(path); it != m_RayTracingShaders.end())
        if (auto existing = it->second.lock()) return existing;
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadRayTracingShader: cannot read " + path).c_str());
        return nullptr;
    }
    IO::RayTracingShaderData data;
    std::string              error;
    if (!IO::ReadRayTracingShaderData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_WARN(("AssetManager::LoadRayTracingShader: " + path + ": " + error).c_str());
        return nullptr;
    }
    auto shader = Graphics::RayTracingShader::Create(std::move(data));
    if (!shader) return nullptr;
    m_RayTracingShaders[path] = shader;
    m_FrameKeepAlive.push_back(shader);
    return shader;
}

namespace Assets {

std::shared_ptr<Graphics::RayTracingShader> LoadRayTracingShader(const std::string& path) {
    if (!Current()) { FIRE2D_ERROR("Assets::LoadRayTracingShader: no current AssetManager"); return nullptr; }
    return Current()->LoadRayTracingShader(path);
}

} // namespace Assets

} // namespace Fire2D
