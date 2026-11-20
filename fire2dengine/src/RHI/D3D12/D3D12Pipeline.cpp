#include "D3D12Pipeline.h"
#include "D3D12Device.h"
#include "D3D12Formats.h"
#include "D3D12Shader.h"

#include "Fire2D/Core/Log.h"

#include <cstring>

namespace Fire2D::RHI::D3D12 {

namespace {

// Ключ кэша PSO - только байтовые поля, без паддинга с мусором.
struct PsoKey {
    uint8_t  blend[7];
    uint8_t  cull[2];
    uint8_t  depth[3];
    uint8_t  stencil[11];
    uint8_t  samples;
    uint32_t color;
    uint32_t depthFormat;
};

uint64_t Hash(const PsoKey& k) {
    uint64_t h = 1469598103934665603ull;
    const auto* p = reinterpret_cast<const uint8_t*>(&k);
    for (std::size_t i = 0; i < sizeof k; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

D3D12_DEPTH_STENCILOP_DESC Face(const StencilFaceOps& f) {
    D3D12_DEPTH_STENCILOP_DESC d{};
    d.StencilFailOp      = StencilOperation(f.failOp);
    d.StencilDepthFailOp = StencilOperation(f.depthFailOp);
    d.StencilPassOp      = StencilOperation(f.passOp);
    d.StencilFunc        = Compare(f.compare);
    return d;
}

} // namespace

D3D12Pipeline::D3D12Pipeline(D3D12Device& device, const PipelineDesc& desc)
    : m_Device(device), m_Primitive(desc.primitive), m_State(desc.state),
      m_Stride(desc.vertexLayout.stride), m_DebugName(desc.debugName) {
    m_Vs = dynamic_cast<D3D12Shader*>(desc.vertex);
    m_Fs = dynamic_cast<D3D12Shader*>(desc.fragment);
    if (!Valid()) return;

    // location атрибута (порядок полей входной структуры VS у glslang) = номер
    // среди обычных (не SV_) входов DXIL-сигнатуры, отсортированных по регистру.
    std::vector<const DxilInputElement*> inputs;
    for (const auto& e : m_Vs->Inputs()) if (!e.systemValue) inputs.push_back(&e);
    m_SemanticNames.reserve(desc.vertexLayout.attributes.size());
    for (const VertexAttribute& a : desc.vertexLayout.attributes) {
        if (a.location >= inputs.size()) continue;   // шейдер этот атрибут не читает
        m_SemanticNames.push_back(inputs[a.location]->semantic);
    }
    std::size_t name = 0;
    for (const VertexAttribute& a : desc.vertexLayout.attributes) {
        if (a.location >= inputs.size()) continue;
        D3D12_INPUT_ELEMENT_DESC e{};
        e.SemanticName         = m_SemanticNames[name++].c_str();
        e.SemanticIndex        = inputs[a.location]->semanticIndex;
        e.Format               = VertexElementFormat(a.format);
        e.InputSlot            = 0;
        e.AlignedByteOffset    = a.offset;
        e.InputSlotClass       = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
        m_InputLayout.push_back(e);
    }
    if (m_InputLayout.size() < inputs.size())
        FIRE2D_WARN("D3D12: pipeline '" + m_DebugName + "' - vertex layout feeds " +
                    std::to_string(m_InputLayout.size()) + " of " + std::to_string(inputs.size()) +
                    " shader inputs");
}

D3D12Pipeline::~D3D12Pipeline() {
    if (!D3D12Device::IsLive(&m_Device)) return;
    for (auto& [hash, pso] : m_Psos)
        if (pso) m_Device.DeferRelease(ComPtr<IUnknown>(pso.Get()));
    m_Device.ForgetPipeline(this);
}

ID3D12PipelineState* D3D12Pipeline::Pso(const RenderState& s, DXGI_FORMAT color, DXGI_FORMAT depth,
                                        uint32_t samples) {
    PsoKey key;
    std::memset(&key, 0, sizeof key);
    const BlendState& b = s.blend;
    const uint8_t blend[7] = { b.enabled, uint8_t(b.srcColor), uint8_t(b.dstColor), uint8_t(b.opColor),
                               uint8_t(b.srcAlpha), uint8_t(b.dstAlpha), uint8_t(b.opAlpha) };
    std::memcpy(key.blend, blend, sizeof blend);
    key.cull[0]  = uint8_t(s.cull.mode);
    key.cull[1]  = uint8_t(s.cull.frontFace);
    key.depth[0] = s.depth.testEnabled;
    key.depth[1] = s.depth.writeEnabled;
    key.depth[2] = uint8_t(s.depth.compare);
    const StencilState& st = s.stencil;
    const uint8_t stencil[11] = { st.enabled, st.readMask, st.writeMask,
                                  uint8_t(st.front.compare), uint8_t(st.front.failOp),
                                  uint8_t(st.front.depthFailOp), uint8_t(st.front.passOp),
                                  uint8_t(st.back.compare), uint8_t(st.back.failOp),
                                  uint8_t(st.back.depthFailOp), uint8_t(st.back.passOp) };
    std::memcpy(key.stencil, stencil, sizeof stencil);
    key.samples     = uint8_t(samples);
    key.color       = uint32_t(color);
    key.depthFormat = uint32_t(depth);
    const uint64_t hash = Hash(key);
    if (auto it = m_Psos.find(hash); it != m_Psos.end()) return it->second.Get();

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = m_Device.RootSignature();
    d.VS = { m_Vs->Bytecode().data(), m_Vs->Bytecode().size() };
    d.PS = { m_Fs->Bytecode().data(), m_Fs->Bytecode().size() };

    D3D12_RENDER_TARGET_BLEND_DESC& rt = d.BlendState.RenderTarget[0];
    rt.BlendEnable           = b.enabled;
    rt.SrcBlend              = BlendFactor(b.srcColor, false);
    rt.DestBlend             = BlendFactor(b.dstColor, false);
    rt.BlendOp               = BlendOperation(b.opColor);
    rt.SrcBlendAlpha         = BlendFactor(b.srcAlpha, true);
    rt.DestBlendAlpha        = BlendFactor(b.dstAlpha, true);
    rt.BlendOpAlpha          = BlendOperation(b.opAlpha);
    rt.LogicOp               = D3D12_LOGIC_OP_NOOP;
    rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;

    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = Cull(s.cull.mode);
    // Обход и в GL, и в D3D12 - как треугольник виден на экране (D3D12 считает в
    // координатах таргета с Y вниз, но и "по часовой" там - визуально), поэтому
    // GL CCW = D3D12 FrontCounterClockwise.
    d.RasterizerState.FrontCounterClockwise = s.cull.frontFace == FrontFace::CCW;
    d.RasterizerState.DepthClipEnable       = TRUE;
    d.RasterizerState.MultisampleEnable     = samples > 1;

    // Без буфера глубины тест и запись выключены (как в GL без depth-attachment).
    const bool hasDepth = depth != DXGI_FORMAT_UNKNOWN;
    d.DepthStencilState.DepthEnable      = hasDepth && s.depth.testEnabled;
    d.DepthStencilState.DepthWriteMask   = s.depth.writeEnabled ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthStencilState.DepthFunc        = Compare(s.depth.compare);
    d.DepthStencilState.StencilEnable    = hasDepth && st.enabled;
    d.DepthStencilState.StencilReadMask  = st.readMask;
    d.DepthStencilState.StencilWriteMask = st.writeMask;
    d.DepthStencilState.FrontFace        = Face(st.front);
    d.DepthStencilState.BackFace         = Face(st.back);

    d.InputLayout           = { m_InputLayout.data(), UINT(m_InputLayout.size()) };
    d.PrimitiveTopologyType = TopologyType(m_Primitive);
    d.NumRenderTargets      = color != DXGI_FORMAT_UNKNOWN ? 1 : 0;
    d.RTVFormats[0]         = color;
    d.DSVFormat             = depth;
    d.SampleDesc.Count      = samples;

    ComPtr<ID3D12PipelineState> pso;
    const HRESULT hr = m_Device.Native()->CreateGraphicsPipelineState(
        &d, __uuidof(ID3D12PipelineState), reinterpret_cast<void**>(pso.Put()));
    if (FAILED(hr)) {
        FIRE2D_ERROR("D3D12: PSO for '" + m_DebugName + "' failed: " + HrText(hr));
        m_Psos[hash] = {};   // не пытаться снова на каждой отрисовке
        return nullptr;
    }
    return (m_Psos[hash] = std::move(pso)).Get();
}

} // namespace Fire2D::RHI::D3D12
