#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Graphics/AtlasSprite.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/RayTracing/RayTracingShader.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/SpriteAtlas.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Mesh/ModelData.h"
#include "Fire2D/IO/Shader/ShaderData.h"
#include "Fire2D/IO/Sprite/SpriteAtlasData.h"
#include "Fire2D/IO/Sprite/SpriteData.h"
#include "Fire2D/IO/Serialization/Json/Value.h"
#include "Fire2D/RHI/VertexTypes.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace Fire2D {

namespace IO { class IMount; struct MaterialData; }
namespace Graphics { class Material; }

// AssetManager - кэш ассетов с weak-ссылками.
//
// Логика: пользователи получают shared_ptr<Texture>. Менеджер хранит weak_ptr
// по ключу. Повторный запрос с тем же ключом вернёт ту же текстуру, если
// она ещё жива. Когда последний shared_ptr исчезает - ассет выгружается
// автоматически (weak_ptr протухает; UnloadUnused() удалит запись).
//
// Для удержания "навсегда" - просто держи shared_ptr где-то (например в
// GameObject-компоненте). Никаких ref-count-ов вручную считать не надо.
class FIRE2D_EXPORT AssetManager {
public:
    // --- Текстуры из файла ----------------------------------------------------
    // Ключ кэша - сам path. Одинаковые пути с разными opts возвращают ТУ ЖЕ
    // текстуру (первые opts «выигрывают»). Если нужно раздельно - используй
    // GetOrCreateTexture с разными ключами.
    std::shared_ptr<Graphics::Texture> LoadTexture(
        const std::string& path,
        const Graphics::TextureOptions& opts = Graphics::TextureOptions{});

    // --- Процедурные текстуры -------------------------------------------------
    // Ключ задаёт пользователь; factory вызывается только при промахе кэша.
    // Пример:
    //   auto tex = Assets::GetOrCreateTexture("circle_yellow",
    //       []{ return MakeCircle({1,.9f,.2f,1}); });
    std::shared_ptr<Graphics::Texture> GetOrCreateTexture(
        const std::string& key,
        const std::function<std::shared_ptr<Graphics::Texture>()>& factory);

    // Удалить конкретный ключ из кэша. Если на него ещё держат shared_ptr -
    // текстура останется жива, но следующий Load/GetOrCreate создаст новую.
    void Unload(const std::string& key);

    // Удалить все протухшие weak-записи (ассеты, которые никто не держит).
    // Полезно после смены сцены, если хочешь сжать таблицу.
    void UnloadUnused();

    // Очистить всю таблицу (не влияет на живущие shared_ptr у пользователей).
    void Clear();

    // ---- Frame keep-alive --------------------------------------------------
    // AssetManager держит weak_ptr - если caller не сохранил shared_ptr,
    // asset выгружается сразу. Это ловушка: два LoadX в одном кадре с одним
    // ключом, между которыми shared_ptr "потерян", приводят к re-load'у с
    // потенциально другими options (filter/sRGB/mips). Поэтому каждый LoadX
    // / CacheX дополнительно кладёт strong-ref в m_FrameKeepAlive - список,
    // который Application::Frame() очищает в начале каждого нового кадра.
    // Эффект: всё загруженное в кадре N живо как минимум до начала кадра N+1;
    // у caller'а full frame чтобы сохранить shared_ptr куда-то постоянно
    // (component, scene member, etc).
    //
    // Вызывается Application::Frame() автоматически. Game-code обычно не
    // трогает.
    void EndFrameKeepAlive();

    // --- Hot-reload шейдеров ---------------------------------------------
    // Включить отслеживание изменений .shader и .hlsli файлов. Когда любой
    // tracked файл изменился, AssetManager вызывает Fire2DShaderc.exe для
    // пересборки .fgs и применяет новый Shader::ReloadPipelines.
    //
    // Дефолтный путь к shaderc:
    //   1. env FIRE2D_SHADERC
    //   2. рядом с running executable
    //   3. ./tools/Fire2DShaderc.exe
    //   4. если не найден - silently no-op (логируется один раз)
    void EnableShaderHotReload(bool enabled);
    bool IsShaderHotReloadEnabled() const { return m_HotReloadEnabled; }

    // Вызывается Application::Frame() каждый кадр (или реже - внутренне
    // дросселится до ~2 проверок в секунду).
    void TickHotReload();

    // --- Шейдеры -------------------------------------------------------------
    // Загружает .fgs, парсит и собирает RHI-pipeline. Ключ кэша - path.
    // Vertex layout по умолчанию берётся из reflection (записан packager'ом).
    // Передавай override только если нужно non-default packing.
    std::shared_ptr<Graphics::Shader> LoadShader(
        const std::string&       path,
        const RHI::VertexLayout&  overrideLayout = {});

    // Шейдер трассировки лучей (.frt - Fire2DShaderc из .raytrace). URI без
    // расширения ("fres://RayTraced"). Кэш по path. Без поддержки трассировки
    // ассет всё равно грузится (IsSupported() == false, Dispatch - no-op).
    std::shared_ptr<Graphics::RayTracingShader> LoadRayTracingShader(const std::string& path);

    // --- Audio ---------------------------------------------------------------
    // .fsnd (запечённый Fire2DSoundc; URI без расширения - "fres://Sfx/Laser")
    // либо исходный wav/ogg/mp3/flac (dev). Способ загрузки - из .fsnd:
    // DecompressOnLoad распаковывается в частоту AudioEngine'а, сжатые
    // (CompressedInMemory/Streaming - музыка) держат .fsnd и декодируются
    // голосами. Кэш по path: один клип - сколько угодно голосов.
    std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path);

    // SoundFont (.sf2) - sampleRate берётся из текущего AudioEngine через
    // Audio::Current(), поэтому Init движка должен быть до загрузки.
    std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path);

    // --- Fonts ---------------------------------------------------------------
    // Запечённый .fnt (Fire2DFontc). Шрифт с глифами из атласов спрайтов заодно
    // грузит эти атласы (пути из шрифта - от его папки) и рисуется их
    // текстурами; нет атласа - nullptr + ошибка в логе. Кэш-ключ = path + "@" + pixelSize.
    std::shared_ptr<Graphics::Font> LoadFont(const std::string& path,
                                              float pixelSize = 64.0f);
    // Загрузить и привязать атласы спрайтов шрифта из fontPath (LoadFont и
    // preload манифеста делают это сами). false (+ лог) - атлас не найден /
    // не того размера.
    bool BindFontAtlases(Graphics::Font& font, const std::string& fontPath);

    // --- Sprite atlases ------------------------------------------------------
    // Грузит запечённый атлас через VFS и его текстуру (LoadTexture по пути из
    // данных атласа, "fres://" добавляется). После - GetSprite(name) даёт
    // AtlasSprite в O(1).
    //
    // ВАЖНО: после успешной загрузки все sprite'ы атласа авто-регистрируются
    // в global sprite registry. Дальше `GetSprite("name")` даёт sprite без
    // знания, в каком атласе он лежит (Unity-style). Имена унифицированы
    // globally - дубликаты выдают warning и перезаписываются last-win.
    std::shared_ptr<Graphics::SpriteAtlas> LoadSpriteAtlas(const std::string& path);
    // Из уже прочитанных данных (async preload: разбор на worker'е) - текстура,
    // атлас, кэш по path.
    std::shared_ptr<Graphics::SpriteAtlas> LoadSpriteAtlas(const std::string& path,
                                                           const IO::SpriteAtlasData& data);

    // --- Standalone sprite -------------------------------------------------
    // Загружает .sprite или .fspr и регистрирует сериализуемый Sprite в global registry.
    std::shared_ptr<Sprite> LoadSpriteAsset(const std::string& path);
    std::shared_ptr<Sprite> LoadSpriteAsset(const std::string& path, const IO::SpriteData& data);
    const Graphics::AtlasSprite* LoadSprite(const std::string& path);
    const Graphics::AtlasSprite* LoadSprite(const std::string& path, const IO::SpriteData& data);

    // Lookup в global sprite registry. shared_ptr сохраняет ассет живым в сцене.
    std::shared_ptr<Sprite> GetSpriteAsset(std::string_view name) const;
    const Graphics::AtlasSprite* GetSprite(std::string_view name) const;
    std::optional<std::string> FindSpriteKey(const std::shared_ptr<Sprite>& sprite) const;

    // 3D-геометрия запечённой модели (Fire2DMeshc: glTF/GLB, FBX, OBJ) - только
    // меш (VertexLit + сабмеши + bounds), материалы ставит вызывающий.
    std::shared_ptr<Graphics::Mesh> LoadMesh(const std::string& path);
    void CacheMesh(const std::string& key, const std::shared_ptr<Graphics::Mesh>& mesh);
    void UnregisterMesh(const std::string& key, const Graphics::Mesh* expected);

    // Модель целиком: меш (общий с LoadMesh по тому же пути) + материалы
    // SimpleLit по описанию из файла + их текстуры. Встроенные в модель
    // картинки декодируются (sRGB под linear-пайплайном); внешние берутся
    // через LoadTexture по пути относительно модели ("fres://Models/Ship" +
    // "Tex/hull.png" -> "fres://Models/Tex/hull", затем ".../hull.png").
    std::shared_ptr<Graphics::Model> LoadModel(const std::string& path);
    // То же из уже разобранных данных (async preload: чтение, распаковка и
    // разбор - на worker'е, здесь - буферы и материалы); кэш - под path.
    std::shared_ptr<Graphics::Model> LoadModel(const std::string& path, const IO::ModelData& data);

    // JSON-ассет (.json в .fres - упакован как есть, или файл на диске). Разбор
    // JSONC (комментарии, висячие запятые) - конфиги пишут руками. Кэш по path:
    // один документ на всех, кто его держит (только чтение). Ошибка разбора -
    // nullptr + warning с файлом, строкой и столбцом.
    std::shared_ptr<const IO::Serialization::Json::Value> LoadJson(const std::string& path);

    // Ручная регистрация sprite (редко нужно - атлас делает это сам).
    void RegisterSprite(const std::string& name, const Graphics::AtlasSprite& sprite);
    // Importers can bind multiple keys to one sprite without copying the object.
    void RegisterSpriteAsset(const std::string& name, std::shared_ptr<Sprite> sprite);
    void UnregisterSpriteAsset(const std::string& key, const Sprite* expected);

    std::size_t CachedCount() const {
        return m_Textures.size() + m_AudioClips.size() + m_SoundFonts.size()
             + m_Shaders.size()  + m_Fonts.size()      + m_SpriteAtlases.size()
             + m_Meshes.size()   + m_Models.size()      + m_Json.size()
             + m_RayTracingShaders.size() + m_Materials.size();
    }

    // Низкоуровневая чтение байт ассета. Пробует FileSystem (VFS - .fres
    // mounts), при промахе fallback на std::ifstream(path) - так dev
    // workflow без .fres продолжает работать. Возвращает false если ассет
    // не найден ни через VFS, ни на диске.
    static bool ReadAssetBytes(const std::string& uriOrPath,
                                std::vector<uint8_t>& out);

    // Cache-install: положить уже-готовый shared_ptr в кэш под ключом
    // (обходя disk read и decode). Используется AsyncManifestLoader'ом -
    // worker thread читает bytes + decode'ит → main thread upload через
    // Texture::Create → install в кэш. Дальше Assets::LoadX по тому же
    // ключу возвращает из кэша мгновенно.
    void CacheTexture    (const std::string& key, std::shared_ptr<Graphics::Texture>);
    void CacheFont       (const std::string& key, std::shared_ptr<Graphics::Font>);
    void CacheAudioClip  (const std::string& key, std::shared_ptr<AudioClip>);
    std::shared_ptr<Graphics::Material> LoadMaterial(const std::string& key);
    std::shared_ptr<Graphics::Material> CreateMaterial(const IO::MaterialData& data, std::string& error);
    std::shared_ptr<Graphics::Material> GetCachedMaterial(const std::string& key) const;
    void CacheMaterial(const std::string& key, const std::shared_ptr<Graphics::Material>& material);
    void UnregisterMaterial(const std::string& key, const Graphics::Material* expected);
    void CacheShader     (const std::string& key, std::shared_ptr<Graphics::Shader>);
    std::shared_ptr<Graphics::Shader> GetCachedShader(const std::string& key) const;
    void UnregisterShader(const std::string& key, const Graphics::Shader* expected);
    void CacheSpriteAtlas(const std::string& key, std::shared_ptr<Graphics::SpriteAtlas>);

    template <class T>
    std::optional<std::string> FindAssetKey(const std::shared_ptr<T>& asset) const {
        if (!asset) return std::nullopt;
        if constexpr (std::is_same_v<T, Graphics::Texture>) return FindAssetKeyImpl(m_Textures, asset);
        else if constexpr (std::is_same_v<T, Sprite>) return FindSpriteKey(asset);
        else if constexpr (std::is_same_v<T, Graphics::Material>) return FindAssetKeyImpl(m_Materials, asset);
        else if constexpr (std::is_same_v<T, Graphics::Shader>) return FindShaderKey(asset);
        else if constexpr (std::is_same_v<T, Graphics::RayTracingShader>) return FindAssetKeyImpl(m_RayTracingShaders, asset);
        else if constexpr (std::is_same_v<T, AudioClip>) return FindAssetKeyImpl(m_AudioClips, asset);
        else if constexpr (std::is_same_v<T, SoundFont>) return FindAssetKeyImpl(m_SoundFonts, asset);
        else if constexpr (std::is_same_v<T, Graphics::Font>) return FindAssetKeyImpl(m_Fonts, asset);
        else if constexpr (std::is_same_v<T, Graphics::SpriteAtlas>) return FindAssetKeyImpl(m_SpriteAtlases, asset);
        else if constexpr (std::is_same_v<T, Graphics::Mesh>) return FindAssetKeyImpl(m_Meshes, asset);
        else if constexpr (std::is_same_v<T, Graphics::Model>) return FindAssetKeyImpl(m_Models, asset);
        else if constexpr (std::is_same_v<T, const IO::Serialization::Json::Value>) return FindAssetKeyImpl(m_Json, asset);
        else return std::nullopt;
    }

private:
    std::unordered_map<std::string, std::weak_ptr<Graphics::Texture>>     m_Textures;
    std::unordered_map<std::string, std::weak_ptr<Graphics::Material>>    m_Materials;
    std::unordered_map<std::string, std::weak_ptr<Graphics::Shader>>      m_Shaders;
    std::unordered_map<std::string, std::weak_ptr<Graphics::RayTracingShader>> m_RayTracingShaders;
    std::unordered_map<std::string, std::weak_ptr<AudioClip>>             m_AudioClips;
    std::unordered_map<std::string, std::weak_ptr<SoundFont>>             m_SoundFonts;
    std::unordered_map<std::string, std::weak_ptr<Graphics::Font>>        m_Fonts;
    std::unordered_map<std::string, std::weak_ptr<Graphics::SpriteAtlas>> m_SpriteAtlases;
    std::unordered_map<std::string, std::weak_ptr<Graphics::Mesh>>        m_Meshes;
    std::unordered_map<std::string, std::weak_ptr<Graphics::Model>>       m_Models;
    std::unordered_map<std::string, std::weak_ptr<const IO::Serialization::Json::Value>> m_Json;

    // Global sprite registry. Алиасы имён ссылаются на один shared_ptr<Sprite>.
    std::unordered_map<std::string, std::shared_ptr<Sprite>>                  m_Sprites;
    std::unordered_map<std::string, std::shared_ptr<Sprite>>                  m_SpriteAssets;

    // Strong-refs на ассеты, загруженные в текущем кадре. Очищается раз в
    // кадр в EndFrameKeepAlive. Защищает от weak-cache trap (см. EndFrameKeepAlive).
    std::vector<std::shared_ptr<void>>                                    m_FrameKeepAlive;

    // ---- Hot-reload state ----
    struct WatchedShader {
        std::string                                  binPath;       // ключ кэша
        std::weak_ptr<Graphics::Shader>              shader;
        std::string                                  sourcePath;    // .shader на диске
        std::vector<std::string>                     watchPaths;    // sourcePath + .hlsli deps
        std::vector<std::filesystem::file_time_type> lastWriteTimes;
    };
    std::vector<WatchedShader>            m_HotReloadList;
    bool                                  m_HotReloadEnabled  = false;
    std::filesystem::file_time_type       m_LastReloadCheck{};
    std::string                           m_ShadercPath;             // cached
    bool                                  m_ShadercSearched   = false;
    bool                                  m_ShadercMissingLogged = false;

    // Helpers

    template <class T>
    static std::optional<std::string> FindAssetKeyImpl(
        const std::unordered_map<std::string, std::weak_ptr<T>>& cache,
        const std::shared_ptr<T>& asset) {
        std::optional<std::string> result;
        for (const auto& [key, weak] : cache) {
            if (weak.lock() != asset) continue;
            if (!result || key < *result) result = key;
        }
        return result;
    }

    std::shared_ptr<Graphics::Texture> LoadTextureImpl(const std::string& path,
                                                       const Graphics::TextureOptions& opts,
                                                       bool warnIfMissing);
    std::optional<std::string> FindShaderKey(const std::shared_ptr<Graphics::Shader>& shader) const;
    std::string FindShadercExecutable();
    bool        TryHotReload(WatchedShader& w);
    void        TrackShaderForHotReload(const std::string& binPath,
                                          const std::shared_ptr<Graphics::Shader>& shader,
                                          const IO::ShaderData& data);
};

// --- Глобальный доступ (current asset manager) ------------------------------
// Application регистрирует свой AssetManager как "текущий" при создании.
// Это даёт свободный доступ из любого места кода, не таская указатель через
// цепочки вызовов. Аналог Graphics::MainCamera().
namespace Assets {

FIRE2D_EXPORT AssetManager* Current();
FIRE2D_EXPORT void           SetCurrent(AssetManager* mgr);

FIRE2D_EXPORT std::shared_ptr<Graphics::Texture> LoadTexture(
    const std::string& path,
    const Graphics::TextureOptions& opts = Graphics::TextureOptions{});

FIRE2D_EXPORT std::shared_ptr<Graphics::Texture> GetOrCreateTexture(
    const std::string& key,
    const std::function<std::shared_ptr<Graphics::Texture>()>& factory);

FIRE2D_EXPORT std::shared_ptr<Graphics::Material> LoadMaterial(const std::string& path);
FIRE2D_EXPORT std::shared_ptr<Graphics::Shader> LoadShader(
    const std::string&       path,
    const RHI::VertexLayout&  overrideLayout = {});

FIRE2D_EXPORT std::shared_ptr<Graphics::RayTracingShader> LoadRayTracingShader(const std::string& path);

FIRE2D_EXPORT std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path);
FIRE2D_EXPORT std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path);

FIRE2D_EXPORT std::shared_ptr<Graphics::Font> LoadFont(const std::string& path,
                                                       float pixelSize = 64.0f);

FIRE2D_EXPORT std::shared_ptr<Graphics::SpriteAtlas> LoadSpriteAtlas(
    const std::string& path);

// Standalone sprite (.sprite или .fspr) - см. AssetManager::LoadSpriteAsset.
FIRE2D_EXPORT std::shared_ptr<Sprite> LoadSpriteAsset(const std::string& path);
FIRE2D_EXPORT const Graphics::AtlasSprite* LoadSprite(const std::string& path);

// 3D-модели (.fmesh) - см. AssetManager::LoadMesh / LoadModel.
FIRE2D_EXPORT std::shared_ptr<Graphics::Mesh>  LoadMesh (const std::string& path);
FIRE2D_EXPORT std::shared_ptr<Graphics::Model> LoadModel(const std::string& path);

// JSON-ассет (JSONC) - см. AssetManager::LoadJson.
FIRE2D_EXPORT std::shared_ptr<const IO::Serialization::Json::Value> LoadJson(const std::string& path);

// Global sprite lookup. Sprite автоматически попадает в registry при загрузке
// его атласа через LoadSpriteAtlas (или PreloadManifest со spriteatlas entry).
// nullptr если не найден.
//
// Имена: КАНОНИЧЕСКОЕ - "<atlas>/<sprite>" (напр. "blue_blob/idle",
// "buddy/buddy_idle_01"), где <atlas> - stem ключа LoadSpriteAtlas. Короткое
// имя ("idle") - legacy-алиас первого загрузившего атласа: у разных существ
// бывают одинаковые стемы, поэтому в game-коде лучше звать полное имя.
FIRE2D_EXPORT std::shared_ptr<Sprite> GetSpriteAsset(std::string_view name);
FIRE2D_EXPORT const Graphics::AtlasSprite* GetSprite(std::string_view name);

// --- VFS / .fres bundles ----------------------------------------------------
// Подмонтировать .fres (типично делается в Application::OnInit, до первого
// Assets::LoadX). Возвращает false если файл не существует или формат битый.
// Mount'ы ищутся в порядке добавления.
FIRE2D_EXPORT bool MountFres(const std::string& fresPath);
FIRE2D_EXPORT void UnmountAllFres();

// Подмонтировать папку на диске (IO::DirMount): "fres://<path>" →
// <dirPath>/<path>, ключи cooked-ассетов без расширения находят и сырые .png.
// front = true - поверх уже смонтированных паков (dev-overlay: свежий экспорт
// без пересборки .fres). Возвращает ключ для Unmount; кэш AssetManager не
// сбрасывается - уже загруженные (живые) ассеты остаются прежними.
FIRE2D_EXPORT IO::IMount* MountDirectory(const std::string& dirPath, bool front = false);

// Снять mount, полученный из MountDirectory. false - такого нет.
FIRE2D_EXPORT bool Unmount(IO::IMount* mount);

// --- Manifest preload -------------------------------------------------------
// Загружает все ассеты из .manifest blob'а в AssetManager-кэш. Удобный
// shortcut вокруг IO::AssetManifest::Load + Preload (список в коде - сам
// AssetManifest::Preload или IO::AsyncManifestLoader).
// uri - путь к manifest blob'у (например "fres://main_scene").
// groupFilter - пустой = все entries; иначе только указанная группа.
// Возвращает кол-во успешно загруженных ассетов; 0 = либо манифест не
// загрузился, либо все entries упали (детали в логе).
FIRE2D_EXPORT uint32_t PreloadManifest(const std::string& uri,
                                        std::string_view groupFilter = {});

} // namespace Assets

} // namespace Fire2D
