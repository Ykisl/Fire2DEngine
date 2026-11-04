#include "Fire2D/IO/AsyncManifestLoader.h"

#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/SpriteAtlas.h"
#include "Fire2D/Graphics/Text/Font.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/ManifestLoader.h"
#include "Fire2D/Shading/ShaderAsset.h"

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
    m_Callback  = std::move(onProgress);
    m_Total     = 0;
    m_Loaded    = 0;
    m_Failed    = 0;
    m_Processed = 0;
    m_State->cancelled = false;
    m_State->submitted = 0;
    m_State->workerDone = 0;
    {
        std::lock_guard lk(m_State->mutex);
        std::queue<LoadedItem> empty;
        std::swap(m_State->queue, empty);
    }

    ManifestLoader m;
    if (!m.Load(manifestUri)) {
        FIRE2D_ERROR(std::string("AsyncManifestLoader::Begin: cannot load ") + manifestUri);
        return false;
    }

    // Собираем relevant entries - фильтр по group, сорт по priority desc.
    struct PendingEntry {
        ManifestAssetType type;
        std::string       path;
        float             fontPixelSize;
        uint16_t          priority;
    };
    std::vector<PendingEntry> pending;
    pending.reserve(m.EntryCount());
    for (const auto& e : m.Entries()) {
        if (!groupFilter.empty() && e.group != groupFilter) continue;
        pending.push_back({ e.type, std::string(e.path), e.fontPixelSize, e.priority });
    }
    std::stable_sort(pending.begin(), pending.end(),
        [](const PendingEntry& a, const PendingEntry& b) { return a.priority > b.priority; });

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

            const bool gotBytes = AssetManager::ReadAssetBytes(item.path, item.rawBytes);
            if (gotBytes) {
                if (e.type == ManifestAssetType::Texture) {
                    item.textureDecoded = Graphics::Texture::DecodeFromMemory(
                        item.rawBytes.data(), item.rawBytes.size(),
                        Graphics::TextureOptions{});
                    item.decodeOk = item.textureDecoded.ok;
                } else if (e.type == ManifestAssetType::Audio) {
                    item.clip = AudioClip::FromBytes(std::move(item.rawBytes), sampleRate);
                    item.decodeOk = item.clip != nullptr;
                    item.rawBytes = {};
                } else {
                    // Для не-Texture: install будет на main через FromMemory.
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

        ProcessItem(item);
        ++m_Processed;
        ++processed;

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
            auto tex = Graphics::Texture::CreateFromDecoded(
                item.textureDecoded, Graphics::TextureOptions{});
            if (tex) {
                mgr->CacheTexture(item.path, tex);
                ok = true;
            }
            break;
        }
        case ManifestAssetType::Font: {
            const float pixelSize = item.fontPixelSize > 0 ? item.fontPixelSize : 64.0f;
            auto font = Graphics::Font::FromMemory(item.rawBytes.data(),
                                                    item.rawBytes.size(), pixelSize);
            // Глифы из атласов спрайтов: атласы грузятся тут же (main thread) - текстуры общие.
            if (font && !mgr->BindFontAtlases(*font, item.path))
                font.reset();
            if (font) {
                const std::string key = item.path + "@" + std::to_string((int)pixelSize);
                mgr->CacheFont(key, font);
                ok = true;
            }
            break;
        }
        case ManifestAssetType::Audio:
            // Распакован на worker'е - здесь только в кэш.
            mgr->CacheAudioClip(item.path, item.clip);
            ok = true;
            break;
        case ManifestAssetType::Shader: {
            auto asset = Shading::ParseShaderBinary(item.rawBytes.data(),
                                                      item.rawBytes.size());
            if (asset) {
                auto shader = Graphics::Shader::FromBinary(*asset, RHI::VertexLayout{});
                if (shader) { mgr->CacheShader(item.path, shader); ok = true; }
            }
            break;
        }
        case ManifestAssetType::Raw:
            // Raw bytes - нет типизированного cache в AssetManager.
            // Bytes были прочитаны воркером (warmed OS cache) - это и есть
            // value preload'а для Raw entries.
            ok = true;
            break;
        case ManifestAssetType::SpriteAtlas: {
            // .fsa parse - fast (CPU only). Internal LoadTexture попадёт в
            // кэш если atlas-texture entry уже preload'нут отдельно.
            auto atlas = Graphics::SpriteAtlas::FromMemory(
                item.rawBytes.data(), item.rawBytes.size());
            if (atlas) { mgr->CacheSpriteAtlas(item.path, atlas); ok = true; }
            break;
        }
        case ManifestAssetType::Sprite:
            // .fspr - small header + LoadTexture call. Async path не выигрывает
            // ничего (texture decode уже async для своих entries), поэтому
            // делаем main-thread LoadSprite. Bytes уже прогреты воркером.
            ok = mgr->LoadSprite(item.path) != nullptr;
            break;
        case ManifestAssetType::Model:
            // Буферы меша, материалы и встроенные текстуры создаются на main
            // (GL); bytes уже прогреты воркером. Внешние текстуры модели
            // ускоряются своими texture-entries манифеста (кэш по пути).
            ok = static_cast<bool>(mgr->LoadModel(item.path));
            break;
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
