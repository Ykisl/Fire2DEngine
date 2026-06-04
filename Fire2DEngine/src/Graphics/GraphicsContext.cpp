#include "Fire2D/Graphics/GraphicsContext.h"

namespace Fire2D::Graphics {

static RHI::IRenderDevice* s_Device     = nullptr;
static Camera2D*           s_MainCamera = nullptr;

void                SetCurrentDevice(RHI::IRenderDevice* d) { s_Device = d; }
RHI::IRenderDevice* CurrentDevice()                         { return s_Device; }

void      SetMainCamera(Camera2D* c) { s_MainCamera = c; }
Camera2D* MainCamera()               { return s_MainCamera; }

} // namespace Fire2D::Graphics
