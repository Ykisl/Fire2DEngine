#pragma once

#include "Types.h"
#include "Fire2D/IO/Serialization/Writer.h"

namespace Fire2D::IO::Serialization::Iris {

class Writer : public Serialization::Writer {
public:
    Writer();

    using Serialization::Writer::Write;

    bool BeginObject() override;
    bool BeginObject(FieldId id) override;
    bool EndObject() override;
    bool BeginArray() override;
    bool BeginArray(FieldId id) override;
    bool EndArray() override;

    bool WriteNull() override;
    bool WriteNull(FieldId id) override;
    bool Write(bool value) override;
    bool Write(FieldId id, bool value) override;
    bool Write(const char* value) override;
    bool Write(FieldId id, const char* value) override;
    bool Write(std::string_view value) override;
    bool Write(FieldId id, std::string_view value) override;
    bool Write(std::span<const uint8_t> value) override;
    bool Write(FieldId id, std::span<const uint8_t> value) override;
    bool Write(const std::vector<uint8_t>& value) override;
    bool Write(FieldId id, const std::vector<uint8_t>& value) override;
    bool WriteObjectRef(ObjectId value) override;
    bool WriteObjectRef(FieldId id, ObjectId value) override;
    bool WriteAssetRef(std::string_view value) override;
    bool WriteAssetRef(FieldId id, std::string_view value) override;

    bool Finish() override;
    bool Valid() const override { return !m_Error; }
    const Error& LastError() const override { return m_Error; }

    const std::vector<uint8_t>& Data() const { return m_Data; }
    std::vector<uint8_t> TakeData();

private:
    enum class ScopeKind : uint8_t { Object, Array };

    struct Scope {
        ScopeKind   kind;
        std::size_t sizeOffset;
        std::size_t countOffset;
        uint32_t    count;
    };

    bool BeginContainer(ScopeKind kind);
    bool BeginContainer(FieldId id, ScopeKind kind);
    bool EndContainer(ScopeKind kind);

    bool WriteSigned(int64_t value) override;
    bool WriteSigned(FieldId id, int64_t value) override;
    bool WriteUnsigned(uint64_t value) override;
    bool WriteUnsigned(FieldId id, uint64_t value) override;
    bool WriteFloat(double value) override;
    bool WriteFloat(FieldId id, double value) override;

    bool Put(WireType type, std::span<const uint8_t> payload);
    bool Put(FieldId id, WireType type, std::span<const uint8_t> payload);
    bool CanPutField();
    bool CanPutElement();
    bool Fail(std::string_view message);

    std::vector<uint8_t> m_Data;
    std::vector<Scope>   m_Scopes;
    Error                m_Error;
    bool                 m_HasRoot = false;
};

} // namespace Fire2D::IO::Serialization::Iris
