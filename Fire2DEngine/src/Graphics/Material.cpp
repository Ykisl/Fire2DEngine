#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/GraphicsContext.h"

namespace Fire2D::Graphics {

void Material::SetTexture(std::string name, std::shared_ptr<Texture> tex, int unit) {
    // Перезаписать, если uniform с таким именем уже есть.
    for (auto& b : m_Textures) {
        if (b.uniformName == name) {
            b.texture = std::move(tex);
            b.unit    = unit;
            return;
        }
    }
    m_Textures.push_back({ std::move(name), std::move(tex), unit });
}

void Material::Apply() {
    if (!m_Shader) return;
    m_Shader->Bind(); // в т.ч. подхватывает engine built-ins (u_ViewProj и т.д.)

    for (auto& [k, v] : m_Floats) m_Shader->SetFloat(k.c_str(), v);
    for (auto& [k, v] : m_Vec2s)  m_Shader->SetVec2 (k.c_str(), v);
    for (auto& [k, v] : m_Vec4s)  m_Shader->SetVec4 (k.c_str(), v);
    for (auto& [k, v] : m_Ints)   m_Shader->SetInt  (k.c_str(), v);
    for (auto& [k, v] : m_Mat4s)  m_Shader->SetMat4 (k.c_str(), v);

    if (auto* dev = CurrentDevice()) {
        for (auto& b : m_Textures) {
            dev->BindTexture((uint32_t)b.unit, b.texture ? b.texture->Handle() : nullptr);
            m_Shader->SetInt(b.uniformName.c_str(), b.unit);
        }
    }
}

} // namespace Fire2D::Graphics
