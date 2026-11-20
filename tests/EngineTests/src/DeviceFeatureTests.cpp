// RHI::DeviceFeature без устройства: у каждой возможности своё имя для логов.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/RHI/DeviceFeature.h>

#include <cstring>
#include <set>
#include <string>

using Fire2D::RHI::DeviceFeature;

void RunDeviceFeatureTests() {
    Test::Suite s("DeviceFeature");
    std::set<std::string> names;
    bool named = true;
    for (uint8_t i = 0; i < uint8_t(DeviceFeature::Count); ++i) {
        const char* n = Fire2D::RHI::DeviceFeatureName(DeviceFeature(i));
        if (!n || !*n || std::strcmp(n, "Unknown") == 0) named = false;
        else names.insert(n);
    }
    CHECK_MSG(named, "every DeviceFeature needs a name");
    CHECK_MSG(names.size() == std::size_t(DeviceFeature::Count), "DeviceFeature names must be unique");
    CHECK(std::strcmp(Fire2D::RHI::DeviceFeatureName(DeviceFeature::Count), "Unknown") == 0);
    CHECK(std::strcmp(Fire2D::RHI::DeviceFeatureName(DeviceFeature::RayTracing), "RayTracing") == 0);
}
