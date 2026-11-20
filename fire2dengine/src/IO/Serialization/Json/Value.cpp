// Json::Value: тег + union (16 байт); строка, массив и объект - в куче.
// Объект хранит ключи в порядке добавления; при 16+ ключах поиск идёт через
// хеш-индекс (строится лениво, при удалении сбрасывается) - большие словари из
// ответа сервера не делают разбор и доступ квадратичными.

#include "Fire2D/IO/Serialization/Json/Value.h"
#include "ObjectData.h"

#include <cmath>
#include <utility>

namespace Fire2D::IO::Serialization::Json {

// ---- построение ----

Value::Value(const char* s) {
    if (!s) return;   // nullptr - null
    m_Kind = Kind::String;
    m_.s = new std::string(s);
}
Value::Value(std::string_view s) : m_Kind(Kind::String) { m_.s = new std::string(s); }
Value::Value(std::string&& s) : m_Kind(Kind::String) { m_.s = new std::string(std::move(s)); }

Value::Value(Object object) {
    ObjectData& o = MakeObject();
    for (auto& [key, value] : object.m_Members) {
        const std::size_t i = o.Find(key);
        if (i != ObjectData::npos) o.members[i].value = std::move(value);   // повтор - последнее
        else o.Append(std::move(key)) = std::move(value);
    }
}

Value::Value(Array array) : m_Kind(Kind::Array) { m_.a = new std::vector<Value>(std::move(array.m_Items)); }

Value::Value(Math::Vec2 v) : Value(Array{ v.x, v.y }) {}
Value::Value(Math::Vec3 v) : Value(Array{ v.x, v.y, v.z }) {}
Value::Value(Math::Vec4 v) : Value(Array{ v.x, v.y, v.z, v.w }) {}
Value::Value(Math::Quat q) : Value(Array{ q.x, q.y, q.z, q.w }) {}
Value::Value(Math::Rect r) : Value(Array{ r.x, r.y, r.width, r.height }) {}
Value::Value(Color c)      : Value(Array{ c.r, c.g, c.b, c.a }) {}

Value::Value(const Value& o) { CopyFrom(o); }
Value::Value(Value&& o) noexcept : m_Kind(o.m_Kind), m_(o.m_) { o.m_Kind = Kind::Null; }

Value& Value::operator=(const Value& o) {
    if (this != &o) {
        Value copy(o);              // o может жить внутри *this - копируем до разрушения
        *this = std::move(copy);
    }
    return *this;
}

Value& Value::operator=(Value&& o) noexcept {
    if (this != &o) {
        Value tmp(std::move(o));    // o может жить внутри *this
        Destroy();
        m_Kind = tmp.m_Kind;
        m_     = tmp.m_;
        tmp.m_Kind = Kind::Null;
    }
    return *this;
}

Value::~Value() { Destroy(); }

void Value::Destroy() noexcept {
    switch (m_Kind) {
        case Kind::String: delete m_.s; break;
        case Kind::Array:  delete m_.a; break;
        case Kind::Object: delete m_.o; break;
        default: break;
    }
    m_Kind = Kind::Null;
}

void Value::CopyFrom(const Value& o) {
    m_Kind = o.m_Kind;
    switch (o.m_Kind) {
        case Kind::String: m_.s = new std::string(*o.m_.s); break;
        case Kind::Array:  m_.a = new std::vector<Value>(*o.m_.a); break;
        case Kind::Object: m_.o = new ObjectData(*o.m_.o); break;
        default:           m_ = o.m_; break;
    }
}

Value::ObjectData& Value::MakeObject() {
    Destroy();
    m_Kind = Kind::Object;
    m_.o = new ObjectData();
    return *m_.o;
}

std::vector<Value>& Value::MakeArray() {
    Destroy();
    m_Kind = Kind::Array;
    m_.a = new std::vector<Value>();
    return *m_.a;
}

const Value& Value::Null() noexcept {
    static const Value kNull;
    return kNull;
}

// ---- тип и чтение ----

Type Value::GetType() const noexcept {
    switch (m_Kind) {
        case Kind::Null:   return Type::Null;
        case Kind::Bool:   return Type::Bool;
        case Kind::String: return Type::String;
        case Kind::Array:  return Type::Array;
        case Kind::Object: return Type::Object;
        default:           return Type::Number;
    }
}

bool Value::AsBool(bool def) const noexcept { return m_Kind == Kind::Bool ? m_.b : def; }

int64_t Value::AsInt(int64_t def) const noexcept {
    switch (m_Kind) {
        case Kind::Int:  return m_.i;
        case Kind::UInt: return def;                                   // > INT64_MAX
        case Kind::Double:
            if (m_.d >= -9223372036854775808.0 && m_.d < 9223372036854775808.0 && m_.d == std::floor(m_.d))
                return int64_t(m_.d);
            return def;
        default: return def;
    }
}

uint64_t Value::AsUInt(uint64_t def) const noexcept {
    switch (m_Kind) {
        case Kind::Int:  return m_.i >= 0 ? uint64_t(m_.i) : def;
        case Kind::UInt: return m_.u;
        case Kind::Double:
            if (m_.d >= 0.0 && m_.d < 18446744073709551616.0 && m_.d == std::floor(m_.d)) return uint64_t(m_.d);
            return def;
        default: return def;
    }
}

double Value::AsDouble(double def) const noexcept {
    switch (m_Kind) {
        case Kind::Int:    return double(m_.i);
        case Kind::UInt:   return double(m_.u);
        case Kind::Double: return m_.d;
        default:           return def;
    }
}

float Value::AsFloat(float def) const noexcept { return IsNumber() ? float(AsDouble()) : def; }

std::string_view Value::AsString(std::string_view def) const noexcept {
    return m_Kind == Kind::String ? std::string_view(*m_.s) : def;
}

// ---- объект ----

const Value& Value::operator[](std::string_view key) const noexcept {
    const Value* v = Find(key);
    return v ? *v : Null();
}

Value& Value::operator[](std::string_view key) {
    if (m_Kind != Kind::Object) MakeObject();
    const std::size_t i = m_.o->Find(key);
    if (i != ObjectData::npos) return m_.o->members[i].value;
    return m_.o->Append(std::string(key));
}

const Value* Value::Find(std::string_view key) const noexcept {
    if (m_Kind != Kind::Object) return nullptr;
    const std::size_t i = m_.o->Find(key);
    return i == ObjectData::npos ? nullptr : &m_.o->members[i].value;
}

Value* Value::Find(std::string_view key) noexcept {
    return const_cast<Value*>(static_cast<const Value*>(this)->Find(key));
}

bool Value::Remove(std::string_view key) { return m_Kind == Kind::Object && m_.o->Remove(key); }

Value& Value::Set(std::string_view key, Value v) {
    Value& slot = (*this)[key];
    slot = std::move(v);
    return slot;
}

// ---- массив ----

const Value& Value::operator[](std::size_t i) const noexcept {
    if (m_Kind != Kind::Array || i >= m_.a->size()) return Null();
    return (*m_.a)[i];
}

Value& Value::operator[](std::size_t i) {
    if (m_Kind != Kind::Array) MakeArray();
    if (i >= m_.a->size()) m_.a->resize(i + 1);
    return (*m_.a)[i];
}

Value& Value::Push(Value v) {
    if (m_Kind != Kind::Array) MakeArray();
    m_.a->push_back(std::move(v));
    return m_.a->back();
}

std::size_t Value::Size() const noexcept {
    if (m_Kind == Kind::Array)  return m_.a->size();
    if (m_Kind == Kind::Object) return m_.o->members.size();
    return 0;
}

std::span<const Member> Value::Items() const noexcept {
    if (m_Kind != Kind::Object) return {};
    return m_.o->members;
}
std::span<Member> Value::Items() noexcept {
    if (m_Kind != Kind::Object) return {};
    // Ключи менять нельзя (индекс) - только значения; span<Member> отдаёт и ключ,
    // но объект сам ключ не переиндексирует: правка key через Items() - ошибка игры.
    return m_.o->members;
}
std::span<const Value> Value::Elements() const noexcept {
    if (m_Kind != Kind::Array) return {};
    return *m_.a;
}
std::span<Value> Value::Elements() noexcept {
    if (m_Kind != Kind::Array) return {};
    return *m_.a;
}

// ---- сравнение ----

bool Value::operator==(const Value& o) const noexcept {
    if (IsNumber() && o.IsNumber()) {
        if (m_Kind == Kind::Double || o.m_Kind == Kind::Double) return AsDouble() == o.AsDouble();
        if (m_Kind != o.m_Kind) return false;          // Int и UInt не пересекаются по значению
        return m_Kind == Kind::Int ? m_.i == o.m_.i : m_.u == o.m_.u;
    }
    if (m_Kind != o.m_Kind) return false;
    switch (m_Kind) {
        case Kind::Null:   return true;
        case Kind::Bool:   return m_.b == o.m_.b;
        case Kind::String: return *m_.s == *o.m_.s;
        case Kind::Array:  return *m_.a == *o.m_.a;
        case Kind::Object: {
            if (m_.o->members.size() != o.m_.o->members.size()) return false;
            for (const Member& m : m_.o->members) {
                const Value* other = o.Find(m.key);
                if (!other || !(m.value == *other)) return false;
            }
            return true;
        }
        default: return false;
    }
}

} // namespace Fire2D::IO::Serialization::Json
