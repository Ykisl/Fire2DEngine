#pragma once

#include "Fire2D/IO/Serialization/TypeRegistry.h"
#include "Fire2D/Scene/Serialization/Export.h"
#include "Fire2D/Scene/Scene.h"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <vector>

namespace Fire2D {

using IO::Serialization::TypeId;
using IO::Serialization::TypeRegistry;

enum class SceneTypeKind : uint8_t {
    Component,
    GameObject,
};

struct SceneTypeInfo {
    TypeId id = 0;
    SceneTypeKind kind = SceneTypeKind::Component;
    std::string name;
    const std::type_info* runtimeType = nullptr;
    std::function<Component*(GameObject&)> createComponent;
    std::function<GameObject*(Scene&)> createGameObject;
};

class FIRE2D_SCENE_SERIALIZATION_EXPORT SceneTypeRegistry {
public:
    static SceneTypeRegistry& Instance();

    template <class T, class Base>
    bool RegisterComponent(TypeId id, std::string name) {
        static_assert(std::is_base_of_v<Component, T>);
        return RegisterReflection<T, Base>(id, name) && RegisterComponentFactory<T>(id, std::move(name));
    }

    template <class T, class Base>
    bool RegisterGameObject(TypeId id, std::string name) {
        static_assert(std::is_base_of_v<GameObject, T>);
        return RegisterReflection<T, Base>(id, name) && RegisterGameObjectFactory<T>(id, std::move(name));
    }

    template <class T>
    bool RegisterComponentFactory(TypeId id, std::string name) {
        static_assert(std::is_base_of_v<Component, T>);
        SceneTypeInfo info;
        info.id = id;
        info.kind = SceneTypeKind::Component;
        info.name = std::move(name);
        info.runtimeType = &typeid(T);
        info.createComponent = [](GameObject& object) -> Component* {
            return object.AddComponentDeferred<T>();
        };
        return Register(std::move(info));
    }

    template <class T>
    bool RegisterGameObjectFactory(TypeId id, std::string name) {
        static_assert(std::is_base_of_v<GameObject, T>);
        SceneTypeInfo info;
        info.id = id;
        info.kind = SceneTypeKind::GameObject;
        info.name = std::move(name);
        info.runtimeType = &typeid(T);
        info.createGameObject = [](Scene& scene) -> GameObject* {
            return scene.InstantiateDeferred<T>();
        };
        return Register(std::move(info));
    }

    template <class T>
    bool RegisterComponent(TypeId id, std::string name) {
        return RegisterComponent<T, Component>(id, std::move(name));
    }

    template <class T>
    bool RegisterGameObject(TypeId id, std::string name) {
        return RegisterGameObject<T, GameObject>(id, std::move(name));
    }

    const SceneTypeInfo* Find(TypeId id) const;
    const SceneTypeInfo* Find(const std::type_info& type) const;
    std::vector<SceneTypeInfo> RegisteredTypes() const;
    std::string LastError() const;

private:
    template <class T, class Base>
    bool RegisterReflection(TypeId id, const std::string& name) {
        if constexpr (requires { Base::Fire2DTypeId(); })
            return TypeRegistry::Instance().RegisterType<T, Base>(id, name, Base::Fire2DTypeId());
        else
            return TypeRegistry::Instance().RegisterType<T>(id, name);
    }

    bool Register(SceneTypeInfo info);
    bool Fail(std::string message);

    mutable std::mutex m_Mutex;
    std::unordered_map<TypeId, std::unique_ptr<SceneTypeInfo>> m_Types;
    std::string m_LastError;
};

FIRE2D_SCENE_SERIALIZATION_EXPORT void RegisterBuiltinSceneTypes();

} // namespace Fire2D
