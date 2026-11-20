#pragma once

#include "Fire2D/IO/Serialization/Json/DeserializeOptions.h"
#include "Fire2D/IO/Serialization/Json/Error.h"
#include "Fire2D/IO/Serialization/Json/Value.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

// Состояние чтения структуры из Value: опции, текущий путь в документе и первая
// ошибка. Свой FromJson сообщает о проблеме через Fail / TypeMismatch - путь
// (items[3].count) добавится сам:
//   bool FromJson(const Json::Value& in, Money& out, Json::ReadContext& ctx) {
//       if (!in.IsString()) return ctx.TypeMismatch("string", in);
//       ...
//   }
class ReadContext {
public:
    explicit ReadContext(const DeserializeOptions& options = {}) : m_Options(options) {}

    const DeserializeOptions& Options() const noexcept { return m_Options; }

    // Путь ведут адаптеры контейнеров и полей; свой FromJson его не трогает.
    void PushKey(std::string_view key) { m_Path.push_back({ std::string(key), 0, true }); }
    void PushIndex(std::size_t index)  { m_Path.push_back({ {}, index, false }); }
    void Pop() noexcept { if (!m_Path.empty()) m_Path.pop_back(); }
    std::string Path() const;

    // Запомнить ошибку (первую) с текущим путём. Всегда false - удобно для return.
    bool Fail(std::string message);
    // "expected integer, got string"
    bool TypeMismatch(std::string_view expected, const Value& got);

    // rejectUnknown: ключи объекта, которых нет среди полей. applyNaming - имена
    // полей ещё надо перевести политикой Options().naming (FIRE2D_JSON; у _NAMED ключи явные).
    bool CheckUnknownKeys(const Value& object, std::span<const std::string_view> fieldNames, bool applyNaming);

    bool                 HasError() const noexcept { return m_Error.has_value(); }
    const Error&         GetError() const { return *m_Error; }
    std::optional<Error> TakeError() { return std::move(m_Error); }

private:
    struct Segment {
        std::string key;
        std::size_t index;
        bool        isKey;
    };
    DeserializeOptions   m_Options;
    std::vector<Segment> m_Path;
    std::optional<Error> m_Error;
};

} // namespace Fire2D::IO::Serialization::Json
