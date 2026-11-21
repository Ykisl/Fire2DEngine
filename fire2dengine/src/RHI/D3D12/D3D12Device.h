#pragma once

// Direct3D 12 бэкенд RHI. Поверх немедленной модели IRenderDevice (как GL:
// BindPipeline / BindTexture / Draw) - состояние копится и применяется перед
// каждой отрисовкой (FlushDrawState): PSO из кэша конвейера по эффективному
// состоянию и форматам таргета, корневые CBV из кольца загрузки, таблицы
// текстур и сэмплеров. Список команд всегда открыт: загрузки ресурсов пишутся
// туда же в порядке вызовов; Present закрывает кадр и открывает следующий.

#include "D3D12Common.h"
#include "D3D12CpuDescriptors.h"
#include "D3D12GpuDescriptorRing.h"
#include "D3D12TrackedResource.h"
#include "D3D12UploadRing.h"

#include "Fire2D/RHI/IRenderDevice.h"

#include <array>
#include <string>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Fire2D::RHI::D3D12 {

class D3D12AccelerationStructure;
class D3D12Buffer;
class D3D12Pipeline;
class D3D12RenderTarget;
class D3D12Texture;

class D3D12Device final : public IRenderDevice {
public:
    D3D12Device();
    ~D3D12Device() override;

    // --- IRenderDevice ----------------------------------------------------
    bool Initialize(const DeviceInitInfo& info) override;
    void Shutdown() override;
    bool OwnsSwapchain() const override { return true; }
    void Present(bool vsync) override;

    GraphicsAPI   API() const override { return GraphicsAPI::Direct3D12; }
    ShaderFormat  PreferredShaderFormat() const override { return ShaderFormat::DXIL; }
    bool          SupportsShaderFormat(ShaderFormat f) const override { return f == ShaderFormat::DXIL; }
    TextureOrigin Origin() const override { return TextureOrigin::TopLeft; }
    bool          ClipSpaceDepthZeroToOne() const override { return true; }
    uint32_t      MaxTextureSize() const override { return D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION; }
    float         MaxAnisotropy() const override { return 16.0f; }
    // Уровень 11_0+: BC6H / BC7 есть всегда.
    bool          SupportsTextureFormat(PixelFormat fmt) const override { return fmt != PixelFormat::Unknown; }
    bool          IsFeatureSupported(DeviceFeature feature) const override;
    void          BeginGpuTimer(const char* name) override;
    void          EndGpuTimer() override;
    bool          ReadGpuTimings(std::vector<GpuTiming>& out) override;

    std::unique_ptr<IShader>       CreateShader      (const ShaderDesc&       desc) override;
    std::unique_ptr<IBuffer>       CreateBuffer      (const BufferDesc&       desc) override;
    std::unique_ptr<IPipeline>     CreatePipeline    (const PipelineDesc&     desc) override;
    std::unique_ptr<ITexture>      CreateTexture     (const TextureDesc&      desc) override;
    std::unique_ptr<IRenderTarget> CreateRenderTarget(const RenderTargetDesc& desc) override;
    std::unique_ptr<IRenderTarget> CreateRenderTargetSharingDepthStencil(
        const RenderTargetDesc& colorDesc, IRenderTarget* depthStencilSource) override;

    void SetViewport(const Viewport& vp) override;
    void SetClearColor(const Fire2D::Color& color) override;
    void Clear(uint32_t flags) override;
    void SetBlendState(const BlendState& blend) override;
    void SetStencilState(const StencilState& stencil) override;
    void SetDepthState(const DepthState& depth) override;
    void SetInvertCulling(bool invert) override { m_InvertCulling = invert; }
    void BindRenderTarget(IRenderTarget* rt) override;
    void ResolveRenderTarget(IRenderTarget* rt) override;
    void BlitColor(IRenderTarget* src, IRenderTarget* dst) override;
    void BlitDepth(IRenderTarget* src, IRenderTarget* dst) override;
    void ReadPixelsRGBA8(uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out) override;
    bool ReadPixelsFromTarget(IRenderTarget* rt, uint32_t x, uint32_t y,
                              uint32_t w, uint32_t h, void* out) override;

    void BindPipeline(IPipeline* pipeline) override;
    void BindVertexBuffer(IBuffer* buffer) override;
    void BindIndexBuffer(IBuffer* buffer, IndexFormat format) override;
    void BindTexture(uint32_t unit, ITexture* texture) override;
    void BindUniformBuffer(uint32_t binding, IBuffer* buffer) override;
    void Draw(uint32_t vertexCount, uint32_t firstVertex) override;
    void DrawIndexed(uint32_t indexCount, uint32_t firstIndex) override;
    void DrawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
                              uint32_t firstIndex, uint32_t baseInstance) override;
    void SetUniform1i(const char*, int32_t) override {}   // D3D12: юнит = регистр, имя не нужно

    // --- Трассировка лучей (D3D12DeviceRayTracing.cpp) ---------------------
    std::unique_ptr<IAccelerationStructure> CreateBottomLevelAS(const BottomLevelASDesc& desc) override;
    std::unique_ptr<IAccelerationStructure> CreateTopLevelAS(const TopLevelASDesc& desc) override;
    void BuildTopLevelAS(IAccelerationStructure* tlas, std::span<const RayTracingInstance> instances) override;
    std::unique_ptr<IRayTracingPipeline> CreateRayTracingPipeline(const RayTracingPipelineDesc& desc) override;
    void DispatchRays(const RayTracingDispatchDesc& desc) override;

    // --- Для ресурсов бэкенда ---------------------------------------------
    ID3D12Device*               Native()  const { return m_Device.Get(); }
    ID3D12Device5*              Native5() const { return m_Device5.Get(); }   // null - без DXR
    ID3D12GraphicsCommandList*  List()    const { return m_List.Get(); }
    ID3D12GraphicsCommandList4* List4()   const { return m_List4.Get(); }
    uint64_t                   FrameSerial() const { return m_FrameSerial; }
    UploadAllocation           Upload(uint64_t size, uint64_t align) { return m_Upload.Allocate(size, align); }
    CpuDescriptors&            SrvDescriptors() { return m_SrvCpu; }
    CpuDescriptors&            RtvDescriptors() { return m_RtvCpu; }
    CpuDescriptors&            DsvDescriptors() { return m_DsvCpu; }
    void Transition(TrackedResource& r, D3D12_RESOURCE_STATES state);
    // Ресурс может ещё читаться GPU: отпустить, когда закончатся кадры в полёте.
    void DeferRelease(ComPtr<IUnknown> object);
    // Заглушки: ресурс снят с текущих привязок (до удаления).
    void ForgetTexture(D3D12Texture* t);
    void ForgetBuffer(D3D12Buffer* b);
    void ForgetRenderTarget(D3D12RenderTarget* rt);
    void ForgetPipeline(D3D12Pipeline* p) { if (m_Pipeline == p) m_Pipeline = nullptr; }
    ID3D12RootSignature* RootSignature() const { return m_RootSignature.Get(); }
    // Живо ли устройство: глобальные ресурсы движка (кэши встроенных шейдеров,
    // общие буферы) удаляются при статическом завершении - уже после устройства;
    // их деструкторы тогда просто отпускают COM-объекты.
    static bool IsLive(const D3D12Device* device);

private:
    struct Frame {
        ComPtr<ID3D12CommandAllocator> allocator;
        uint64_t                       fence = 0;
        std::vector<ComPtr<IUnknown>>  graveyard;
    };
    // Текущий таргет отрисовки (RT или backbuffer + его глубина).
    struct BoundTarget {
        TrackedResource*            color = nullptr;
        TrackedResource*            depth = nullptr;
        D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
        D3D12_CPU_DESCRIPTOR_HANDLE dsv{};
        DXGI_FORMAT                 colorFormat = DXGI_FORMAT_UNKNOWN;
        DXGI_FORMAT                 depthFormat = DXGI_FORMAT_UNKNOWN;
        uint32_t                    samples = 1;
        uint32_t                    width   = 0;
        uint32_t                    height  = 0;
    };

    // D3D12Device.cpp - устройство, кадр, swapchain.
    bool CreateSwapchainTargets();
    void ReleaseSwapchainTargets();
    void BeginFrame();
    void Submit();
    void WaitForFence(uint64_t value);
    void WaitIdle();
    void ReopenList();             // после Submit: новый список того же кадра
    void ResizeIfNeeded();
    void DrainDebugMessages();
    bool CreateRootSignature();
    bool CreateDefaults();
    void InitRayTracing();         // D3D12DeviceRayTracing.cpp
    void BindListState();          // новый список: корневая сигнатура отрисовок + кучи дескрипторов

    // D3D12DeviceDraw.cpp - привязки и отрисовка.
    void ResolveTarget();          // m_Target из m_RenderTarget / backbuffer
    void PrepareTarget();          // переходы таргета, OMSetRenderTargets
    bool FlushDrawState();
    D3D12_GPU_DESCRIPTOR_HANDLE SamplerTable(const std::array<uint32_t, kMaxTextureUnits>& keys, uint32_t count);

    // D3D12DeviceRayTracing.cpp - таблицы дескрипторов запуска лучей.
    void WriteRayTracingResource(const RayTracingResource& r, D3D12_CPU_DESCRIPTOR_HANDLE dest);
    void WriteSceneSrv(IAccelerationStructure* scene, D3D12_CPU_DESCRIPTOR_HANDLE dest);
    void WriteNullBufferSrv(D3D12_CPU_DESCRIPTOR_HANDLE dest, bool structured);

    // D3D12DeviceCopy.cpp - копирование, readback.
    bool ReadTexture(TrackedResource& src, PixelFormat format, uint32_t texW, uint32_t texH,
                     uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out);

    // Устройство.
    ComPtr<IDXGIFactory4>             m_Factory;
    ComPtr<ID3D12Device>              m_Device;
    ComPtr<ID3D12CommandQueue>        m_Queue;
    ComPtr<ID3D12GraphicsCommandList> m_List;
    ComPtr<ID3D12Device5>             m_Device5;   // DXR (null - нет поддержки)
    ComPtr<ID3D12GraphicsCommandList4> m_List4;
    ComPtr<ID3D12Fence>               m_Fence;
    HANDLE                            m_FenceEvent = nullptr;
    uint64_t                          m_FenceValue = 0;
    std::array<Frame, kFramesInFlight> m_Frames;
    uint32_t                          m_FrameIndex  = 0;
    uint64_t                          m_FrameSerial = 1;
    bool                              m_Debug = false;
    bool                              m_Initialized = false;
    bool                              m_DeviceLost  = false;

    // Swapchain.
    HWND                                             m_Hwnd = nullptr;
    ComPtr<IDXGISwapChain3>                          m_Swapchain;
    static constexpr uint32_t                        kBackBuffers = 3;
    std::array<TrackedResource, kBackBuffers>        m_BackBuffers;
    std::array<D3D12_CPU_DESCRIPTOR_HANDLE, kBackBuffers> m_BackBufferRtv{};
    TrackedResource                                  m_BackDepth;
    D3D12_CPU_DESCRIPTOR_HANDLE                      m_BackDepthDsv{};
    uint32_t                                         m_BackWidth = 0, m_BackHeight = 0;
    bool                                             m_TearingSupported = false;

    // Дескрипторы, загрузка, корневая сигнатура, заглушки.
    CpuDescriptors                   m_SrvCpu, m_RtvCpu, m_DsvCpu;
    GpuDescriptorRing                m_SrvRing;
    ComPtr<ID3D12DescriptorHeap>     m_SamplerHeap;
    uint32_t                         m_SamplerIncrement = 0, m_SamplerUsed = 0;
    std::unordered_map<uint64_t, D3D12_GPU_DESCRIPTOR_HANDLE> m_SamplerTables;
    UploadRing                       m_Upload;
    ComPtr<ID3D12RootSignature>      m_RootSignature;
    TrackedResource                  m_NullConstants;     // 64 КБ нулей для непривязанных b0..b3
    D3D12_CPU_DESCRIPTOR_HANDLE      m_NullSrv{};

    // Состояние привязок (как в GL - живёт между отрисовками).
    D3D12Pipeline*      m_Pipeline     = nullptr;
    D3D12Buffer*        m_VertexBuffer = nullptr;
    D3D12Buffer*        m_IndexBuffer  = nullptr;
    DXGI_FORMAT         m_IndexFormat  = DXGI_FORMAT_R16_UINT;
    std::array<D3D12Buffer*, kMaxConstantBuffers>  m_ConstantBuffers{};
    std::array<D3D12Texture*, kMaxTextureUnits>    m_Textures{};
    bool                        m_TexturesDirty  = true;   // таблицу t0..t15 пересобрать
    uint64_t                    m_SrvTableSerial = 0;      // кадр, в кольце которого лежит таблица
    D3D12_GPU_DESCRIPTOR_HANDLE m_SrvTable{};
    // Таблицы t0..t15 кадра по набору текстур: сотни отрисовок с одними текстурами
    // (дома, каскады теней) - одна таблица в кольце. Ключ - ресурсы и их SRV:
    // ресурс живёт до конца кадра (graveyard), его адрес в кадре не переиспользуется.
    struct SrvTableKey {
        std::array<uintptr_t, kMaxTextureUnits * 2> items{};
        bool operator==(const SrvTableKey& o) const { return items == o.items; }
    };
    struct SrvTableKeyHash {
        std::size_t operator()(const SrvTableKey& k) const {
            uint64_t h = 1469598103934665603ull;
            for (uintptr_t v : k.items) { h ^= uint64_t(v); h *= 1099511628211ull; }
            return std::size_t(h);
        }
    };
    std::unordered_map<SrvTableKey, D3D12_GPU_DESCRIPTOR_HANDLE, SrvTableKeyHash> m_SrvTables;
    uint64_t                    m_SrvTablesSerial = 0;     // кадр, к которому относится m_SrvTables
    D3D12_GPU_DESCRIPTOR_HANDLE m_SamplerTableHandle{};
    bool                m_HasBlendOverride = false, m_HasStencilOverride = false, m_HasDepthOverride = false;
    BlendState          m_BlendOverride;
    StencilState        m_StencilOverride;
    DepthState          m_DepthOverride;
    bool                m_InvertCulling = false;   // GL.invertCulling: лицевая - по часовой
    D3D12RenderTarget*  m_RenderTarget = nullptr;   // nullptr - backbuffer
    BoundTarget         m_Target;
    bool                m_TargetDirty  = true;
    Viewport            m_Viewport;
    bool                m_ViewportDirty = true;
    Fire2D::Color       m_ClearColor{ 0, 0, 0, 1 };
    bool                m_ListFresh = true;          // корень/кучи ещё не выставлены в новом списке

    // Трассировка лучей.
    D3D12_RAYTRACING_TIER                        m_RayTracingTier = D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
    std::unique_ptr<D3D12AccelerationStructure> m_EmptyScene;   // TLAS без экземпляров для пустых привязок

    // Время на GPU (D3D12DeviceTimers.cpp): метки времени в своей части кучи
    // запросов на слот кадра, разрешение в readback при Present, чтение после
    // fence слота (BeginFrame).
    struct GpuTimerScope {
        std::string name;
        uint32_t    depth = 0, begin = 0, end = UINT32_MAX;
    };
    static constexpr uint32_t kTimerQueriesPerFrame = 1024;
    void InitTimers();
    void ResolveTimers();               // Present: запросы кадра -> readback
    void CollectTimers(uint32_t slot);  // BeginFrame: GPU закончил слот - время
    ComPtr<ID3D12QueryHeap>                                     m_TimerHeap;
    ComPtr<ID3D12Resource>                                      m_TimerReadback;
    uint64_t                                                    m_TimerFrequency = 0;
    std::array<std::vector<GpuTimerScope>, kFramesInFlight>     m_TimerScopes;
    std::array<uint32_t, kFramesInFlight>                       m_TimerQueries{};
    std::vector<uint32_t>                                       m_TimerStack;   // открытые (индексы отрезков)
    std::vector<GpuTiming>                                      m_TimerResults;
    bool                                                        m_TimerFresh = false;
};

} // namespace Fire2D::RHI::D3D12
