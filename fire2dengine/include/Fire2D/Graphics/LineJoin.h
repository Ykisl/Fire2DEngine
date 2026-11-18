#pragma once

#include <algorithm>
#include <cstdint>

namespace Fire2D::Graphics {

// Join mode для polyline corner'ов. Применяется к interior vertex'ам
// (соединениям между двумя segment'ами), не к endpoint'ам и не к
// одиночным AddLine.
//
// - Miter:  classic mitered join - vertex выезжает в intersection двух
//           offset segment'ов. Для очень острых углов clamp'ится через
//           miterLimit (иначе spike может уйти бесконечно далеко).
//           Default для большинства геометрии.
// - Bevel:  flat cut - corner заменяется отрезком, прямой треугольник
//           заливает gap на outer side. Безопасно для любых углов,
//           без spike'ов.
// - Round:  arc fan между двумя normal'ями. Самое плавное, но генерит
//           много дополнительных треугольников (segments на arc).
enum class LineJoin : uint8_t {
    Miter = 0,
    Bevel = 1,
    Round = 2,
};

// Насколько контур штриха может отойти от осевой линии (для границ / отсечения).
// Bevel/Round и концы - полутолщина; miter-угол выезжает до miterLimit
// полутолщин (LineBatch клампит ровно так).
inline float LineStrokeOutset(float thickness, LineJoin join, float miterLimit) {
    const float half = thickness * 0.5f;
    return join == LineJoin::Miter ? half * std::max(1.0f, miterLimit) : half;
}

} // namespace Fire2D::Graphics
