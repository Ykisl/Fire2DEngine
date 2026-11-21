#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Font/FontData.h"
#include "Fire2D/IO/Mesh/ModelData.h"
#include "Fire2D/IO/Shader/ShaderData.h"
#include "Fire2D/IO/Sprite/SpriteAtlasData.h"
#include "Fire2D/IO/Sprite/SpriteData.h"
#include "Fire2D/IO/Texture/TextureData.h"
#include "Fire2D/IO/AssetManifest.h"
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
// (распаковка .fpck - самое дорогое у больших ассетов) + decode'ят Texture и
// Audio entries. Main thread в Tick() забирает готовые items, делает GPU
// upload и install в AssetManager cache. Прогресс-callback вызывается из
// Tick() (на main thread → UI-safe).
//
// - Текстуры - с параметрами записи (wrap=repeat / mipmaps / filter, см.
//   ManifestTextureFlags), как их потом загрузит потребитель.
// - Модели - из байтов, прочитанных worker'ом (на main - только разбор и
//   буферы), и последними: их внешние текстуры - отдельные записи манифеста,
//   к моменту установки модели они уже в кэше.
// - Загруженное loader ДЕРЖИТ (strong-ref), пока жив: кэш AssetManager слабый,
//   без этого ассеты, загруженные на кадр раньше, протухли бы до следующей
//   сцены. Держи loader, пока сцена не взяла ассеты (например, в Application).
//   ReleaseAssets() - отпустить раньше.
//
// Использование (типично - в loading-сцене):
//
//   Application::OnInit():
//       m_Loader.Begin("fres://main", {}, [](float p, std::string_view name) {
//           // UI thread; обновить progress bar
//       });
//       // или список из кода: IO::AssetManifest m; m.Model(...).Texture(...);
//       //                     m_Loader.Begin(m, {}, {});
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

    // Для каждой записи манифеста (groupFilter пустой - все) submits
    // read+decode-job в pool. Манифест копируется - его можно не держать.
    bool Begin(const AssetManifest& manifest,
                std::string_view     groupFilter,
                ProgressCallback     onProgress);
    // То же для .fam по uri (AssetManifest::Load). false - не загрузился.
    bool Begin(const std::string& manifestUri,
                std::string_view  groupFilter,
                ProgressCallback   onProgress);

    // Main-thread tick: drains готовые items из worker queue, делает upload
    // + cache-install. maxItems - сколько обработать за один Tick (default
    // 4 - чтобы один тяжёлый GL-upload не задушил frame'тайм).
    // Вызовет onProgress callback после каждого обработанного item.
    void Tick(uint32_t maxItems = 4);

    bool     IsDone()           const;
    // Отпустить удержанные ассеты (остаются в кэше, пока их держит кто-то ещё).
    void     ReleaseAssets() { m_Held.clear(); }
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
        Graphics::TextureOptions textureOptions;   // Texture

        // true если worker успешно прочитал/распарсил.
        bool                 decodeOk  = false;

        // Для Texture entries - pre-decoded на worker'е (mip levels).
        TextureData textureData;   // разобрана и подготовлена к устройству на worker-е

        // Для Model - данные, разобранные на worker'е (main - буферы и материалы).
        ModelData modelData;

        // Для Audio - клип, распакованный на worker'е (main только кладёт в кэш).
        std::shared_ptr<AudioClip> clip;

        // Для Font - данные, разобранные на worker'е (main - текстура атласа).
        FontData fontData;

        // Для Shader - данные, разобранные на worker'е (main - конвейеры).
        ShaderData shaderData;

        // Для SpriteAtlas / Sprite - описание, разобранное на worker'е (main -
        // текстура из кэша и регистрация спрайтов).
        SpriteAtlasData atlasData;
        SpriteData      spriteData;

        // Для Raw - байты (прогретый кэш ОС - это и есть смысл preload'а).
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
    void Hold(std::shared_ptr<void> asset) { if (asset) m_Held.push_back(std::move(asset)); }

    std::shared_ptr<State>   m_State;
    std::unique_ptr<ThreadPool> m_Pool;

    uint32_t                 m_Total   = 0;
    uint32_t                 m_Loaded  = 0;
    uint32_t                 m_Failed  = 0;
    uint32_t                 m_Processed = 0; // обработано в main thread

    ProgressCallback         m_Callback;
    std::vector<LoadedItem>  m_DeferredModels;   // ставятся последними
    std::vector<std::shared_ptr<void>> m_Held;   // загруженное - до ReleaseAssets/деструктора
};

} // namespace Fire2D::IO
