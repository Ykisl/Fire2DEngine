#pragma once

#include "Reader.h"
#include "Writer.h"
#include "Fire2D/IO/Serialization/CoreExport.h"

#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Fire2D::IO::Serialization {

template <class T>
struct FieldAdapter;

struct EnumValueInfo {
    std::string name;
    int64_t value = 0;
};

struct EnumInfo {
    std::vector<EnumValueInfo> values;
    std::function<int64_t(const void*)> get;
    std::function<void(void*, int64_t)> set;
};

struct FieldInfo {
    FieldId id = 0;
    std::string name;
    std::size_t order = 0;
    const std::type_info* valueType = nullptr;
    std::optional<EnumInfo> enumInfo;
    std::function<const void*(const void*)> get;
    std::function<void*(void*)> getMutable;
    std::function<bool(const void*, Writer&)> write;
    std::function<ReadStatus(void*, Reader&)> read;
};

struct TypeInfo {
    TypeId id = 0;
    TypeId baseId = 0;
    std::string name;
    const std::type_info* runtimeType = nullptr;
    std::function<void*(void*)> toBase;
    std::function<const void*(const void*)> toBaseConst;
    std::vector<FieldInfo> fields;
    std::size_t nextFieldOrder = 0;
};

class FIRE2D_SERIALIZATION_CORE_EXPORT TypeRegistry {
public:
    static TypeRegistry& Instance();

    template <class T>
    bool RegisterType(TypeId id, std::string name) {
        TypeInfo info;
        info.id = id;
        info.name = std::move(name);
        info.runtimeType = &typeid(T);
        return RegisterType(std::move(info));
    }

    template <class T, class Base>
    bool RegisterType(TypeId id, std::string name, TypeId baseId) {
        TypeInfo info;
        info.id = id;
        info.baseId = baseId;
        info.name = std::move(name);
        info.runtimeType = &typeid(T);
        info.toBase = [](void* object) -> void* {
            return static_cast<Base*>(static_cast<T*>(object));
        };
        info.toBaseConst = [](const void* object) -> const void* {
            return static_cast<const Base*>(static_cast<const T*>(object));
        };
        return RegisterType(std::move(info));
    }

    template <class Owner, class Member>
    bool RegisterField(TypeId ownerId, std::string_view name, Member Owner::* member, FieldId id = 0,
                       std::initializer_list<EnumValueInfo> enumValues = {}) {
        FieldInfo field;
        field.id = id == 0 ? FieldIdOf(name) : id;
        field.name = std::string(name);
        field.valueType = &typeid(Member);
        field.get = [member](const void* object) -> const void* {
            const auto& typed = *static_cast<const Owner*>(object);
            return &(typed.*member);
        };
        field.getMutable = [member](void* object) -> void* {
            auto& typed = *static_cast<Owner*>(object);
            return &(typed.*member);
        };
        field.write = [member, id = field.id](const void* object, Writer& writer) {
            const auto& typed = *static_cast<const Owner*>(object);
            return FieldAdapter<Member>::Write(id, typed.*member, writer);
        };
        field.read = [member, id = field.id](void* object, Reader& reader) {
            auto& typed = *static_cast<Owner*>(object);
            return FieldAdapter<Member>::Read(id, typed.*member, reader);
        };
        if (enumValues.size() != 0) {
            if constexpr (!std::is_enum_v<Member>) {
                return Fail("enum values require an enum field: " + std::string(name));
            } else {
                field.enumInfo = EnumInfo{};
                field.enumInfo->values = enumValues;
                field.enumInfo->get = [](const void* object) {
                    return static_cast<int64_t>(static_cast<std::underlying_type_t<Member>>(
                        *static_cast<const Member*>(object)));
                };
                field.enumInfo->set = [](void* object, int64_t value) {
                    auto& typed = *static_cast<Member*>(object);
                    typed = static_cast<Member>(static_cast<std::underlying_type_t<Member>>(value));
                };
            }
        }
        return RegisterField(ownerId, std::move(field));
    }

    template <class Owner, class Member>
        requires std::is_enum_v<Member>
    bool RegisterEnumField(TypeId ownerId, std::string_view name, Member Owner::* member, FieldId id,
                           std::initializer_list<EnumValueInfo> values) {
        return RegisterField(ownerId, name, member, id, values);
    }

    const TypeInfo* Find(TypeId id) const;
    bool Write(TypeId id, const void* object, Writer& writer, Error& error) const;
    bool Read(TypeId id, void* object, Reader& reader, Error& error) const;
    std::string LastError() const;

private:
    bool RegisterType(TypeInfo info);
    bool RegisterField(TypeId ownerId, FieldInfo field);
    bool WriteType(TypeId id, const void* object, Writer& writer, Error& error, uint32_t depth) const;
    bool ReadType(TypeId id, void* object, Reader& reader, Error& error, uint32_t depth) const;
    bool Fail(std::string message);

    mutable std::mutex m_Mutex;
    std::unordered_map<TypeId, std::unique_ptr<TypeInfo>> m_Types;
    std::string m_LastError;
};

template <class T>
struct FieldAdapter {
    static bool Write(FieldId id, const T& value, Writer& writer) {
        if constexpr (requires { T::Fire2DTypeId(); }) {
            if (!writer.BeginObject(id)) return false;
            Error error;
            if (!TypeRegistry::Instance().Write(T::Fire2DTypeId(), &value, writer, error)) return false;
            return writer.EndObject();
        } else {
            return writer.Write(id, value);
        }
    }

    static ReadStatus Read(FieldId id, T& value, Reader& reader) {
        if constexpr (requires { T::Fire2DTypeId(); }) {
            const ReadStatus begin = reader.BeginObject(id);
            if (begin != ReadStatus::Ok) return begin;
            Error error;
            if (!TypeRegistry::Instance().Read(T::Fire2DTypeId(), &value, reader, error)) return ReadStatus::Error;
            return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
        } else {
            return reader.Read(id, value);
        }
    }
};

template <class T>
struct FieldAdapter<AssetRef<T>> {
    static bool Write(FieldId id, const AssetRef<T>& value, Writer& writer) {
        return writer.WriteAssetRef(id, value.uri);
    }

    static ReadStatus Read(FieldId id, AssetRef<T>& value, Reader& reader) {
        return reader.ReadAssetRef(id, value.uri);
    }
};

} // namespace Fire2D::IO::Serialization
