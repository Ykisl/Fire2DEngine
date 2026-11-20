// AssetManager: шейдеры трассировки лучей (.frt).

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D {

std::shared_ptr<Graphics::RayTracingShader> AssetManager::LoadRayTracingShader(const std::string& path) {
    if (auto it = m_RayTracingShaders.find(path); it != m_RayTracingShaders.end())
        if (auto existing = it->second.lock()) return existing;
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadRayTracingShader: cannot read " + path).c_str());
        return nullptr;
    }
    auto shader = Graphics::RayTracingShader::FromMemory(bytes.data(), bytes.size());
    if (!shader) {
        FIRE2D_WARN(("AssetManager::LoadRayTracingShader: cannot parse " + path).c_str());
        return nullptr;
    }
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
