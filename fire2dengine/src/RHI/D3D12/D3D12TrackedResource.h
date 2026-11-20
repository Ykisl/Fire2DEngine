#pragma once

#include "D3D12Common.h"

namespace Fire2D::RHI::D3D12 {

// Ресурс + его текущее состояние (весь ресурс целиком - движок не держит
// мипы/слои в разных состояниях). Переходы делает D3D12Device::Transition.
struct TrackedResource {
    ComPtr<ID3D12Resource> resource;
    D3D12_RESOURCE_STATES  state = D3D12_RESOURCE_STATE_COMMON;
};

} // namespace Fire2D::RHI::D3D12
