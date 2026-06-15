#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Camera2D.h"   // полное определение Camera2D

namespace Fire2D::Graphics {

static RHI::IRenderDevice* s_Device     = nullptr;
static Camera2D*           s_MainCamera = nullptr;
static float               s_LastDt     = 1.0f / 60.0f; // дефолт чтобы избежать /0 на первом кадре
static float               s_SmoothDt   = 1.0f / 60.0f;

void                SetCurrentDevice(RHI::IRenderDevice* d) { s_Device = d; }
RHI::IRenderDevice* CurrentDevice()                         { return s_Device; }

void      SetMainCamera(Camera2D* c) { s_MainCamera = c; }
Camera2D* MainCamera()               { return s_MainCamera; }

void  SetFrameDeltaTime(float dt) {
    if (dt > 0.0f) {
        s_LastDt   = dt;
        // EMA: tau ~10 кадров. Подходит для motion blur / fade-эффектов.
        s_SmoothDt = s_SmoothDt * 0.9f + dt * 0.1f;
    }
}
float LastDeltaTime()   { return s_LastDt; }
float SmoothDeltaTime() { return s_SmoothDt; }

static float s_RenderAlpha = 0.0f;
void  SetRenderAlpha(float a) {
    s_RenderAlpha = a < 0.0f ? 0.0f : (a >= 1.0f ? 0.9999f : a);
}
float RenderAlpha() { return s_RenderAlpha; }

} // namespace Fire2D::Graphics
