// Генерация HLSL-префикса с auto-объявленными built-ins/properties.
//
// Подход: явные cbuffer'ы - оставляем их через всю компиляцию как UBO.
//
//   • cbuffer EngineConstants : register(b0)  - все built-ins (u_ViewProj, ...)
//   • cbuffer MaterialConstants : register(b1) - не-текстурные properties
//   • Texture2D + SamplerState - отдельные ресурсы с register(t/s N)
//
// SPIRV-Cross при транспиле сохранит ИМЕНА (EngineConstants.u_ViewProj),
// runtime будет писать в UBO через offsets, прочитанные из SPIR-V reflection.

#include "HlslInjector.h"

#include <sstream>

namespace Fire2D::Shaderc {

namespace {

const char* HlslTypeOf(PropertyType t) {
    switch (t) {
        case PropertyType::Float:  return "float";
        case PropertyType::Range:  return "float";
        case PropertyType::Color:  return "float4";
        case PropertyType::Vector: return "float4";
        default:                   return nullptr; // Texture2D - отдельно
    }
}

} // namespace

std::string BuildHlslPrefix(const ShaderAsset& asset) {
    std::ostringstream o;

    // Помечаем prefix как сгенерированный, чтобы glslang error message
    // показывал понятное имя «<auto-injected>» вместо абсолютной строки в
    // объединённом HLSL. После prefix'а препроцессор сам ставит #line 1 с
    // owner-файлом.
    o << "#line 1 \"<auto-injected>\"\n";
    o << "// --- Auto-injected by Fire2DShaderc ----------------------------------\n";

    // Column-major matrices - соответствует конвенции GLSL/GL/Vulkan/Metal.
    // По умолчанию HLSL хранит матрицы row-major, что после транспиляции даёт
    // `v * M` в GLSL вместо `M * v`. C++ Mat4::Data() возвращает column-major
    // данные (как требует glUniformMatrix4fv по умолчанию) - этот pragma
    // согласовывает обе стороны.
    // -------------------------------------------------------------------
    // Engine built-ins → cbuffer EngineConstants (b0)
    // Эти значения движок пишет в runtime до draw'а (Shader::Bind).
    //
    // `column_major` явно - HLSL default row-major, но GLSL/GL/Vulkan/Metal
    // используют column-major. C++ Mat4::Data() возвращает column-major,
    // совпадает с этим объявлением.
    // -------------------------------------------------------------------
    o << "cbuffer EngineConstants : register(b0) {\n";
    o << "    column_major float4x4 u_ViewProj;\n";
    o << "    column_major float4x4 u_View;\n";
    o << "    column_major float4x4 u_Projection;\n";
    o << "    float2   u_CameraPos;\n";
    o << "    float2   _engine_pad0;\n";   // выравнивание до 16 байт
    o << "    float4   u_Time;\n";          // (t/20, t, t*2, t*3) - Unity _Time
    o << "    float4   u_DeltaTime;\n";     // (dt, 1/dt, smoothDt, 1/smoothDt)
    o << "    float4   u_Resolution;\n";    // (w, h, 1/w, 1/h) viewport size
    o << "    float4   u_SinTime;\n";       // (sin(t/8), sin(t/4), sin(t/2), sin(t))
    o << "    float4   u_CosTime;\n";       // (cos(t/8), cos(t/4), cos(t/2), cos(t))
    o << "    column_major float4x4 u_InvViewProj;\n"; // inverse(ViewProj): clip→world (post-fx screen→world)
    o << "};\n\n";

    // -------------------------------------------------------------------
    // Material properties (non-texture) → cbuffer MaterialConstants (b1)
    // Не эмитим пустой блок, если non-texture properties нет.
    // -------------------------------------------------------------------
    bool anyMaterialField = false;
    for (const auto& p : asset.properties) {
        if (HlslTypeOf(p.type)) { anyMaterialField = true; break; }
    }
    if (anyMaterialField) {
        o << "cbuffer MaterialConstants : register(b1) {\n";
        for (const auto& p : asset.properties) {
            if (const char* t = HlslTypeOf(p.type)) {
                o << "    " << t << " " << p.name << ";\n";
            }
        }
        o << "};\n\n";
    }

    // -------------------------------------------------------------------
    // Texture2D + SamplerState. Слоты раскладываются последовательно;
    // SPIRV-Cross потом назначит свои binding'и (наша схема - с 2).
    // -------------------------------------------------------------------
    int slot = 0;
    for (const auto& p : asset.properties) {
        if (p.type != PropertyType::Texture2D) continue;
        o << "Texture2D    " << p.name << " : register(t" << slot << ");\n";
        o << "SamplerState " << p.name << "_sampler : register(s" << slot << ");\n";
        ++slot;
    }
    if (slot > 0) o << "\n";

    o << "// --- End auto-injected -----------------------------------------------\n\n";
    return o.str();
}

} // namespace Fire2D::Shaderc
