#include <Fire2D/IO/Material/MaterialData.h>
#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Core/Log.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Model.h>
#include <charconv>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace Fire2D {
namespace IO {
namespace {
using Type = ShaderProperty::Type;
constexpr std::pair<Type,const char*> kinds[] = {
    {Type::Float,"float"}, {Type::Range,"range"}, {Type::Color,"color"},
    {Type::Vector,"vector"}, {Type::Texture2D,"texture"}
};
}

bool ReadMaterialData(std::string_view text, MaterialData& out, std::string& error) {
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    MaterialData parsed;
    std::string tag, version;
    if (!(input >> tag >> version) || tag!="Fire2D.Material" || version!="1" ||
        !(input >> tag >> std::quoted(parsed.shader)) || tag!="shader" || parsed.shader.empty()) {
        error = "Expected Fire2D.Material 1 and a shader reference";
        return false;
    }
    while (input >> tag) {
        auto kind = std::find_if(std::begin(kinds),std::end(kinds),[&](auto pair){ return tag==pair.second; });
        std::string key;
        if (kind==std::end(kinds) || !(input >> std::quoted(key)) || key.empty() || parsed.overrides.contains(key)) {
            error = "Invalid or duplicate material property: " + tag + " " + key;
            return false;
        }
        auto& property = parsed.overrides[key];
        property.type = kind->first;
        if (property.type==Type::Texture2D) {
            if (!(input >> std::quoted(property.texture)) || property.texture.empty()) {
                error = "Missing texture for " + key;
                return false;
            }
        } else {
            const int count = property.type==Type::Color || property.type==Type::Vector ? 4 : 1;
            for (int i=0; i<count; ++i) {
                auto& n = property.value.Data()[i];
                if (!(input >> n) || !std::isfinite(n)) {
                    error = "Invalid number for " + key;
                    return false;
                }
            }
        }
    }
    out = std::move(parsed);
    error.clear();
    return true;
}

std::string WriteMaterialData(const MaterialData& data) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << "Fire2D.Material 1\nshader " << std::quoted(data.shader) << '\n'
           << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto& [key,property] : data.overrides) {
        for (auto [type,label] : kinds) if (property.type == type) stream << label;
        stream << ' ' << std::quoted(key) << ' ';
        if (property.type == Type::Texture2D) stream << std::quoted(property.texture);
        else {
            const auto v = property.value;
            stream << v.x;
            if (property.type==Type::Color || property.type==Type::Vector)
                stream << ' ' << v.y << ' ' << v.z << ' ' << v.w;
        }
        stream << '\n';
    }
    return stream.str();
}
} // namespace IO

std::shared_ptr<Graphics::Material> AssetManager::CreateMaterial(const IO::MaterialData& data,
                                                                  std::string& error) {
    auto shader = LoadShader(data.shader);
    if (!shader) { error = "Cannot resolve shader " + data.shader; return {}; }
    auto material = std::make_shared<Graphics::Material>(shader);
    using Type = IO::ShaderProperty::Type;
    for (const auto& p : shader->Properties()) {
        auto it = data.overrides.find(p.name);
        if (it==data.overrides.end() || it->second.type!=p.type) continue;
        const auto& value = it->second;
        if (p.type==Type::Texture2D) {
            auto tex = LoadTexture(value.texture);
            if (!tex) { error = "Cannot resolve texture " + value.texture; return {}; }
            material->SetTexture(p.name,tex);
        } else if (p.type==Type::Float || p.type==Type::Range) {
            float n = value.value.x;
            if (p.type==Type::Range && p.rangeMin<=p.rangeMax) n = std::clamp(n,p.rangeMin,p.rangeMax);
            material->SetFloat(p.name,n);
        } else if (p.type==Type::Color) {
            const auto& v = value.value;
            material->SetColor(p.name,Color{v.x,v.y,v.z,v.w});
        } else material->SetVec4(p.name,value.value);
    }
    error.clear();
    return material;
}

std::shared_ptr<Graphics::Material> AssetManager::GetCachedMaterial(const std::string& key) const {
    auto found = m_Materials.find(key);
    return found==m_Materials.end() ? nullptr : found->second.lock();
}

void AssetManager::CacheMaterial(const std::string& key, const std::shared_ptr<Graphics::Material>& material) {
    if (!material) return;
    m_Materials[key] = material;
    m_FrameKeepAlive.push_back(material);
}

void AssetManager::UnregisterMaterial(const std::string& key, const Graphics::Material* expected) {
    auto it = m_Materials.find(key);
    if (it!=m_Materials.end() && it->second.lock().get()==expected) m_Materials.erase(it);
}

std::shared_ptr<Graphics::Material> AssetManager::LoadMaterial(const std::string& key) {
    if (auto existing = GetCachedMaterial(key)) return existing;
    if (key.starts_with("guid://")) return {};
    // A packaged model owns its materials and embedded textures. Index by
    // submesh slot in this immutable .fmesh, never by editor import ID.
    constexpr std::string_view suffix = ".fmesh#material=";
    if (auto pos = key.rfind(suffix); pos != std::string::npos && key.starts_with("fres://")) {
        size_t slot = 0;
        const auto* end = key.data() + key.size();
        auto [next, ec] = std::from_chars(key.data() + pos + suffix.size(), end, slot);
        if (ec != std::errc{} || next != end) return {};
        auto model = LoadModel(key.substr(0, key.find('#', pos)));
        if (!model || slot >= model->materials.size()) return {};
        auto material = model->materials[slot];
        CacheMaterial(key, material);
        return material;
    }
    if (key == "builtin://Materials/SimpleLit") {
        auto shader = LoadShader("builtin://Shaders/SimpleLit");
        if (!shader) return {};
        auto material = std::make_shared<Graphics::Material>(shader);
        CacheMaterial(key,material);
        return material;
    }
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(key,bytes) || bytes.empty()) return {};
    IO::MaterialData data;
    std::string error;
    if (!IO::ReadMaterialData({reinterpret_cast<const char*>(bytes.data()),bytes.size()},data,error)) {
        FIRE2D_ERROR(error);
        return {};
    }
    auto material = CreateMaterial(data,error);
    if (material) CacheMaterial(key,material);
    else FIRE2D_ERROR(error);
    return material;
}

std::shared_ptr<Graphics::Material> Assets::LoadMaterial(const std::string& key) {
    auto* manager = Assets::Current();
    return manager ? manager->LoadMaterial(key) : nullptr;
}
} // namespace Fire2D
