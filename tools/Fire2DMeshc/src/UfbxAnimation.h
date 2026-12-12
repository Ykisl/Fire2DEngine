#pragma once
#include "UfbxSkin.h"

namespace Fire2D::Meshc {
void CollectAnimation(const ufbx_scene& scene, const UfbxSkeleton& skeleton, ImportScene& out);
}
