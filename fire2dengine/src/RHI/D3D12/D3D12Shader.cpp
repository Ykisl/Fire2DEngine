#include "D3D12Shader.h"

namespace Fire2D::RHI::D3D12 {

D3D12Shader::D3D12Shader(ShaderStage stage, const void* data, std::size_t size)
    : m_Stage(stage),
      m_Bytecode(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size) {
    if (stage == ShaderStage::Vertex) ParseDxilInputSignature(m_Bytecode.data(), m_Bytecode.size(), m_Inputs);
}

} // namespace Fire2D::RHI::D3D12
