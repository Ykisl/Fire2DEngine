#pragma once

#include "TypeRegistry.h"

#define FIRE2D_SERIALIZABLE(Type, StableName)                                                       \
public:                                                                                           \
    using Fire2DReflectionType = Type;                                                            \
    static constexpr ::Fire2D::IO::Serialization::TypeId Fire2DTypeId() {                         \
        return ::Fire2D::IO::Serialization::TypeIdOf(StableName);                                  \
    }                                                                                             \
    inline static const bool Fire2DTypeRegistered = [] {                                          \
        return ::Fire2D::IO::Serialization::TypeRegistry::Instance().RegisterType<Type>(           \
            Fire2DTypeId(), StableName);                                                          \
    }();

#define FIRE2D_SERIALIZABLE_BASE(Type, Base, StableName)                                           \
public:                                                                                           \
    using Fire2DReflectionType = Type;                                                            \
    static constexpr ::Fire2D::IO::Serialization::TypeId Fire2DTypeId() {                         \
        return ::Fire2D::IO::Serialization::TypeIdOf(StableName);                                  \
    }                                                                                             \
    inline static const bool Fire2DTypeRegistered = [] {                                          \
        return ::Fire2D::IO::Serialization::TypeRegistry::Instance().RegisterType<Type, Base>(     \
            Fire2DTypeId(), StableName, Base::Fire2DTypeId());                                    \
    }();

#define FIRE2D_SERIALIZE_FIELD_DETAIL(Field, Id)                                                   \
    inline static const bool Fire2DFieldRegistered_##Field = [] {                                  \
        return ::Fire2D::IO::Serialization::TypeRegistry::Instance().RegisterField(                \
            Fire2DReflectionType::Fire2DTypeId(), #Field, &Fire2DReflectionType::Field, Id);       \
    }();

#define FIRE2D_SERIALIZE_FIELD(Field)                                                              \
    FIRE2D_SERIALIZE_FIELD_DETAIL(Field, 0)

#define FIRE2D_SERIALIZE_FIELD_ID(Field, Id)                                                       \
    FIRE2D_SERIALIZE_FIELD_DETAIL(Field, Id)

#define FIRE2D_DETAIL_CAT_I(A, B) A##B
#define FIRE2D_DETAIL_CAT(A, B) FIRE2D_DETAIL_CAT_I(A, B)
#define FIRE2D_DETAIL_NARG(...) FIRE2D_DETAIL_NARG_I(__VA_ARGS__, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1)
#define FIRE2D_DETAIL_NARG_I(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, _16, N, ...) N
#define FIRE2D_DETAIL_FOR_EACH_1(M, D, X) M(D, X)
#define FIRE2D_DETAIL_FOR_EACH_2(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_1(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_3(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_2(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_4(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_3(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_5(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_4(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_6(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_5(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_7(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_6(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_8(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_7(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_9(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_8(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_10(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_9(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_11(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_10(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_12(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_11(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_13(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_12(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_14(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_13(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_15(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_14(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH_16(M, D, X, ...) M(D, X) FIRE2D_DETAIL_FOR_EACH_15(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_FOR_EACH(M, D, ...) \
    FIRE2D_DETAIL_CAT(FIRE2D_DETAIL_FOR_EACH_, FIRE2D_DETAIL_NARG(__VA_ARGS__))(M, D, __VA_ARGS__)
#define FIRE2D_DETAIL_ENUM_VALUE(Field, Value)                                                     \
    { #Value, static_cast<int64_t>(decltype(Fire2DReflectionType::Field)::Value) },

#define FIRE2D_SERIALIZE_ENUM_FIELD_DETAIL(Field, Id, ...)                                         \
    inline static const bool Fire2DFieldRegistered_##Field = [] {                                  \
        return ::Fire2D::IO::Serialization::TypeRegistry::Instance().RegisterEnumField(            \
            Fire2DReflectionType::Fire2DTypeId(), #Field, &Fire2DReflectionType::Field, Id,        \
            { FIRE2D_DETAIL_FOR_EACH(FIRE2D_DETAIL_ENUM_VALUE, Field, __VA_ARGS__) });             \
    }();

#define FIRE2D_SERIALIZE_ENUM_FIELD(Field, ...)                                                    \
    FIRE2D_SERIALIZE_ENUM_FIELD_DETAIL(Field, 0, __VA_ARGS__)

#define FIRE2D_SERIALIZE_ENUM_FIELD_ID(Field, Id, ...)                                             \
    FIRE2D_SERIALIZE_ENUM_FIELD_DETAIL(Field, Id, __VA_ARGS__)
