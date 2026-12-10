#include "GameScripts.h"

#include <Fire2D/IO/Serialization/Iris.h>
#include <Fire2D/Scene/Serialization.h>

#include <cstdio>
#include <string>

int main() {
    namespace Iris = Fire2D::IO::Serialization::Iris;
    using namespace Fire2D;

    if (!RegisterSharedDemoTypes()) {
        std::fprintf(stderr, "SharedSerializationDemo: component registration failed\n");
        return 1;
    }

    Scene original;
    CreateSharedDemoScene(original);
    original.Update(0.0f);

    Iris::Writer writer;
    IO::Serialization::Error error;
    if (!SceneSerializer::Write(original, writer, error)) {
        std::fprintf(stderr, "SharedSerializationDemo: write failed: %s\n", error.message.c_str());
        return 1;
    }
    const auto bytes = writer.TakeData();
    if (bytes.empty()) {
        std::fprintf(stderr, "SharedSerializationDemo: empty IRIS document\n");
        return 1;
    }

    Iris::Reader reader(bytes);
    auto loaded = SceneSerializer::Read(reader, error);
    if (!loaded) {
        std::fprintf(stderr, "SharedSerializationDemo: read failed: %s\n", error.message.c_str());
        return 1;
    }
    loaded->Update(0.0f);

    std::string validation;
    if (!ValidateSharedDemoScene(*loaded, validation)) {
        std::fprintf(stderr, "SharedSerializationDemo: validation failed: %s\n", validation.c_str());
        return 1;
    }

    std::printf("SharedSerializationDemo: PASS (%zu bytes, GameScripts type 0x%llx)\n",
                bytes.size(), static_cast<unsigned long long>(IO::Serialization::TypeIdOf("shared_demo.player_controller")));
    return 0;
}
