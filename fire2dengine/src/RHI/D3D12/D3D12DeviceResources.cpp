// D3D12Device: создание шейдеров, буферов, конвейеров, текстур, render target'ов.

#include "D3D12Buffer.h"
#include "D3D12Device.h"
#include "D3D12Formats.h"
#include "D3D12Mips.h"
#include "D3D12Pipeline.h"
#include "D3D12RenderTarget.h"
#include "D3D12Shader.h"
#include "D3D12Texture.h"

#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <bit>

namespace Fire2D::RHI::D3D12 {

namespace {

bool CreateTexture2D(ID3D12Device* device, DXGI_FORMAT format, uint32_t w, uint32_t h, uint32_t mips,
                     uint32_t samples, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state,
                     const D3D12_CLEAR_VALUE* clear, TrackedResource& out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width            = w;
    rd.Height           = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels        = uint16_t(mips);
    rd.Format           = format;
    rd.SampleDesc.Count = samples;
    rd.Layout           = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags            = flags;
    const HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, state, clear,
                                                       __uuidof(ID3D12Resource),
                                                       reinterpret_cast<void**>(out.resource.Put()));
    if (FAILED(hr)) {
        FIRE2D_ERROR("D3D12: texture " + std::to_string(w) + "x" + std::to_string(h) + " creation failed: " + HrText(hr));
        return false;
    }
    out.state = state;
    return true;
}

constexpr D3D12_RESOURCE_STATES kShaderRead =
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

// Формат, в который можно писать из шейдера (typed UAV): без sRGB и глубины.
bool RandomWriteFormat(PixelFormat f) {
    return f == PixelFormat::R8 || f == PixelFormat::RG8 || f == PixelFormat::RGBA8 ||
           f == PixelFormat::RGBA16F || f == PixelFormat::RGBA32F;
}

} // namespace

std::unique_ptr<IShader> D3D12Device::CreateShader(const ShaderDesc& desc) {
    if (desc.format != ShaderFormat::DXIL || !desc.data || desc.size == 0) {
        FIRE2D_ERROR("D3D12: shader '" + std::string(desc.debugName) + "' has no DXIL (re-cook with Fire2DShaderc)");
        return nullptr;
    }
    return std::make_unique<D3D12Shader>(desc.stage, desc.data, desc.size);
}

std::unique_ptr<IBuffer> D3D12Device::CreateBuffer(const BufferDesc& desc) {
    if (desc.size == 0) return nullptr;
    auto buffer = std::make_unique<D3D12Buffer>(*this, desc);
    return buffer->Valid() ? std::move(buffer) : nullptr;
}

std::unique_ptr<IPipeline> D3D12Device::CreatePipeline(const PipelineDesc& desc) {
    auto pipeline = std::make_unique<D3D12Pipeline>(*this, desc);
    if (!pipeline->Valid()) {
        FIRE2D_ERROR("D3D12: pipeline '" + std::string(desc.debugName) + "' needs DXIL vertex + fragment shaders");
        return nullptr;
    }
    return pipeline;
}

std::unique_ptr<ITexture> D3D12Device::CreateTexture(const TextureDesc& desc) {
    if (desc.width == 0 || desc.height == 0) {
        FIRE2D_ERROR("D3D12Device::CreateTexture: zero dimensions");
        return nullptr;
    }
    const PixelFormat f = desc.format;
    std::vector<std::vector<uint8_t>> levels;
    if (IsBlockCompressed(f)) {
        // Блоки - как есть; верхний уровень BC в D3D12 - кратный 4.
        if (desc.width % 4 != 0 || desc.height % 4 != 0) {
            FIRE2D_ERROR("D3D12Device::CreateTexture: BC7 / BC6H need a top level with sides divisible by 4");
            return nullptr;
        }
        const uint32_t count = desc.mipDataCount > 1 && desc.mipData ? desc.mipDataCount : (desc.initialData ? 1 : 0);
        for (uint32_t i = 0; i < count; ++i) {
            const auto* src = static_cast<const uint8_t*>(count > 1 ? desc.mipData[i] : desc.initialData);
            levels.emplace_back(src, src + BlockCompressedBytes(std::max(1u, desc.width >> i),
                                                                std::max(1u, desc.height >> i)));
        }
    } else if (desc.mipDataCount > 1 && desc.mipData) {
        for (uint32_t i = 0; i < desc.mipDataCount; ++i)
            levels.push_back(ToResourcePixels(f, desc.mipData[i], std::max(1u, desc.width >> i),
                                              std::max(1u, desc.height >> i)));
    } else if (desc.initialData) {
        std::vector<uint8_t> base = ToResourcePixels(f, desc.initialData, desc.width, desc.height);
        if (desc.generateMipmaps) levels = BuildMipChain(f, std::move(base), desc.width, desc.height);
        else                      levels.push_back(std::move(base));
    }
    const bool streamed = f==PixelFormat::RGBA16F && !desc.initialData && !desc.mipData;
    const uint32_t mips = std::max(1u, streamed ? desc.mipDataCount : uint32_t(levels.size()));
    if (mips>std::bit_width(std::max(desc.width,desc.height))) return nullptr;
    if (desc.randomWrite && !RandomWriteFormat(f)) {
        FIRE2D_ERROR("D3D12Device::CreateTexture: randomWrite needs R8 / RG8 / RGBA8 / RGBA16F / RGBA32F");
        return nullptr;
    }

    TrackedResource res;
    if (!CreateTexture2D(m_Device.Get(), ResourceFormat(f), desc.width, desc.height, mips, 1,
                         desc.randomWrite ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE,
                         levels.empty() ? kShaderRead : D3D12_RESOURCE_STATE_COPY_DEST, nullptr, res))
        return nullptr;
    auto tex = std::make_unique<D3D12Texture>(*this, std::move(res), f, desc.width, desc.height, mips,
                                              SamplerKey(desc.minFilter, desc.magFilter, mips > 1, desc.wrapU, desc.wrapV),
                                              desc.randomWrite);
    for (uint32_t i = 0; i < levels.size(); ++i)
        if (!tex->UploadLevel(i, levels[i].data(), 0, 0, std::max(1u, desc.width >> i), std::max(1u, desc.height >> i)))
            return nullptr;
    Transition(tex->Resource(), kShaderRead);
    return tex;
}

std::unique_ptr<IRenderTarget> D3D12Device::CreateRenderTarget(const RenderTargetDesc& desc) {
    if (desc.width == 0 || desc.height == 0) {
        FIRE2D_ERROR("D3D12Device::CreateRenderTarget: zero dimensions");
        return nullptr;
    }
    const uint32_t samples = std::max(1u, desc.sampleCount);
    auto rt = std::make_unique<D3D12RenderTarget>(*this, desc.width, desc.height, samples);

    if (desc.colorFormat != PixelFormat::Unknown) {
        const DXGI_FORMAT fmt = ResourceFormat(desc.colorFormat);
        const bool randomWrite = desc.randomWrite && samples == 1 && RandomWriteFormat(desc.colorFormat);
        if (desc.randomWrite && !randomWrite)
            FIRE2D_WARN("D3D12: render target randomWrite ignored (needs no MSAA and a non-sRGB color format)");
        TrackedResource color;
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (randomWrite) flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if (!CreateTexture2D(m_Device.Get(), fmt, desc.width, desc.height, 1, 1, flags, kShaderRead, nullptr, color))
            return nullptr;
        rt->m_Color = std::make_unique<D3D12Texture>(*this, std::move(color), desc.colorFormat, desc.width, desc.height,
                                                     1, SamplerKey(desc.filter, desc.filter, false, desc.wrap, desc.wrap),
                                                     randomWrite);
        rt->m_ColorFormat = RenderTargetFormat(desc.colorFormat);
        rt->m_Rtv = m_RtvCpu.Allocate();
        if (samples > 1) {
            if (!CreateTexture2D(m_Device.Get(), fmt, desc.width, desc.height, 1, samples,
                                 D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                 nullptr, rt->m_MsaaColor))
                return nullptr;
            m_Device->CreateRenderTargetView(rt->m_MsaaColor.resource.Get(), nullptr, rt->m_Rtv);
        } else {
            m_Device->CreateRenderTargetView(rt->m_Color->Resource().resource.Get(), nullptr, rt->m_Rtv);
        }
    }

    if (desc.hasDepth || desc.hasStencil) {
        D3D12_CLEAR_VALUE clear{};
        clear.Format             = DXGI_FORMAT_D24_UNORM_S8_UINT;
        clear.DepthStencil.Depth = 1.0f;
        const bool sampled = desc.depthAsTexture && samples == 1;
        if (sampled) {
            TrackedResource depth;
            if (!CreateTexture2D(m_Device.Get(), DXGI_FORMAT_R24G8_TYPELESS, desc.width, desc.height, 1, 1,
                                 D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                 &clear, depth))
                return nullptr;
            // depthCompare - карта теней: сравнивающий сэмплер с билинейным PCF.
            const TextureFilter f = desc.depthCompare ? TextureFilter::Linear : TextureFilter::Nearest;
            rt->m_DepthTexture = std::make_unique<D3D12Texture>(
                *this, std::move(depth), PixelFormat::Depth24Stencil8, desc.width, desc.height, 1,
                SamplerKey(f, f, false, TextureWrap::ClampToEdge, TextureWrap::ClampToEdge,
                           desc.depthCompare));
        } else if (!CreateTexture2D(m_Device.Get(), DXGI_FORMAT_D24_UNORM_S8_UINT, desc.width, desc.height, 1,
                                    samples, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE,
                                    D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear, rt->m_DepthResource)) {
            return nullptr;
        }
        rt->m_Dsv = m_DsvCpu.Allocate();
        D3D12_DEPTH_STENCIL_VIEW_DESC dd{};
        dd.Format        = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dd.ViewDimension = samples > 1 ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
        m_Device->CreateDepthStencilView(rt->DepthTarget()->resource.Get(), &dd, rt->m_Dsv);
    }
    return rt;
}

std::unique_ptr<IRenderTarget> D3D12Device::CreateRenderTargetSharingDepthStencil(
    const RenderTargetDesc& colorDesc, IRenderTarget* depthStencilSource) {
    auto* source = dynamic_cast<D3D12RenderTarget*>(depthStencilSource);
    if (!source || !source->HasDepth() || source->Width() != colorDesc.width || source->Height() != colorDesc.height)
        return nullptr;
    RenderTargetDesc desc = colorDesc;
    desc.hasDepth = desc.hasStencil = desc.depthAsTexture = false;
    desc.sampleCount = source->SampleCount();
    auto rt = CreateRenderTarget(desc);
    if (rt) static_cast<D3D12RenderTarget*>(rt.get())->m_SharedDepth = source;
    return rt;
}

} // namespace Fire2D::RHI::D3D12
