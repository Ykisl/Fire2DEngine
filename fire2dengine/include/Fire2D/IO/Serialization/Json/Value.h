#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/IO/Serialization/Json/DeserializeOptions.h"
#include "Fire2D/IO/Serialization/Json/Type.h"
#include "Fire2D/IO/Serialization/Json/WriteOptions.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Vec4.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Fire2D::IO::Serialization::Json {

struct Member;
class Object;
class Array;
class ReadContext;

// Значение JSON: null, bool, число, строка, массив или объект.
//
// Чтение никогда не бросает и ничего не создаёт: нет ключа / не тот тип - Null,
// у As* - значение по умолчанию. Цепочки безопасны:
//   int id = resp["data"]["items"][0]["id"].AsInt();     // чего-то нет - 0
//   auto name = doc.Get("player", std::string("anon"));   // как nlohmann value()
// Неконстантный [] создаёт (для сборки документа):
//   doc["meta"]["build"] = "1.4.2";
//
// Числа: целые хранятся точно (int64, а больше INT64_MAX - uint64; 64-битные id
// сервера не теряются), дробные - double. Объект хранит ключи в порядке
// добавления (чистые диффы сейвов/уровней); при 16+ ключах - хеш-индекс.
class Value {
public:
    Value() noexcept {}
    Value(std::nullptr_t) noexcept {}
    Value(bool b) noexcept : m_Kind(Kind::Bool) { m_.b = b; }

    template <class I>
        requires(std::is_integral_v<I> && !std::is_same_v<I, bool> && !std::is_same_v<I, char> &&
                 !std::is_same_v<I, wchar_t> && !std::is_same_v<I, char8_t> &&
                 !std::is_same_v<I, char16_t> && !std::is_same_v<I, char32_t>)
    Value(I i) noexcept {
        if constexpr (std::is_signed_v<I>) { m_Kind = Kind::Int; m_.i = int64_t(i); }
        else if (uint64_t(i) <= uint64_t(INT64_MAX)) { m_Kind = Kind::Int; m_.i = int64_t(i); }
        else { m_Kind = Kind::UInt; m_.u = uint64_t(i); }
    }
    Value(float f) noexcept : m_Kind(Kind::Double) { m_.d = double(f); }
    Value(double d) noexcept : m_Kind(Kind::Double) { m_.d = d; }

    Value(const char* s);
    Value(std::string_view s);
    Value(const std::string& s) : Value(std::string_view(s)) {}
    Value(std::string&& s);

    Value(Object object);       // Json::Object{ { "key", value }, ... }
    Value(Array array);         // Json::Array{ 1, "two", 3.0 }

    // Типы движка - массивами: [x, y], [x, y, z], [x, y, z, w], [r, g, b, a], [x, y, w, h].
    Value(Math::Vec2 v);
    Value(Math::Vec3 v);
    Value(Math::Vec4 v);
    Value(Math::Quat q);
    Value(Math::Rect r);
    Value(Color c);

    Value(const Value& o);
    Value(Value&& o) noexcept;
    Value& operator=(const Value& o);
    Value& operator=(Value&& o) noexcept;
    ~Value();

    // --- тип ---
    Type GetType() const noexcept;
    bool IsNull()    const noexcept { return m_Kind == Kind::Null; }
    bool IsBool()    const noexcept { return m_Kind == Kind::Bool; }
    bool IsNumber()  const noexcept { return m_Kind == Kind::Int || m_Kind == Kind::UInt || m_Kind == Kind::Double; }
    bool IsInteger() const noexcept { return m_Kind == Kind::Int || m_Kind == Kind::UInt; }   // хранится точно целым
    bool IsString()  const noexcept { return m_Kind == Kind::String; }
    bool IsArray()   const noexcept { return m_Kind == Kind::Array; }
    bool IsObject()  const noexcept { return m_Kind == Kind::Object; }

    // --- чтение с дефолтом (не тот тип - def) ---
    bool             AsBool  (bool def = false) const noexcept;          // только true/false, без "истинности"
    int64_t          AsInt   (int64_t def = 0) const noexcept;           // целое; дробное - если оно точно целое
    uint64_t         AsUInt  (uint64_t def = 0) const noexcept;
    double           AsDouble(double def = 0.0) const noexcept;          // любое число
    float            AsFloat (float def = 0.0f) const noexcept;
    std::string_view AsString(std::string_view def = {}) const noexcept; // вид на строку внутри Value

    // Любой тип, который читает FIRE2D_JSON / свой FromJson (int, std::vector<Item>, Vec2...).
    // Нужен полный API: #include <Fire2D/IO/Serialization/Json.h>.
    template <class T, class Ctx = ReadContext>
    std::optional<T> TryAs(const DeserializeOptions& options = {}) const {      // строго
        Ctx ctx(options);
        T   out{};
        if (!FromJson(*this, out, ctx)) return std::nullopt;
        return out;
    }
    template <class T> T As(T def = T{}) const {                                // или def
        if (auto v = TryAs<T>()) return std::move(*v);
        return def;
    }
    template <class T> T Get(std::string_view key, T def) const {               // (*this)[key].As(def)
        return (*this)[key].template As<T>(std::move(def));
    }

    // --- объект ---
    // Ключ - std::string_view (литералы "key" сюда же); v[0] - индекс массива, не ключ.
    const Value& operator[](std::string_view key) const noexcept;   // нет - Null
    // Нет ключа - добавить null. Null-значение становится объектом; значение
    // другого типа ЗАМЕНЯЕТСЯ пустым объектом (как и неконстантный [i] - массивом).
    Value&       operator[](std::string_view key);
    const Value* Find(std::string_view key) const noexcept;         // nullptr - нет ключа / не объект
    Value*       Find(std::string_view key) noexcept;
    bool         Has(std::string_view key) const noexcept { return Find(key) != nullptr; }
    bool         Remove(std::string_view key);                      // false - не было
    Value&       Set(std::string_view key, Value v);                // вставить или заменить

    // --- массив ---
    const Value& operator[](std::size_t i) const noexcept;          // вне массива - Null
    Value&       operator[](std::size_t i);                         // растит массив null'ами до i
    Value&       Push(Value v);                                     // null становится массивом

    std::size_t Size() const noexcept;                              // элементов / ключей; 0 у прочих
    bool        Empty() const noexcept { return Size() == 0; }

    // Обход: for (auto& [key, v] : doc.Items()) / for (auto& v : doc.Elements()).
    // Не объект / не массив - пустой диапазон.
    std::span<const Member> Items() const noexcept;
    std::span<Member>       Items() noexcept;
    std::span<const Value>  Elements() const noexcept;
    std::span<Value>        Elements() noexcept;

    // JSON Pointer (RFC 6901): "/data/items/0/id", "" - сам документ, ~1 = '/', ~0 = '~'.
    const Value& At(std::string_view pointer) const noexcept;

    // JSON Merge Patch (RFC 7386): объект патча сливается рекурсивно, null удаляет
    // ключ, всё прочее заменяет. База настроек + правки игрока:
    //   Value cfg = defaults; cfg.Merge(userOverrides);
    void Merge(const Value& patch);

    std::string Dump(const WriteOptions& options = {}) const;

    // Глубокое сравнение. Числа - по значению (1 == 1.0), объекты - без учёта порядка ключей.
    bool operator==(const Value& o) const noexcept;

    static const Value& Null() noexcept;   // общий null (то, что возвращают отсутствующие пути)

private:
    enum class Kind : uint8_t { Null, Bool, Int, UInt, Double, String, Array, Object };
    struct ObjectData;
    friend struct ObjectData;
    friend class Parser;

    Kind m_Kind = Kind::Null;
    union {
        bool                b;
        int64_t             i;
        uint64_t            u;
        double              d;
        std::string*        s;
        std::vector<Value>* a;
        ObjectData*         o;
    } m_{};

    void              Destroy() noexcept;
    void              CopyFrom(const Value& o);
    ObjectData&       MakeObject();     // этот Value - пустой объект
    std::vector<Value>& MakeArray();    // этот Value - пустой массив
};

} // namespace Fire2D::IO::Serialization::Json

// Ключ-значение объекта и построители - рядом с Value (зависят только от него).
// Весь API (разбор, структуры, файлы) - #include <Fire2D/IO/Serialization/Json.h>.
#include "Fire2D/IO/Serialization/Json/Member.h"
#include "Fire2D/IO/Serialization/Json/Object.h"
#include "Fire2D/IO/Serialization/Json/Array.h"
