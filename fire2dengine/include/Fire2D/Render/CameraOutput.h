#pragma once

#include "Fire2D/Fire2DExport.h"
#include <cstdint>
#include <functional>
#include <memory>

namespace Fire2D { class Scene; }
namespace Fire2D::Graphics { class RenderTexture; class BaseCamera; }
namespace Fire2D::Render {

class RenderHost;
struct ShadowStats;

// Persistent single-view renderer. Uses the screen camera pipeline, without
// presenting a window or executing unrelated target-camera callbacks.
// Pass an RGBA8_SRGB target for linear UI composition, RGBA8 for encoded pixels.
// Call outside a render pass. Leaves the backbuffer bound.
class FIRE2D_EXPORT CameraOutput {
public:
    CameraOutput();
    ~CameraOutput();
    bool Render(Scene&, Graphics::BaseCamera&, Graphics::RenderTexture&,
                std::function<void()> beforeWorld = {}, std::function<void()> overlay = {});
    bool IsHDR() const;
    uint32_t SampleCount() const;
    const ShadowStats& Shadows() const;
private:
    std::unique_ptr<RenderHost> m_Host;
};

} // namespace Fire2D::Render
