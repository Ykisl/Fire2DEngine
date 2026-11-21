#pragma once

#include "Fire2D/Core/FrameProfiler.h"

#include <string_view>

namespace Fire2D {

// Отрезок профиля на время блока (FrameProfiler): CPU + GPU.
//   { FIRE2D_PROFILE_SCOPE("Shadows"); ... }
class ProfileScope {
public:
    explicit ProfileScope(std::string_view name, bool gpu = true) : m_On(FrameProfiler::Instance().IsEnabled()) {
        if (m_On) FrameProfiler::Instance().Begin(name, gpu);
    }
    ~ProfileScope() {
        if (m_On) FrameProfiler::Instance().End();
    }
    ProfileScope(const ProfileScope&)            = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    bool m_On;
};

} // namespace Fire2D

#define FIRE2D_PROFILE_CONCAT_(a, b) a##b
#define FIRE2D_PROFILE_CONCAT(a, b)  FIRE2D_PROFILE_CONCAT_(a, b)
#define FIRE2D_PROFILE_SCOPE(name) ::Fire2D::ProfileScope FIRE2D_PROFILE_CONCAT(fire2dProfileScope_, __LINE__)(name)
#define FIRE2D_PROFILE_CPU_SCOPE(name) ::Fire2D::ProfileScope FIRE2D_PROFILE_CONCAT(fire2dProfileScope_, __LINE__)(name, false)
