#pragma once

#include "Types.h"

#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Fire2D::IO::Serialization {

class Writer {
public:
    virtual ~Writer() = default;

    virtual bool BeginObject() = 0;
    virtual bool BeginObject(FieldId id) = 0;
    virtual bool EndObject() = 0;
    virtual bool BeginArray() = 0;
    virtual bool BeginArray(FieldId id) = 0;
    virtual bool EndArray() = 0;

    virtual bool WriteNull() = 0;
    virtual bool WriteNull(FieldId id) = 0;
    virtual bool Write(bool value) = 0;
    virtual bool Write(FieldId id, bool value) = 0;
    virtual bool Write(const char* value) = 0;
    virtual bool Write(FieldId id, const char* value) = 0;
    virtual bool Write(std::string_view value) = 0;
    virtual bool Write(FieldId id, std::string_view value) = 0;
    virtual bool Write(std::span<const uint8_t> value) = 0;
    virtual bool Write(FieldId id, std::span<const uint8_t> value) = 0;
    virtual bool Write(const std::vector<uint8_t>& value) = 0;
    virtual bool Write(FieldId id, const std::vector<uint8_t>& value) = 0;
    virtual bool WriteObjectRef(ObjectId value) = 0;
    virtual bool WriteObjectRef(FieldId id, ObjectId value) = 0;
    virtual bool WriteAssetRef(std::string_view value) = 0;
    virtual bool WriteAssetRef(FieldId id, std::string_view value) = 0;

    template <class T>
        requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
    bool Write(T value) {
        if constexpr (std::is_signed_v<T>) return WriteSigned(static_cast<int64_t>(value));
        else                               return WriteUnsigned(static_cast<uint64_t>(value));
    }

    template <class T>
        requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
    bool Write(FieldId id, T value) {
        if constexpr (std::is_signed_v<T>) return WriteSigned(id, static_cast<int64_t>(value));
        else                               return WriteUnsigned(id, static_cast<uint64_t>(value));
    }

    template <class T>
        requires std::is_floating_point_v<T>
    bool Write(T value) {
        return WriteFloat(static_cast<double>(value));
    }

    template <class T>
        requires std::is_floating_point_v<T>
    bool Write(FieldId id, T value) {
        return WriteFloat(id, static_cast<double>(value));
    }

    template <class T>
        requires std::is_enum_v<T>
    bool Write(T value) {
        return Write(static_cast<std::underlying_type_t<T>>(value));
    }

    template <class T>
        requires std::is_enum_v<T>
    bool Write(FieldId id, T value) {
        return Write(id, static_cast<std::underlying_type_t<T>>(value));
    }

    template <class T>
    bool Write(const std::vector<T>& values) {
        if (!BeginArray()) return false;
        for (const auto& value : values)
            if (!Write(value)) return false;
        return EndArray();
    }

    template <class T>
    bool Write(FieldId id, const std::vector<T>& values) {
        if (!BeginArray(id)) return false;
        for (const auto& value : values)
            if (!Write(value)) return false;
        return EndArray();
    }

    void SetUserData(void* value) { m_UserData = value; }
    void* UserData() const { return m_UserData; }

    virtual bool Finish() = 0;
    virtual bool Valid() const = 0;
    virtual const Error& LastError() const = 0;

protected:
    virtual bool WriteSigned(int64_t value) = 0;
    virtual bool WriteSigned(FieldId id, int64_t value) = 0;
    virtual bool WriteUnsigned(uint64_t value) = 0;
    virtual bool WriteUnsigned(FieldId id, uint64_t value) = 0;
    virtual bool WriteFloat(double value) = 0;
    virtual bool WriteFloat(FieldId id, double value) = 0;

private:
    void* m_UserData = nullptr;
};

} // namespace Fire2D::IO::Serialization
