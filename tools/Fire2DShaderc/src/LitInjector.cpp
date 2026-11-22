// Общий вход в освещение (SurfaceData / InputData / FragmentLit) - см. LitInjector.h.

#include "LitInjector.h"

#include <cctype>
#include <ostream>

namespace Fire2D::Shaderc {

namespace {

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

} // namespace

bool NeedsLitSurface(std::string_view passSource) {
    for (std::string_view token : { "FragmentLit", "SurfaceData", "InputData", "LightingStandard",
                                    "InitializeSurfaceData", "InitializeInputData" })
        if (passSource.find(token) != std::string_view::npos) return true;
    return !FindLightingModel(passSource).empty();
}

std::string FindLightingModel(std::string_view src) {
    size_t i = 0;
    while (i < src.size()) {
        const size_t lineEnd = src.find('\n', i);
        std::string_view line = src.substr(i, (lineEnd == std::string_view::npos ? src.size() : lineEnd) - i);
        i = (lineEnd == std::string_view::npos) ? src.size() : lineEnd + 1;

        while (!line.empty() && IsSpace(line.front())) line.remove_prefix(1);
        if (!line.starts_with("#pragma")) continue;
        line.remove_prefix(7);
        if (line.empty() || !IsSpace(line.front())) continue;
        while (!line.empty() && IsSpace(line.front())) line.remove_prefix(1);
        if (!line.starts_with("lighting")) continue;
        line.remove_prefix(8);
        if (line.empty() || !IsSpace(line.front())) continue;
        while (!line.empty() && IsSpace(line.front())) line.remove_prefix(1);
        size_t n = 0;
        while (n < line.size() && !IsSpace(line[n])) ++n;
        return std::string(line.substr(0, n));
    }
    return {};
}

bool IsValidLightingModelName(std::string_view name) {
    if (name.empty() || !(std::isalpha((unsigned char)name[0]) || name[0] == '_')) return false;
    for (char c : name)
        if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    return true;
}

void AppendLitSurface(std::ostream& o, std::string_view model) {
    const std::string function = (model.empty() || model == "Standard")
        ? std::string("LightingStandard") : "Lighting" + std::string(model);

    o << "// Поверхность материала (URP SurfaceData): цвета - в render-space (linear).\n";
    o << "struct SurfaceData {\n";
    o << "    float3 albedo;       // базовый цвет\n";
    o << "    float  metallic;     // 0..1\n";
    o << "    float  smoothness;   // 0..1\n";
    o << "    float  specular;     // 0.5 = F0 4% (конвенция Blender); 0 - диэлектрик без бликов\n";
    o << "    float  occlusion;    // AO материала: 1 - не затенено (с экранным AO - меньший)\n";
    o << "    float3 emission;     // не затеняется\n";
    o << "    float  alpha;\n";
    o << "};\n";
    o << "// Освещаемая точка (URP InputData).\n";
    o << "struct InputData {\n";
    o << "    float3 positionWS;\n";
    o << "    float3 normalWS;          // единичная\n";
    o << "    float3 viewDirectionWS;   // на камеру, единичная\n";
    o << "    float4 positionCS;        // SV_POSITION фрагмента (экранный AO)\n";
    o << "};\n";
    o << "SurfaceData InitializeSurfaceData() {\n";
    o << "    SurfaceData s;\n";
    o << "    s.albedo     = float3(1.0, 1.0, 1.0);\n";
    o << "    s.metallic   = 0.0;\n";
    o << "    s.smoothness = 0.5;\n";
    o << "    s.specular   = 0.5;\n";
    o << "    s.occlusion  = 1.0;\n";
    o << "    s.emission   = float3(0.0, 0.0, 0.0);\n";
    o << "    s.alpha      = 1.0;\n";
    o << "    return s;\n";
    o << "}\n";
    o << "InputData InitializeInputData(float3 positionWS, float3 normalWS, float4 positionCS) {\n";
    o << "    InputData i;\n";
    o << "    i.positionWS      = positionWS;\n";
    o << "    i.normalWS        = normalize(normalWS);\n";
    o << "    i.viewDirectionWS = GetWorldSpaceViewDir(positionWS);\n";
    o << "    i.positionCS      = positionCS;\n";
    o << "    return i;\n";
    o << "}\n";
    // Модель SimpleLit: Lambert + нормированный Blinn-Phong, F0 по metallic/specular.
    o << "float3 LightingStandard(SurfaceData s, Light light, InputData i) {\n";
    o << "    float3 radiance = light.color * light.distanceAttenuation * light.shadowAttenuation;\n";
    o << "    float3 f0 = lerp((0.08 * s.specular).xxx, s.albedo, s.metallic);\n";
    o << "    return s.albedo * (1.0 - s.metallic) * LightingLambert(radiance, light.direction, i.normalWS)\n";
    o << "         + LightingSpecular(radiance, light.direction, i.normalWS, i.viewDirectionWS, f0, s.smoothness);\n";
    o << "}\n";
    if (function != "LightingStandard")
        o << "float3 " << function << "(SurfaceData s, Light light, InputData i);   // #pragma lighting - определяет шейдер\n";
    // Ambient (+ экранный AO и AO материала), источники (свет * доля прямого AO,
    // тени - в Light), эмиссия.
    o << "float4 FragmentLit(InputData i, SurfaceData s) {\n";
    o << "    AmbientOcclusion ao = GetAmbientOcclusion(i.positionCS);\n";
    o << "    float  indirect = min(ao.indirect, s.occlusion);\n";
    o << "    float3 color    = s.albedo * (1.0 - s.metallic) * SampleAmbient(i.normalWS) * indirect;\n";
    o << "    int count = GetLightCount();\n";
    o << "    for (int li = 0; li < count; ++li) {\n";
    o << "        if (!LightInRange(li, i.positionWS)) continue;   // вне range / конуса - мимо\n";
    o << "        Light l = GetLight(li, i.positionWS);\n";
    o << "        l.color *= ao.direct;\n";
    o << "        color += " << function << "(s, l, i);\n";
    o << "    }\n";
    o << "    return float4(color + s.emission, s.alpha);\n";
    o << "}\n\n";
}

} // namespace Fire2D::Shaderc
