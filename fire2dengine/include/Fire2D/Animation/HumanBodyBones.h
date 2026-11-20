#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <string_view>

namespace Fire2D::Animation {

// Кости гуманоида (Unity HumanBodyBones, тот же порядок): общий язык для
// переноса анимации между скелетами с разными именами костей.
enum class HumanBodyBones : uint8_t {
    Hips, LeftUpperLeg, RightUpperLeg, LeftLowerLeg, RightLowerLeg, LeftFoot, RightFoot,
    Spine, Chest, Neck, Head, LeftShoulder, RightShoulder, LeftUpperArm, RightUpperArm,
    LeftLowerArm, RightLowerArm, LeftHand, RightHand, LeftToes, RightToes, LeftEye, RightEye, Jaw,
    LeftThumbProximal, LeftThumbIntermediate, LeftThumbDistal,
    LeftIndexProximal, LeftIndexIntermediate, LeftIndexDistal,
    LeftMiddleProximal, LeftMiddleIntermediate, LeftMiddleDistal,
    LeftRingProximal, LeftRingIntermediate, LeftRingDistal,
    LeftLittleProximal, LeftLittleIntermediate, LeftLittleDistal,
    RightThumbProximal, RightThumbIntermediate, RightThumbDistal,
    RightIndexProximal, RightIndexIntermediate, RightIndexDistal,
    RightMiddleProximal, RightMiddleIntermediate, RightMiddleDistal,
    RightRingProximal, RightRingIntermediate, RightRingDistal,
    RightLittleProximal, RightLittleIntermediate, RightLittleDistal,
    UpperChest,
    Count
};

// Имя кости, как в humanDescription Unity ("LeftUpperLeg", "Left Thumb
// Proximal"); Count и вне диапазона - "".
FIRE2D_EXPORT std::string_view HumanBodyBoneName(HumanBodyBones bone);
// Обратно по имени Unity; не нашлось - Count.
FIRE2D_EXPORT HumanBodyBones HumanBodyBoneFromName(std::string_view name);

} // namespace Fire2D::Animation
