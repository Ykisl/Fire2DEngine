#include "Fire2D/Animation/HumanBodyBones.h"

namespace Fire2D::Animation {

namespace {

constexpr std::string_view kNames[] = {
    "Hips", "LeftUpperLeg", "RightUpperLeg", "LeftLowerLeg", "RightLowerLeg", "LeftFoot", "RightFoot",
    "Spine", "Chest", "Neck", "Head", "LeftShoulder", "RightShoulder", "LeftUpperArm", "RightUpperArm",
    "LeftLowerArm", "RightLowerArm", "LeftHand", "RightHand", "LeftToes", "RightToes", "LeftEye", "RightEye", "Jaw",
    "Left Thumb Proximal", "Left Thumb Intermediate", "Left Thumb Distal",
    "Left Index Proximal", "Left Index Intermediate", "Left Index Distal",
    "Left Middle Proximal", "Left Middle Intermediate", "Left Middle Distal",
    "Left Ring Proximal", "Left Ring Intermediate", "Left Ring Distal",
    "Left Little Proximal", "Left Little Intermediate", "Left Little Distal",
    "Right Thumb Proximal", "Right Thumb Intermediate", "Right Thumb Distal",
    "Right Index Proximal", "Right Index Intermediate", "Right Index Distal",
    "Right Middle Proximal", "Right Middle Intermediate", "Right Middle Distal",
    "Right Ring Proximal", "Right Ring Intermediate", "Right Ring Distal",
    "Right Little Proximal", "Right Little Intermediate", "Right Little Distal",
    "UpperChest",
};
static_assert(sizeof(kNames) / sizeof(kNames[0]) == size_t(HumanBodyBones::Count),
              "every HumanBodyBones value needs a name");

} // namespace

std::string_view HumanBodyBoneName(HumanBodyBones bone) {
    const size_t i = size_t(bone);
    return i < size_t(HumanBodyBones::Count) ? kNames[i] : std::string_view{};
}

HumanBodyBones HumanBodyBoneFromName(std::string_view name) {
    for (size_t i = 0; i < size_t(HumanBodyBones::Count); ++i)
        if (kNames[i] == name) return HumanBodyBones(i);
    return HumanBodyBones::Count;
}

} // namespace Fire2D::Animation
