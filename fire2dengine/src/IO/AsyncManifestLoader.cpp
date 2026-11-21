#include "Fire2D/IO/AsyncManifestLoader.h"
#include "Fire2D/IO/Font/FontSerialization.h"
#include "Fire2D/IO/Mesh/ModelSerialization.h"
#include "Fire2D/IO/Shader/ShaderSerialization.h"
#include "Fire2D/IO/Sprite/SpriteAtlasSerialization.h"
#include "Fire2D/IO/Sprite/SpriteSerialization.h"
#include "Fire2D/IO/Sound/SoundCook.h"
#include "Fire2D/IO/Texture/ImageConversion.h"

#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/SpriteAtlas.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/AssetManifest.h"

#include <algorithm>
#include <string>

namespace Fire2D::IO {

AsyncManifestLoader::AsyncManifestLoader()
    : m_State(std::make_shared<State>())
    , m_Pool(std::make_unique<ThreadPool>()) {}

AsyncManifestLoader::~AsyncManifestLoader() {
    Cancel();
    // m_Pool destructor join'нет worker'ов - state живёт пока есть captured
    // shared_ptr'ы в job'ах.
}

bool AsyncManifestLoader::Begin(const std::string& manifestUri,
                                  std::string_view  groupFilter,
                                  ProgressCallback  onProgress)
{
    AssetManifest m;
    if (!m.Load(manifestUri)) {
        FIRE2D_ERROR(std::string("AsyncManifestLoader::Begin: cannot load ") + manifestUri);
        return false;
    }
    return Begin(m, groupFilter, std::move(onProgress));
}

bool AsyncManifestLoader::Begin(const AssetManifest& manifest,
                                  std::string_view     groupFilter,
                                  ProgressCallback     onProgress)
{
    m_Callback  = std::move(onProgress);
    m_Total     = 0;
    m_Loaded    = 0;
    m_Failed    = 0;
    m_Processed = 0;
    m_DeferredModels.clear();
    m_State->cancelled = false;
    m_State->submitted = 0;
    m_State->workerDone = 0;
    {
        std::lock_guard lk(m_State->mutex);
        std::queue<LoadedItem> empty;
        std::swap(m_State->queue, empty);
    }

    // Собираем relevant entries - фильтр по group, сорт по priority desc.
    std::vector<AssetManifest::Entry> pending;
    pending.reserve(manifest.EntryCount());
    for (const auto& e : manifest.Entries()) {
        if (!groupFilter.empty() && e.group != groupFilter) continue;
        pending.push_back(e);
    }
    std::stable_sort(pending.begin(), pending.end(),
        [](const AssetManifest::Entry& a, const AssetManifest::Entry& b) { return a.priority > b.priority; });

    m_Total = static_cast<uint32_t>(pending.size());

    // Submits decode-job per entry. Worker reads bytes from VFS; для Texture
    // дополнительно делает stb_image / F2DT decode в CPU pixels, для Audio -
    // распаковку клипа в частоту микса (снята здесь, на main).
    auto state = m_State;
    const uint32_t sampleRate = Audio::Current() ? Audio::Current()->SampleRate() : 0;
    for (auto& pe : pending) {
        m_State->submitted.fetch_add(1);
        m_Pool->Submit([state, sampleRate, e = std::move(pe)] () mutable {
            if (state->cancelled.load()) {
                state->workerDone.fetch_add(1);
                return;
            }
            LoadedItem item;
            item.type          = e.type;
            item.path          = std::move(e.path);
            item.fontPixelSize = e.fontPixelSize;
            item.textureOptions = e.textureOptions;

            const bool gotBytes = AssetManager::ReadAssetBytes(item.path, item.rawBytes);
            if (gotBytes) {
                if (e.type == ManifestAssetType::Texture) {
                    // Разбор + распаковка того, что устройство не читает, - здесь;
                    // на главном потоке остаётся только заливка.
                    item.decodeOk = ReadTextureOrImage(std::move(item.rawBytes), item.textureData) &&
                                    Graphics::Texture::PrepareData(item.textureData);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::Model) {
                    // Разбор модели - тоже здесь; на main - буферы и материалы.
                    std::string error;
                    item.decodeOk = ReadModelData(item.rawBytes.data(), item.rawBytes.size(), item.modelData, &error);
                    if (!item.decodeOk) FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::Font) {
                    std::string error;
                    item.decodeOk = ReadFontData(std::move(item.rawBytes), item.fontData, &error);
                    if (!item.decodeOk) FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::Shader) {
                    std::string error;
                    item.decodeOk = ReadShaderData(item.rawBytes.data(), item.rawBytes.size(),
                                                   item.shaderData, &error);
                    if (!item.decodeOk) FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::SpriteAtlas) {
                    std::string error;
                    item.decodeOk = ReadSpriteAtlasData(item.rawBytes.data(), item.rawBytes.size(),
                                                        item.atlasData, &error);
                    if (!item.decodeOk) FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::Sprite) {
                    std::string error;
                    item.decodeOk = ReadSpriteData(item.rawBytes.data(), item.rawBytes.size(),
                                                   item.spriteData, &error);
                    if (!item.decodeOk) FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.rawBytes = {};
                } else if (e.type == ManifestAssetType::Audio) {
                    AudioClipData data;
                    std::string   error;
                    if (ReadAudioClipOrSource(std::move(item.rawBytes), data, &error))
                        item.clip = AudioClip::Create(std::move(data), sampleRate);
                    else
                        FIRE2D_WARN("AsyncManifestLoader: " + item.path + ": " + error);
                    item.decodeOk = item.clip != nullptr;
                    item.rawBytes = {};
                } else {
                    // Raw: байты прочитаны (кэш ОС прогрет) - больше ничего.
                    item.decodeOk = true;
                }
            }

            {
                std::lock_guard lk(state->mutex);
                state->queue.push(std::move(item));
            }
            state->workerDone.fetch_add(1);
        });
    }

    if (m_Callback) m_Callback(ProgressFraction(), {});
    return true;
}

void AsyncManifestLoader::Tick(uint32_t maxItems) {
    uint32_t processed = 0;
    while (processed < maxItems) {
        LoadedItem item;
        {
            std::lock_guard lk(m_State->mutex);
            if (m_State->queue.empty()) break;
            item = std::move(m_State->queue.front());
            m_State->queue.pop();
        }

        // Модель - последней: её внешние текстуры (отдельные записи) должны
        // успеть попасть в кэш, иначе LoadModel грузил бы их сам на main.
        if (item.type == ManifestAssetType::Model) {
            m_DeferredModels.push_back(std::move(item));
            continue;
        }
        ProcessItem(item);
        ++m_Processed;
        ++processed;

        if (m_Callback) m_Callback(ProgressFraction(), item.path);
    }
    // Остальное установлено - модели, по одной за Tick (их буферы тяжёлые).
    if (processed < maxItems && !m_DeferredModels.empty()
        && m_Processed + m_DeferredModels.size() == m_Total) {
        LoadedItem item = std::move(m_DeferredModels.front());
        m_DeferredModels.erase(m_DeferredModels.begin());
        ProcessItem(item);
        ++m_Processed;
        if (m_Callback) m_Callback(ProgressFraction(), item.path);
    }
}

void AsyncManifestLoader::ProcessItem(LoadedItem& item) {
    if (!item.decodeOk) {
        FIRE2D_WARN(std::string("AsyncManifestLoader: failed ") + item.path);
        ++m_Failed;
        return;
    }

    auto* mgr = Assets::Current();
    if (!mgr) {
        FIRE2D_ERROR("AsyncManifestLoader::Tick: no current AssetManager");
        ++m_Failed;
        return;
    }

    bool ok = false;
    switch (item.type) {
        case ManifestAssetType::Texture: {
            auto tex = Graphics::Texture::Create(item.textureData, item.textureOptions);
            if (tex) {
                mgr->CacheTexture(item.path, tex);
                Hold(tex);
                ok = true;
            }
            break;
        }
        case ManifestAssetType::Font: {
            const float pixelSize = item.fontPixelSize > 0 ? item.fontPixelSize : 64.0f;
            auto font = Graphics::Font::Create(item.fontData);
            // Глифы из атласов спрайтов: атласы грузятся тут же (main thread) - текстуры общие.
            if (font && !mgr->BindFontAtlases(*font, item.path))
                font.reset();
            if (font) {
                const std::string key = item.path + "@" + std::to_string((int)pixelSize);
                mgr->CacheFont(key, font);
                Hold(font);
                ok = true;
            }
            break;
        }
        case ManifestAssetType::Audio:
            // Распакован на worker'е - здесь только в кэш.
            mgr->CacheAudioClip(item.path, item.clip);
            Hold(item.clip);
            ok = true;
            break;
        case ManifestAssetType::Shader: {
            // Разобран worker'ом; на main - конвейеры устройства.
            auto shader = Graphics::Shader::Create(item.shaderData);
            if (shader) { mgr->CacheShader(item.path, shader); Hold(shader); ok = true; }
            break;
        }
        case ManifestAssetType::Raw:
            // Raw bytes - нет типизированного cache в AssetManager.
            // Bytes были прочитаны воркером (warmed OS cache) - это и есть
            // value preload'а для Raw entries.
            ok = true;
            break;
        case ManifestAssetType::SpriteAtlas: {
            // Разобран worker'ом; текстура атласа попадёт в кэш, если её запись
            // манифеста уже загружена (иначе грузится здесь).
            auto atlas = mgr->LoadSpriteAtlas(item.path, item.atlasData);
            if (atlas) { Hold(atlas); ok = true; }
            break;
        }
        case ManifestAssetType::Sprite:
            // Разобран worker'ом; на main - текстура и регистрация спрайта.
            ok = mgr->LoadSprite(item.path, item.spriteData) != nullptr;
            break;
        case ManifestAssetType::Model: {
            // Прочитана, распакована и разобрана worker'ом; на main - буферы
            // меша, материалы. Внешние текстуры - из кэша (свои записи манифеста).
            auto model = mgr->LoadModel(item.path, item.modelData);
            Hold(model);
            ok = static_cast<bool>(model);
            break;
        }
        default:
            FIRE2D_WARN(std::string("AsyncManifestLoader: unknown type for ") + item.path);
            break;
    }

    if (ok) ++m_Loaded;
    else    ++m_Failed;
}

bool AsyncManifestLoader::IsDone() const {
    if (m_State->cancelled.load()) return true;
    if (m_Total == 0) return true;
    // Готово когда все workers завершили И всю queue вычерпали через Tick.
    return m_State->workerDone.load() == m_Total && m_Processed == m_Total;
}

float AsyncManifestLoader::ProgressFraction() const {
    if (m_Total == 0) return 1.0f;
    return float(m_Processed) / float(m_Total);
}

uint32_t AsyncManifestLoader::Loaded() const { return m_Loaded; }
uint32_t AsyncManifestLoader::Failed() const { return m_Failed; }
uint32_t AsyncManifestLoader::Total()  const { return m_Total;  }

void AsyncManifestLoader::Cancel() {
    m_State->cancelled = true;
}

} // namespace Fire2D::IO
