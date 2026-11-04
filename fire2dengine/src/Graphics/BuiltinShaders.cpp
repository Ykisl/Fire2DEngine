#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Shader.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Shading {
    // .fgs байт-массивы, генерируются Fire2DShaderc'ом при билде
    // (fire2d_add_shader в fire2dengine/CMakeLists.txt).
    extern const std::uint8_t kShader_Sprite[];        extern const std::size_t kShader_Sprite_Size;
    extern const std::uint8_t kShader_Line[];          extern const std::size_t kShader_Line_Size;
    extern const std::uint8_t kShader_SDF_Text[];      extern const std::size_t kShader_SDF_Text_Size;
    extern const std::uint8_t kShader_LinearPresent[]; extern const std::size_t kShader_LinearPresent_Size;
    extern const std::uint8_t kShader_MaskResolve[];   extern const std::size_t kShader_MaskResolve_Size;
    extern const std::uint8_t kShader_Standard[];    extern const std::size_t kShader_Standard_Size;
    extern const std::uint8_t kShader_Mesh[];          extern const std::size_t kShader_Mesh_Size;
    extern const std::uint8_t kShader_Refraction[];    extern const std::size_t kShader_Refraction_Size;
    extern const std::uint8_t kShader_SimpleLit[];     extern const std::size_t kShader_SimpleLit_Size;
}

namespace Fire2D::Graphics::BuiltinShaders {
namespace {

// weak_ptr-кэш: переиспользуем живой экземпляр, пересоздаём после релиза.
std::shared_ptr<Shader> Cached(std::weak_ptr<Shader>& slot,
                               const std::uint8_t* blob, std::size_t size) {
    if (auto s = slot.lock()) return s;
    auto s = Shader::FromMemory(blob, size);
    slot = s;
    return s;
}

} // namespace

std::shared_ptr<Shader> Sprite() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Sprite, Shading::kShader_Sprite_Size);
}

std::shared_ptr<Shader> Line() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Line, Shading::kShader_Line_Size);
}

std::shared_ptr<Shader> LinearPresent() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_LinearPresent, Shading::kShader_LinearPresent_Size);
}

std::shared_ptr<Shader> MaskResolve() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size);
}

std::shared_ptr<Shader> SDFText(const RHI::VertexLayout& vertexLayout) {
    // Без кэша: layout - параметр (разные callers могли бы передать разный),
    // а конструируется он редко (раз на Canvas).
    return Shader::FromMemory(Shading::kShader_SDF_Text,
                              Shading::kShader_SDF_Text_Size, vertexLayout);
}

std::shared_ptr<Shader> Standard() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Standard, Shading::kShader_Standard_Size);
}

std::shared_ptr<Shader> Mesh() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Mesh, Shading::kShader_Mesh_Size);
}

std::shared_ptr<Shader> Refraction() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Refraction, Shading::kShader_Refraction_Size);
}

std::shared_ptr<Shader> SimpleLit() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_SimpleLit, Shading::kShader_SimpleLit_Size);
}

} // namespace Fire2D::Graphics::BuiltinShaders
