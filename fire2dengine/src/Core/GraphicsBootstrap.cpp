#include "GraphicsBootstrap.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace Fire2D::detail {

namespace {

#ifndef FIRE2D_RHI_ORDER
#define FIRE2D_RHI_ORDER "gles3"
#endif

std::vector<RHI::GraphicsAPI> ParseBackendList(std::string list) {
    std::vector<RHI::GraphicsAPI> order;
    for (char& c : list) c = char(std::tolower((unsigned char)c));
    std::size_t pos = 0;
    while (pos <= list.size()) {
        const std::size_t end = std::min(list.find(',', pos), list.size());
        const std::string name = list.substr(pos, end - pos);
        if (name == "d3d12")                   order.push_back(RHI::GraphicsAPI::Direct3D12);
        if (name == "gles3" || name == "gles") order.push_back(RHI::GraphicsAPI::OpenGLES3);
        pos = end + 1;
    }
    return order;
}

// Порядок бэкендов: FIRE2D_RHI=d3d12 | gles3 | "d3d12,gles3" - явный список
// (диагностика, тесты); иначе - порядок сборки (FIRE2D_RHI_BACKENDS).
std::vector<RHI::GraphicsAPI> BackendOrder() {
    if (const char* env = std::getenv("FIRE2D_RHI"); env && *env) {
        std::vector<RHI::GraphicsAPI> order = ParseBackendList(env);
        if (!order.empty()) {
            FIRE2D_INFO("FIRE2D_RHI override: " + std::string(env));
            return order;
        }
    }
    return ParseBackendList(FIRE2D_RHI_ORDER);
}

const char* BackendName(RHI::GraphicsAPI api) {
    return api == RHI::GraphicsAPI::Direct3D12 ? "Direct3D 12" : "OpenGL ES 3";
}

} // namespace

GraphicsRuntime CreateGraphicsRuntime(const WindowDesc& desc) {
    // Бэкенды по порядку: окно под бэкенд (GL-контекст или голая поверхность для
    // D3D12) + устройство. Не вышло - окно закрывается, пробуем следующий.
    for (const RHI::GraphicsAPI api : BackendOrder()) {
        const WindowSurface surface = api == RHI::GraphicsAPI::OpenGLES3
                                    ? WindowSurface::OpenGLES : WindowSurface::None;
        auto output = std::make_unique<Window>(desc, surface);
        if (output->IsValid()) {
            auto device = RHI::CreateDevice(api);
            RHI::DeviceInitInfo info;
            info.glProcLoader = output->GLProcLoader();
            info.nativeWindow = output->NativeWindowHandle();
            info.width        = output->Width();
            info.height       = output->Height();
            const char* dbg   = std::getenv("FIRE2D_D3D12_DEBUG");
            info.debugLayer   = dbg && *dbg && *dbg != '0';
            if (device && device->Initialize(info)) {
                FIRE2D_INFO(std::string("Render backend: ") + BackendName(api));
                std::string features;
                for (uint8_t f = 0; f < uint8_t(RHI::DeviceFeature::Count); ++f)
                    if (device->IsFeatureSupported(RHI::DeviceFeature(f)))
                        features += std::string(features.empty() ? "" : ", ") + RHI::DeviceFeatureName(RHI::DeviceFeature(f));
                FIRE2D_INFO("Render features: " + (features.empty() ? std::string("none") : features));
                // Сжатые форматы текстур, которые GPU читает как есть (остальные -
                // распаковка на CPU; запрос из игры - Graphics::GetTextureFormatSupport).
                std::string blocks;
                for (auto [fmt, name] : { std::pair{ RHI::PixelFormat::BC7, "BC7" }, std::pair{ RHI::PixelFormat::BC6H, "BC6H" } })
                    if (device->SupportsTextureFormat(fmt)) blocks += std::string(blocks.empty() ? "" : ", ") + name;
                FIRE2D_INFO("Compressed textures: " + (blocks.empty() ? std::string("none (decoded on the CPU)") : blocks));
                return { std::move(output), std::move(device) };
            }
        }
        FIRE2D_WARN(std::string("Render backend ") + BackendName(api) + " unavailable - trying the next one");
    }
    return {};
}

} // namespace Fire2D::detail
