#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

class Camera2D; // fwd

// --- Текущее устройство рендеринга -----------------------------------------
// Application выставляет его в конструкторе и снимает в деструкторе; фабрики
// Graphics-слоя берут устройство отсюда, чтобы прикладной код не передавал
// его каждый раз.
FIRE2D_EXPORT void                SetCurrentDevice(RHI::IRenderDevice* device);
FIRE2D_EXPORT RHI::IRenderDevice* CurrentDevice();

// --- Главная камера --------------------------------------------------------
// В сцене может существовать произвольное число Camera2D. «Главная» —
// та, через которую движок рендерит в главный экран. В будущем
// второстепенные камеры будут получать targetTexture и рендерить в
// render target'ы (мини-карта, превью, отражения — паттерн Unity).
//
// Application автоматически синхронизирует viewport главной камеры с
// размером окна каждый кадр.
FIRE2D_EXPORT void       SetMainCamera(Camera2D* cam);
FIRE2D_EXPORT Camera2D*  MainCamera();

} // namespace Fire2D::Graphics
