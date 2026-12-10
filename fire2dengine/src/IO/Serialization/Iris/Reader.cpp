#include "Fire2D/IO/Serialization/Iris/Reader.h"

#include <cstring>

namespace Fire2D::IO::Serialization::Iris {
namespace {

constexpr std::size_t kDocumentHeaderSize = 8;
constexpr std::size_t kValueHeaderSize = 5;
constexpr std::size_t kFieldHeaderSize = 13;

uint32_t ReadU32(const uint8_t* data) {
    return uint32_t(data[0]) | (uint32_t(data[1]) << 8) |
           (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
}

uint64_t ReadU64(const uint8_t* data) {
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= uint64_t(data[i]) << (i * 8);
    return value;
}

bool IsWireType(uint8_t value) {
    return value <= static_cast<uint8_t>(WireType::AssetRef);
}

} // namespace

Reader::Reader(std::span<const uint8_t> data) : m_Data(data) {
    if (m_Data.size() < kDocumentHeaderSize) {
        Fail(m_Data.size(), "document is shorter than the IRIS header");
        return;
    }
    if (m_Data[0] != 'I' || m_Data[1] != 'R' || m_Data[2] != 'I' || m_Data[3] != 'S') {
        Fail(0, "invalid IRIS magic");
        return;
    }
    if (m_Data[4] != FormatVersion) {
        Fail(4, "unsupported IRIS format version");
        return;
    }
    if (m_Data[5] != 0 || m_Data[6] != 0 || m_Data[7] != 0) {
        Fail(5, "unsupported IRIS header flags");
    }
}

bool Reader::BeginObject() {
    return BeginRootOrElement(WireType::Object);
}

bool Reader::BeginArray() {
    return BeginRootOrElement(WireType::Array);
}

ReadStatus Reader::BeginObject(FieldId id) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    if (CheckType(field, WireType::Object) != ReadStatus::Ok)
        return Fail(field.offset, "field is not an object");
    return PushValue(field);
}

ReadStatus Reader::BeginArray(FieldId id) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    if (CheckType(field, WireType::Array) != ReadStatus::Ok)
        return Fail(field.offset, "field is not an array");
    return PushValue(field);
}

bool Reader::BeginRootOrElement(WireType expected) {
    if (!Valid()) return false;
    FieldView field;
    if (m_Scopes.empty()) {
        if (m_RootStarted) {
            Fail(0, "document root was already opened");
            return false;
        }
        if (m_Data.size() < kDocumentHeaderSize + kValueHeaderSize) {
            Fail(m_Data.size(), "document is missing its root value");
            return false;
        }
        const std::size_t offset = kDocumentHeaderSize;
        const uint8_t rawType = m_Data[offset];
        if (!IsWireType(rawType)) {
            Fail(offset, "invalid root wire type");
            return false;
        }
        const uint32_t size = ReadU32(m_Data.data() + offset + 1);
        const std::size_t payload = offset + kValueHeaderSize;
        if (size > m_Data.size() - payload) {
            Fail(offset, "root value exceeds the document size");
            return false;
        }
        field = { 0, static_cast<WireType>(rawType), m_Data.subspan(payload, size), offset };
        m_RootEnd = payload + size;
        m_RootStarted = true;
    } else {
        if (NextValue(field) != ReadStatus::Ok) return false;
    }
    if (CheckType(field, expected) != ReadStatus::Ok) {
        Fail(field.offset, "unexpected root or element wire type");
        return false;
    }
    return PushValue(field) == ReadStatus::Ok;
}

ReadStatus Reader::PushValue(const FieldView& field) {
    if (field.type == WireType::Object) {
        const std::size_t begin = static_cast<std::size_t>(field.data.data() - m_Data.data());
        m_Scopes.push_back({ ScopeKind::Object, begin, begin, begin + field.data.size(), 0, 0 });
        return ReadStatus::Ok;
    }
    if (field.type == WireType::Array) {
        if (field.data.size() < sizeof(uint32_t))
            return Fail(field.offset, "array is missing its element count");
        const uint32_t count = ReadU32(field.data.data());
        const std::size_t begin = static_cast<std::size_t>(field.data.data() - m_Data.data());
        m_Scopes.push_back({ ScopeKind::Array, begin, begin + sizeof(uint32_t),
                             begin + field.data.size(), count, 0 });
        return ReadStatus::Ok;
    }
    return Fail(field.offset, "value is not an object or array");
}

bool Reader::EndObject() {
    if (!Valid()) return false;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Object) {
        Fail(m_Data.size(), "EndObject without BeginObject");
        return false;
    }
    m_Scopes.pop_back();
    if (m_Scopes.empty()) m_RootClosed = true;
    return true;
}

bool Reader::EndArray() {
    if (!Valid()) return false;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Array) {
        Fail(m_Data.size(), "EndArray without BeginArray");
        return false;
    }
    m_Scopes.pop_back();
    if (m_Scopes.empty()) m_RootClosed = true;
    return true;
}

uint32_t Reader::ArraySize() const {
    return !m_Scopes.empty() && m_Scopes.back().kind == ScopeKind::Array ? m_Scopes.back().count : 0;
}

ReadStatus Reader::Find(FieldId id, FieldView& out) {
    if (!Valid()) return ReadStatus::Error;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Object)
        return Fail(m_Data.size(), "a named field can only be read inside an object");

    const Scope& scope = m_Scopes.back();
    std::size_t cursor = scope.begin;
    bool found = false;
    FieldView result;
    while (cursor < scope.end) {
        const std::size_t remaining = scope.end - cursor;
        if (remaining < kFieldHeaderSize)
            return Fail(cursor, "truncated field header");
        const uint8_t rawType = m_Data[cursor + 8];
        if (!IsWireType(rawType)) return Fail(cursor + 8, "invalid field wire type");
        const uint32_t size = ReadU32(m_Data.data() + cursor + 9);
        const std::size_t payload = cursor + kFieldHeaderSize;
        if (size > scope.end - payload)
            return Fail(cursor, "field payload exceeds its parent object");

        const FieldId currentId = ReadU64(m_Data.data() + cursor);
        if (currentId == id) {
            if (found) return Fail(cursor, "duplicate field id");
            result = { currentId, static_cast<WireType>(rawType), m_Data.subspan(payload, size), cursor };
            found = true;
        }
        cursor = payload + size;
    }
    if (!found) return ReadStatus::Missing;
    out = result;
    return ReadStatus::Ok;
}

ReadStatus Reader::NextValue(FieldView& out) {
    if (!Valid()) return ReadStatus::Error;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Array)
        return Fail(m_Data.size(), "an array element can only be read inside an array");

    Scope& scope = m_Scopes.back();
    if (scope.index >= scope.count) return Fail(scope.cursor, "array element index is out of range");
    if (scope.end - scope.cursor < kValueHeaderSize)
        return Fail(scope.cursor, "truncated array element header");
    const std::size_t offset = scope.cursor;
    const uint8_t rawType = m_Data[offset];
    if (!IsWireType(rawType)) return Fail(offset, "invalid array element wire type");
    const uint32_t size = ReadU32(m_Data.data() + offset + 1);
    const std::size_t payload = offset + kValueHeaderSize;
    if (size > scope.end - payload)
        return Fail(offset, "array element exceeds its parent array");

    out = { 0, static_cast<WireType>(rawType), m_Data.subspan(payload, size), offset };
    scope.cursor = payload + size;
    ++scope.index;
    return ReadStatus::Ok;
}

ReadStatus Reader::CheckType(const FieldView& field, WireType expected) const {
    return field.type == expected ? ReadStatus::Ok : ReadStatus::Error;
}

ReadStatus Reader::ReadNull(FieldId id) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    if (CheckType(field, WireType::Null) != ReadStatus::Ok)
        return Fail(field.offset, "field is not null");
    return ReadStatus::Ok;
}

ReadStatus Reader::ReadNextNull() {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    if (CheckType(field, WireType::Null) != ReadStatus::Ok)
        return Fail(field.offset, "array element is not null");
    return ReadStatus::Ok;
}

ReadStatus Reader::Read(FieldId id, bool& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadNext(bool& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::Read(FieldId id, std::string& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return DecodeText(field, WireType::String, value);
}

ReadStatus Reader::ReadNext(std::string& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return DecodeText(field, WireType::String, value);
}

ReadStatus Reader::Read(FieldId id, std::vector<uint8_t>& value) {
    std::span<const uint8_t> bytes;
    const ReadStatus status = ReadBytes(id, bytes);
    if (status == ReadStatus::Ok) value.assign(bytes.begin(), bytes.end());
    return status;
}

ReadStatus Reader::ReadNext(std::vector<uint8_t>& value) {
    std::span<const uint8_t> bytes;
    const ReadStatus status = ReadNextBytes(bytes);
    if (status == ReadStatus::Ok) value.assign(bytes.begin(), bytes.end());
    return status;
}

ReadStatus Reader::ReadBytes(FieldId id, std::span<const uint8_t>& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return DecodeBytes(field, value);
}

ReadStatus Reader::ReadNextBytes(std::span<const uint8_t>& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return DecodeBytes(field, value);
}

ReadStatus Reader::ReadObjectRef(FieldId id, ObjectId& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return DecodeObjectRef(field, value);
}

ReadStatus Reader::ReadNextObjectRef(ObjectId& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return DecodeObjectRef(field, value);
}

ReadStatus Reader::ReadAssetRef(FieldId id, std::string& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return DecodeText(field, WireType::AssetRef, value);
}

ReadStatus Reader::ReadNextAssetRef(std::string& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return DecodeText(field, WireType::AssetRef, value);
}

ReadStatus Reader::ReadSigned(FieldId id, int64_t& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadUnsigned(FieldId id, uint64_t& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadFloat(FieldId id, double& value) {
    FieldView field;
    const ReadStatus status = Find(id, field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadNextSigned(int64_t& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadNextUnsigned(uint64_t& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::ReadNextFloat(double& value) {
    FieldView field;
    const ReadStatus status = NextValue(field);
    if (status != ReadStatus::Ok) return status;
    return Decode(field, value);
}

ReadStatus Reader::Decode(const FieldView& field, bool& value) {
    if (CheckType(field, WireType::Bool) != ReadStatus::Ok)
        return Fail(field.offset, "field is not a boolean");
    if (field.data.size() != 1 || field.data[0] > 1)
        return Fail(field.offset, "invalid boolean payload");
    value = field.data[0] != 0;
    return ReadStatus::Ok;
}

ReadStatus Reader::Decode(const FieldView& field, int64_t& value) {
    if (CheckType(field, WireType::Int) != ReadStatus::Ok)
        return Fail(field.offset, "field is not a signed integer");
    if (field.data.size() != sizeof(uint64_t))
        return Fail(field.offset, "invalid signed integer size");
    value = static_cast<int64_t>(ReadU64(field.data.data()));
    return ReadStatus::Ok;
}

ReadStatus Reader::Decode(const FieldView& field, uint64_t& value) {
    if (CheckType(field, WireType::UInt) != ReadStatus::Ok)
        return Fail(field.offset, "field is not an unsigned integer");
    if (field.data.size() != sizeof(uint64_t))
        return Fail(field.offset, "invalid unsigned integer size");
    value = ReadU64(field.data.data());
    return ReadStatus::Ok;
}

ReadStatus Reader::Decode(const FieldView& field, double& value) {
    if (CheckType(field, WireType::Float) != ReadStatus::Ok)
        return Fail(field.offset, "field is not a floating-point number");
    if (field.data.size() != sizeof(uint64_t))
        return Fail(field.offset, "invalid floating-point size");
    const uint64_t bits = ReadU64(field.data.data());
    std::memcpy(&value, &bits, sizeof(value));
    return ReadStatus::Ok;
}

ReadStatus Reader::DecodeText(const FieldView& field, WireType expected, std::string& value) {
    if (CheckType(field, expected) != ReadStatus::Ok)
        return Fail(field.offset, "field has a different text type");
    value.assign(reinterpret_cast<const char*>(field.data.data()), field.data.size());
    return ReadStatus::Ok;
}

ReadStatus Reader::DecodeBytes(const FieldView& field, std::span<const uint8_t>& value) {
    if (CheckType(field, WireType::Bytes) != ReadStatus::Ok)
        return Fail(field.offset, "field is not a byte array");
    value = field.data;
    return ReadStatus::Ok;
}

ReadStatus Reader::DecodeObjectRef(const FieldView& field, ObjectId& value) {
    if (CheckType(field, WireType::ObjectRef) != ReadStatus::Ok)
        return Fail(field.offset, "field is not an object reference");
    if (field.data.size() != sizeof(uint64_t))
        return Fail(field.offset, "invalid object reference size");
    value = ReadU64(field.data.data());
    return ReadStatus::Ok;
}

bool Reader::Finish() {
    if (!Valid()) return false;
    if (!m_RootStarted) {
        Fail(0, "document root was not read");
        return false;
    }
    if (!m_Scopes.empty() || !m_RootClosed) {
        Fail(m_Data.size(), "document has an unclosed object or array");
        return false;
    }
    if (m_RootEnd != m_Data.size()) {
        Fail(m_RootEnd, "trailing bytes after the root value");
        return false;
    }
    return true;
}

ReadStatus Reader::Fail(std::size_t offset, std::string_view message) {
    if (!m_Error) m_Error = { offset, std::string(message) };
    return ReadStatus::Error;
}

} // namespace Fire2D::IO::Serialization::Iris
