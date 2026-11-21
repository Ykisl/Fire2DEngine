// D3D12Device: устройство, очередь, swapchain, кадры в полёте, корневая
// сигнатура, отладочный слой. Привязки/отрисовка - D3D12DeviceDraw.cpp,
// создание ресурсов - D3D12DeviceResources.cpp, копирование/readback -
// D3D12DeviceCopy.cpp.

#include "D3D12Device.h"
#include "D3D12AccelerationStructure.h"
#include "D3D12Buffer.h"
#include "D3D12Formats.h"
#include "D3D12RenderTarget.h"
#include "D3D12Texture.h"

#include "Fire2D/Core/Log.h"

#include <cstring>

namespace Fire2D::RHI::D3D12 {

namespace {
const D3D12Device* g_LiveDevice = nullptr;
} // namespace

D3D12Device::D3D12Device() = default;
D3D12Device::~D3D12Device() {
    Shutdown();
    if (g_LiveDevice == this) g_LiveDevice = nullptr;
}

bool D3D12Device::IsLive(const D3D12Device* device) { return device && device == g_LiveDevice; }

bool D3D12Device::Initialize(const DeviceInitInfo& info) {
    m_Hwnd = static_cast<HWND>(info.nativeWindow);
    if (!m_Hwnd) { FIRE2D_ERROR("D3D12: no native window"); return false; }
    if (!LoadApi()) { FIRE2D_WARN("D3D12: d3d12.dll / dxgi.dll not available"); return false; }
    const Api& api = GetApi();

    m_Debug = info.debugLayer;
    if (m_Debug && api.GetDebugInterface) {
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(api.GetDebugInterface(__uuidof(ID3D12Debug), reinterpret_cast<void**>(debug.Put())))) {
            debug->EnableDebugLayer();
            FIRE2D_INFO("D3D12: debug layer enabled");
        } else {
            FIRE2D_WARN("D3D12: debug layer requested but not installed (Windows 'Graphics Tools')");
            m_Debug = false;
        }
    }
    if (FAILED(api.CreateDXGIFactory2(m_Debug ? DXGI_CREATE_FACTORY_DEBUG : 0, __uuidof(IDXGIFactory4),
                                      reinterpret_cast<void**>(m_Factory.Put())))) {
        FIRE2D_ERROR("D3D12: CreateDXGIFactory2 failed");
        return false;
    }

    // Адаптер: самый производительный (дискретный), не программный.
    ComPtr<IDXGIAdapter1> adapter;
    if (auto f6 = m_Factory.As<IDXGIFactory6>()) {
        for (UINT i = 0; f6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                         __uuidof(IDXGIAdapter1), reinterpret_cast<void**>(adapter.Put())) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 d;
            adapter->GetDesc1(&d);
            if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
                SUCCEEDED(api.CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                                           reinterpret_cast<void**>(m_Device.Put()))))
                break;
            adapter.Reset();
        }
    }
    if (!m_Device &&
        FAILED(api.CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                                reinterpret_cast<void**>(m_Device.Put())))) {
        FIRE2D_WARN("D3D12: no device with feature level 11_0");
        return false;
    }
    if (adapter) {
        DXGI_ADAPTER_DESC1 d;
        adapter->GetDesc1(&d);
        char name[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name - 1, nullptr, nullptr);
        FIRE2D_INFO(std::string("D3D12 adapter: ") + name + " (" +
                    std::to_string(d.DedicatedVideoMemory >> 20) + " MB)");
    }
    if (m_Debug) {
        if (auto q = m_Device.As<ID3D12InfoQueue>()) {
            // Шумные, но безобидные сообщения о значении очистки.
            D3D12_MESSAGE_ID deny[] = { D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
                                        D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE };
            D3D12_INFO_QUEUE_FILTER filter{};
            filter.DenyList.NumIDs  = UINT(std::size(deny));
            filter.DenyList.pIDList = deny;
            q->AddStorageFilterEntries(&filter);
        }
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(m_Device->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), reinterpret_cast<void**>(m_Queue.Put()))))
        return false;
    for (Frame& f : m_Frames)
        if (FAILED(m_Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator),
                                                    reinterpret_cast<void**>(f.allocator.Put()))))
            return false;
    if (FAILED(m_Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_Frames[0].allocator.Get(), nullptr,
                                           __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void**>(m_List.Put()))))
        return false;
    if (FAILED(m_Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void**>(m_Fence.Put()))))
        return false;
    m_FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    m_SrvCpu.Init(m_Device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    m_RtvCpu.Init(m_Device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    m_DsvCpu.Init(m_Device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    m_Upload.Init(m_Device.Get());
    if (!m_SrvRing.Init(m_Device.Get(), 65536)) return false;
    D3D12_DESCRIPTOR_HEAP_DESC sh{};
    sh.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
    sh.NumDescriptors = D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE;
    sh.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(m_Device->CreateDescriptorHeap(&sh, __uuidof(ID3D12DescriptorHeap),
                                              reinterpret_cast<void**>(m_SamplerHeap.Put()))))
        return false;
    m_SamplerIncrement = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

    if (!CreateRootSignature() || !CreateDefaults()) return false;

    // Swapchain: flip-модель, 3 буфера, RGBA8 без sRGB (как FBO 0 в GL).
    BOOL tearing = FALSE;
    if (auto f5 = m_Factory.As<IDXGIFactory5>())
        f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing);
    m_TearingSupported = tearing != FALSE;
    RECT rc{};
    GetClientRect(m_Hwnd, &rc);
    m_BackWidth  = std::max<LONG>(1, rc.right - rc.left);
    m_BackHeight = std::max<LONG>(1, rc.bottom - rc.top);
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width            = m_BackWidth;
    sd.Height           = m_BackHeight;
    sd.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount      = kBackBuffers;
    sd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags            = m_TearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(m_Factory->CreateSwapChainForHwnd(m_Queue.Get(), m_Hwnd, &sd, nullptr, nullptr, sc1.Put()))) {
        FIRE2D_ERROR("D3D12: swapchain creation failed");
        return false;
    }
    m_Factory->MakeWindowAssociation(m_Hwnd, DXGI_MWA_NO_ALT_ENTER);   // полноэкранный режим - у окна (GLFW)
    m_Swapchain = sc1.As<IDXGISwapChain3>();
    if (!m_Swapchain || !CreateSwapchainTargets()) return false;
    InitRayTracing();
    InitTimers();

    // Кадр 0: список команд уже открыт (CreateCommandList) и записывает загрузки
    // ресурсов - не сбрасываем его, только готовим кольца.
    m_FrameIndex = 0;
    m_Upload.BeginFrame(0);
    m_SrvRing.BeginFrame(0);
    m_ListFresh = m_TargetDirty = m_ViewportDirty = true;
    m_Initialized = true;
    g_LiveDevice  = this;
    return true;
}

bool D3D12Device::IsFeatureSupported(DeviceFeature feature) const {
    switch (feature) {
        case DeviceFeature::Instancing:
        case DeviceFeature::MultisampleRenderTargets:
        case DeviceFeature::DepthTexture:
        case DeviceFeature::SharedDepthStencil:
        case DeviceFeature::ColorRenderableFloat:
        case DeviceFeature::AnisotropicFiltering:
        case DeviceFeature::RandomWriteTextures:
        case DeviceFeature::StorageBuffers:
            return true;
        case DeviceFeature::RayTracing:
            return m_RayTracingTier >= D3D12_RAYTRACING_TIER_1_0;
        case DeviceFeature::RayQuery:
            return m_RayTracingTier >= D3D12_RAYTRACING_TIER_1_1;
        case DeviceFeature::GpuTimestamps:
            return m_TimerHeap.Get() != nullptr;
        case DeviceFeature::SrgbBackbuffer:        // swapchain R8G8B8A8_UNORM, как FBO 0 в GL
        case DeviceFeature::AccuratePresentTime:   // GetTime - часы CPU (статистика DXGI - позже)
        case DeviceFeature::Count:
            break;
    }
    return false;
}

void D3D12Device::Shutdown() {
    if (!m_Device) return;
    if (m_Initialized && !m_DeviceLost) {
        m_List->Close();
        WaitIdle();
    }
    DrainDebugMessages();   // без Present (тесты, тулы) сообщения слоя иначе не видны
    m_Initialized = false;
    m_EmptyScene.reset();
    ReleaseSwapchainTargets();
    for (Frame& f : m_Frames) f.graveyard.clear();
    if (m_FenceEvent) { CloseHandle(m_FenceEvent); m_FenceEvent = nullptr; }
    m_Swapchain.Reset();
    m_List4.Reset();
    m_List.Reset();
    m_TimerHeap.Reset();
    m_TimerReadback.Reset();
    m_Queue.Reset();
    m_Device5.Reset();
    m_Device.Reset();
}

bool D3D12Device::CreateRootSignature() {
    // b0..b3 - корневые CBV (адреса срезов кольца загрузки); t0..t15 и s0..s15 - таблицы.
    D3D12_ROOT_PARAMETER params[kMaxConstantBuffers + 2] = {};
    for (uint32_t i = 0; i < kMaxConstantBuffers; ++i) {
        params[i].ParameterType             = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[i].Descriptor.ShaderRegister = i;
        params[i].ShaderVisibility          = D3D12_SHADER_VISIBILITY_ALL;
    }
    D3D12_DESCRIPTOR_RANGE srv{ D3D12_DESCRIPTOR_RANGE_TYPE_SRV, kMaxTextureUnits, 0, 0, 0 };
    D3D12_DESCRIPTOR_RANGE smp{ D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, kMaxTextureUnits, 0, 0, 0 };
    params[kMaxConstantBuffers].ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[kMaxConstantBuffers].DescriptorTable.NumDescriptorRanges = 1;
    params[kMaxConstantBuffers].DescriptorTable.pDescriptorRanges   = &srv;
    params[kMaxConstantBuffers].ShaderVisibility                    = D3D12_SHADER_VISIBILITY_ALL;
    params[kMaxConstantBuffers + 1] = params[kMaxConstantBuffers];
    params[kMaxConstantBuffers + 1].DescriptorTable.pDescriptorRanges = &smp;

    D3D12_ROOT_SIGNATURE_DESC rd{};
    rd.NumParameters = UINT(std::size(params));
    rd.pParameters   = params;
    rd.Flags         = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ComPtr<ID3DBlob> blob, error;
    if (FAILED(GetApi().SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, blob.Put(), error.Put()))) {
        FIRE2D_ERROR(std::string("D3D12: root signature: ") +
                     (error ? static_cast<const char*>(error->GetBufferPointer()) : "?"));
        return false;
    }
    return SUCCEEDED(m_Device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                   __uuidof(ID3D12RootSignature),
                                                   reinterpret_cast<void**>(m_RootSignature.Put())));
}

bool D3D12Device::CreateDefaults() {
    // Нули для непривязанных b0..b3 (шейдер может читать cbuffer до 64 КБ).
    constexpr uint64_t kNullSize = 64 * 1024;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = kNullSize; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(m_Device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                 __uuidof(ID3D12Resource),
                                                 reinterpret_cast<void**>(m_NullConstants.resource.Put()))))
        return false;
    m_NullConstants.state = D3D12_RESOURCE_STATE_COMMON;   // ресурс в куче DEFAULT создаётся обнулённым
    Transition(m_NullConstants, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);

    // Пустой SRV для непривязанных t0..t15 (сэмпл = 0).
    m_NullSrv = m_SrvCpu.Allocate();
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels     = 1;
    m_Device->CreateShaderResourceView(nullptr, &sd, m_NullSrv);
    return true;
}

bool D3D12Device::CreateSwapchainTargets() {
    for (uint32_t i = 0; i < kBackBuffers; ++i) {
        if (FAILED(m_Swapchain->GetBuffer(i, __uuidof(ID3D12Resource),
                                          reinterpret_cast<void**>(m_BackBuffers[i].resource.Put()))))
            return false;
        m_BackBuffers[i].state = D3D12_RESOURCE_STATE_PRESENT;
        if (!m_BackBufferRtv[i].ptr) m_BackBufferRtv[i] = m_RtvCpu.Allocate();
        m_Device->CreateRenderTargetView(m_BackBuffers[i].resource.Get(), nullptr, m_BackBufferRtv[i]);
    }
    // Глубина/трафарет backbuffer'а (у FBO 0 в GL она есть).
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = m_BackWidth; rd.Height = m_BackHeight; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; rd.SampleDesc.Count = 1;
    rd.Flags  = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    clear.DepthStencil.Depth = 1.0f;
    if (FAILED(m_Device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                                 &clear, __uuidof(ID3D12Resource),
                                                 reinterpret_cast<void**>(m_BackDepth.resource.Put()))))
        return false;
    m_BackDepth.state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    if (!m_BackDepthDsv.ptr) m_BackDepthDsv = m_DsvCpu.Allocate();
    m_Device->CreateDepthStencilView(m_BackDepth.resource.Get(), nullptr, m_BackDepthDsv);
    m_TargetDirty = true;
    return true;
}

void D3D12Device::ReleaseSwapchainTargets() {
    for (TrackedResource& b : m_BackBuffers) b.resource.Reset();
    m_BackDepth.resource.Reset();
}

void D3D12Device::Transition(TrackedResource& r, D3D12_RESOURCE_STATES state) {
    if (!r.resource || r.state == state) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource   = r.resource.Get();
    b.Transition.StateBefore = r.state;
    b.Transition.StateAfter  = state;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    m_List->ResourceBarrier(1, &b);
    r.state = state;
}

void D3D12Device::DeferRelease(ComPtr<IUnknown> object) {
    if (object && m_Initialized) m_Frames[m_FrameIndex].graveyard.push_back(std::move(object));
}

void D3D12Device::WaitForFence(uint64_t value) {
    if (m_Fence->GetCompletedValue() >= value) return;
    m_Fence->SetEventOnCompletion(value, m_FenceEvent);
    WaitForSingleObject(m_FenceEvent, INFINITE);
}

void D3D12Device::Submit() {
    m_List->Close();
    ID3D12CommandList* lists[] = { m_List.Get() };
    m_Queue->ExecuteCommandLists(1, lists);
    m_Queue->Signal(m_Fence.Get(), ++m_FenceValue);
    m_Frames[m_FrameIndex].fence = m_FenceValue;
}

void D3D12Device::WaitIdle() {
    m_Queue->Signal(m_Fence.Get(), ++m_FenceValue);
    WaitForFence(m_FenceValue);
}

void D3D12Device::ReopenList() {
    m_List->Reset(m_Frames[m_FrameIndex].allocator.Get(), nullptr);
    m_ListFresh   = true;
    m_TargetDirty = true;
    m_ViewportDirty = true;
}

void D3D12Device::BeginFrame() {
    Frame& f = m_Frames[m_FrameIndex];
    WaitForFence(f.fence);              // GPU закончил кадр, который был в этом слоте
    f.graveyard.clear();
    f.allocator->Reset();
    m_Upload.BeginFrame(m_FrameIndex);
    m_SrvRing.BeginFrame(m_FrameIndex);
    CollectTimers(m_FrameIndex);
    ++m_FrameSerial;
    ReopenList();
}

void D3D12Device::Present(bool vsync) {
    if (!m_Initialized || m_DeviceLost) return;
    TrackedResource& back = m_BackBuffers[m_Swapchain->GetCurrentBackBufferIndex()];
    Transition(back, D3D12_RESOURCE_STATE_PRESENT);
    ResolveTimers();
    Submit();
    const UINT flags = (!vsync && m_TearingSupported) ? DXGI_PRESENT_ALLOW_TEARING : 0;
    const HRESULT hr = m_Swapchain->Present(vsync ? 1 : 0, flags);
    DrainDebugMessages();
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        FIRE2D_ERROR("D3D12: device lost on Present: " + HrText(m_Device->GetDeviceRemovedReason()));
        m_DeviceLost = true;
        return;
    }
    m_FrameIndex = (m_FrameIndex + 1) % kFramesInFlight;
    ResizeIfNeeded();
    BeginFrame();
}

void D3D12Device::ResizeIfNeeded() {
    RECT rc{};
    GetClientRect(m_Hwnd, &rc);
    const uint32_t w = uint32_t(rc.right - rc.left), h = uint32_t(rc.bottom - rc.top);
    if (w == 0 || h == 0 || (w == m_BackWidth && h == m_BackHeight)) return;   // свёрнуто / без изменений
    WaitIdle();
    ReleaseSwapchainTargets();
    if (FAILED(m_Swapchain->ResizeBuffers(kBackBuffers, w, h, DXGI_FORMAT_R8G8B8A8_UNORM,
                                          m_TearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0))) {
        FIRE2D_ERROR("D3D12: swapchain resize failed");
        return;
    }
    m_BackWidth  = w;
    m_BackHeight = h;
    CreateSwapchainTargets();
}

void D3D12Device::DrainDebugMessages() {
    if (!m_Debug) return;
    auto q = m_Device.As<ID3D12InfoQueue>();
    if (!q) return;
    const UINT64 n = q->GetNumStoredMessages();
    for (UINT64 i = 0; i < n; ++i) {
        SIZE_T len = 0;
        q->GetMessage(i, nullptr, &len);
        std::string buf(len, '\0');
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
        if (FAILED(q->GetMessage(i, m, &len))) continue;
        if (m->Severity == D3D12_MESSAGE_SEVERITY_INFO || m->Severity == D3D12_MESSAGE_SEVERITY_MESSAGE) continue;
        FIRE2D_WARN(std::string("D3D12 debug: ") + m->pDescription);
    }
    q->ClearStoredMessages();
}

void D3D12Device::ForgetTexture(D3D12Texture* t) {
    for (auto& slot : m_Textures) if (slot == t) { slot = nullptr; m_TexturesDirty = true; }
}

void D3D12Device::ForgetBuffer(D3D12Buffer* b) {
    if (m_VertexBuffer == b) m_VertexBuffer = nullptr;
    if (m_IndexBuffer == b)  m_IndexBuffer  = nullptr;
    for (auto& slot : m_ConstantBuffers) if (slot == b) slot = nullptr;
}

void D3D12Device::ForgetRenderTarget(D3D12RenderTarget* rt) {
    if (m_RenderTarget == rt) { m_RenderTarget = nullptr; m_TargetDirty = true; }
}

std::unique_ptr<IRenderDevice> CreateD3D12Device() { return std::make_unique<D3D12Device>(); }

} // namespace Fire2D::RHI::D3D12

namespace Fire2D::RHI {
std::unique_ptr<IRenderDevice> CreateD3D12Device() { return D3D12::CreateD3D12Device(); }
} // namespace Fire2D::RHI
