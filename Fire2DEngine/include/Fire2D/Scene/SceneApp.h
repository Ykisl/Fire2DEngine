#pragma once
// SceneApp устарел - сцена теперь встроена в Application.
// Используй Application напрямую: GetScene(), Instantiate<T>(), OnInit/OnUpdate.
#include "Fire2D/Core/Application.h"
namespace Fire2D { using SceneApp = Application; }
