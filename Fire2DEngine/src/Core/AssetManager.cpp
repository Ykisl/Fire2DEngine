#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D {

std::shared_ptr<Graphics::Texture> AssetManager::LoadTexture(
    const std::string& path, const Graphics::TextureOptions& opts)
{
    auto it = m_Textures.find(path);
    if (it != m_Textures.end()) {
        if (auto existing = it->second.lock()) return existing;
        // протухла — перезагрузим
    }
    auto tex = Graphics::Texture::FromFile(path, opts);
    if (!tex) {
        FIRE2D_WARN(("AssetManager::LoadTexture failed: " + path).c_str());
        return nullptr;
    }
    m_Textures[path] = tex;
    return tex;
}

std::shared_ptr<Graphics::Texture> AssetManager::GetOrCreateTexture(
    const std::string& key,
    const std::function<std::shared_ptr<Graphics::Texture>()>& factory)
{
    auto it = m_Textures.find(key);
    if (it != m_Textures.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    auto tex = factory();
    if (tex) m_Textures[key] = tex;
    return tex;
}

void AssetManager::Unload(const std::string& key) {
    m_Textures.erase(key);
}

void AssetManager::UnloadUnused() {
    for (auto it = m_Textures.begin(); it != m_Textures.end(); ) {
        if (it->second.expired()) it = m_Textures.erase(it);
        else                      ++it;
    }
}

void AssetManager::Clear() {
    m_Textures.clear();
    m_AudioClips.clear();
    m_SoundFonts.clear();
}

std::shared_ptr<AudioClip> AssetManager::LoadAudioClip(const std::string& path) {
    auto it = m_AudioClips.find(path);
    if (it != m_AudioClips.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    uint32_t sr = Audio::Current() ? Audio::Current()->SampleRate() : 0;
    auto clip = AudioClip::FromFile(path, sr);
    if (!clip) {
        FIRE2D_WARN(("AssetManager::LoadAudioClip failed: " + path).c_str());
        return nullptr;
    }
    m_AudioClips[path] = clip;
    return clip;
}

std::shared_ptr<SoundFont> AssetManager::LoadSoundFont(const std::string& path) {
    auto it = m_SoundFonts.find(path);
    if (it != m_SoundFonts.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    if (!Audio::Current()) {
        FIRE2D_ERROR("AssetManager::LoadSoundFont: AudioEngine не инициализирован");
        return nullptr;
    }
    auto sf = SoundFont::FromFile(path, Audio::Current()->SampleRate());
    if (!sf) return nullptr;
    m_SoundFonts[path] = sf;
    return sf;
}

// --- Глобальный доступ ------------------------------------------------------
namespace {
    AssetManager* s_Current = nullptr;
}

namespace Assets {

AssetManager* Current() { return s_Current; }

void SetCurrent(AssetManager* mgr) { s_Current = mgr; }

std::shared_ptr<Graphics::Texture> LoadTexture(
    const std::string& path, const Graphics::TextureOptions& opts)
{
    if (!s_Current) {
        FIRE2D_ERROR("Assets::LoadTexture: no current AssetManager (Application not running?)");
        return nullptr;
    }
    return s_Current->LoadTexture(path, opts);
}

std::shared_ptr<Graphics::Texture> GetOrCreateTexture(
    const std::string& key,
    const std::function<std::shared_ptr<Graphics::Texture>()>& factory)
{
    if (!s_Current) {
        FIRE2D_ERROR("Assets::GetOrCreateTexture: no current AssetManager");
        return factory(); // fallback — просто создадим без кэша
    }
    return s_Current->GetOrCreateTexture(key, factory);
}

std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadAudioClip: no current AssetManager"); return nullptr; }
    return s_Current->LoadAudioClip(path);
}

std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadSoundFont: no current AssetManager"); return nullptr; }
    return s_Current->LoadSoundFont(path);
}

} // namespace Assets

} // namespace Fire2D
