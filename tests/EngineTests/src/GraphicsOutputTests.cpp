#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Platform/GraphicsOutput.h>

using namespace Fire2D;

namespace {

class FakeGraphicsOutput final : public IGraphicsOutput {
public:
    GraphicsOutputFeatures features = 0;
    uint32_t width = 0;
    uint32_t height = 0;

    bool IsValid() const override { return true; }
    uint32_t Width() const override { return width; }
    uint32_t Height() const override { return height; }
    void SwapBuffers() override {}
    void* NativeWindowHandle() const override { return nullptr; }
    RHI::ProcLoaderFn GLProcLoader() const override { return nullptr; }
    double RefreshRate() const override { return 0.0; }
    double LastSwapSeconds() const override { return 0.0; }
    GraphicsOutputFeatures GetGraphicsOutputFeatures() const override { return features; }
};

} // namespace

void RunGraphicsOutputTests() {
    Test::Suite s("GraphicsOutput");
    FakeGraphicsOutput output;
    output.width = 1920;
    output.height = 1080;
    output.features =
        GraphicsOutputFeatureBit(GraphicsOutputFeature::WindowEvents) |
        GraphicsOutputFeatureBit(GraphicsOutputFeature::VSync) |
        GraphicsOutputFeatureBit(GraphicsOutputFeature::OpenGLESContext);

    CHECK(output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::WindowEvents));
    CHECK(output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::VSync));
    CHECK(output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::OpenGLESContext));
    CHECK(!output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::NativeWindow));
    CHECK(!output.IsGraphicsOutputFeatureSupported(GraphicsOutputFeature::Count));
    CHECK(output.HasGLContext());
    CHECK(output.Aspect() == 1920.0f / 1080.0f);

    output.height = 0;
    CHECK(output.Aspect() == 1.0f);
}
