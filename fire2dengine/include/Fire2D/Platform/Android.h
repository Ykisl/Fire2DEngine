#pragma once

#include "Fire2D/Fire2DExport.h"

#ifdef __ANDROID__
struct android_app;

namespace Fire2D::Platform {

// Вызывается один раз из android_main до создания Application.
FIRE2D_EXPORT void SetAndroidApp(android_app* app);
FIRE2D_EXPORT android_app* GetAndroidApp();
// 1.0 = 160 dpi; используется для перевода dp в физические screen pixels.
FIRE2D_EXPORT float GetAndroidDensityScale();

} // namespace Fire2D::Platform
#endif
