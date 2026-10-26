#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/RHI/RHITypes.h"
#include <cstddef>
#include <cstdint>

namespace Fire2D::Graphics {
using namespace Math;

// Трейт: связывает C++-тип поля с RHI-форматом атрибута.
// При необходимости добавить новый формат - пишется ещё одна специализация.
template<typename T> struct VertexFormatOf;

template<> struct VertexFormatOf<float>          { static constexpr RHI::VertexFormat value = RHI::VertexFormat::Float32;   };
template<> struct VertexFormatOf<Vec2>           { static constexpr RHI::VertexFormat value = RHI::VertexFormat::Float32x2; };
template<> struct VertexFormatOf<Vec3>           { static constexpr RHI::VertexFormat value = RHI::VertexFormat::Float32x3; };
template<> struct VertexFormatOf<Vec4>           { static constexpr RHI::VertexFormat value = RHI::VertexFormat::Float32x4; };
// Color = 4 contiguous float'а (r,g,b,a), бинарно совместим с Float32x4.
template<> struct VertexFormatOf<Fire2D::Color>  { static constexpr RHI::VertexFormat value = RHI::VertexFormat::Float32x4; };

// Строитель vertex layout'а по вашей C++-структуре.
//
// Пример:
//   struct Vertex { Vec2 pos; Vec4 color; };
//   auto layout = Graphics::VertexLayoutOf<Vertex>()
//                     .Attr(0, &Vertex::pos)
//                     .Attr(1, &Vertex::color)
//                     .Build();
//
// stride берётся из sizeof(Vertex), формат - из типа поля,
// offset - из указателя-на-член. Никаких ручных offsetof и магических чисел.
template<typename Vertex>
class VertexLayoutBuilder {
    static_assert(std::is_default_constructible_v<Vertex>,
                  "Vertex must be default-constructible");
public:
    template<typename Member>
    VertexLayoutBuilder& Attr(uint32_t location, Member Vertex::* ptr) {
        const Vertex inst{};
        const auto base  = reinterpret_cast<const std::byte*>(&inst);
        const auto field = reinterpret_cast<const std::byte*>(&(inst.*ptr));
        m_Layout.attributes.push_back({
            location,
            VertexFormatOf<Member>::value,
            (uint32_t)(field - base),
        });
        return *this;
    }

    RHI::VertexLayout Build() {
        m_Layout.stride = sizeof(Vertex);
        return std::move(m_Layout);
    }

private:
    RHI::VertexLayout m_Layout;
};

template<typename Vertex>
inline VertexLayoutBuilder<Vertex> VertexLayoutOf() { return {}; }

} // namespace Fire2D::Graphics
