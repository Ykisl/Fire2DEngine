#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/LensFlareElement.h"

#include <memory>
#include <vector>

namespace Fire2D::Graphics {

// Набор элементов блика (Unity LensFlareDataSRP): общий для многих источников.
struct FIRE2D_EXPORT LensFlareData {
    std::vector<LensFlareElement> elements;

    // Прожектор, светящий в объектив: яркое ядро, широкая засветка, лучи звезды,
    // анаморфная полоса, призраки диафрагмы с радужной кромкой и гало.
    static std::shared_ptr<LensFlareData> Spotlight();
};

} // namespace Fire2D::Graphics
