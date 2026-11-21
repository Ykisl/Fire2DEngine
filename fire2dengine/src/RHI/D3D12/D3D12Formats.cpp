#include "D3D12Formats.h"

#include <cstring>

namespace Fire2D::RHI::D3D12 {

DXGI_FORMAT ResourceFormat(PixelFormat f) {
    switch (f) {
        case PixelFormat::R8:              return DXGI_FORMAT_R8_UNORM;
        case PixelFormat::RG8:             return DXGI_FORMAT_R8G8_UNORM;
        case PixelFormat::RGB8:
        case PixelFormat::RGBA8:           return DXGI_FORMAT_R8G8B8A8_UNORM;
        case PixelFormat::RGBA8_SRGB:      return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case PixelFormat::RGBA16F:         return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case PixelFormat::RGBA32F:         return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case PixelFormat::Depth24Stencil8: return DXGI_FORMAT_R24G8_TYPELESS;
        case PixelFormat::BC7:             return DXGI_FORMAT_BC7_UNORM;
        case PixelFormat::BC7_SRGB:        return DXGI_FORMAT_BC7_UNORM_SRGB;
        case PixelFormat::BC6H:            return DXGI_FORMAT_BC6H_UF16;
        default:                           return DXGI_FORMAT_UNKNOWN;
    }
}

DXGI_FORMAT ShaderViewFormat(PixelFormat f) {
    return f == PixelFormat::Depth24Stencil8 ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS : ResourceFormat(f);
}

DXGI_FORMAT RenderTargetFormat(PixelFormat f) {
    return f == PixelFormat::Depth24Stencil8 ? DXGI_FORMAT_D24_UNORM_S8_UINT : ResourceFormat(f);
}

uint32_t SourceBytesPerPixel(PixelFormat f) {
    switch (f) {
        case PixelFormat::R8:              return 1;
        case PixelFormat::RG8:             return 2;
        case PixelFormat::RGB8:            return 3;
        case PixelFormat::RGBA8:
        case PixelFormat::RGBA8_SRGB:
        case PixelFormat::Depth24Stencil8: return 4;
        case PixelFormat::RGBA16F:         return 8;
        case PixelFormat::RGBA32F:         return 16;
        default:                           return 0;
    }
}

uint32_t ResourceBytesPerPixel(PixelFormat f) {
    return f == PixelFormat::RGB8 ? 4 : SourceBytesPerPixel(f);
}

std::vector<uint8_t> ToResourcePixels(PixelFormat f, const void* src, uint32_t w, uint32_t h) {
    const std::size_t count = std::size_t(w) * h;
    std::vector<uint8_t> out(count * ResourceBytesPerPixel(f));
    if (!src) return out;
    const auto* s = static_cast<const uint8_t*>(src);
    if (f == PixelFormat::RGB8) {
        for (std::size_t i = 0; i < count; ++i) {
            out[i * 4 + 0] = s[i * 3 + 0];
            out[i * 4 + 1] = s[i * 3 + 1];
            out[i * 4 + 2] = s[i * 3 + 2];
            out[i * 4 + 3] = 255;
        }
    } else {
        std::memcpy(out.data(), s, out.size());
    }
    return out;
}

DXGI_FORMAT VertexElementFormat(VertexFormat f) {
    switch (f) {
        case VertexFormat::Float32:     return DXGI_FORMAT_R32_FLOAT;
        case VertexFormat::Float32x2:   return DXGI_FORMAT_R32G32_FLOAT;
        case VertexFormat::Float32x3:   return DXGI_FORMAT_R32G32B32_FLOAT;
        case VertexFormat::Float32x4:   return DXGI_FORMAT_R32G32B32A32_FLOAT;
        case VertexFormat::UInt8x4Norm: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case VertexFormat::Int16x2Norm: return DXGI_FORMAT_R16G16_SNORM;
    }
    return DXGI_FORMAT_UNKNOWN;
}

D3D12_BLEND BlendFactor(RHI::BlendFactor f, bool alphaSlot) {
    // В альфа-слоте D3D12 не принимает *_COLOR - берём альфа-эквивалент
    // (в GL для альфа-канала это одно и то же).
    switch (f) {
        case RHI::BlendFactor::Zero:             return D3D12_BLEND_ZERO;
        case RHI::BlendFactor::One:              return D3D12_BLEND_ONE;
        case RHI::BlendFactor::SrcAlpha:         return D3D12_BLEND_SRC_ALPHA;
        case RHI::BlendFactor::OneMinusSrcAlpha: return D3D12_BLEND_INV_SRC_ALPHA;
        case RHI::BlendFactor::DstAlpha:         return D3D12_BLEND_DEST_ALPHA;
        case RHI::BlendFactor::OneMinusDstAlpha: return D3D12_BLEND_INV_DEST_ALPHA;
        case RHI::BlendFactor::SrcColor:         return alphaSlot ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_SRC_COLOR;
        case RHI::BlendFactor::OneMinusSrcColor: return alphaSlot ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_INV_SRC_COLOR;
        case RHI::BlendFactor::DstColor:         return alphaSlot ? D3D12_BLEND_DEST_ALPHA : D3D12_BLEND_DEST_COLOR;
        case RHI::BlendFactor::OneMinusDstColor: return alphaSlot ? D3D12_BLEND_INV_DEST_ALPHA : D3D12_BLEND_INV_DEST_COLOR;
    }
    return D3D12_BLEND_ONE;
}

D3D12_BLEND_OP BlendOperation(RHI::BlendOp op) {
    switch (op) {
        case RHI::BlendOp::Add:             return D3D12_BLEND_OP_ADD;
        case RHI::BlendOp::Subtract:        return D3D12_BLEND_OP_SUBTRACT;
        case RHI::BlendOp::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
        case RHI::BlendOp::Min:             return D3D12_BLEND_OP_MIN;
        case RHI::BlendOp::Max:             return D3D12_BLEND_OP_MAX;
    }
    return D3D12_BLEND_OP_ADD;
}

D3D12_COMPARISON_FUNC Compare(CompareOp op) {
    switch (op) {
        case CompareOp::Never:        return D3D12_COMPARISON_FUNC_NEVER;
        case CompareOp::Less:         return D3D12_COMPARISON_FUNC_LESS;
        case CompareOp::LessEqual:    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
        case CompareOp::Equal:        return D3D12_COMPARISON_FUNC_EQUAL;
        case CompareOp::NotEqual:     return D3D12_COMPARISON_FUNC_NOT_EQUAL;
        case CompareOp::GreaterEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        case CompareOp::Greater:      return D3D12_COMPARISON_FUNC_GREATER;
        case CompareOp::Always:       return D3D12_COMPARISON_FUNC_ALWAYS;
    }
    return D3D12_COMPARISON_FUNC_ALWAYS;
}

D3D12_STENCIL_OP StencilOperation(StencilOp op) {
    switch (op) {
        case StencilOp::Keep:           return D3D12_STENCIL_OP_KEEP;
        case StencilOp::Zero:           return D3D12_STENCIL_OP_ZERO;
        case StencilOp::Replace:        return D3D12_STENCIL_OP_REPLACE;
        case StencilOp::IncrementClamp: return D3D12_STENCIL_OP_INCR_SAT;
        case StencilOp::DecrementClamp: return D3D12_STENCIL_OP_DECR_SAT;
        case StencilOp::Invert:         return D3D12_STENCIL_OP_INVERT;
        case StencilOp::IncrementWrap:  return D3D12_STENCIL_OP_INCR;
        case StencilOp::DecrementWrap:  return D3D12_STENCIL_OP_DECR;
    }
    return D3D12_STENCIL_OP_KEEP;
}

D3D12_CULL_MODE Cull(CullMode mode) {
    switch (mode) {
        case CullMode::Off:   return D3D12_CULL_MODE_NONE;
        case CullMode::Front: return D3D12_CULL_MODE_FRONT;
        case CullMode::Back:  return D3D12_CULL_MODE_BACK;
    }
    return D3D12_CULL_MODE_NONE;
}

D3D12_PRIMITIVE_TOPOLOGY Topology(PrimitiveType t) {
    switch (t) {
        case PrimitiveType::Triangles:     return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        case PrimitiveType::TriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        case PrimitiveType::Lines:         return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
        case PrimitiveType::LineStrip:     return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
        case PrimitiveType::Points:        return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
    }
    return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
}

D3D12_PRIMITIVE_TOPOLOGY_TYPE TopologyType(PrimitiveType t) {
    switch (t) {
        case PrimitiveType::Lines:
        case PrimitiveType::LineStrip: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
        case PrimitiveType::Points:    return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
        default:                       return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    }
}

uint32_t SamplerKey(TextureFilter minF, TextureFilter magF, bool mips, TextureWrap u, TextureWrap v,
                    bool compare) {
    return uint32_t(minF == TextureFilter::Linear) | (uint32_t(magF == TextureFilter::Linear) << 1) |
           (uint32_t(mips) << 2) | (uint32_t(u) << 3) | (uint32_t(v) << 5) | (uint32_t(compare) << 7);
}

namespace {

D3D12_TEXTURE_ADDRESS_MODE Address(uint32_t wrap) {
    switch (TextureWrap(wrap)) {
        case TextureWrap::Repeat:         return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        case TextureWrap::MirroredRepeat: return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
        default:                          return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    }
}

} // namespace

D3D12_SAMPLER_DESC SamplerDescFromKey(uint32_t key) {
    const bool minLinear = key & 1;
    const bool magLinear = key & 2;
    const bool mips      = key & 4;
    // Как GL_*_MIPMAP_LINEAR / GL_NEAREST_MIPMAP_NEAREST: мип-фильтр следует min-фильтру.
    D3D12_FILTER filter;
    if (minLinear) filter = magLinear ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
    else           filter = magLinear ? D3D12_FILTER_MIN_POINT_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_MIP_POINT;
    if (minLinear && !mips) filter = magLinear ? D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_LINEAR_MAG_MIP_POINT;
    if (!minLinear && !mips) filter = magLinear ? D3D12_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_POINT;

    // Сравнение (карта теней): результат сравнения фильтруется как цвет -
    // билинейно при Linear (аппаратный PCF 2x2), как GL_COMPARE_REF_TO_TEXTURE.
    const bool compare = key & 128;
    if (compare) filter = minLinear ? D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT
                                    : D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT;

    D3D12_SAMPLER_DESC d{};
    d.Filter         = filter;
    d.AddressU       = Address((key >> 3) & 3);
    d.AddressV       = Address((key >> 5) & 3);
    d.AddressW       = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    d.MaxAnisotropy  = 1;
    d.ComparisonFunc = compare ? D3D12_COMPARISON_FUNC_LESS_EQUAL : D3D12_COMPARISON_FUNC_NEVER;
    d.MinLOD         = 0.0f;
    d.MaxLOD         = mips ? D3D12_FLOAT32_MAX : 0.0f;   // без мипов - только уровень 0, как GL
    return d;
}

} // namespace Fire2D::RHI::D3D12
