#pragma once

#include "ReferenceContext.h"
#include "Fire2D/Core/WeakRef.h"
#include "Fire2D/IO/Serialization/TypeRegistry.h"

#include <type_traits>

namespace Fire2D::IO::Serialization {
namespace {

template <class T>
T* ResolveSceneObject(const Fire2D::SceneReadContext::Target& target) {
    if constexpr (std::is_base_of_v<Fire2D::Component, T>)
        return dynamic_cast<T*>(target.component);
    else if constexpr (std::is_base_of_v<Fire2D::GameObject, T>)
        return dynamic_cast<T*>(target.gameObject);
    else
        return nullptr;
}

template <class T>
const void* SceneObjectKey(T* object) {
    if constexpr (std::is_base_of_v<Fire2D::Component, T>)
        return static_cast<const Fire2D::Component*>(object);
    else if constexpr (std::is_base_of_v<Fire2D::GameObject, T>)
        return static_cast<const Fire2D::GameObject*>(object);
    else
        return object;
}

} // namespace

template <class T>
struct FieldAdapter<Fire2D::WeakRef<T>> {
    static bool Write(FieldId id, const Fire2D::WeakRef<T>& value, Writer& writer) {
        auto* context = static_cast<Fire2D::SceneWriteContext*>(writer.UserData());
        if (!context) return false;
        T* target = value.Get();
        ObjectId targetId = 0;
        if (target) {
            const auto it = context->ids.find(SceneObjectKey(target));
            if (it == context->ids.end()) return false;
            targetId = it->second;
        }
        return writer.WriteObjectRef(id, targetId);
    }

    static ReadStatus Read(FieldId id, Fire2D::WeakRef<T>& value, Reader& reader) {
        ObjectId targetId = 0;
        const ReadStatus status = reader.ReadObjectRef(id, targetId);
        if (status != ReadStatus::Ok) return status;
        if (targetId == 0) {
            value = nullptr;
            return ReadStatus::Ok;
        }
        auto* context = static_cast<Fire2D::SceneReadContext*>(reader.UserData());
        if (!context) return ReadStatus::Error;
        Fire2D::WeakRef<T>* field = &value;
        context->pending.push_back([targetId, field](Fire2D::SceneReadContext& context, Error& error) {
            const auto it = context.targets.find(targetId);
            if (it == context.targets.end()) {
                error.message = "object reference does not exist";
                return false;
            }
            T* resolved = ResolveSceneObject<T>(it->second);
            if (!resolved) {
                error.message = "object reference has an incompatible type";
                return false;
            }
            *field = resolved;
            return true;
        });
        return ReadStatus::Ok;
    }
};

template <class T>
struct FieldAdapter<T*> {
    static bool Write(FieldId id, T* value, Writer& writer) {
        auto* context = static_cast<Fire2D::SceneWriteContext*>(writer.UserData());
        if (!context) return false;
        ObjectId targetId = 0;
        if (value) {
            const auto it = context->ids.find(SceneObjectKey(value));
            if (it == context->ids.end()) return false;
            targetId = it->second;
        }
        return writer.WriteObjectRef(id, targetId);
    }

    static ReadStatus Read(FieldId id, T*& value, Reader& reader) {
        ObjectId targetId = 0;
        const ReadStatus status = reader.ReadObjectRef(id, targetId);
        if (status != ReadStatus::Ok) return status;
        if (targetId == 0) {
            value = nullptr;
            return ReadStatus::Ok;
        }
        auto* context = static_cast<Fire2D::SceneReadContext*>(reader.UserData());
        if (!context) return ReadStatus::Error;
        T** field = &value;
        context->pending.push_back([targetId, field](Fire2D::SceneReadContext& context, Error& error) {
            const auto it = context.targets.find(targetId);
            if (it == context.targets.end()) {
                error.message = "object reference does not exist";
                return false;
            }
            T* resolved = ResolveSceneObject<T>(it->second);
            if (!resolved) {
                error.message = "object reference has an incompatible type";
                return false;
            }
            *field = resolved;
            return true;
        });
        return ReadStatus::Ok;
    }
};

} // namespace Fire2D::IO::Serialization
