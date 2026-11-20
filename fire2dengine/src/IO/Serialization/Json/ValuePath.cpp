// JSON Pointer (RFC 6901) и JSON Merge Patch (RFC 7386) поверх Value.

#include "Fire2D/IO/Serialization/Json/Value.h"

#include <string>

namespace Fire2D::IO::Serialization::Json {

namespace {

// "~1" -> '/', "~0" -> '~'. false - другой символ после '~'.
bool Unescape(std::string_view token, std::string& out) {
    out.clear();
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (token[i] != '~') { out += token[i]; continue; }
        if (i + 1 >= token.size()) return false;
        const char e = token[++i];
        if (e == '0')      out += '~';
        else if (e == '1') out += '/';
        else return false;
    }
    return true;
}

// Индекс массива: "0" или без ведущих нулей.
bool ParseIndex(std::string_view token, std::size_t& index) {
    if (token.empty() || (token.size() > 1 && token[0] == '0')) return false;
    index = 0;
    for (const char c : token) {
        if (c < '0' || c > '9') return false;
        if (index > (std::size_t(-1) - std::size_t(c - '0')) / 10) return false;
        index = index * 10 + std::size_t(c - '0');
    }
    return true;
}

void MergeInto(Value& target, const Value& patch) {
    if (!patch.IsObject()) { target = patch; return; }
    if (!target.IsObject()) target = Object{};
    for (const Member& m : patch.Items()) {
        if (m.value.IsNull()) target.Remove(m.key);
        else MergeInto(target[m.key], m.value);
    }
}

} // namespace

const Value& Value::At(std::string_view pointer) const noexcept {
    if (pointer.empty()) return *this;
    if (pointer[0] != '/') return Null();
    const Value* cur = this;
    std::string  key;
    std::size_t  pos = 1;
    for (;;) {
        const std::size_t slash = pointer.find('/', pos);
        const std::string_view token = pointer.substr(pos, slash == std::string_view::npos ? std::string_view::npos : slash - pos);
        if (!Unescape(token, key)) return Null();
        if (cur->IsObject()) {
            cur = cur->Find(key);
            if (!cur) return Null();
        } else if (cur->IsArray()) {
            std::size_t i;
            if (!ParseIndex(key, i) || i >= cur->Size()) return Null();
            cur = &(*cur)[i];
        } else {
            return Null();
        }
        if (slash == std::string_view::npos) return *cur;
        pos = slash + 1;
    }
}

void Value::Merge(const Value& patch) {
    const Value copy = patch;      // патч может лежать внутри *this
    MergeInto(*this, copy);
}

} // namespace Fire2D::IO::Serialization::Json
