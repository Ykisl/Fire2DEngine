#pragma once

namespace Fire2D {

struct VoiceSpatial;
struct ListenerState;

// Сменный спатилайзер: из пространственных параметров voice'а + состояния
// listener'а вычисляет стерео-гейны. MVP = PanSpatializer (equal-power пан +
// дистанционное затухание). Phase-2 HRTF/surround подменяют реализацию через
// AudioEngine::SetSpatializer, не трогая AudioEngine-микс и компоненты.
//
// Возвращает ДВЕ пары гейнов:
//   g2 = 2D-доля  - panStereo passthrough (по исходным L/R, центр = 0 dB)
//   g3 = 3D-доля  - equal-power пан по направлению * затухание (по моно-даунмиксу)
// Вызывающий (OnData) блендит их по spatialBlend. Раздельные пары решают
// double-pan стерео-клипа в 3D: 2D-доля идёт passthrough, 3D-доля - по
// mono = 0.5*(L+R), так стерео-клип не панится дважды.
struct ISpatializer {
    virtual ~ISpatializer() = default;

    virtual void ComputeGains(const VoiceSpatial& voice, const ListenerState& listener,
                              float& g2L, float& g2R,
                              float& g3L, float& g3R) const = 0;
};

} // namespace Fire2D
