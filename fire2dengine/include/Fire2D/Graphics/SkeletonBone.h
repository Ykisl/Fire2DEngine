#pragma once

#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec3.h"

#include <string>

namespace Fire2D::Graphics {

// Кость скелета модели в позе покоя: локальная TRS относительно родителя
// (корневая - относительно объекта модели).
struct SkeletonBone {
    std::string name;
    int         parent = -1;   // индекс в Skeleton::bones, -1 - корень; < своего индекса
    Math::Vec3  localPosition{ 0.0f, 0.0f, 0.0f };
    Math::Quat  localRotation = Math::Quat::Identity();
    Math::Vec3  localScale{ 1.0f, 1.0f, 1.0f };
};

} // namespace Fire2D::Graphics
