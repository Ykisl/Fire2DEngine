// AsyncManifestLoader на живом устройстве, манифест - собранный в коде
// (IO::AssetManifest): модель - последней (её текстура из кэша, тот же объект,
// что у texture-записи), модель - из байтов worker'а, загруженное держится
// loader'ом дольше кадра и отпускается ReleaseAssets.
// Фикстура - Cube.fmesh со ссылкой Tex/checker.png (FIRE2D_TEST_MESH_OUT).

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Graphics/Model.h>
#include <Fire2D/IO/AssetManifest.h>
#include <Fire2D/IO/AsyncManifestLoader.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace Fire2D;

void RunAsyncManifestTests(RHI::IRenderDevice* device) {
    Test::Suite suite("AsyncManifest");
    (void)device;
#if defined(FIRE2D_TEST_MESH_OUT)
    const std::string dir   = FIRE2D_TEST_MESH_OUT;
    const std::string model = dir + "/Cube.fmesh";
    const std::string tex   = dir + "/Tex/checker.png";   // так её находит модель (по ссылке)

    // Текстура - с параметрами, с которыми её грузит модель (repeat + мипы).
    Graphics::TextureOptions modelTexture;
    modelTexture.wrapU = modelTexture.wrapV = RHI::TextureWrap::Repeat;
    modelTexture.mipmaps = true;
    IO::AssetManifest manifest;
    manifest.Model(model).Priority(100)   // высший приоритет - но ставится последней
            .Texture(tex, modelTexture);

    AssetManager assets;
    AssetManager* previous = Assets::Current();
    Assets::SetCurrent(&assets);
    {
        IO::AsyncManifestLoader loader;
        CHECK_MSG(!loader.Begin(std::string("fres://NoSuchManifest"), {}, {}), "missing .fam - Begin(uri) fails");
        std::vector<std::string> order;
        CHECK(loader.Begin(manifest, {}, [&](float, std::string_view path) {
            if (!path.empty()) order.emplace_back(path);
        }));
        for (int i = 0; i < 5000 && !loader.IsDone(); ++i) {
            loader.Tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(loader.IsDone());
        CHECK(loader.Loaded() == 2 && loader.Failed() == 0);
        CHECK_MSG(order.size() == 2 && order.back() == model, "model is installed after its texture");

        std::weak_ptr<Graphics::Texture> texWeak;
        std::weak_ptr<Graphics::Model>   modelWeak;
        {
            auto t = assets.LoadTexture(tex);
            auto m = assets.LoadModel(model);
            CHECK(t && m);
            CHECK_MSG(m && !m->importedMaterials.empty() && m->TextureAt(m->importedMaterials[0].baseColorTexture) == t,
                      "model texture comes from the texture entry (cache), not a second load");
            texWeak   = t;
            modelWeak = m;
        }
        // Новый кадр: одно-кадровый keep-alive кэша сброшен - держит loader.
        assets.EndFrameKeepAlive();
        CHECK_MSG(!texWeak.expired() && !modelWeak.expired(), "loader holds loaded assets past the frame");
        loader.ReleaseAssets();
        assets.EndFrameKeepAlive();
        CHECK_MSG(texWeak.expired() && modelWeak.expired(), "ReleaseAssets lets them go");
    }
    Assets::SetCurrent(previous);
#endif
}
