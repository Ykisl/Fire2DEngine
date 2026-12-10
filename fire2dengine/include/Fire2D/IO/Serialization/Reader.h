#pragma once

#include "Types.h"

#include <cmath>
#include <limits>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Fire2D::IO::Serialization {

class Reader {
public:
    virtual ~Reader() = default;

    virtual bool BeginObject() = 0;
    virtual bool BeginArray() = 0;
    virtual ReadStatus BeginObject(FieldId id) = 0;
    virtual ReadStatus BeginArray(FieldId id) = 0;
    virtual bool EndObject() = 0;
    virtual bool EndArray() = 0;
    virtual uint32_t ArraySize() const = 0;

    virtual ReadStatus ReadNull(FieldId id) = 0;
    virtual ReadStatus ReadNextNull() = 0;
    virtual ReadStatus ReadObjectRef(FieldId id, ObjectId& value) = 0;
    virtual ReadStatus ReadNextObjectRef(ObjectId& value) = 0;
    virtual ReadStatus ReadAssetRef(FieldId id, std::string& value) = 0;
    virtual ReadStatus ReadNextAssetRef(std::string& value) = 0;
    virtual ReadStatus Read(FieldId id, bool& value) = 0;
    virtual ReadStatus ReadNext(bool& value) = 0;
    virtual ReadStatus Read(FieldId id, std::string& value) = 0;
    virtual ReadStatus ReadNext(std::string& value) = 0;
    virtual ReadStatus Read(FieldId id, std::vector<uint8_t>& value) = 0;
    virtual ReadStatus ReadNext(std::vector<uint8_t>& value) = 0;
    virtual ReadStatus ReadBytes(FieldId id, std::span<const uint8_t>& value) = 0;
    virtual ReadStatus ReadNextBytes(std::span<const uint8_t>& value) = 0;

    template <class T>
        requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
    ReadStatus Read(FieldId id, T& value) {
        if constexpr (std::is_signed_v<T>) {
            int64_t raw = 0;
            const ReadStatus status = ReadSigned(id, raw);
            if (status != ReadStatus::Ok) return status;
            if (raw < static_cast<int64_t>(std::numeric_limits<T>::min()) ||
                raw > static_cast<int64_t>(std::numeric_limits<T>::max()))
                return Fail(0, "signed integer is out of range");
            value = static_cast<T>(raw);
            return ReadStatus::Ok;
        } else {
            uint64_t raw = 0;
            const ReadStatus status = ReadUnsigned(id, raw);
            if (status != ReadStatus::Ok) return status;
            if (raw > static_cast<uint64_t>(std::numeric_limits<T>::max()))
                return Fail(0, "unsigned integer is out of range");
            value = static_cast<T>(raw);
            return ReadStatus::Ok;
        }
    }

    template <class T>
        requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
    ReadStatus ReadNext(T& value) {
        if constexpr (std::is_signed_v<T>) {
            int64_t raw = 0;
            const ReadStatus status = ReadNextSigned(raw);
            if (status != ReadStatus::Ok) return status;
            if (raw < static_cast<int64_t>(std::numeric_limits<T>::min()) ||
                raw > static_cast<int64_t>(std::numeric_limits<T>::max()))
                return Fail(0, "signed integer is out of range");
            value = static_cast<T>(raw);
            return ReadStatus::Ok;
        } else {
            uint64_t raw = 0;
            const ReadStatus status = ReadNextUnsigned(raw);
            if (status != ReadStatus::Ok) return status;
            if (raw > static_cast<uint64_t>(std::numeric_limits<T>::max()))
                return Fail(0, "unsigned integer is out of range");
            value = static_cast<T>(raw);
            return ReadStatus::Ok;
        }
    }

    template <class T>
        requires std::is_floating_point_v<T>
    ReadStatus Read(FieldId id, T& value) {
        double raw = 0;
        const ReadStatus status = ReadFloat(id, raw);
        if (status != ReadStatus::Ok) return status;
        return AssignFloat(raw, value);
    }

    template <class T>
        requires std::is_floating_point_v<T>
    ReadStatus ReadNext(T& value) {
        double raw = 0;
        const ReadStatus status = ReadNextFloat(raw);
        if (status != ReadStatus::Ok) return status;
        return AssignFloat(raw, value);
    }

    template <class T>
        requires std::is_enum_v<T>
    ReadStatus Read(FieldId id, T& value) {
        std::underlying_type_t<T> raw{};
        const ReadStatus status = Read(id, raw);
        if (status == ReadStatus::Ok) value = static_cast<T>(raw);
        return status;
    }

    template <class T>
        requires std::is_enum_v<T>
    ReadStatus ReadNext(T& value) {
        std::underlying_type_t<T> raw{};
        const ReadStatus status = ReadNext(raw);
        if (status == ReadStatus::Ok) value = static_cast<T>(raw);
        return status;
    }

    template <class T>
    ReadStatus Read(FieldId id, std::vector<T>& values) {
        const ReadStatus begin = BeginArray(id);
        if (begin != ReadStatus::Ok) return begin;
        std::vector<T> result;
        result.reserve(ArraySize());
        for (uint32_t i = 0; i < ArraySize(); ++i) {
            T value{};
            const ReadStatus status = ReadNext(value);
            if (status != ReadStatus::Ok) return status;
            result.push_back(std::move(value));
        }
        if (!EndArray()) return ReadStatus::Error;
        values = std::move(result);
        return ReadStatus::Ok;
    }

    template <class T>
    ReadStatus ReadNext(std::vector<T>& values) {
        if (!BeginArray()) return ReadStatus::Error;
        std::vector<T> result;
        result.reserve(ArraySize());
        for (uint32_t i = 0; i < ArraySize(); ++i) {
            T value{};
            const ReadStatus status = ReadNext(value);
            if (status != ReadStatus::Ok) return status;
            result.push_back(std::move(value));
        }
        if (!EndArray()) return ReadStatus::Error;
        values = std::move(result);
        return ReadStatus::Ok;
    }

    void SetUserData(void* value) { m_UserData = value; }
    void* UserData() const { return m_UserData; }

    virtual bool Finish() = 0;
    virtual bool Valid() const = 0;
    virtual const Error& LastError() const = 0;

protected:
    virtual ReadStatus ReadSigned(FieldId id, int64_t& value) = 0;
    virtual ReadStatus ReadUnsigned(FieldId id, uint64_t& value) = 0;
    virtual ReadStatus ReadFloat(FieldId id, double& value) = 0;
    virtual ReadStatus ReadNextSigned(int64_t& value) = 0;
    virtual ReadStatus ReadNextUnsigned(uint64_t& value) = 0;
    virtual ReadStatus ReadNextFloat(double& value) = 0;
    virtual ReadStatus Fail(std::size_t offset, std::string_view message) = 0;

private:
    template <class T>
    ReadStatus AssignFloat(double raw, T& value) {
        if (std::isfinite(raw) && std::fabs(raw) > static_cast<double>(std::numeric_limits<T>::max()))
            return Fail(0, "floating-point value is out of range");
        value = static_cast<T>(raw);
        return ReadStatus::Ok;
    }

    void* m_UserData = nullptr;
};

} // namespace Fire2D::IO::Serialization
