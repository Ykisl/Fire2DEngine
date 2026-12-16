#pragma once
#include "Fire2D/IO/ProjectSettings/ProjectSettingsBin.h"
#include <string>
#include <utility>
#include <vector>

namespace Fire2D::IO {
// The editor and offline settings compiler share one little-endian F2PS writer.
// Empty output indicates the input exceeds the format limits.
inline std::vector<std::uint8_t> BuildF2PS(const std::vector<std::pair<std::string, std::string>>& kv) {
    if (kv.size()>UINT16_MAX) return {};
    std::vector<std::uint8_t> b;
    auto u16 = [&](std::uint16_t v) { b.push_back((std::uint8_t)(v & 0xFF)); b.push_back((std::uint8_t)(v >> 8)); };
    b.insert(b.end(), Fire2D::IO::kProjectSettingsMagic, Fire2D::IO::kProjectSettingsMagic + 4);
    u16(Fire2D::IO::kProjectSettingsVersion);
    u16((std::uint16_t)kv.size());
    for (auto& [k, v] : kv) {
        if (k.size()>UINT16_MAX || v.size()>UINT16_MAX) return {};
        u16((std::uint16_t)k.size()); b.insert(b.end(), k.begin(), k.end());
        u16((std::uint16_t)v.size()); b.insert(b.end(), v.begin(), v.end());
    }
    return b;
}

} // namespace Fire2D::IO
