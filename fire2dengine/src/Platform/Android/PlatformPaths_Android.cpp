#include "../PlatformPaths_Internal.h"

#include "Fire2D/Platform/Android.h"

#include <android_native_app_glue.h>

#include <filesystem>

namespace Fire2D::Platform::detail {

namespace {
std::string InternalDataPath() {
    android_app* app = GetAndroidApp();
    if (app && app->activity && app->activity->internalDataPath)
        return app->activity->internalDataPath;
    return "/data/local/tmp";
}
}

std::string SystemAppDataRoot() {
    return InternalDataPath();
}

std::string SystemExecutableDir() {
    return InternalDataPath();
}

std::string SystemTempDir() {
    const std::string path = InternalDataPath() + "/cache";
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return path;
}

} // namespace Fire2D::Platform::detail
