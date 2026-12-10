#include "Fire2D/IO/Serialization/TypeRegistry.h"

#include <algorithm>
#include <utility>

namespace Fire2D::IO::Serialization {
namespace {

constexpr uint32_t kMaxInheritanceDepth = 64;

void SetError(Error& error, std::size_t offset, std::string message) {
    error.offset = offset;
    error.message = std::move(message);
}

} // namespace

TypeRegistry& TypeRegistry::Instance() {
    static TypeRegistry registry;
    return registry;
}

bool TypeRegistry::RegisterType(TypeInfo info) {
    std::lock_guard lock(m_Mutex);
    if (info.id == 0) return Fail("type id 0 is reserved");
    if (info.name.empty()) return Fail("type name must not be empty");
    if (info.baseId == info.id) return Fail("type '" + info.name + "' inherits from itself");

    auto& slot = m_Types[info.id];
    if (!slot) {
        slot = std::make_unique<TypeInfo>(std::move(info));
        return true;
    }

    TypeInfo& current = *slot;
    if (current.runtimeType) {
        if (current.name != info.name) return Fail("type id collision between '" + current.name + "' and '" + info.name + "'");
        if (current.baseId != info.baseId) return Fail("duplicate type registration changes the base type of '" + info.name + "'");
        if (*current.runtimeType != *info.runtimeType) return Fail("type id '" + info.name + "' is used by different C++ types");
        return true;
    }

    current.baseId = info.baseId;
    current.name = std::move(info.name);
    current.runtimeType = info.runtimeType;
    current.toBase = std::move(info.toBase);
    current.toBaseConst = std::move(info.toBaseConst);
    return true;
}

bool TypeRegistry::RegisterField(TypeId ownerId, FieldInfo field) {
    std::lock_guard lock(m_Mutex);
    if (ownerId == 0) return Fail("field owner id 0 is reserved");
    if (field.id == 0) return Fail("field id 0 is reserved");
    if (field.name.empty()) return Fail("field name must not be empty");
    if (!field.write || !field.read) return Fail("field '" + field.name + "' has no accessors");

    auto& slot = m_Types[ownerId];
    if (!slot) {
        slot = std::make_unique<TypeInfo>();
        slot->id = ownerId;
    }
    auto& fields = slot->fields;
    field.order = slot->nextFieldOrder;
    for (const auto& current : fields) {
        if (current.id == field.id) return Fail("field id collision in '" + slot->name + "': '" + field.name + "'");
        if (current.name == field.name) return Fail("duplicate field '" + field.name + "' in '" + slot->name + "'");
    }
    fields.insert(std::lower_bound(fields.begin(), fields.end(), field.id,
                                   [](const FieldInfo& value, FieldId id) { return value.id < id; }),
                  std::move(field));
    ++slot->nextFieldOrder;
    return true;
}

const TypeInfo* TypeRegistry::Find(TypeId id) const {
    std::lock_guard lock(m_Mutex);
    const auto it = m_Types.find(id);
    return it == m_Types.end() ? nullptr : it->second.get();
}

bool TypeRegistry::Write(TypeId id, const void* object, Writer& writer, Error& error) const {
    return WriteType(id, object, writer, error, 0);
}

bool TypeRegistry::WriteType(TypeId id, const void* object, Writer& writer, Error& error, uint32_t depth) const {
    if (depth > kMaxInheritanceDepth) {
        SetError(error, 0, "inheritance depth exceeds 64");
        return false;
    }
    const TypeInfo* type = Find(id);
    if (!type) {
        SetError(error, 0, "type is not registered");
        return false;
    }
    if (!object) {
        SetError(error, 0, "cannot write a null object of type '" + type->name + "'");
        return false;
    }
    if (type->baseId != 0) {
        if (!type->toBaseConst) {
            SetError(error, 0, "type '" + type->name + "' has no base cast");
            return false;
        }
        if (!WriteType(type->baseId, type->toBaseConst(object), writer, error, depth + 1)) return false;
    }
    for (const auto& field : type->fields) {
        if (field.write(object, writer)) continue;
        if (writer.LastError()) error = writer.LastError();
        else SetError(error, 0, "failed to write field '" + field.name + "' of '" + type->name + "'");
        return false;
    }
    return true;
}

bool TypeRegistry::Read(TypeId id, void* object, Reader& reader, Error& error) const {
    return ReadType(id, object, reader, error, 0);
}

bool TypeRegistry::ReadType(TypeId id, void* object, Reader& reader, Error& error, uint32_t depth) const {
    if (depth > kMaxInheritanceDepth) {
        SetError(error, 0, "inheritance depth exceeds 64");
        return false;
    }
    const TypeInfo* type = Find(id);
    if (!type) {
        SetError(error, 0, "type is not registered");
        return false;
    }
    if (!object) {
        SetError(error, 0, "cannot read a null object of type '" + type->name + "'");
        return false;
    }
    if (type->baseId != 0) {
        if (!type->toBase) {
            SetError(error, 0, "type '" + type->name + "' has no base cast");
            return false;
        }
        if (!ReadType(type->baseId, type->toBase(object), reader, error, depth + 1)) return false;
    }
    for (const auto& field : type->fields) {
        const ReadStatus status = field.read(object, reader);
        if (status == ReadStatus::Ok || status == ReadStatus::Missing) continue;
        if (reader.LastError()) error = reader.LastError();
        else SetError(error, 0, "failed to read field '" + field.name + "' of '" + type->name + "'");
        return false;
    }
    return true;
}

std::string TypeRegistry::LastError() const {
    std::lock_guard lock(m_Mutex);
    return m_LastError;
}

bool TypeRegistry::Fail(std::string message) {
    m_LastError = std::move(message);
    return false;
}

} // namespace Fire2D::IO::Serialization
