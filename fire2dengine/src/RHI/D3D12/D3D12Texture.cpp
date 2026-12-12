#include "D3D12Texture.h"
#include "D3D12Device.h"
#include "D3D12Formats.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::RHI::D3D12 {

D3D12Texture::D3D12Texture(D3D12Device& device, TrackedResource resource, PixelFormat format,
                           uint32_t width, uint32_t height, uint32_t mipLevels, uint32_t samplerKey,
                           bool randomWrite)
    : m_Device(device), m_Resource(std::move(resource)), m_Format(format),
      m_Width(width), m_Height(height), m_MipLevels(mipLevels), m_SamplerKey(samplerKey),
      m_RandomWrite(randomWrite) {
    m_Srv = device.SrvDescriptors().Allocate();
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format                  = ShaderViewFormat(format);
    sd.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels     = mipLevels;
    device.Native()->CreateShaderResourceView(m_Resource.resource.Get(), &sd, m_Srv);
}

D3D12Texture::~D3D12Texture() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    m_Device.ForgetTexture(this);
    m_Device.SrvDescriptors().Free(m_Srv);
    if (m_Resource.resource) m_Device.DeferRelease(ComPtr<IUnknown>(m_Resource.resource.Get()));
}

bool D3D12Texture::WriteUav(D3D12_CPU_DESCRIPTOR_HANDLE dest) const {
    if (!m_RandomWrite || !m_Resource.resource) return false;
    D3D12_UNORDERED_ACCESS_VIEW_DESC ud{};
    ud.Format        = ResourceFormat(m_Format);
    ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    m_Device.Native()->CreateUnorderedAccessView(m_Resource.resource.Get(), nullptr, &ud, dest);
    return true;
}

bool D3D12Texture::UploadLevel(uint32_t mip, const void* pixels, uint32_t x, uint32_t y,
                               uint32_t w, uint32_t h) {
    if (IsBlockCompressed(m_Format)) {
        // Уровень целиком строками блоков; раскладка (уровни меньше 4x4 - целый
        // блок) - от устройства.
        D3D12_RESOURCE_DESC rd = m_Resource.resource->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT   rows = 0;
        UINT64 rowSize = 0, total = 0;
        m_Device.Native()->GetCopyableFootprints(&rd, mip, 1, 0, &fp, &rows, &rowSize, &total);
        const UploadAllocation a = m_Device.Upload(total, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (!a.cpu) return false;
        const auto*    src      = static_cast<const uint8_t*>(pixels);
        const uint32_t rowBytes = ((w + 3) / 4) * 16;
        for (UINT row = 0; row < rows; ++row)
            std::memcpy(a.cpu + std::size_t(row) * fp.Footprint.RowPitch, src + std::size_t(row) * rowBytes,
                        std::min<std::size_t>(rowBytes, std::size_t(rowSize)));
        (void)x; (void)y; (void)h;
        m_Device.Transition(m_Resource, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource        = m_Resource.resource.Get();
        dst.Type             = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = mip;
        D3D12_TEXTURE_COPY_LOCATION from{};
        from.pResource       = a.resource;
        from.Type            = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        from.PlacedFootprint = fp;
        from.PlacedFootprint.Offset = a.offset;
        m_Device.List()->CopyTextureRegion(&dst, 0, 0, 0, &from, nullptr);
        return true;
    }
    const uint32_t bpp      = ResourceBytesPerPixel(m_Format);
    const uint32_t rowBytes = w * bpp;
    const uint32_t pitch    = (rowBytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) &
                              ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    const UploadAllocation a = m_Device.Upload(uint64_t(pitch) * h, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
    if (!a.cpu) return false;
    const auto* src = static_cast<const uint8_t*>(pixels);
    for (uint32_t row = 0; row < h; ++row)
        std::memcpy(a.cpu + std::size_t(row) * pitch, src + std::size_t(row) * rowBytes, rowBytes);

    m_Device.Transition(m_Resource, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource        = m_Resource.resource.Get();
    dst.Type             = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = mip;
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource                          = a.resource;
    from.Type                               = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint.Offset             = a.offset;
    from.PlacedFootprint.Footprint.Format   = ResourceFormat(m_Format);
    from.PlacedFootprint.Footprint.Width    = w;
    from.PlacedFootprint.Footprint.Height   = h;
    from.PlacedFootprint.Footprint.Depth    = 1;
    from.PlacedFootprint.Footprint.RowPitch = pitch;
    m_Device.List()->CopyTextureRegion(&dst, x, y, 0, &from, nullptr);
    return true;
}

bool D3D12Texture::UploadHalfRows(uint32_t mip,uint32_t first,uint32_t count,const void* pixels) {
    if (!pixels || !count || mip>=m_MipLevels || m_Format!=PixelFormat::RGBA16F) return false;
    const auto height=std::max(1u,m_Height>>mip);
    if (first>=height || count>height-first) return false;
    // The source is already in resource format. Copy directly into the
    // current frame's upload heap instead of allocating a shadow buffer.
    if (!UploadLevel(mip,pixels,0,first,std::max(1u,m_Width>>mip),count)) return false;
    m_Device.Transition(m_Resource,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                                   D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    return true;
}

void D3D12Texture::Update(const void* data, uint32_t offsetX, uint32_t offsetY,
                          uint32_t width, uint32_t height) {
    if (!data || width == 0 || height == 0 || offsetX + width > m_Width || offsetY + height > m_Height) return;
    if (IsBlockCompressed(m_Format)) return;   // сжатые - только целиком при создании
    const std::vector<uint8_t> pixels = ToResourcePixels(m_Format, data, width, height);
    UploadLevel(0, pixels.data(), offsetX, offsetY, width, height);
    m_Device.Transition(m_Resource, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                                    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
}

} // namespace Fire2D::RHI::D3D12
