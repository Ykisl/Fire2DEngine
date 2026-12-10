#pragma once

#include "Types.h"
#include "Fire2D/IO/Serialization/Reader.h"

namespace Fire2D::IO::Serialization::Iris {

class Reader : public Serialization::Reader {
public:
    explicit Reader(std::span<const uint8_t> data);

    using Serialization::Reader::Read;
    using Serialization::Reader::ReadNext;

    bool BeginObject() override;
    bool BeginArray() override;
    ReadStatus BeginObject(FieldId id) override;
    ReadStatus BeginArray(FieldId id) override;
    bool EndObject() override;
    bool EndArray() override;

    uint32_t ArraySize() const override;
    ReadStatus Find(FieldId id, FieldView& out);

    ReadStatus ReadNull(FieldId id) override;
    ReadStatus ReadNextNull() override;
    ReadStatus ReadObjectRef(FieldId id, ObjectId& value) override;
    ReadStatus ReadNextObjectRef(ObjectId& value) override;
    ReadStatus ReadAssetRef(FieldId id, std::string& value) override;
    ReadStatus ReadNextAssetRef(std::string& value) override;
    ReadStatus Read(FieldId id, bool& value) override;
    ReadStatus ReadNext(bool& value) override;
    ReadStatus Read(FieldId id, std::string& value) override;
    ReadStatus ReadNext(std::string& value) override;
    ReadStatus Read(FieldId id, std::vector<uint8_t>& value) override;
    ReadStatus ReadNext(std::vector<uint8_t>& value) override;
    ReadStatus ReadBytes(FieldId id, std::span<const uint8_t>& value) override;
    ReadStatus ReadNextBytes(std::span<const uint8_t>& value) override;

    bool Finish() override;
    bool Valid() const override { return !m_Error; }
    const Error& LastError() const override { return m_Error; }

private:
    enum class ScopeKind : uint8_t { Object, Array };

    struct Scope {
        ScopeKind   kind;
        std::size_t begin;
        std::size_t cursor;
        std::size_t end;
        uint32_t    count;
        uint32_t    index;
    };

    bool BeginRootOrElement(WireType expected);
    ReadStatus PushValue(const FieldView& field);
    ReadStatus NextValue(FieldView& out);

    ReadStatus Decode(const FieldView& field, bool& value);
    ReadStatus Decode(const FieldView& field, int64_t& value);
    ReadStatus Decode(const FieldView& field, uint64_t& value);
    ReadStatus Decode(const FieldView& field, double& value);
    ReadStatus DecodeText(const FieldView& field, WireType expected, std::string& value);
    ReadStatus DecodeBytes(const FieldView& field, std::span<const uint8_t>& value);
    ReadStatus DecodeObjectRef(const FieldView& field, ObjectId& value);
    ReadStatus CheckType(const FieldView& field, WireType expected) const;

    ReadStatus ReadSigned(FieldId id, int64_t& value) override;
    ReadStatus ReadUnsigned(FieldId id, uint64_t& value) override;
    ReadStatus ReadFloat(FieldId id, double& value) override;
    ReadStatus ReadNextSigned(int64_t& value) override;
    ReadStatus ReadNextUnsigned(uint64_t& value) override;
    ReadStatus ReadNextFloat(double& value) override;
    ReadStatus Fail(std::size_t offset, std::string_view message) override;

    std::span<const uint8_t> m_Data;
    std::vector<Scope>     m_Scopes;
    Error                  m_Error;
    std::size_t            m_RootEnd = 0;
    bool                   m_RootStarted = false;
    bool                   m_RootClosed = false;
};

} // namespace Fire2D::IO::Serialization::Iris
