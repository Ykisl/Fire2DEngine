#pragma once

#include "Fire2D/IO/Serialization/Reader.h"
#include "Fire2D/IO/Serialization/Types.h"
#include "Fire2D/IO/Serialization/Writer.h"
#include "Fire2D/Scene/Serialization/Export.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

class FIRE2D_SCENE_SERIALIZATION_EXPORT SceneSerializer {
public:
    static bool Write(Scene& scene, IO::Serialization::Writer& writer, IO::Serialization::Error& error);
    static std::unique_ptr<Scene> Read(IO::Serialization::Reader& reader, IO::Serialization::Error& error);
};

} // namespace Fire2D
