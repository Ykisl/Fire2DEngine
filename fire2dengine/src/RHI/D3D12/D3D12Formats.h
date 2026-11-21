#pragma once

// Перевод типов RHI в D3D12/DXGI: форматы, состояние смешивания/глубины/
// трафарета/отсечения, топология, сэмплеры.

#include "D3D12Common.h"

#include "Fire2D/RHI/BlendState.h"
#include "Fire2D/RHI/CompareOp.h"
#include "Fire2D/RHI/CullState.h"
#include "Fire2D/RHI/PrimitiveType.h"
#include "Fire2D/RHI/StencilState.h"
#include "Fire2D/RHI/TextureTypes.h"
#include "Fire2D/RHI/VertexTypes.h"

#include <vector>

namespace Fire2D::RHI::D3D12 {

// Формат ресурса текстуры. RGB8 хранится как RGBA8 (в DXGI трёхканального
// 8-битного нет - данные расширяются при загрузке), Depth24Stencil8 - typeless
// (DSV D24_UNORM_S8_UINT + SRV R24_UNORM_X8_TYPELESS).
DXGI_FORMAT ResourceFormat(PixelFormat f);
DXGI_FORMAT ShaderViewFormat(PixelFormat f);   // формат SRV
DXGI_FORMAT RenderTargetFormat(PixelFormat f); // формат RTV
uint32_t    SourceBytesPerPixel(PixelFormat f);   // как в данных движка (RGB8 = 3)
uint32_t    ResourceBytesPerPixel(PixelFormat f); // как в ресурсе (RGB8 = 4)

// Пиксели движка (top-down) -> строки в формате ресурса (RGB8 -> RGBA8, A = 255).
std::vector<uint8_t> ToResourcePixels(PixelFormat f, const void* src, uint32_t w, uint32_t h);

DXGI_FORMAT VertexElementFormat(VertexFormat f);

D3D12_BLEND              BlendFactor(RHI::BlendFactor f, bool alphaSlot);
D3D12_BLEND_OP           BlendOperation(RHI::BlendOp op);
D3D12_COMPARISON_FUNC    Compare(CompareOp op);
D3D12_STENCIL_OP         StencilOperation(StencilOp op);
D3D12_CULL_MODE          Cull(CullMode mode);
D3D12_PRIMITIVE_TOPOLOGY Topology(PrimitiveType t);
D3D12_PRIMITIVE_TOPOLOGY_TYPE TopologyType(PrimitiveType t);

// Состояние сэмплера текстуры: 8 бит (фильтры, мипы, адресация U/V, сравнение
// глубины) - индекс в кэше дескрипторов сэмплеров (256 вариантов).
// compare - сравнивающий сэмплер карты теней (LessEqual, билинейный PCF).
uint32_t           SamplerKey(TextureFilter minF, TextureFilter magF, bool mips,
                              TextureWrap u, TextureWrap v, bool compare = false);
inline constexpr uint32_t kSamplerKeyCount = 256;
D3D12_SAMPLER_DESC SamplerDescFromKey(uint32_t key);

} // namespace Fire2D::RHI::D3D12
