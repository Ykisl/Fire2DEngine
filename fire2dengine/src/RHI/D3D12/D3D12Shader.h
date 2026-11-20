#pragma once

#include "DxilSignature.h"

#include "Fire2D/RHI/IShader.h"
#include "Fire2D/RHI/ShaderTypes.h"

#include <cstdint>
#include <vector>

namespace Fire2D::RHI::D3D12 {

// Байткод DXIL одной стадии (+ входная сигнатура вершинного шейдера - по ней
// конвейер строит input layout).
class D3D12Shader final : public IShader {
public:
    D3D12Shader(ShaderStage stage, const void* data, std::size_t size);

    ShaderStage  Stage()  const override { return m_Stage; }
    ShaderFormat Format() const override { return ShaderFormat::DXIL; }

    const std::vector<uint8_t>&          Bytecode() const { return m_Bytecode; }
    const std::vector<DxilInputElement>& Inputs()   const { return m_Inputs; }

private:
    ShaderStage                   m_Stage;
    std::vector<uint8_t>          m_Bytecode;
    std::vector<DxilInputElement> m_Inputs;
};

} // namespace Fire2D::RHI::D3D12
