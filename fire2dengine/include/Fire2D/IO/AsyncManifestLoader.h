#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Manifest/ManifestAssetType.h"
#include "Fire2D/IO/ThreadPool.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D { class AudioClip; }

namespace Fire2D::IO {

// Асинхронная preload-обёртка над .manifest. Worker'ы читают bytes из VFS
// + decode'ят Texture и Audio entries (stb_image / распаковка .fsnd - самое
// дорогое). Main thread в
// Tick() забирает готовые items, делает GL upload и install в AssetManager
// cache. Прогресс-callback вызывается из Tick() (на main thread → UI-safe).
//
// Использование (типично - в loading-сцене):
//
//   Application::OnInit():
//       m_Loader.Begin("fres://main", [](float p, std::string_view name) {
//           // UI thread; обновить progress bar
//       });
//
//   Application::OnUpdate(dt):
//       m_Loader.Tick();
//       if (m_Loader.IsDone()) LoadScene<MainScene>();
class FIRE2D_EXPORT AsyncManifestLoader {
public:
    using ProgressCallback = std::function<void(float fraction,
                                                  std::string_view currentAsset)>;

    AsyncManifestLoader();
    ~AsyncManifestLoader();

    AsyncManifestLoader(const AsyncManifestLoader&)            = delete;
    AsyncManifestLoader& operator=(const AsyncManifestLoader&) = delete;

    // Парсит manifest blob, для каждой entry submits decode-job в pool.
    // Возвращает false если manifest не загрузился. groupFilter - пустой
    // = все entries.
    bool Begin(const std::string& manifestUri,
                std::string_view  groupFilter,
                ProgressCallback   onProgress);

    // Main-thread tick: drains готовые items из worker queue, делает upload
    // + cache-install. maxItems - сколько обработать за один Tick (default
    // 4 - чтобы один тяжёлый GL-upload не задушил frame'тайм).
    // Вызовет onProgress callback после каждого обработанного item.
    void Tick(uint32_t maxItems = 4);

    bool     IsDone()           const;
    float    ProgressFraction() const;          // 0..1
    uint32_t Loaded()           const;
    uint32_t Failed()           const;
    uint32_t Total()            const;

    // Прекратить новые decode'ы. Уже-в-flight worker tasks завершатся (их
    // результаты будут проигнорированы). После Cancel - IsDone == true.
    void Cancel();

private:
    struct LoadedItem {
        ManifestAssetType    type      = ManifestAssetType::Unknown;
        std::string          path;
        float                fontPixelSize = 0.0f;

        // true если worker успешно прочитал/распарсил.
        bool                 decodeOk  = false;

        // Для Texture entries - pre-decoded на worker'е (mip levels).
        Graphics::Texture::DecodedTexture textureDecoded;

        // Для Audio - клип, распакованный на worker'е (main только кладёт в кэш).
        std::shared_ptr<AudioClip> clip;

        // Для Font/Shader/Raw - raw bytes, install идёт на main через
        // соответствующий FromMemory.
        std::vector<uint8_t> rawBytes;
    };

    // Shared state: workers захватывают по shared_ptr - пережит loader-
    // destruction если кто-то ещё в полёте.
    struct State {
        std::mutex             mutex;
        std::queue<LoadedItem> queue;
        std::atomic<bool>      cancelled{ false };
        std::atomic<uint32_t>  submitted{ 0 };  // сколько entries отправлено
        std::atomic<uint32_t>  workerDone{ 0 }; // сколько worker'ов завершило задачу
    };

    void ProcessItem(LoadedItem& item);

    std::shared_ptr<State>   m_State;
    std::unique_ptr<ThreadPool> m_Pool;

    uint32_t                 m_Total   = 0;
    uint32_t                 m_Loaded  = 0;
    uint32_t                 m_Failed  = 0;
    uint32_t                 m_Processed = 0; // обработано в main thread

    ProgressCallback         m_Callback;
};

} // namespace Fire2D::IO
