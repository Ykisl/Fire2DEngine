#pragma once

#include "GameScriptsExport.h"
#include "Fire2D/Scene/Scene.h"

#include <string>

SHARED_DEMO_SCRIPTS_EXPORT bool RegisterSharedDemoTypes();
SHARED_DEMO_SCRIPTS_EXPORT void CreateSharedDemoScene(Fire2D::Scene& scene);
SHARED_DEMO_SCRIPTS_EXPORT bool ValidateSharedDemoScene(Fire2D::Scene& scene, std::string& error);
