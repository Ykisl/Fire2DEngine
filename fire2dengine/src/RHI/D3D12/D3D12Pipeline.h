#pragma once

#include "D3D12Common.h"

#include "Fire2D/RHI/IPipeline.h"
#include "Fire2D/RHI/PipelineTypes.h"
#include "Fire2D/RHI/RenderState.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace Fire2D::RHI::D3D12 {

class D3D12Device;
class D3D12Shader;

// Конвейер RHI = шейдеры + input layout + базовое состояние. Объекты PSO
// создаются лениво под эффективное состояние (база + переопределения
// SetBlend/Depth/StencilState) и форматы таргета, кэшируются.
class D3D12Pipeline final : public IPipeline {
public:
    D3D12Pipeline(D3D12Device& device, const PipelineDesc& desc);
    ~D3D12Pipeline() override;   // PSO могут быть в записанном, ещё не выполненном списке

    PrimitiveType      Primitive() const override { return m_Primitive; }
    const RenderState& State()     const { return m_State; }
    uint32_t           Stride()    const { return m_Stride; }
    bool               Valid()     const { return m_Vs && m_Fs; }

    // PSO под состояние и таргет (nullptr - создать не вышло, ошибка в логе).
    ID3D12PipelineState* Pso(const RenderState& state, DXGI_FORMAT color, DXGI_FORMAT depth, uint32_t samples);

private:
    D3D12Device&                          m_Device;
    D3D12Shader*                          m_Vs = nullptr;
    D3D12Shader*                          m_Fs = nullptr;
    PrimitiveType                         m_Primitive;
    RenderState                           m_State;
    uint32_t                              m_Stride = 0;
    std::vector<std::string>              m_SemanticNames;   // хранилище имён для m_InputLayout
    std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;
    std::string                           m_DebugName;
    std::unordered_map<uint64_t, ComPtr<ID3D12PipelineState>> m_Psos;
};

} // namespace Fire2D::RHI::D3D12
