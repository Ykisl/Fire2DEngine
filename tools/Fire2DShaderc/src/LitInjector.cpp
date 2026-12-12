// Общий вход в освещение (SurfaceData / InputData / FragmentLit) - см. LitInjector.h.

#include "LitInjector.h"

#include <cctype>
#include <ostream>

namespace Fire2D::Shaderc {

namespace {

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// Модель PBR - BRDF как URP Lit (BRDFData, DirectBRDF: "minimalist Cook-Torrance", GGX):
// диэлектрик - F0 4% и диффузный 96%, металл - F0 = albedo без диффузного. Непрямой
// свет - ambient сцены по нормали (диффузный) и по отражённому лучу, размытому к нормали
// шероховатостью (отражение окружения вместо отражающих проб), с EnvironmentBRDF URP.
void AppendPbrModel(std::ostream& o) {
    o << "struct BRDFData {\n";
    o << "    float3 diffuse;\n";
    o << "    float3 specular;               // F0\n";
    o << "    float  perceptualRoughness;    // 1 - smoothness\n";
    o << "    float  roughness;\n";
    o << "    float  roughness2;\n";
    o << "    float  grazingTerm;\n";
    o << "    float  normalizationTerm;\n";
    o << "    float  roughness2MinusOne;\n";
    o << "};\n";
    o << "BRDFData InitializeBRDFData(SurfaceData s) {\n";
    o << "    BRDFData b;\n";
    o << "    float oneMinusReflectivity = 0.96 * (1.0 - s.metallic);\n";
    o << "    b.diffuse  = s.albedo * oneMinusReflectivity;\n";
    o << "    b.specular = lerp(float3(0.04, 0.04, 0.04), s.albedo, s.metallic);\n";
    o << "    b.perceptualRoughness = 1.0 - s.smoothness;\n";
    o << "    b.roughness  = max(b.perceptualRoughness * b.perceptualRoughness, 0.0078125);\n";
    o << "    b.roughness2 = max(b.roughness * b.roughness, 6.103515625e-5);\n";
    o << "    b.grazingTerm        = saturate(s.smoothness + 1.0 - oneMinusReflectivity);\n";
    o << "    b.normalizationTerm  = b.roughness * 4.0 + 2.0;\n";
    o << "    b.roughness2MinusOne = b.roughness2 - 1.0;\n";
    o << "    return b;\n";
    o << "}\n";
    o << "float3 LightingPBR(SurfaceData s, Light light, InputData i) {\n";
    o << "    BRDFData b = InitializeBRDFData(s);\n";
    o << "    float  NdotL    = saturate(dot(i.normalWS, light.direction));\n";
    o << "    float3 radiance = light.color * (light.distanceAttenuation * light.shadowAttenuation * NdotL);\n";
    o << "    float3 h   = light.direction + i.viewDirectionWS;\n";
    o << "    h *= rsqrt(max(dot(h, h), 1e-12));\n";
    o << "    float  NoH = saturate(dot(i.normalWS, h));\n";
    o << "    float  LoH = saturate(dot(light.direction, h));\n";
    o << "    float  d   = NoH * NoH * b.roughness2MinusOne + 1.00001;\n";
    o << "    float  specularTerm = b.roughness2 / ((d * d) * max(0.1, LoH * LoH) * b.normalizationTerm);\n";
    o << "    specularTerm = min(specularTerm, 100.0);   // как URP на мобильных: блик гладкой поверхности конечен\n";
    o << "    return (b.diffuse + b.specular * specularTerm) * radiance;\n";
    o << "}\n";
    o << "float3 LightingPBR_GI(SurfaceData s, InputData i) {\n";
    o << "    BRDFData b = InitializeBRDFData(s);\n";
    o << "    float3 reflectDir = reflect(-i.viewDirectionWS, i.normalWS);\n";
    o << R"(
    float3 diffuseGI = SampleAmbient(i.normalWS) * b.diffuse;
    if (u_ReflectionParams.z < 0.0) return diffuseGI;
#ifdef FIRE2D_REFLECTION_MAPS
    if (u_ReflectionParams.z > 0.0) {
        float2 cs = u_ReflectionParams.xy;
        float3 r = float3(cs.x*reflectDir.x-cs.y*reflectDir.z, reflectDir.y,
                          cs.y*reflectDir.x+cs.x*reflectDir.z);
        float angle = abs(r.x)+abs(r.z)<1e-6 ? 0.0 : atan2(r.x,-r.z);
        float2 uv = float2(frac(0.5+angle*0.159154943),
            0.5+u_ReflectionParams.w*asin(clamp(r.y,-1.0,1.0))*0.318309886);
        float roughness = saturate(b.perceptualRoughness);
        float NoV = saturate(dot(i.normalWS,i.viewDirectionWS));
        float3 radiance = _EnvironmentGGX.SampleLevel(_EnvironmentGGX_sampler,
            uv,roughness*u_ReflectionParams.z).rgb;
        float2 lutUV = float2(NoV,u_ReflectionParams.w>0.0 ? 1.0-roughness : roughness);
        float2 brdf = _EnvironmentBRDF.SampleLevel(_EnvironmentBRDF_sampler,lutUV,0).rg;
        return diffuseGI + radiance * u_ReflectionGain.rgb * (b.specular*brdf.x+brdf.y);
    }
#endif
)";
    o << "    float3 envDir     = normalize(lerp(reflectDir, i.normalWS, b.roughness));\n";
    o << "    float  t          = 1.0 - saturate(dot(i.normalWS, i.viewDirectionWS));\n";
    o << "    float  fresnel    = t * t * t * t;\n";
    o << "    float3 envBrdf    = lerp(b.specular, b.grazingTerm.xxx, fresnel) / (b.roughness2 + 1.0);\n";
    o << "    return diffuseGI + SampleAmbient(envDir) * envBrdf * (u_ReflectionGain.w > 0 ? u_ReflectionGain.x : 1.0);\n";
    o << "}\n";
}

} // namespace

bool NeedsLitSurface(std::string_view passSource) {
    for (std::string_view token : { "FragmentLit", "SurfaceData", "InputData", "LightingStandard",
                                    "LightingPBR", "BRDFData",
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

void AppendLitSurface(std::ostream& o, std::string_view model, std::string_view passSource) {
    const std::string name     = model.empty() ? std::string("Standard") : std::string(model);
    const bool        builtin  = name == "Standard" || name == "PBR";
    const std::string function = "Lighting" + name;
    // Непрямой свет модели: у встроенной - свой; у своей - Lighting<Имя>_GI, если шейдер
    // её определил, иначе как у Standard.
    std::string gi = function + "_GI";
    const bool ownGI = !builtin && passSource.find(gi) != std::string_view::npos;
    if (!builtin && !ownGI) gi = "LightingStandard_GI";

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
    o << "float3 LightingStandard_GI(SurfaceData s, InputData i) {\n";
    o << "    return s.albedo * (1.0 - s.metallic) * SampleAmbient(i.normalWS);\n";
    o << "}\n";
    AppendPbrModel(o);
    if (!builtin) {
        o << "float3 " << function << "(SurfaceData s, Light light, InputData i);   // #pragma lighting - определяет шейдер\n";
        if (ownGI) o << "float3 " << gi << "(SurfaceData s, InputData i);\n";
    }
    // Непрямой свет модели (* экранный AO и AO материала), источники (свет * доля
    // прямого AO, тени - в Light), эмиссия.
    o << "float4 FragmentLit(InputData i, SurfaceData s) {\n";
    o << "    AmbientOcclusion ao = GetAmbientOcclusion(i.positionCS);\n";
    o << "    float  indirect = min(ao.indirect, s.occlusion);\n";
    o << "    float3 color    = " << gi << "(s, i) * indirect;\n";
    o << R"(
#ifdef FIRE2D_TILED_LIGHTS
    if (u_LightCount.y > 0.0) {
        int2 tile = int2(i.positionCS.xy / u_LightCount.y);
        int address = tile.y * int(u_LightCount.z) + tile.x;
        float2 header = LoadForwardTexel(int(u_LightCount.w) * 512 - 1 - address).xy;
        float4 indices = 0.0;
        for (int j = 0; j < int(header.y); ++j) {
            if ((j & 3) == 0) indices = LoadForwardTexel(int(header.x) + (j >> 2));
            int li = int(indices[j & 3]);
            int base = 4 * li;
            float4 pos = LoadForwardTexel(base);
            float4 at = LoadForwardTexel(base+1);
            float3 axis = LoadForwardTexel(base+2).xyz;
            if (!LightAffectsPoint(pos, at, axis, i.positionWS)) continue;
            Light l = EvaluatePackedLight(li, i.positionWS, pos, at, axis, LoadForwardTexel(base+3));
            l.color *= ao.direct;
)";
    o << "            color += " << function << "(s, l, i);\n";
    o << "        }\n        return float4(color + s.emission, s.alpha);\n    }\n#endif\n";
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
