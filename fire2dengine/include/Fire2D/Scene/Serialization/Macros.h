#pragma once

#include "SceneTypeRegistry.h"
#include "Fire2D/IO/Serialization/Macros.h"

#define FIRE2D_COMPONENT(Type, Base, StableName)                                                   \
public:                                                                                           \
    using Fire2DReflectionType = Type;                                                            \
    static constexpr ::Fire2D::IO::Serialization::TypeId Fire2DTypeId() {                         \
        return ::Fire2D::IO::Serialization::TypeIdOf(StableName);                                  \
    }                                                                                             \
    inline static const bool Fire2DSceneTypeRegistered = [] {                                     \
        return ::Fire2D::SceneTypeRegistry::Instance().RegisterComponent<Type, Base>(              \
            Fire2DTypeId(), StableName);                                                          \
    }();

#define FIRE2D_GAME_OBJECT(Type, Base, StableName)                                                 \
public:                                                                                           \
    using Fire2DReflectionType = Type;                                                            \
    static constexpr ::Fire2D::IO::Serialization::TypeId Fire2DTypeId() {                         \
        return ::Fire2D::IO::Serialization::TypeIdOf(StableName);                                  \
    }                                                                                             \
    inline static const bool Fire2DSceneTypeRegistered = [] {                                     \
        return ::Fire2D::SceneTypeRegistry::Instance().RegisterGameObject<Type, Base>(             \
            Fire2DTypeId(), StableName);                                                          \
    }();
