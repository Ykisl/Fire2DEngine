#pragma once

#include "Fire2D/Input/Keys.h"
#include "Fire2D/Input/MouseButton.h"

namespace Fire2D::Platform {

Input::Key MapGlfwKey(int key);
Input::MouseButton MapGlfwMouseButton(int button);

} // namespace Fire2D::Platform
