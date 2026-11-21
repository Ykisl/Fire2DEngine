#pragma once

#include "Fire2D/Graphics/HDRColor.h"

#include <cstdint>

namespace Fire2D::Graphics {

// Форма элемента блика в объективе (Unity SRP Lens Flare: Shape) - процедурная,
// без текстур.
enum class LensFlareShape : uint8_t {
    Glow,        // мягкое пятно: ядро источника, засветка, ореол
    Ring,        // кольцо - гало
    Polygon,     // многоугольник диафрагмы - "призрак" отражения в линзах
    Streak,      // анаморфная полоса (вытягивается aspect'ом)
    Starburst,   // лучи звезды - дифракция на лепестках диафрагмы
};

// Элемент блика. Стоит на оси "источник -> центр кадра": position 0 - у
// источника, 1 - в центре кадра, 2 - зеркально от центра (призраки бегут через
// кадр при движении камеры).
struct LensFlareElement {
    LensFlareShape shape       = LensFlareShape::Glow;
    HDRColor       color       = HDRColor(Color::White());   // цвет + яркость в стопах
    float          position    = 0.0f;
    float          size        = 0.1f;    // радиус, доля высоты кадра
    float          aspect      = 1.0f;    // ширина / высота (Streak - десятки)
    float          rotation    = 0.0f;    // градусы
    bool           alignToAxis = false;   // поворачивать вдоль оси источник -> центр
    int            sides       = 6;       // Polygon: число сторон
    float          softness    = 0.5f;    // мягкость края 0..1
    float          ringWidth   = 0.12f;   // Ring: толщина, доля радиуса
    int            rays        = 12;      // Starburst: число лучей
    float          chromatic   = 0.0f;    // разнос каналов (Polygon/Ring/Glow): радужная кромка
};

} // namespace Fire2D::Graphics
