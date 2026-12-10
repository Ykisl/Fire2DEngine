#include "Fire2D/IO/Serialization/Iris/Writer.h"

#include <array>
#include <bit>
#include <cstring>
#include <string>

namespace Fire2D::IO::Serialization::Iris {
namespace {

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(value >> (i * 8)));
}

void AppendU64(std::vector<uint8_t>& out, uint64_t value) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>(value >> (i * 8)));
}

void PatchU32(std::vector<uint8_t>& out, std::size_t offset, uint32_t value) {
    for (int i = 0; i < 4; ++i) out[offset + i] = static_cast<uint8_t>(value >> (i * 8));
}

std::array<uint8_t, 8> EncodeU64(uint64_t value) {
    std::array<uint8_t, 8> bytes{};
    for (int i = 0; i < 8; ++i) bytes[i] = static_cast<uint8_t>(value >> (i * 8));
    return bytes;
}

} // namespace

Writer::Writer() {
    m_Data = { 'I', 'R', 'I', 'S', FormatVersion, 0, 0, 0 };
}

bool Writer::BeginObject() {
    return BeginContainer(ScopeKind::Object);
}

bool Writer::BeginObject(FieldId id) {
    return BeginContainer(id, ScopeKind::Object);
}

bool Writer::EndObject() {
    return EndContainer(ScopeKind::Object);
}

bool Writer::BeginArray() {
    return BeginContainer(ScopeKind::Array);
}

bool Writer::BeginArray(FieldId id) {
    return BeginContainer(id, ScopeKind::Array);
}

bool Writer::EndArray() {
    return EndContainer(ScopeKind::Array);
}

bool Writer::BeginContainer(ScopeKind kind) {
    if (!Valid()) return false;
    const bool root = m_Scopes.empty();
    if (root && m_HasRoot) return Fail("document already has a root value");
    if (!root && m_Scopes.back().kind != ScopeKind::Array)
        return Fail("a value without a field id is only valid inside an array");

    const WireType type = kind == ScopeKind::Object ? WireType::Object : WireType::Array;
    m_Data.push_back(static_cast<uint8_t>(type));
    const std::size_t sizeOffset = m_Data.size();
    AppendU32(m_Data, 0);
    const std::size_t countOffset = kind == ScopeKind::Array ? m_Data.size() : 0;
    if (kind == ScopeKind::Array) AppendU32(m_Data, 0);

    if (!root) ++m_Scopes.back().count;
    m_Scopes.push_back({ kind, sizeOffset, countOffset, 0 });
    m_HasRoot = true;
    return true;
}

bool Writer::BeginContainer(FieldId id, ScopeKind kind) {
    if (!CanPutField()) return false;
    const WireType type = kind == ScopeKind::Object ? WireType::Object : WireType::Array;
    AppendU64(m_Data, id);
    m_Data.push_back(static_cast<uint8_t>(type));
    const std::size_t sizeOffset = m_Data.size();
    AppendU32(m_Data, 0);
    const std::size_t countOffset = kind == ScopeKind::Array ? m_Data.size() : 0;
    if (kind == ScopeKind::Array) AppendU32(m_Data, 0);
    m_Scopes.push_back({ kind, sizeOffset, countOffset, 0 });
    return true;
}

bool Writer::EndContainer(ScopeKind kind) {
    if (!Valid()) return false;
    if (m_Scopes.empty() || m_Scopes.back().kind != kind)
        return Fail(kind == ScopeKind::Object ? "EndObject without BeginObject" : "EndArray without BeginArray");

    const Scope scope = m_Scopes.back();
    const std::size_t payloadSize = m_Data.size() - scope.sizeOffset - sizeof(uint32_t);
    if (payloadSize > MaxValueSize) return Fail("value exceeds the 32-bit IRIS size limit");
    PatchU32(m_Data, scope.sizeOffset, static_cast<uint32_t>(payloadSize));
    if (kind == ScopeKind::Array) PatchU32(m_Data, scope.countOffset, scope.count);
    m_Scopes.pop_back();
    return true;
}

bool Writer::WriteNull() {
    return Put(WireType::Null, {});
}

bool Writer::WriteNull(FieldId id) {
    return Put(id, WireType::Null, {});
}

bool Writer::Write(bool value) {
    const uint8_t byte = value ? 1 : 0;
    return Put(WireType::Bool, { &byte, 1 });
}

bool Writer::Write(FieldId id, bool value) {
    const uint8_t byte = value ? 1 : 0;
    return Put(id, WireType::Bool, { &byte, 1 });
}

bool Writer::Write(const char* value) {
    if (!value) return Fail("null string pointer");
    return Write(std::string_view(value));
}

bool Writer::Write(FieldId id, const char* value) {
    if (!value) return Fail("null string pointer");
    return Write(id, std::string_view(value));
}

bool Writer::Write(std::string_view value) {
    return Put(WireType::String, { reinterpret_cast<const uint8_t*>(value.data()), value.size() });
}

bool Writer::Write(FieldId id, std::string_view value) {
    return Put(id, WireType::String, { reinterpret_cast<const uint8_t*>(value.data()), value.size() });
}

bool Writer::Write(std::span<const uint8_t> value) {
    return Put(WireType::Bytes, value);
}

bool Writer::Write(FieldId id, std::span<const uint8_t> value) {
    return Put(id, WireType::Bytes, value);
}

bool Writer::Write(const std::vector<uint8_t>& value) {
    return Write(std::span<const uint8_t>(value));
}

bool Writer::Write(FieldId id, const std::vector<uint8_t>& value) {
    return Write(id, std::span<const uint8_t>(value));
}

bool Writer::WriteObjectRef(ObjectId value) {
    const auto bytes = EncodeU64(value);
    return Put(WireType::ObjectRef, bytes);
}

bool Writer::WriteObjectRef(FieldId id, ObjectId value) {
    const auto bytes = EncodeU64(value);
    return Put(id, WireType::ObjectRef, bytes);
}

bool Writer::WriteAssetRef(std::string_view value) {
    return Put(WireType::AssetRef, { reinterpret_cast<const uint8_t*>(value.data()), value.size() });
}

bool Writer::WriteAssetRef(FieldId id, std::string_view value) {
    return Put(id, WireType::AssetRef, { reinterpret_cast<const uint8_t*>(value.data()), value.size() });
}

bool Writer::WriteSigned(int64_t value) {
    const auto bytes = EncodeU64(static_cast<uint64_t>(value));
    return Put(WireType::Int, bytes);
}

bool Writer::WriteSigned(FieldId id, int64_t value) {
    const auto bytes = EncodeU64(static_cast<uint64_t>(value));
    return Put(id, WireType::Int, bytes);
}

bool Writer::WriteUnsigned(uint64_t value) {
    const auto bytes = EncodeU64(value);
    return Put(WireType::UInt, bytes);
}

bool Writer::WriteUnsigned(FieldId id, uint64_t value) {
    const auto bytes = EncodeU64(value);
    return Put(id, WireType::UInt, bytes);
}

bool Writer::WriteFloat(double value) {
    const auto bytes = EncodeU64(std::bit_cast<uint64_t>(value));
    return Put(WireType::Float, bytes);
}

bool Writer::WriteFloat(FieldId id, double value) {
    const auto bytes = EncodeU64(std::bit_cast<uint64_t>(value));
    return Put(id, WireType::Float, bytes);
}

bool Writer::Put(WireType type, std::span<const uint8_t> payload) {
    if (!CanPutElement()) return false;
    if (payload.size() > MaxValueSize) return Fail("value exceeds the 32-bit IRIS size limit");
    m_Data.push_back(static_cast<uint8_t>(type));
    AppendU32(m_Data, static_cast<uint32_t>(payload.size()));
    if (!payload.empty()) m_Data.insert(m_Data.end(), payload.begin(), payload.end());
    ++m_Scopes.back().count;
    return true;
}

bool Writer::Put(FieldId id, WireType type, std::span<const uint8_t> payload) {
    if (!CanPutField()) return false;
    if (payload.size() > MaxValueSize) return Fail("value exceeds the 32-bit IRIS size limit");
    AppendU64(m_Data, id);
    m_Data.push_back(static_cast<uint8_t>(type));
    AppendU32(m_Data, static_cast<uint32_t>(payload.size()));
    if (!payload.empty()) m_Data.insert(m_Data.end(), payload.begin(), payload.end());
    return true;
}

bool Writer::CanPutField() {
    if (!Valid()) return false;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Object)
        return Fail("a named field is only valid inside an object");
    return true;
}

bool Writer::CanPutElement() {
    if (!Valid()) return false;
    if (m_Scopes.empty() || m_Scopes.back().kind != ScopeKind::Array)
        return Fail("a value without a field id is only valid inside an array");
    return true;
}

bool Writer::Finish() {
    if (!Valid()) return false;
    if (!m_HasRoot) return Fail("document has no root value");
    if (!m_Scopes.empty()) return Fail("document has an unfinished object or array");
    return true;
}

std::vector<uint8_t> Writer::TakeData() {
    if (!Finish()) return {};
    return std::move(m_Data);
}

bool Writer::Fail(std::string_view message) {
    if (!m_Error) m_Error = { m_Data.size(), std::string(message) };
    return false;
}

} // namespace Fire2D::IO::Serialization::Iris
