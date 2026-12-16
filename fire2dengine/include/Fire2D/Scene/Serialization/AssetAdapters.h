#pragma once

#include "Fire2D/Core/AssetManager.h"
#include "UnresolvedAsset.h"
#include "Fire2D/IO/Serialization/TypeRegistry.h"

#include <charconv>
#include <memory>
#include <string>
#include <type_traits>

namespace Fire2D::IO::Serialization {

template <class T>
std::shared_ptr<T> LoadSceneAsset(AssetManager& manager, const std::string& key) {
    if constexpr (std::is_same_v<T, Graphics::Texture>) return manager.LoadTexture(key);
    else if constexpr (std::is_same_v<T, Sprite>) return manager.LoadSpriteAsset(key);
    else if constexpr (std::is_same_v<T, Graphics::Material>) return manager.LoadMaterial(key);
    else if constexpr (std::is_same_v<T, Graphics::Shader>) return manager.LoadShader(key);
    else if constexpr (std::is_same_v<T, Graphics::RayTracingShader>) return manager.LoadRayTracingShader(key);
    else if constexpr (std::is_same_v<T, AudioClip>) return manager.LoadAudioClip(key);
    else if constexpr (std::is_same_v<T, SoundFont>) return manager.LoadSoundFont(key);
    else if constexpr (std::is_same_v<T, Graphics::SpriteAtlas>) return manager.LoadSpriteAtlas(key);
    else if constexpr (std::is_same_v<T, Graphics::Mesh>) return manager.LoadMesh(key);
    else if constexpr (std::is_same_v<T, Graphics::Model>) return manager.LoadModel(key);
    else if constexpr (std::is_same_v<T, const Json::Value>) return manager.LoadJson(key);
    else if constexpr (std::is_same_v<T, Graphics::Font>) {
        const auto separator = key.find_last_of('@');
        if (separator != std::string::npos) {
            int pixelSize = 0;
            const char* begin = key.data() + separator + 1;
            const char* end = key.data() + key.size();
            const auto result = std::from_chars(begin, end, pixelSize);
            if (result.ec == std::errc{} && result.ptr == end)
                return manager.LoadFont(key.substr(0, separator), static_cast<float>(pixelSize));
        }
        return manager.LoadFont(key);
    }
    else return nullptr;
}

template<class T>
bool ReadSceneAsset(Reader& reader, const std::string& key, std::shared_ptr<T>& value) {
    if (key.empty()) {
        value.reset();
        return true;
    }
    auto* manager = Fire2D::Assets::Current();
    auto asset = manager ? LoadSceneAsset<T>(*manager, key) : nullptr;
    if (!asset) {
        const auto* policy = dynamic_cast<const UnresolvedAssetPolicy*>(&reader);
        if (!policy || !policy->PreserveUnresolvedAsset(typeid(std::shared_ptr<T>), key)) return false;
        asset = UnresolvedAsset::Retain<T>(key);
    }
    value = std::move(asset);
    return true;
}

template <class T>
struct FieldAdapter<std::shared_ptr<T>> {
    static bool Write(FieldId id, const std::shared_ptr<T>& value, Writer& writer) {
        if (!value) return writer.WriteAssetRef(id, UnresolvedAsset::Uri(value));
        AssetManager* manager = Fire2D::Assets::Current();
        if (!manager) return false;
        const auto key = manager->FindAssetKey(value);
        if (!key) return false;
        return writer.WriteAssetRef(id, *key);
    }

    static ReadStatus Read(FieldId id, std::shared_ptr<T>& value, Reader& reader) {
        std::string key;
        const ReadStatus status = reader.ReadAssetRef(id, key);
        if (status != ReadStatus::Ok) return status;
        return ReadSceneAsset(reader, key, value) ? ReadStatus::Ok : ReadStatus::Error;
    }
};

// Keep empty slots in place. A null entry inherits the renderer material.
template<class T>
struct FieldAdapter<std::vector<std::shared_ptr<T>>> {
    using Slots = std::vector<std::shared_ptr<T>>;
    static bool Write(FieldId id, const Slots& values, Writer& writer) {
        auto* manager = Fire2D::Assets::Current();
        if (!writer.BeginArray(id)) return false;
        for (const auto& value : values) {
            if (!value) {
                if (!writer.WriteAssetRef(UnresolvedAsset::Uri(value))) return false;
                continue;
            }
            if (!manager) return false;
            auto key = manager->FindAssetKey(value);
            if (!key || !writer.WriteAssetRef(*key)) return false;
        }
        return writer.EndArray();
    }
    static ReadStatus Read(FieldId id, Slots& values, Reader& reader) {
        const auto status = reader.BeginArray(id);
        if (status != ReadStatus::Ok) return status;
        Slots loaded;
        const auto count = reader.ArraySize();
        for (uint32_t i = 0; i < count; ++i) {
            std::string key;
            if (reader.ReadNextAssetRef(key) != ReadStatus::Ok) return ReadStatus::Error;
            if (!ReadSceneAsset(reader, key, loaded.emplace_back())) return ReadStatus::Error;
        }
        if (!reader.EndArray()) return ReadStatus::Error;
        values = std::move(loaded);
        return ReadStatus::Ok;
    }
};

} // namespace Fire2D::IO::Serialization
