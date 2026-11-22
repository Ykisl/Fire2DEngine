#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/IO/Font/FontSerialization.h"
#include "Fire2D/IO/Mesh/ModelSerialization.h"
#include "Fire2D/IO/Shader/ShaderSerialization.h"
#include "Fire2D/IO/Sound/SoundCook.h"
#include "Fire2D/IO/Texture/ImageConversion.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/DirMount.h"
#include "Fire2D/IO/FileSystem.h"
#include "Fire2D/IO/AssetManifest.h"
#include "Fire2D/IO/Serialization/Json/Parse.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/IO/Sprite/SpriteAtlasSerialization.h"
#include "Fire2D/IO/Sprite/SpriteSerialization.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#if defined(_WIN32)
    #include <windows.h>
#endif

namespace fs = std::filesystem;

namespace Fire2D {

bool AssetManager::ReadAssetBytes(const std::string& uriOrPath,
                                   std::vector<uint8_t>& out) {
    // 1. VFS (mounted .fres'ы).
    if (IO::FileSystem::Instance().ReadAsset(uriOrPath, out)) return true;

    // 2. Disk fallback. URL-префикс "fres://" с диска не читается - там
    // путь не file-system'ный.
    constexpr std::string_view kFresPrefix = "fres://";
    if (uriOrPath.size() >= kFresPrefix.size() &&
        std::string_view(uriOrPath).substr(0, kFresPrefix.size()) == kFresPrefix) {
        return false;
    }
    std::ifstream f(uriOrPath, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const auto size = f.tellg();
    if (size < 0) return false;
    f.seekg(0);
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) f.read(reinterpret_cast<char*>(out.data()), size);
    return f.good() || f.eof();
}

std::shared_ptr<Graphics::Texture> AssetManager::LoadTexture(
    const std::string& path, const Graphics::TextureOptions& opts)
{
    return LoadTextureImpl(path, opts, /*warnIfMissing=*/true);
}

std::shared_ptr<Graphics::Texture> AssetManager::LoadTextureImpl(
    const std::string& path, const Graphics::TextureOptions& opts, bool warnIfMissing)
{
    auto it = m_Textures.find(path);
    if (it != m_Textures.end()) {
        if (auto existing = it->second.lock()) return existing;
        // протухла - перезагрузим
    }
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        if (warnIfMissing)
            FIRE2D_WARN(("AssetManager::LoadTexture: cannot read " + path).c_str());
        return nullptr;
    }
    // Запечённая текстура или картинка (сырой PNG с диска / из папки-оверлея).
    IO::TextureData data;
    std::string     error;
    if (!IO::ReadTextureOrImage(std::move(bytes), data, &error)) {
        FIRE2D_WARN("AssetManager::LoadTexture: " + path + ": " + error);
        return nullptr;
    }
    auto tex = Graphics::Texture::Create(data, opts);
    if (!tex) {
        FIRE2D_WARN(("AssetManager::LoadTexture: cannot create " + path).c_str());
        return nullptr;
    }
    m_Textures[path] = tex;
    m_FrameKeepAlive.push_back(tex);   // keep alive until end of frame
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
    if (tex) {
        m_Textures[key] = tex;
        m_FrameKeepAlive.push_back(tex);
    }
    return tex;
}

void AssetManager::Unload(const std::string& key) {
    m_Textures.erase(key);
}

void AssetManager::CacheTexture    (const std::string& key, std::shared_ptr<Graphics::Texture>    t) { if (t) { m_Textures   [key] = t; m_FrameKeepAlive.push_back(t); } }
void AssetManager::CacheFont       (const std::string& key, std::shared_ptr<Graphics::Font>       f) { if (f) { m_Fonts      [key] = f; m_FrameKeepAlive.push_back(f); } }
void AssetManager::CacheAudioClip  (const std::string& key, std::shared_ptr<AudioClip>            a) { if (a) { m_AudioClips [key] = a; m_FrameKeepAlive.push_back(a); } }
void AssetManager::CacheShader     (const std::string& key, std::shared_ptr<Graphics::Shader>     s) { if (s) { m_Shaders    [key] = s; m_FrameKeepAlive.push_back(s); } }
void AssetManager::CacheSpriteAtlas(const std::string& key, std::shared_ptr<Graphics::SpriteAtlas> a) {
    if (!a) return;
    m_SpriteAtlases[key] = a;
    m_FrameKeepAlive.push_back(a);

    // Имя атласа для квалифицированных имён = stem ключа загрузки:
    // "fres://blue_blob" → "blue_blob", "fres://buddy" → "buddy".
    std::string atlasName = key;
    if (const auto slash = atlasName.find_last_of("/\\");
        slash != std::string::npos) {
        atlasName.erase(0, slash + 1);
    }
    if (const auto dot = atlasName.find_last_of('.');
        dot != std::string::npos) {
        atlasName.erase(dot);
    }

    // Auto-register все sprite'ы атласа в global registry (Unity-style).
    // Этот путь хитов из manifest preload (AssetManifest / AsyncManifestLoader) - без
    // него GetSprite("name") вернёт nullptr.
    for (const auto& [name, sprite] : a->Sprites()) {
        // КАНОНИЧЕСКОЕ имя - всегда "<atlas>/<sprite>". Атласы разных существ
        // легко имеют одинаковые стемы (idle.png, jump.png, death.png) -
        // без префикса они затирали бы друг друга в глобальном registry.
        if (!atlasName.empty()) {
            RegisterSprite(atlasName + "/" + name, sprite);
        }
        // Короткое имя - legacy-алиас: регистрируем ТОЛЬКО если ещё свободно
        // (первый атлас выигрывает), иначе порядок загрузки молча менял бы
        // смысл коротких имён. Кто хочет однозначности - зовёт "<atlas>/<name>".
        if (m_Sprites.find(name) == m_Sprites.end()) {
            m_Sprites.emplace(name, sprite);
        }
    }
}

void AssetManager::UnloadUnused() {
    for (auto it = m_Textures.begin(); it != m_Textures.end(); ) {
        if (it->second.expired()) it = m_Textures.erase(it);
        else                      ++it;
    }
}

// =========================================================================
// JSON
// =========================================================================

std::shared_ptr<const IO::Serialization::Json::Value> AssetManager::LoadJson(const std::string& path) {
    namespace Json = IO::Serialization::Json;
    if (auto it = m_Json.find(path); it != m_Json.end())
        if (auto existing = it->second.lock()) return existing;

    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadJson: cannot read " + path).c_str());
        return nullptr;
    }
    Json::ParseResult r = Json::Parse(std::span<const uint8_t>(bytes), Json::ParseOptions::Jsonc());
    if (!r) {
        r.error.source = path;
        FIRE2D_WARN(("AssetManager::LoadJson: " + r.error.ToString()).c_str());
        return nullptr;
    }
    auto doc = std::make_shared<const Json::Value>(std::move(r.value));
    m_Json[path] = doc;
    m_FrameKeepAlive.push_back(std::const_pointer_cast<Json::Value>(doc));
    return doc;
}

// =========================================================================
// 3D-модели (запечённые .fmesh -> IO::ModelData)
// =========================================================================

std::shared_ptr<Graphics::Mesh> AssetManager::LoadMesh(const std::string& path) {
    if (auto it = m_Meshes.find(path); it != m_Meshes.end())
        if (auto existing = it->second.lock()) return existing;

    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadMesh: cannot read " + path).c_str());
        return nullptr;
    }
    IO::ModelData data;
    std::string   error;
    if (!IO::ReadModelData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_WARN("AssetManager::LoadMesh: " + path + ": " + error);
        return nullptr;
    }
    std::shared_ptr<Graphics::Mesh> mesh = Graphics::Mesh::Create(data.mesh, path);
    if (!mesh) return nullptr;
    m_Meshes[path] = mesh;
    m_FrameKeepAlive.push_back(mesh);
    return mesh;
}

namespace {

// Путь относительно папки ассета (текстура модели, атлас спрайтов шрифта):
// "fres://Models/Ship" + "../Tex/hull.png" -> "fres://Tex/hull.png".
std::string ResolveRelativeUri(const std::string& assetUri, std::string_view rel) {
    constexpr std::string_view kFres = "fres://";
    std::string prefix, path = assetUri;
    if (path.compare(0, kFres.size(), kFres) == 0) {
        prefix = std::string(kFres);
        path.erase(0, kFres.size());
    }
    const fs::path joined = (fs::path(path).parent_path() / fs::path(std::string(rel))).lexically_normal();
    return prefix + joined.generic_string();
}

} // namespace

std::shared_ptr<Graphics::Model> AssetManager::LoadModel(const std::string& path) {
    if (auto it = m_Models.find(path); it != m_Models.end())
        if (auto existing = it->second.lock()) return existing;

    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadModel: cannot read " + path).c_str());
        return nullptr;
    }
    IO::ModelData data;
    std::string   error;
    if (!IO::ReadModelData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_WARN("AssetManager::LoadModel: " + path + ": " + error);
        return nullptr;
    }
    return LoadModel(path, data);
}

std::shared_ptr<Graphics::Model> AssetManager::LoadModel(const std::string& path, const IO::ModelData& data) {
    if (auto it = m_Models.find(path); it != m_Models.end())
        if (auto existing = it->second.lock()) return existing;

    std::shared_ptr<Graphics::Mesh> mesh;
    if (auto it = m_Meshes.find(path); it != m_Meshes.end()) mesh = it->second.lock();
    if (!mesh) {
        mesh = Graphics::Mesh::Create(data.mesh, path);
        if (!mesh) return nullptr;
        m_Meshes[path] = mesh;
        m_FrameKeepAlive.push_back(mesh);
    }

    // Текстуры моделей: мипы + повтор (UV моделей выходят за [0,1]).
    Graphics::TextureOptions opts;
    opts.wrapU   = RHI::TextureWrap::Repeat;
    opts.wrapV   = RHI::TextureWrap::Repeat;
    opts.mipmaps = true;

    auto resolve = [&](uint32_t index, bool srgb) -> std::shared_ptr<Graphics::Texture> {
        const IO::ModelTexture& t = data.textures[index];
        if (t.IsEmbedded()) {
            const std::string key = path + "#tex" + std::to_string(index);
            return GetOrCreateTexture(key, [&]() -> std::shared_ptr<Graphics::Texture> {
                IO::TextureData image;
                std::string     error;
                if (!IO::ReadTextureOrImage(t.bytes.data(), t.bytes.size(), image, &error)) {
                    FIRE2D_WARN("AssetManager::LoadModel: embedded texture of " + path + ": " + error);
                    return nullptr;
                }
                // Цвет материала (base, emission) - sRGB-картинка: под linear-пайплайном
                // GPU линеаризует на сэмпле; карты данных (metallic-roughness, occlusion) -
                // linear, как есть.
                if (image.format == IO::TextureFormat::RGBA8) image.srgb = srgb;
                return Graphics::Texture::Create(image, opts);
            });
        }
        // Внешний файл: запечённый ключ без расширения, затем как есть.
        const std::string full = ResolveRelativeUri(path, t.path);
        std::string stem = full;
        if (const auto dot = stem.find_last_of('.');
            dot != std::string::npos && stem.find('/', dot) == std::string::npos)
            stem.erase(dot);
        if (auto tex = LoadTextureImpl(stem, opts, false)) return tex;
        if (auto tex = LoadTextureImpl(full, opts, false)) return tex;
        FIRE2D_WARN(("AssetManager::LoadModel: texture '" + t.path +
                     "' of " + path + " not found (" + stem + ")").c_str());
        return nullptr;
    };

    auto model = Graphics::Model::Create(data, mesh, resolve);
    if (!model) return nullptr;
    m_Models[path] = model;
    m_FrameKeepAlive.push_back(model);
    return model;
}

void AssetManager::Clear() {
    m_Textures.clear();
    m_Meshes.clear();
    m_Models.clear();
    m_Json.clear();
    m_Shaders.clear();
    m_RayTracingShaders.clear();
    m_AudioClips.clear();
    m_SoundFonts.clear();
    m_Fonts.clear();
    m_SpriteAtlases.clear();
    m_Sprites.clear();
    m_FrameKeepAlive.clear();
}

void AssetManager::EndFrameKeepAlive() {
    m_FrameKeepAlive.clear();
}

std::shared_ptr<Graphics::Shader> AssetManager::LoadShader(
    const std::string& path, const RHI::VertexLayout& overrideLayout)
{
    auto it = m_Shaders.find(path);
    if (it != m_Shaders.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    // Данные шейдера нужны и hot-reload'у (sourcePath/deps). Bytes идут через
    // ReadAssetBytes - поддержка VFS .fres mount'ов.
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadShader: cannot read " + path).c_str());
        return nullptr;
    }
    IO::ShaderData data;
    std::string    error;
    if (!IO::ReadShaderData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_ERROR(("AssetManager::LoadShader: " + path + ": " + error).c_str());
        return nullptr;
    }
    auto shader = Graphics::Shader::Create(data, overrideLayout);
    if (!shader) {
        FIRE2D_WARN(("AssetManager::LoadShader failed: " + path).c_str());
        return nullptr;
    }
    m_Shaders[path] = shader;
    m_FrameKeepAlive.push_back(shader);
    if (m_HotReloadEnabled) TrackShaderForHotReload(path, shader, data);
    return shader;
}

// =========================================================================
// Hot-reload
// =========================================================================

void AssetManager::EnableShaderHotReload(bool enabled) {
    m_HotReloadEnabled = enabled;
    if (!enabled) m_HotReloadList.clear();
}

std::string AssetManager::FindShadercExecutable() {
    if (m_ShadercSearched) return m_ShadercPath;
    m_ShadercSearched = true;

    auto tryPath = [](const fs::path& p) -> std::string {
        std::error_code ec;
        if (fs::exists(p, ec)) return p.string();
        return {};
    };

    // 1. env var
    if (const char* env = std::getenv("FIRE2D_SHADERC")) {
        auto p = tryPath(env);
        if (!p.empty()) { m_ShadercPath = p; return p; }
    }

    // 2/3. рядом с running executable
#if defined(_WIN32)
    char buf[1024]{};
    DWORD n = GetModuleFileNameA(nullptr, buf, sizeof(buf));
    if (n > 0) {
        fs::path exeDir = fs::path(std::string(buf, n)).parent_path();
        for (const auto& rel : { "Fire2DShaderc.exe",
                                  "tools/Fire2DShaderc.exe",
                                  "../tools/Fire2DShaderc.exe",
                                  "../tools/Fire2DShaderc.exe" }) {
            auto p = tryPath(exeDir / rel);
            if (!p.empty()) { m_ShadercPath = p; return p; }
        }
    }
#endif

    return {};
}

void AssetManager::TrackShaderForHotReload(
    const std::string& binPath,
    const std::shared_ptr<Graphics::Shader>& shader,
    const IO::ShaderData& asset)
{
    if (asset.sourcePath.empty()) return;          // no metadata, can't watch
    std::error_code ec;
    if (!fs::exists(asset.sourcePath, ec)) return; // shipped build - no source

    WatchedShader w;
    w.binPath    = binPath;
    w.shader     = shader;
    w.sourcePath = asset.sourcePath;
    w.watchPaths.push_back(asset.sourcePath);
    for (const auto& d : asset.hotReloadDeps) {
        if (fs::exists(d, ec)) w.watchPaths.push_back(d);
    }
    w.lastWriteTimes.reserve(w.watchPaths.size());
    for (const auto& p : w.watchPaths) {
        w.lastWriteTimes.push_back(fs::last_write_time(p, ec));
    }
    m_HotReloadList.push_back(std::move(w));
}

bool AssetManager::TryHotReload(WatchedShader& w) {
    // 1. Найти shaderc.
    const std::string shaderc = FindShadercExecutable();
    if (shaderc.empty()) {
        if (!m_ShadercMissingLogged) {
            FIRE2D_WARN("Hot-reload: Fire2DShaderc executable not found (set "
                        "FIRE2D_SHADERC env or place next to .exe). Disabling.");
            m_ShadercMissingLogged = true;
        }
        return false;
    }
    // 2. Запустить subprocess: shaderc --emit-bin <source> -o <binPath>
    // Используем std::system - простой кросс-платформенный путь. На Windows
    // обворачиваем в дополнительные кавычки чтобы пробелы в путях не ломали.
    std::string cmd;
#if defined(_WIN32)
    cmd = "\"\"" + shaderc + "\" --emit-bin \"" + w.sourcePath +
          "\" -o \"" + w.binPath + "\"\"";
#else
    cmd = "'" + shaderc + "' --emit-bin '" + w.sourcePath +
          "' -o '" + w.binPath + "'";
#endif
    const int rc = std::system(cmd.c_str());
    if (rc != 0) {
        FIRE2D_WARN(("Hot-reload: shaderc failed (rc=" + std::to_string(rc) +
                     ") for " + w.sourcePath).c_str());
        return false;
    }
    // 3. Прочитать новый .fgs (с диска - пак держит старый) и вызвать
    //    Shader::ReloadPipelines.
    std::vector<uint8_t> bytes;
    {
        std::ifstream f(w.binPath, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    IO::ShaderData fresh;
    std::string    error;
    if (!IO::ReadShaderData(bytes.data(), bytes.size(), fresh, &error)) {
        FIRE2D_WARN(("Hot-reload: failed to read new " + w.binPath + ": " + error).c_str());
        return false;
    }
    const IO::ShaderData* newAsset = &fresh;
    auto sh = w.shader.lock();
    if (!sh) return false;            // Shader был отпущен - больше не нужен
    if (!sh->ReloadPipelines(*newAsset)) {
        FIRE2D_WARN(("Hot-reload: ReloadPipelines failed for " + w.binPath).c_str());
        return false;
    }
    // 4. Обновить трекинг (deps могут поменяться если редактирование изменило
    // includes). Перепрописываем watchPaths.
    w.watchPaths.clear();
    w.watchPaths.push_back(newAsset->sourcePath);
    std::error_code ec;
    for (const auto& d : newAsset->hotReloadDeps) {
        if (fs::exists(d, ec)) w.watchPaths.push_back(d);
    }
    w.lastWriteTimes.clear();
    for (const auto& p : w.watchPaths) {
        w.lastWriteTimes.push_back(fs::last_write_time(p, ec));
    }
    FIRE2D_INFO(("Hot-reload: " + w.binPath + " reloaded").c_str());
    return true;
}

void AssetManager::TickHotReload() {
    if (!m_HotReloadEnabled || m_HotReloadList.empty()) return;

    // Дросселим до ~2 проверок в секунду - не нужно стат'ить файлы каждый кадр.
    using clk = std::chrono::steady_clock;
    static auto s_last = clk::now() - std::chrono::seconds(10);
    if (clk::now() - s_last < std::chrono::milliseconds(500)) return;
    s_last = clk::now();

    std::error_code ec;
    for (auto& w : m_HotReloadList) {
        // Удаляем shader'ы, на которые уже никто не ссылается (lazy cleanup
        // в начале каждого тика).
        if (w.shader.expired()) continue;

        bool changed = false;
        for (size_t i = 0; i < w.watchPaths.size(); ++i) {
            const auto cur = fs::last_write_time(w.watchPaths[i], ec);
            if (ec) continue;
            if (cur != w.lastWriteTimes[i]) { changed = true; break; }
        }
        if (changed) TryHotReload(w);
    }
    // Удаляем expired entries чтобы list не рос.
    m_HotReloadList.erase(
        std::remove_if(m_HotReloadList.begin(), m_HotReloadList.end(),
                       [](const WatchedShader& w) { return w.shader.expired(); }),
        m_HotReloadList.end());
}

std::shared_ptr<AudioClip> AssetManager::LoadAudioClip(const std::string& path) {
    auto it = m_AudioClips.find(path);
    if (it != m_AudioClips.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadAudioClip: cannot read " + path).c_str());
        return nullptr;
    }
    // Запечённый звук (поток без копии) или исходник (dev).
    IO::AudioClipData data;
    std::string       error;
    if (!IO::ReadAudioClipOrSource(std::move(bytes), data, &error)) {
        FIRE2D_WARN("AssetManager::LoadAudioClip: " + path + ": " + error);
        return nullptr;
    }
    const uint32_t sr = Audio::Current() ? Audio::Current()->SampleRate() : 0;
    auto clip = AudioClip::Create(std::move(data), sr);
    if (!clip) {
        FIRE2D_WARN(("AssetManager::LoadAudioClip: cannot create " + path).c_str());
        return nullptr;
    }
    m_AudioClips[path] = clip;
    m_FrameKeepAlive.push_back(clip);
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
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadSoundFont: cannot read " + path).c_str());
        return nullptr;
    }
    auto sf = SoundFont::FromMemory(bytes.data(), bytes.size(),
                                     Audio::Current()->SampleRate());
    if (!sf) return nullptr;
    m_SoundFonts[path] = sf;
    m_FrameKeepAlive.push_back(sf);
    return sf;
}

namespace {

// Путь текстуры из данных атласа / спрайта: импортёр пишет stem без "fres://".
std::string BundledTextureUri(const std::string& texturePath) {
    return texturePath.rfind("fres://", 0) == 0 ? texturePath : "fres://" + texturePath;
}

} // namespace

std::shared_ptr<Graphics::SpriteAtlas> AssetManager::LoadSpriteAtlas(const std::string& path) {
    auto it = m_SpriteAtlases.find(path);
    if (it != m_SpriteAtlases.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadSpriteAtlas: cannot read " + path).c_str());
        return nullptr;
    }
    IO::SpriteAtlasData data;
    std::string         error;
    if (!IO::ReadSpriteAtlasData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_ERROR(("AssetManager::LoadSpriteAtlas: " + path + ": " + error).c_str());
        return nullptr;
    }
    return LoadSpriteAtlas(path, data);
}

std::shared_ptr<Graphics::SpriteAtlas> AssetManager::LoadSpriteAtlas(const std::string& path,
                                                                     const IO::SpriteAtlasData& data) {
    const std::string textureUri = BundledTextureUri(data.texturePath);
    auto tex = LoadTexture(textureUri);
    if (!tex) {
        FIRE2D_ERROR(("AssetManager::LoadSpriteAtlas: cannot load atlas texture " + textureUri +
                      " (from " + path + ")").c_str());
        return nullptr;
    }
    auto atlas = Graphics::SpriteAtlas::Create(data, std::move(tex));
    if (!atlas) return nullptr;
    // Через CacheSpriteAtlas - single source of truth для auto-register.
    CacheSpriteAtlas(path, atlas);
    return atlas;
}

const Graphics::AtlasSprite* AssetManager::LoadSprite(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadSprite: cannot read " + path).c_str());
        return nullptr;
    }
    IO::SpriteData data;
    std::string    error;
    if (!IO::ReadSpriteData(bytes.data(), bytes.size(), data, &error)) {
        FIRE2D_WARN(("AssetManager::LoadSprite: " + path + ": " + error).c_str());
        return nullptr;
    }
    return LoadSprite(path, data);
}

const Graphics::AtlasSprite* AssetManager::LoadSprite(const std::string& path, const IO::SpriteData& data) {
    const std::string textureUri = BundledTextureUri(data.texturePath);
    auto tex = LoadTexture(textureUri);
    if (!tex) {
        FIRE2D_WARN(("AssetManager::LoadSprite: cannot load texture " + textureUri +
                     " (from " + path + ")").c_str());
        return nullptr;
    }

    Graphics::AtlasSprite s;
    s.texture   = tex;
    s.uvRect    = { 0.0f, 0.0f, 1.0f, 1.0f };   // whole texture
    s.pixelSize = { float(data.width), float(data.height) };
    s.pivot     = data.pivot;
    RegisterSprite(data.name, s);
    return GetSprite(data.name);
}

void AssetManager::RegisterSprite(const std::string& name, const Graphics::AtlasSprite& sprite) {
    auto it = m_Sprites.find(name);
    if (it != m_Sprites.end()) {
        // Re-register тем же sprite'ом (повторный preload, или Cache из
        // двух разных мест) - silent, не спамим warning'ом.
        const auto& cur = it->second;
        if (cur.texture == sprite.texture &&
            cur.uvRect.x == sprite.uvRect.x && cur.uvRect.y == sprite.uvRect.y &&
            cur.uvRect.width == sprite.uvRect.width &&
            cur.uvRect.height == sprite.uvRect.height) {
            return;
        }
        FIRE2D_WARN(("AssetManager: duplicate sprite name '" + name +
                     "' - last-win override").c_str());
    }
    m_Sprites[name] = sprite;
}

const Graphics::AtlasSprite* AssetManager::GetSprite(std::string_view name) const {
    auto it = m_Sprites.find(std::string(name));
    return it != m_Sprites.end() ? &it->second : nullptr;
}

std::shared_ptr<Graphics::Font> AssetManager::LoadFont(const std::string& path,
                                                       float pixelSize) {
    const std::string key = path + "@" + std::to_string((int)pixelSize);
    auto it = m_Fonts.find(key);
    if (it != m_Fonts.end()) {
        if (auto existing = it->second.lock()) return existing;
    }
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(path, bytes)) {
        FIRE2D_WARN(("AssetManager::LoadFont: cannot read " + path).c_str());
        return nullptr;
    }
    IO::FontData data;
    std::string  error;
    if (!IO::ReadFontData(std::move(bytes), data, &error)) {
        FIRE2D_ERROR(("AssetManager::LoadFont: " + path + ": " + error).c_str());
        return nullptr;
    }
    auto font = Graphics::Font::Create(data);
    if (!font) return nullptr;
    if (!BindFontAtlases(*font, path)) return nullptr;
    m_Fonts[key] = font;
    m_FrameKeepAlive.push_back(font);
    return font;
}

bool AssetManager::BindFontAtlases(Graphics::Font& font, const std::string& fontPath) {
    for (std::size_t i = 0; i < font.AtlasCount(); ++i) {
        const std::string uri = ResolveRelativeUri(fontPath, font.AtlasReference(i));
        auto atlas = LoadSpriteAtlas(uri);
        if (!atlas) {
            FIRE2D_ERROR(("AssetManager::LoadFont: font " + fontPath + " takes glyphs from atlas " + uri +
                          " - is the .spriteatlas packed next to the font?").c_str());
            return false;
        }
        if (!font.BindAtlas(i, std::move(atlas))) return false;
    }
    return true;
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
        return factory(); // fallback - просто создадим без кэша
    }
    return s_Current->GetOrCreateTexture(key, factory);
}

std::shared_ptr<Graphics::Shader> LoadShader(
    const std::string& path, const RHI::VertexLayout& overrideLayout)
{
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadShader: no current AssetManager"); return nullptr; }
    return s_Current->LoadShader(path, overrideLayout);
}

std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadAudioClip: no current AssetManager"); return nullptr; }
    return s_Current->LoadAudioClip(path);
}

std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadSoundFont: no current AssetManager"); return nullptr; }
    return s_Current->LoadSoundFont(path);
}

std::shared_ptr<Graphics::Font> LoadFont(const std::string& path, float pixelSize) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadFont: no current AssetManager"); return nullptr; }
    return s_Current->LoadFont(path, pixelSize);
}

std::shared_ptr<Graphics::SpriteAtlas> LoadSpriteAtlas(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadSpriteAtlas: no current AssetManager"); return nullptr; }
    return s_Current->LoadSpriteAtlas(path);
}

const Graphics::AtlasSprite* LoadSprite(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadSprite: no current AssetManager"); return nullptr; }
    return s_Current->LoadSprite(path);
}

std::shared_ptr<Graphics::Mesh> LoadMesh(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadMesh: no current AssetManager"); return nullptr; }
    return s_Current->LoadMesh(path);
}

std::shared_ptr<Graphics::Model> LoadModel(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadModel: no current AssetManager"); return nullptr; }
    return s_Current->LoadModel(path);
}

std::shared_ptr<const IO::Serialization::Json::Value> LoadJson(const std::string& path) {
    if (!s_Current) { FIRE2D_ERROR("Assets::LoadJson: no current AssetManager"); return nullptr; }
    return s_Current->LoadJson(path);
}

const Graphics::AtlasSprite* GetSprite(std::string_view name) {
    if (!s_Current) return nullptr;
    return s_Current->GetSprite(name);
}

bool MountFres(const std::string& fresPath) {
    return IO::FileSystem::Instance().MountFres(fresPath);
}

void UnmountAllFres() {
    IO::FileSystem::Instance().UnmountAll();
}

IO::IMount* MountDirectory(const std::string& dirPath, bool front) {
    return IO::FileSystem::Instance().Mount(
        std::make_unique<IO::DirMount>(std::filesystem::path(dirPath)), front);
}

bool Unmount(IO::IMount* mount) {
    return IO::FileSystem::Instance().Unmount(mount);
}

uint32_t PreloadManifest(const std::string& uri, std::string_view groupFilter) {
    IO::AssetManifest m;
    if (!m.Load(uri)) return 0;
    const auto r = m.Preload(groupFilter);
    FIRE2D_INFO((std::string("PreloadManifest: ") + std::to_string(r.loaded) +
                 " / " + std::to_string(r.total) + " loaded from " + uri).c_str());
    return r.loaded;
}

} // namespace Assets

} // namespace Fire2D
