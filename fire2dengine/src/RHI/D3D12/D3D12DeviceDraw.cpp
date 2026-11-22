// D3D12Device: привязки (как в GL - живут между отрисовками), таргет, очистка,
// сборка состояния перед отрисовкой и сами отрисовки.

#include "D3D12Buffer.h"
#include "D3D12Device.h"
#include "D3D12Formats.h"
#include "D3D12Pipeline.h"
#include "D3D12RenderTarget.h"
#include "D3D12Texture.h"

#include "Fire2D/Core/Log.h"

namespace Fire2D::RHI::D3D12 {

namespace {

constexpr D3D12_RESOURCE_STATES kShaderRead =
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

} // namespace

// ---- Таргет -----------------------------------------------------------------

void D3D12Device::ResolveTarget() {
    BoundTarget t;
    if (m_RenderTarget) {
        t.color       = m_RenderTarget->ColorTarget();
        t.rtv         = m_RenderTarget->m_Rtv;
        t.colorFormat = t.color ? m_RenderTarget->m_ColorFormat : DXGI_FORMAT_UNKNOWN;
        t.depth       = m_RenderTarget->DepthTarget();
        t.dsv         = m_RenderTarget->DepthView();
        t.depthFormat = t.depth ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_UNKNOWN;
        t.samples     = m_RenderTarget->SampleCount();
        t.width       = m_RenderTarget->Width();
        t.height      = m_RenderTarget->Height();
    } else {
        const uint32_t i = m_Swapchain->GetCurrentBackBufferIndex();
        t.color       = &m_BackBuffers[i];
        t.rtv         = m_BackBufferRtv[i];
        t.colorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        t.depth       = &m_BackDepth;
        t.dsv         = m_BackDepthDsv;
        t.depthFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        t.width       = m_BackWidth;
        t.height      = m_BackHeight;
    }
    m_Target = t;
}

void D3D12Device::PrepareTarget() {
    const bool rebind = m_TargetDirty;
    if (rebind) ResolveTarget();
    if (m_Target.color) Transition(*m_Target.color, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (m_Target.depth) Transition(*m_Target.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    if (rebind) {
        m_List->OMSetRenderTargets(m_Target.color ? 1 : 0, m_Target.color ? &m_Target.rtv : nullptr, FALSE,
                                   m_Target.depth ? &m_Target.dsv : nullptr);
        m_TargetDirty   = false;
        m_ViewportDirty = true;
    }
}

void D3D12Device::BindRenderTarget(IRenderTarget* rt) {
    m_RenderTarget = static_cast<D3D12RenderTarget*>(rt);
    m_TargetDirty  = true;
    // Как в GL: RT ставит viewport на весь себя; backbuffer viewport не меняет.
    if (rt) m_Viewport = Viewport{ 0, 0, int32_t(rt->Width()), int32_t(rt->Height()) };
    m_ViewportDirty = true;
}

void D3D12Device::SetViewport(const Viewport& vp) {
    m_Viewport      = vp;
    m_ViewportDirty = true;
}

void D3D12Device::SetClearColor(const Fire2D::Color& color) { m_ClearColor = color; }

void D3D12Device::Clear(uint32_t flags) {
    if (m_DeviceLost) return;
    PrepareTarget();
    if ((flags & ClearFlag_Color) && m_Target.color) {
        const float c[4] = { m_ClearColor.r, m_ClearColor.g, m_ClearColor.b, m_ClearColor.a };
        m_List->ClearRenderTargetView(m_Target.rtv, c, 0, nullptr);
    }
    D3D12_CLEAR_FLAGS ds = D3D12_CLEAR_FLAGS(0);
    if (flags & ClearFlag_Depth)   ds |= D3D12_CLEAR_FLAG_DEPTH;
    if (flags & ClearFlag_Stencil) ds |= D3D12_CLEAR_FLAG_STENCIL;
    if (ds && m_Target.depth) m_List->ClearDepthStencilView(m_Target.dsv, ds, 1.0f, 0, 0, nullptr);
}

// ---- Состояние и привязки ---------------------------------------------------

void D3D12Device::SetBlendState(const BlendState& blend)       { m_BlendOverride = blend;     m_HasBlendOverride = true; }
void D3D12Device::SetStencilState(const StencilState& stencil) { m_StencilOverride = stencil; m_HasStencilOverride = true; }
void D3D12Device::SetDepthState(const DepthState& depth)       { m_DepthOverride = depth;     m_HasDepthOverride = true; }

void D3D12Device::BindPipeline(IPipeline* pipeline) {
    m_Pipeline = static_cast<D3D12Pipeline*>(pipeline);
    // Как в GL: переопределения действуют до следующего BindPipeline.
    m_HasBlendOverride = m_HasStencilOverride = m_HasDepthOverride = false;
}

void D3D12Device::BindVertexBuffer(IBuffer* buffer) { m_VertexBuffer = static_cast<D3D12Buffer*>(buffer); }

void D3D12Device::BindIndexBuffer(IBuffer* buffer, IndexFormat format) {
    m_IndexBuffer = static_cast<D3D12Buffer*>(buffer);
    m_IndexFormat = format == IndexFormat::UInt32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
}

void D3D12Device::BindTexture(uint32_t unit, ITexture* texture) {
    if (unit >= kMaxTextureUnits) {
        FIRE2D_WARN("D3D12: texture unit " + std::to_string(unit) + " >= " + std::to_string(kMaxTextureUnits) + " ignored");
        return;
    }
    auto* t = static_cast<D3D12Texture*>(texture);
    if (m_Textures[unit] != t) { m_Textures[unit] = t; m_TexturesDirty = true; }
}

void D3D12Device::BindUniformBuffer(uint32_t binding, IBuffer* buffer) {
    if (binding < kMaxConstantBuffers) m_ConstantBuffers[binding] = static_cast<D3D12Buffer*>(buffer);
}

// ---- Сборка состояния перед отрисовкой --------------------------------------

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::SamplerTable(const std::array<uint32_t, kMaxTextureUnits>& keys,
                                                      uint32_t count) {
    uint64_t hash = 1469598103934665603ull;
    for (uint32_t i = 0; i < count; ++i) { hash ^= keys[i] + 1; hash *= 1099511628211ull; }
    if (auto it = m_SamplerTables.find(hash); it != m_SamplerTables.end()) return it->second;

    if (m_SamplerUsed + count > D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE) {
        // Куча сэмплеров кончилась (сотни разных наборов) - дождаться GPU и начать заново.
        Submit();
        WaitIdle();
        ReopenList();
        m_SamplerTables.clear();
        m_SamplerUsed = 0;
        PrepareTarget();
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE cpuBase = m_SamplerHeap->GetCPUDescriptorHandleForHeapStart();
    const D3D12_GPU_DESCRIPTOR_HANDLE gpuBase = m_SamplerHeap->GetGPUDescriptorHandleForHeapStart();
    for (uint32_t i = 0; i < count; ++i) {
        const D3D12_SAMPLER_DESC sd = SamplerDescFromKey(keys[i]);
        m_Device->CreateSampler(&sd, { cpuBase.ptr + std::size_t(m_SamplerUsed + i) * m_SamplerIncrement });
    }
    const D3D12_GPU_DESCRIPTOR_HANDLE table{ gpuBase.ptr + uint64_t(m_SamplerUsed) * m_SamplerIncrement };
    m_SamplerUsed += count;
    m_SamplerTables[hash] = table;
    return table;
}

void D3D12Device::BindListState() {
    if (!m_ListFresh) return;
    m_List->SetGraphicsRootSignature(m_RootSignature.Get());
    ID3D12DescriptorHeap* heaps[] = { m_SrvRing.Heap(), m_SamplerHeap.Get() };
    m_List->SetDescriptorHeaps(2, heaps);
    m_ListFresh = false;
}

bool D3D12Device::FlushDrawState() {
    if (!m_Pipeline || m_DeviceLost) return false;

    // Таблицы t0..t15 / s0..s15 - первыми: переполнение кучи сэмплеров сбрасывает
    // список команд. Таблица целиком: шейдер может объявить текстуру, которую
    // движок не привязал - там пустой SRV (в GL - юнит без текстуры).
    const bool rebuild = m_TexturesDirty || m_SrvTableSerial != m_FrameSerial || !m_SrvTable.ptr;
    if (rebuild) {
        std::array<uint32_t, kMaxTextureUnits> keys{};
        for (uint32_t i = 0; i < kMaxTextureUnits; ++i) keys[i] = m_Textures[i] ? m_Textures[i]->SamplerKey() : 0;
        m_SamplerTableHandle = SamplerTable(keys, kMaxTextureUnits);

        D3D12_CPU_DESCRIPTOR_HANDLE sources[kMaxTextureUnits];
        UINT sizes[kMaxTextureUnits];
        SrvTableKey key;
        for (uint32_t i = 0; i < kMaxTextureUnits; ++i) {
            sources[i] = m_Textures[i] ? m_Textures[i]->Srv() : m_NullSrv;
            sizes[i]   = 1;
            key.items[i * 2]     = m_Textures[i] ? reinterpret_cast<uintptr_t>(m_Textures[i]->Resource().resource.Get()) : 0;
            key.items[i * 2 + 1] = uintptr_t(sources[i].ptr);
        }
        if (m_SrvTablesSerial != m_FrameSerial) {
            m_SrvTables.clear();                        // таблицы прошлых кадров - в чужих сегментах
            m_SrvTablesSerial = m_FrameSerial;
        }
        if (auto it = m_SrvTables.find(key); it != m_SrvTables.end()) {
            m_SrvTable = it->second;
        } else {
            D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
            if (!m_SrvRing.Allocate(kMaxTextureUnits, cpu, m_SrvTable)) {
                FIRE2D_ERROR("D3D12: descriptor ring exhausted (too many texture sets in one frame)");
                return false;
            }
            const UINT destSize = kMaxTextureUnits;
            m_Device->CopyDescriptors(1, &cpu, &destSize, kMaxTextureUnits, sources, sizes,
                                      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            m_SrvTables.emplace(key, m_SrvTable);
        }
        m_SrvTableSerial = m_FrameSerial;
        m_TexturesDirty  = false;
    }

    PrepareTarget();
    // Текстуры - в состояние чтения шейдером (кроме самого таргета: это была бы
    // обратная связь, в GL - неопределённое поведение).
    for (D3D12Texture* t : m_Textures) {
        if (!t) continue;
        TrackedResource& r = t->Resource();
        if (&r != m_Target.color && &r != m_Target.depth) Transition(r, kShaderRead);
    }
    BindListState();

    RenderState state = m_Pipeline->State();
    if (m_HasBlendOverride)   state.blend   = m_BlendOverride;
    if (m_HasStencilOverride) state.stencil = m_StencilOverride;
    if (m_HasDepthOverride)   state.depth   = m_DepthOverride;
    if (m_InvertCulling)
        state.cull.frontFace = state.cull.frontFace == FrontFace::CCW ? FrontFace::CW : FrontFace::CCW;
    ID3D12PipelineState* pso = m_Pipeline->Pso(state, m_Target.colorFormat, m_Target.depthFormat, m_Target.samples);
    if (!pso) return false;
    m_List->SetPipelineState(pso);
    m_List->IASetPrimitiveTopology(Topology(m_Pipeline->Primitive()));
    m_List->OMSetStencilRef(state.stencil.reference);

    if (m_ViewportDirty) {
        // RHI: от левого нижнего угла (как glViewport); D3D12 - от левого верхнего.
        D3D12_VIEWPORT vp{};
        vp.TopLeftX = float(m_Viewport.x);
        vp.TopLeftY = float(int32_t(m_Target.height) - m_Viewport.y - m_Viewport.height);
        vp.Width    = float(m_Viewport.width);
        vp.Height   = float(m_Viewport.height);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        m_List->RSSetViewports(1, &vp);
        const D3D12_RECT scissor{ 0, 0, LONG(m_Target.width), LONG(m_Target.height) };
        m_List->RSSetScissorRects(1, &scissor);
        m_ViewportDirty = false;
    }

    for (uint32_t i = 0; i < kMaxConstantBuffers; ++i) {
        D3D12_GPU_VIRTUAL_ADDRESS addr = m_ConstantBuffers[i] ? m_ConstantBuffers[i]->Address() : 0;
        if (!addr) addr = m_NullConstants.resource->GetGPUVirtualAddress();
        m_List->SetGraphicsRootConstantBufferView(i, addr);
    }
    m_List->SetGraphicsRootDescriptorTable(kMaxConstantBuffers, m_SrvTable);
    m_List->SetGraphicsRootDescriptorTable(kMaxConstantBuffers + 1, m_SamplerTableHandle);

    if (m_VertexBuffer) {
        D3D12_VERTEX_BUFFER_VIEW vb{};
        vb.BufferLocation = m_VertexBuffer->Address();
        vb.SizeInBytes    = m_VertexBuffer->ViewSize();
        vb.StrideInBytes  = m_VertexBuffer->Stride() ? m_VertexBuffer->Stride() : m_Pipeline->Stride();
        m_List->IASetVertexBuffers(0, 1, &vb);
    }
    return true;
}

// ---- Отрисовка --------------------------------------------------------------

void D3D12Device::Draw(uint32_t vertexCount, uint32_t firstVertex) {
    if (vertexCount == 0 || !FlushDrawState()) return;
    m_List->DrawInstanced(vertexCount, 1, firstVertex, 0);
}

void D3D12Device::DrawIndexed(uint32_t indexCount, uint32_t firstIndex) {
    DrawIndexedInstanced(indexCount, 1, firstIndex, 0);
}

void D3D12Device::DrawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
                                       uint32_t firstIndex, uint32_t baseInstance) {
    if (indexCount == 0 || instanceCount == 0 || !m_IndexBuffer || !FlushDrawState()) return;
    D3D12_INDEX_BUFFER_VIEW ib{};
    ib.BufferLocation = m_IndexBuffer->Address();
    ib.SizeInBytes    = m_IndexBuffer->ViewSize();
    ib.Format         = m_IndexFormat;
    m_List->IASetIndexBuffer(&ib);
    m_List->DrawIndexedInstanced(indexCount, instanceCount, firstIndex, 0, baseInstance);
}

} // namespace Fire2D::RHI::D3D12
