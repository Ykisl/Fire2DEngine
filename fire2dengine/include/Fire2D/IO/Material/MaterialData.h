#pragma once

#include <Fire2D/Fire2DExport.h>
#include <Fire2D/IO/Shader/ShaderProperty.h>
#include <map>
#include <string_view>

namespace Fire2D::IO {

// Only explicit overrides are stored. Unknown or differently typed properties
// remain in the file so switching shaders does not silently erase user values.
struct MaterialOverride {
    ShaderProperty::Type type = ShaderProperty::Type::Float;
    Math::Vec4 value{};
    std::string texture;
};
struct MaterialData {
    std::string shader = "builtin://Shaders/Sprite";
    std::map<std::string,MaterialOverride,std::less<>> overrides;
};

FIRE2D_EXPORT bool ReadMaterialData(std::string_view text, MaterialData& out, std::string& error);
FIRE2D_EXPORT std::string WriteMaterialData(const MaterialData& data);

} // namespace Fire2D::IO
