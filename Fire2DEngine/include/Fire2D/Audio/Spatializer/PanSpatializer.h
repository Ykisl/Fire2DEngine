#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/Spatializer/ISpatializer.h"

namespace Fire2D {

// MVP-спатилайзер: equal-power стерео-пан + дистанционное затухание. Stateless -
// один инстанс можно шарить на все voice'ы (AudioEngine держит дефолтный).
//
// Выход:
//   g2 (2D-доля)  - линейный panStereo passthrough, центр = 0 dB (совпадает с
//                   legacy one-shot, без -3 dB провала).
//   g3 (3D-доля)  - equal-power пан по listener-relative направлению (dot с
//                   listener.right) * затухание (Log/Linear/Custom). Центр =
//                   -3 dB (equal-power), по моно-даунмиксу - сохраняет мощность.
class FIRE2D_EXPORT PanSpatializer : public ISpatializer {
public:
    void ComputeGains(const VoiceSpatial& voice, const ListenerState& listener,
                      float& g2L, float& g2R,
                      float& g3L, float& g3R) const override;
};

} // namespace Fire2D
