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
#include "LitInjector.h"

#include <ostream>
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

bool NeedsInstanceConstants(std::string_view passSource) {
    // Simple token-substring scan. Достаточно для phase 2: пользователь либо
    // декларирует cbuffer ссылками на u_InstanceModels[id] или InstanceConstants,
    // либо нет. Comment-aware parsing - overkill для строгого matching.
    return passSource.find("u_InstanceModels") != std::string_view::npos
        || passSource.find("InstanceConstants") != std::string_view::npos;
}

// Inject LinearEyeDepth/Linear01Depth - только если pass их зовёт (depth-эффекты:
// soft particles, fog, outline). Зависят лишь от u_NearFarFovAspect (всегда в
// EngineConstants), не от текстуры - можно ставить в prefix.
bool NeedsCameraDepthHelpers(std::string_view passSource) {
    return passSource.find("LinearEyeDepth") != std::string_view::npos
        || passSource.find("Linear01Depth") != std::string_view::npos;
}

// Освещение сцены: cbuffer LightConstants (b3) + Light/GetLight/SampleAmbient/
// LightingLambert/LightingSpecular - только если pass их зовёт.
bool NeedsLightConstants(std::string_view passSource) {
    if (NeedsLitSurface(passSource)) return true;
    for (std::string_view token : { "LightConstants", "u_Light", "u_Ambient", "GetLight",
                                    "SampleAmbient", "LightingLambert", "LightingSpecular", "LightInRange",
                                    "MainLightShadow", "ShadowCasterPositionCS", "u_Shadow",
                                    "u_CascadeSpheres" }) {
        if (passSource.find(token) != std::string_view::npos) return true;
    }
    return false;
}

// Карта теней (_ShadowMap) - только pass'ам, которые освещают (GetLight зовёт
// выборку тени) или зовут её сами; отбрасыватель (ShadowCasterPositionCS) и
// ambient-only - без неё: атлас - цель прохода теней, не вход.
bool NeedsShadowMap(std::string_view passSource) {
    return NeedsLitSurface(passSource)
        || passSource.find("GetLight(") != std::string_view::npos
        || passSource.find("MainLightShadow") != std::string_view::npos;
}

// Экранный AO (GetAmbientOcclusion) - текстура затенения кадра.
bool NeedsAmbientOcclusion(std::string_view passSource) {
    return NeedsLitSurface(passSource) || passSource.find("GetAmbientOcclusion") != std::string_view::npos;
}

// Экранные UV <-> UV render target'а (разная ориентация у GL и D3D12).
bool NeedsScreenUvHelpers(std::string_view passSource) {
    for (std::string_view token : { "ClipToScreenUV", "ScreenToTargetUV", "TargetToScreenUV" })
        if (passSource.find(token) != std::string_view::npos) return true;
    return false;
}

// 3D-хелперы без UBO (только EngineConstants): нормаль в мир, взгляд на камеру.
bool NeedsSpaceHelpers(std::string_view passSource) {
    for (std::string_view token : { "ObjectToWorldTangent", "CreateTangentToWorld", "TransformTangentToWorld",
                                    "UnpackNormalScale" })
        if (passSource.find(token) != std::string_view::npos) return true;
    return passSource.find("ObjectToWorldNormal") != std::string_view::npos
        || passSource.find("GetWorldSpaceViewDir") != std::string_view::npos
        || passSource.find("EncodeDepthNormals") != std::string_view::npos
        || NeedsLightConstants(passSource);
}

void AppendPrecisionAliases(std::ostream& o) {
    // Unity-style precision-type алиасы. Стандартный HLSL не имеет `fixed`
    // (это Unity CG/ShaderLab-тип); маппим его на нативный `half`, чтобы
    // портированные Unity-шейдеры компилились без правок. `half`/`float` -
    // нативные HLSL-типы, не трогаем. На нашем GLES3-таргете итоговую точность
    // выбирает SPIRV-Cross (mediump default + highp на критичном) - это и есть
    // Unity-подобное поведение (на desktop всё float, на mobile/web - relaxed).
    // Макрос заменяет только цельный токен `fixed` (fixedFoo/myfixed не тронуты).
    o << "#define fixed    half\n";
    o << "#define fixed2   half2\n";
    o << "#define fixed3   half3\n";
    o << "#define fixed4   half4\n";
    o << "#define fixed2x2 half2x2\n";
    o << "#define fixed2x3 half2x3\n";
    o << "#define fixed2x4 half2x4\n";
    o << "#define fixed3x2 half3x2\n";
    o << "#define fixed3x3 half3x3\n";
    o << "#define fixed3x4 half3x4\n";
    o << "#define fixed4x2 half4x2\n";
    o << "#define fixed4x3 half4x3\n";
    o << "#define fixed4x4 half4x4\n";
}

void AppendEngineConstants(std::ostream& o, std::string_view reg) {
    o << "cbuffer EngineConstants : register(" << reg << ") {\n";
    o << "    column_major float4x4 u_ViewProj;\n";
    o << "    column_major float4x4 u_View;\n";
    o << "    column_major float4x4 u_Projection;\n";
    o << "    float3   u_CameraPos;\n";    // мировая позиция камеры (Unity _WorldSpaceCameraPos)
    o << "    float    u_ReceiveShadows;\n";   // per-draw: 1 - принимать тени (Renderer.receiveShadows)
    o << "    float4   u_Time;\n";          // (t/20, t, t*2, t*3) - Unity _Time
    o << "    float4   u_DeltaTime;\n";     // (dt, 1/dt, smoothDt, 1/smoothDt)
    o << "    float4   u_Resolution;\n";    // (w, h, 1/w, 1/h) viewport size
    o << "    float4   u_SinTime;\n";       // (sin(t/8), sin(t/4), sin(t/2), sin(t))
    o << "    float4   u_CosTime;\n";       // (cos(t/8), cos(t/4), cos(t/2), cos(t))
    o << "    column_major float4x4 u_InvViewProj;\n"; // inverse(ViewProj): clip→world (post-fx screen→world)
    o << "    float4   u_CameraForward;\n";    // xyz = forward, w = pad (3D-camera direction)
    o << "    float4   u_CameraUp;\n";         // xyz = up,      w = pad (3D-camera up)
    o << "    float4   u_NearFarFovAspect;\n"; // (near, far, fovY rad, aspect) - perspective metadata
    o << "    column_major float4x4 u_Model;\n"; // per-draw MODEL (MeshRenderer); identity для batched sprite/line
    o << "};\n\n";
}

void AppendCameraDepthHelpers(std::ostream& o) {
    o << "// Eye-space distance (мир. ед.) из sampled window-depth d in [0,1].\n";
    o << "// Backend-независимо (см. инжектор): чистая функция near/far, без NDC-convention.\n";
    o << "float LinearEyeDepth(float d) {\n";
    o << "    float n = u_NearFarFovAspect.x; float f = u_NearFarFovAspect.y;\n";
    o << "    return (n * f) / (f - d * (f - n));\n";
    o << "}\n";
    o << "// Линейная глубина [0,1]: 0 = near plane, 1 = far plane.\n";
    o << "float Linear01Depth(float d) {\n";
    o << "    float n = u_NearFarFovAspect.x; float f = u_NearFarFovAspect.y;\n";
    o << "    return (LinearEyeDepth(d) - n) / max(f - n, 1e-6);\n";
    o << "}\n\n";
}

void AppendSpaceHelpers(std::ostream& o) {
    o << "float3 ObjectToWorldNormal(float4x4 m, float3 n) {\n";
    o << "    float3 c0 = float3(m[0][0], m[1][0], m[2][0]);\n";
    o << "    float3 c1 = float3(m[0][1], m[1][1], m[2][1]);\n";
    o << "    float3 c2 = float3(m[0][2], m[1][2], m[2][2]);\n";
    o << "    float3 s  = n / max(float3(dot(c0, c0), dot(c1, c1), dot(c2, c2)), 1e-12);\n";
    o << "    return normalize(c0 * s.x + c1 * s.y + c2 * s.z);\n";
    o << "}\n";
    // Тангент (VertexLit.tangent: xyz - рост U, w - знак битангента) в мир; зеркальная
    // матрица (det < 0) переворачивает знак (Unity GetOddNegativeScale).
    o << "float4 ObjectToWorldTangent(float4x4 m, float4 tangentOS) {\n";
    o << "    float3x3 m3 = (float3x3)m;\n";
    o << "    return float4(normalize(mul(m3, tangentOS.xyz)), determinant(m3) < 0.0 ? -tangentOS.w : tangentOS.w);\n";
    o << "}\n";
    // Базис касательных (Unity CreateTangentToWorld): строки T, B = cross(N, T) * знак, N.
    // B - вверх по картинке: карты нормалей +Y (OpenGL / glTF / Blender).
    o << "float3x3 CreateTangentToWorld(float3 normal, float3 tangent, float flipSign) {\n";
    o << "    return float3x3(tangent, cross(normal, tangent) * flipSign, normal);\n";
    o << "}\n";
    o << "float3 TransformTangentToWorld(float3 dirTS, float3x3 tangentToWorld) {\n";
    o << "    return mul(dirTS, tangentToWorld);\n";
    o << "}\n";
    // Нормаль из карты (glTF: normalize((rgb * 2 - 1) * (scale, scale, 1)); нормирует
    // вызывающий после перевода в мир).
    o << "float3 UnpackNormalScale(float4 packedNormal, float bumpScale) {\n";
    o << "    float3 n = packedNormal.rgb * 2.0 - 1.0;\n";
    o << "    n.xy *= bumpScale;\n";
    o << "    return n;\n";
    o << "}\n";
    o << "float3 GetWorldSpaceViewDir(float3 positionWS) {\n";
    o << "    if (u_Projection[3][3] > 0.5) return -u_CameraForward.xyz;\n";
    o << "    return normalize(u_CameraPos - positionWS);\n";
    o << "}\n";
    // Выход своего pass'а LightMode DepthNormals (Render::DepthNormalsPass): нормаль
    // в пространстве камеры * 0.5 + 0.5, повёрнутая к камере (как встроенный).
    o << "float4 EncodeDepthNormals(float3 normalWS, float3 positionWS) {\n";
    o << "    float3 n = normalize(mul((float3x3)u_View, normalWS));\n";
    o << "    if (dot(n, mul(u_View, float4(positionWS, 1.0)).xyz) > 0.0) n = -n;\n";
    o << "    return float4(n * 0.5 + 0.5, 1.0);\n";
    o << "}\n\n";
}

int ShadowMapSlot(const ShaderAsset& asset) {
    int slot = 0;
    for (const auto& p : asset.properties)
        if (p.type == PropertyType::Texture2D) ++slot;
    return slot;
}

int AmbientOcclusionSlot(const ShaderAsset& asset, std::string_view passSource) {
    return ShadowMapSlot(asset) + (NeedsShadowMap(passSource) ? 1 : 0);
}

bool NeedsEnvironmentMaps(const ShaderAsset& asset, std::string_view passSource) {
    // The portable set has 16 image units. Preserve older high-sampler
    // custom shaders on the analytical fallback rather than aliasing a unit.
    return (FindLightingModel(passSource)=="PBR" || passSource.find("LightingPBR")!=passSource.npos)
        && AmbientOcclusionSlot(asset,passSource)+3 <= 16;
}

int ForwardPlusSlot(const ShaderAsset& asset, std::string_view passSource) {
    if (!NeedsLitSurface(passSource)) return -1;
    const int slot = AmbientOcclusionSlot(asset,passSource)
                   + int(NeedsAmbientOcclusion(passSource))
                   + (NeedsEnvironmentMaps(asset,passSource) ? 2 : 0);
    return slot < 16 ? slot : -1;
}

void AppendLightConstants(std::ostream& o, std::string_view reg, int shadowMapSlot) {
    o << "cbuffer LightConstants : register(" << reg << ") {\n";
    o << "    float4 u_AmbientSky;\n";
    o << "    float4 u_AmbientEquator;\n";
    o << "    float4 u_AmbientGround;\n";
    o << "    float4 u_LightCount;\n";
    o << "    float4 u_LightPosition[16];\n";
    o << "    float4 u_LightColor[16];\n";
    o << "    float4 u_LightAttenuation[16];\n";
    o << "    float4 u_LightSpotDir[16];\n";
    o << "    float4 u_ShadowParams;          // x = свет с тенью + 1 (0 - нет), y = strength, z = каскадов, w = мягкая\n";
    o << "    float4 u_ShadowAtlasTexel;      // (1/w, 1/h, w, h) атласа\n";
    o << "    float4 u_ShadowFade;            // гашение у shadowDistance: saturate(d * x + y)\n";
    o << "    float4 u_ShadowCasterLight;     // проход теней: xyz = направление НА свет\n";
    o << "    float4 u_ShadowCasterBias;      // проход теней: x = от света, y = по нормали (мир)\n";
    o << "    float4 u_CascadeSpheres[4];     // xyz = центр, w = радиус^2 выбора каскада\n";
    o << "    column_major float4x4 u_ShadowMatrix[4];   // мир -> атлас: uv (низ-лево), глубина [0,1]\n";
    o << "    float4 u_EnvironmentSH[9];\n";
    o << "    float4 u_ReflectionParams;\n";
    o << "    float4 u_ReflectionGain;\n";
    o << "};\n";
    o << "struct Light {\n";
    o << "    float3 direction;            // от поверхности НА свет, единичный\n";
    o << "    float3 color;                // color * intensity (render-space)\n";
    o << "    float  distanceAttenuation;  // расстояние * конус spot\n";
    o << "    float  shadowAttenuation;    // 1 - освещено, 0 - полная тень (с Light.shadowStrength)\n";
    o << "    float  volumetric;           // множитель в объёмном тумане (Light.volumetricIntensity)\n";
    o << "};\n";
    // Отбрасыватель тени (проход теней): мировая позиция -> clip камеры
    // света со сдвигом против shadow acne - от света и внутрь по нормали
    // (сильнее на гранях вдоль луча). u_ViewProj = камера света каскада.
    o << "float4 ShadowCasterPositionCS(float3 positionWS, float3 normalWS) {\n";
    o << "    float3 l = u_ShadowCasterLight.xyz;\n";
    o << "    float  slope = 1.0 - saturate(dot(l, normalWS));\n";
    o << "    positionWS -= l * u_ShadowCasterBias.x;\n";
    o << "    positionWS -= normalWS * (u_ShadowCasterBias.y * slope);\n";
    o << "    return mul(u_ViewProj, float4(positionWS, 1.0));\n";
    o << "}\n";
    if (shadowMapSlot >= 0) {
        // Карта теней: атлас каскадов, глубина со сравнением (аппаратный PCF
        // 2x2). Каскад - первая сфера, содержащая точку; мягкая тень - 3x3
        // выборки с весами 1-2-1. uv матрицы - снизу вверх (как вьюпорт RHI),
        // у D3D12 строка 0 текстуры - верх.
        o << "Texture2D              _ShadowMap         : register(t" << shadowMapSlot << ");\n";
        o << "SamplerComparisonState _ShadowMap_sampler : register(s" << shadowMapSlot << ");\n";
        o << "float SampleShadowCascade(int c, float3 positionWS) {\n";
        o << "    float4 p = mul(u_ShadowMatrix[c], float4(positionWS, 1.0));\n";
        o << "#if defined(FIRE2D_UV_STARTS_AT_TOP)\n";
        o << "    p.y = 1.0 - p.y;\n";
        o << "#endif\n";
        o << "    if (u_ShadowParams.w < 0.5)\n";
        o << "        return _ShadowMap.SampleCmpLevelZero(_ShadowMap_sampler, p.xy, p.z);\n";
        o << "    float sum = 0.0;\n";
        o << "    [unroll] for (int y = -1; y <= 1; ++y) {\n";
        o << "        [unroll] for (int x = -1; x <= 1; ++x) {\n";
        o << "            float  w  = (2.0 - abs((float)x)) * (2.0 - abs((float)y));\n";
        o << "            float2 uv = p.xy + float2((float)x, (float)y) * u_ShadowAtlasTexel.xy;\n";
        o << "            sum += w * _ShadowMap.SampleCmpLevelZero(_ShadowMap_sampler, uv, p.z);\n";
        o << "        }\n";
        o << "    }\n";
        o << "    return sum * (1.0 / 16.0);\n";
        o << "}\n";
        o << "float MainLightShadow(float3 positionWS) {\n";
        o << "    int count = (int)u_ShadowParams.z;\n";
        o << "    for (int c = 0; c < count; ++c) {\n";
        o << "        float3 d = positionWS - u_CascadeSpheres[c].xyz;\n";
        o << "        if (dot(d, d) < u_CascadeSpheres[c].w) {\n";
        o << "            float s    = SampleShadowCascade(c, positionWS);\n";
        o << "            float fade = saturate(length(positionWS - u_CameraPos) * u_ShadowFade.x + u_ShadowFade.y);\n";
        o << "            return lerp(1.0, s, u_ShadowParams.y * (1.0 - fade));\n";
        o << "        }\n";
        o << "    }\n";
        o << "    return 1.0;\n";
        o << "}\n";
    } else {
        o << "float MainLightShadow(float3 positionWS) { return 1.0; }\n";
    }
    o << "int GetLightCount() { return (int)u_LightCount.x; }\n";
    // Дешёвый отбор до GetLight: point/spot вне range или вне конуса spot не
    // светит точку (directional - всегда). for (...) { if (!LightInRange(i, p)) continue; ... }
    o << "bool LightAffectsPoint(float4 lp, float4 at, float3 axis, float3 positionWS) {\n";
    o << "    if (lp.w < 0.5) return true;\n";
    o << "    float3 toLight = lp.xyz - positionWS;\n";
    o << "    float  distSq  = max(dot(toLight, toLight), 1e-8);\n";
    o << "    if (distSq * at.x >= 1.0) return false;\n";
    o << "    return dot(axis, toLight * rsqrt(distSq)) * at.y + at.z > 0.0;\n";
    o << "}\n";
    o << "bool LightInRange(int i, float3 positionWS) {\n";
    o << "    return LightAffectsPoint(u_LightPosition[i], u_LightAttenuation[i], u_LightSpotDir[i].xyz, positionWS);\n";
    o << "}\n";
    o << "Light EvaluatePackedLight(int i, float3 positionWS, float4 lp, float4 at, float3 axis, float4 tint) {\n";
    o << "    float3 toLight = lp.xyz - positionWS * lp.w;\n";
    o << "    float  distSq  = max(dot(toLight, toLight), 1e-4);\n";
    o << "    Light l;\n";
    o << "    l.direction = toLight * rsqrt(distSq);\n";
    o << "    l.color     = tint.rgb;\n";
    o << "    l.volumetric = tint.w;\n";
    o << "    float fade  = saturate(1.0 - (distSq * at.x) * (distSq * at.x));\n";
    o << "    float dist  = lerp(1.0, fade * fade / distSq, lp.w);\n";
    o << "    float spot  = saturate(dot(axis, l.direction) * at.y + at.z);\n";
    o << "    l.distanceAttenuation = dist * spot * spot;\n";
    o << "    l.shadowAttenuation   = 1.0;\n";
    o << "    if (i + 1 == (int)u_ShadowParams.x && u_ReceiveShadows > 0.5)\n";
    o << "        l.shadowAttenuation = MainLightShadow(positionWS);\n";
    o << "    return l;\n";
    o << "}\n";
    o << "Light GetLight(int i, float3 positionWS) {\n";
    o << "    return EvaluatePackedLight(i, positionWS, u_LightPosition[i], u_LightAttenuation[i], u_LightSpotDir[i].xyz, u_LightColor[i]);\n";
    o << "}\n";
    o << "float3 SampleAmbient(float3 normalWS) {\n";
    o << R"(
    if (u_EnvironmentSH[0].w > 0.5) {
        float c = u_EnvironmentSH[1].w, s = u_EnvironmentSH[2].w;
        float x = normalWS.x*c-normalWS.z*s;
        float y = normalWS.y;
        float z = normalWS.x*s+normalWS.z*c;
        return max(0.0, u_EnvironmentSH[0].rgb
            + u_EnvironmentSH[1].rgb*x + u_EnvironmentSH[2].rgb*y + u_EnvironmentSH[3].rgb*z
            + u_EnvironmentSH[4].rgb*(x*y) + u_EnvironmentSH[5].rgb*(y*z)
            + u_EnvironmentSH[6].rgb*(z*x) + u_EnvironmentSH[7].rgb*(x*x-y*y)
            + u_EnvironmentSH[8].rgb*(3*z*z-1));
    }
)";
    o << "    float up = normalWS.y;\n";
    o << "    return u_AmbientEquator.rgb\n";
    o << "         + (u_AmbientSky.rgb    - u_AmbientEquator.rgb) * saturate(up)\n";
    o << "         + (u_AmbientGround.rgb - u_AmbientEquator.rgb) * saturate(-up);\n";
    o << "}\n";
    o << "float3 LightingLambert(float3 lightColor, float3 lightDir, float3 normal) {\n";
    o << "    return lightColor * saturate(dot(normal, lightDir));\n";
    o << "}\n";
    o << "float3 LightingSpecular(float3 lightColor, float3 lightDir, float3 normal,\n";
    o << "                        float3 viewDir, float3 specular, float smoothness) {\n";
    o << "    float3 h  = normalize(lightDir + viewDir);\n";
    o << "    float  nh = saturate(dot(normal, h));\n";
    o << "    float  nl = saturate(dot(normal, lightDir));\n";
    o << "    float  shininess = exp2(10.0 * smoothness + 1.0);\n";
    o << "    float  norm = (shininess + 8.0) * 0.0397887;   // (n+8)/(8*pi)\n";
    o << "    return lightColor * specular * (norm * pow(nh, shininess) * nl);\n";
    o << "}\n\n";
}

std::string BuildHlslPrefix(const ShaderAsset& asset, std::string_view passSource) {
    std::ostringstream o;

    // Помечаем prefix как сгенерированный, чтобы glslang error message
    // показывал понятное имя «<auto-injected>» вместо абсолютной строки в
    // объединённом HLSL. После prefix'а препроцессор сам ставит #line 1 с
    // owner-файлом.
    o << "#line 1 \"<auto-injected>\"\n";
    o << "// --- Auto-injected by Fire2DShaderc ----------------------------------\n";

    AppendPrecisionAliases(o);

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
    // -------------------------------------------------------------------
    // Экранные UV. ClipToScreenUV - из clip-позиции VS, (0,0) = левый НИЖНИЙ
    // угол на любом бэкенде (как glViewport и экранные координаты движка).
    // ScreenToTargetUV / TargetToScreenUV - переход к UV текстуры render
    // target'а (_SceneColor, _CameraDepthTexture, _MainTex полноэкранного
    // прохода): у D3D12 строка 0 таргета - верх кадра (DXIL собирается с
    // FIRE2D_UV_STARTS_AT_TOP), у GL - низ. Преобразование симметрично.
    // -------------------------------------------------------------------
    if (NeedsScreenUvHelpers(passSource)) {
        o << "float2 ClipToScreenUV(float4 clip) { return clip.xy / clip.w * 0.5 + 0.5; }\n";
        o << "float2 ScreenToTargetUV(float2 uv) {\n";
        o << "#if defined(FIRE2D_UV_STARTS_AT_TOP)\n";
        o << "    uv.y = 1.0 - uv.y;\n";
        o << "#endif\n";
        o << "    return uv;\n";
        o << "}\n";
        o << "float2 TargetToScreenUV(float2 uv) { return ScreenToTargetUV(uv); }\n\n";
    }

    AppendEngineConstants(o, "b0");

    // -------------------------------------------------------------------
    // _CameraDepthTexture линеаризация (Unity LinearEyeDepth/Linear01Depth).
    // Условный инжект - только если pass их зовёт. Зависят лишь от
    // u_NearFarFovAspect (near, far). Шейдер сам сэмплит `_CameraDepthTexture`
    // (raw window-depth d in [0,1]) и зовёт LinearEyeDepth(d).
    //
    // BACKEND-НЕЗАВИСИМО (НЕ RHI-leak): сэмпл depth-текстуры - это window-depth
    // d in [0,1] на ЛЮБОМ бэкенде (depth-range всегда [0,1]), и для данной eye-
    // дистанции window-depth ТОЖДЕСТВЕНЕН при GL [-1,1] и D3D/Vulkan/Metal [0,1]
    // клипе - NDC-диапазоны разные, но depth-range нормализует их в общий [0,1]
    // (d = f(dist-n)/((f-n)dist) в обоих). Поэтому формула - чистая функция
    // near/far, без clip-convention. Допущение: NON-reversed projection (d=0 у
    // near, d=1 у far) - инвариант обоих режимов Mat4::Perspective, не backend-
    // quirk. (Reversed-Z для precision потребовал бы CPU-считанный ZBufferParams.)
    // Perspective-проекция (для ortho глубина уже линейна).
    // -------------------------------------------------------------------
    if (NeedsCameraDepthHelpers(passSource)) AppendCameraDepthHelpers(o);

    // -------------------------------------------------------------------
    // 3D-хелперы (только EngineConstants).
    //
    // ObjectToWorldNormal(model, n): нормаль объекта в мир. Для TRS-матрицы
    // M3 = R*S обратно-транспонированная = R*S^-1 = M3*S^-2, а S^2 - это
    // квадраты длин столбцов M3 - корректно при НЕравномерном масштабе без
    // отдельной normal-матрицы (работает и с u_Model, и с instance-матрицей).
    //
    // GetWorldSpaceViewDir(p): единичный вектор от точки к камере; под
    // ортокамерой (u_Projection[3][3] == 1) - параллельный, -forward.
    // -------------------------------------------------------------------
    if (NeedsSpaceHelpers(passSource)) AppendSpaceHelpers(o);

    // -------------------------------------------------------------------
    // Освещение сцены → cbuffer LightConstants (b3) - зеркало C++
    // Graphics::LightConstantsLayout (kMaxLights = 16). Движок заливает его
    // в Scene::Render из Light-компонентов + Scene::renderSettings.
    //
    //   Light GetLight(i, positionWS) - направление НА свет, цвет*яркость,
    //     затухание: point/spot - 1/d^2 со сглаживанием к нулю на range
    //     (как URP), spot - плавный конус; directional - 1.
    //   SampleAmbient(n) - градиент небо/горизонт/земля по нормали.
    //   LightingLambert / LightingSpecular (нормированный Blinn-Phong:
    //     (n+8)/8pi * pow(NdotH, n) * NdotL, n = exp2(10*smoothness+1)).
    // -------------------------------------------------------------------
    if (NeedsLightConstants(passSource))
        AppendLightConstants(o, "b3", NeedsShadowMap(passSource) ? ShadowMapSlot(asset) : -1);

    // -------------------------------------------------------------------
    // Экранный AO (Graphics::AmbientOcclusionRenderer): AmbientOcclusion
    // GetAmbientOcclusion(SV_POSITION) - indirect гасит окружающий свет, direct -
    // прямой. Пиксель / размер вьюпорта = UV текстуры кадра на любом бэкенде
    // (у GL и FragCoord, и строки RT снизу, у D3D12 - сверху). Нет AO - белая
    // текстура (1, 1): без затенения.
    // -------------------------------------------------------------------
    if (NeedsAmbientOcclusion(passSource)) {
        const int aoSlot = AmbientOcclusionSlot(asset, passSource);
        o << "Texture2D    " << kAmbientOcclusionName << " : register(t" << aoSlot << ");\n";
        o << "SamplerState " << kAmbientOcclusionName << "_sampler : register(s" << aoSlot << ");\n";
        o << "struct AmbientOcclusion {\n";
        o << "    float indirect;   // множитель окружающего света (SampleAmbient)\n";
        o << "    float direct;     // множитель прямого (AmbientOcclusion.directLightingStrength)\n";
        o << "};\n";
        o << "AmbientOcclusion GetAmbientOcclusion(float4 positionCS) {\n";
        o << "    float2 ao = " << kAmbientOcclusionName << ".SampleLevel(" << kAmbientOcclusionName
          << "_sampler, positionCS.xy * u_Resolution.zw, 0.0).rg;\n";
        o << "    AmbientOcclusion r;\n";
        o << "    r.indirect = ao.r;\n";
        o << "    r.direct   = ao.g;\n";
        o << "    return r;\n";
        o << "}\n\n";
    }

    // Общий вход в освещение (URP SurfaceData / InputData / FragmentLit) + своя
    // модель света на источник (#pragma lighting) - LitInjector.
    if (NeedsEnvironmentMaps(asset,passSource)) {
        const int slot=AmbientOcclusionSlot(asset,passSource)+1;
        o << "#define FIRE2D_REFLECTION_MAPS 1\n";
        o << "Texture2D _EnvironmentGGX : register(t" << slot << ");\n";
        o << "SamplerState _EnvironmentGGX_sampler : register(s" << slot << ");\n";
        o << "Texture2D _EnvironmentBRDF : register(t" << slot+1 << ");\n";
        o << "SamplerState _EnvironmentBRDF_sampler : register(s" << slot+1 << ");\n";
    }
    if (const int slot = ForwardPlusSlot(asset,passSource); slot >= 0) {
        o << "#define FIRE2D_TILED_LIGHTS 1\n";
        o << "Texture2D _ForwardLights : register(t" << slot << ");\n";
        o << "SamplerState _ForwardLights_sampler : register(s" << slot << ");\n";
        o << R"(
float4 LoadForwardTexel(int address) {
    float2 uv = (float2(address & 511, address >> 9) + 0.5) / float2(512.0, u_LightCount.w);
    return _ForwardLights.SampleLevel(_ForwardLights_sampler, uv, 0.0);
}
)";
    }
    if (NeedsLitSurface(passSource)) AppendLitSurface(o, FindLightingModel(passSource), passSource);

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

    // -------------------------------------------------------------------
    // GPU Instancing: cbuffer InstanceConstants (b2) - Phase 2 (см. CLAUDE.md).
    //
    // Conditional injection: блок добавляется ТОЛЬКО если пользовательский
    // HLSL ссылается на InstanceConstants или u_InstanceModels - иначе UBO-
    // binding=2 не тратится впустую. kMaxInstancesPerBatch=1024 mat4 - mirror
    // C++-side InstanceConstantsLayout (Graphics/InstanceConstants.h).
    //
    // VS читает: float4x4 model = u_InstanceModels[id]; (id = SV_INSTANCEID)
    // или через helper-макрос GetInstanceModel(id) ниже.
    // -------------------------------------------------------------------
    if (NeedsInstanceConstants(passSource)) {
        o << "cbuffer InstanceConstants : register(b2) {\n";
        o << "    column_major float4x4 u_InstanceModels[1024];\n";
        o << "};\n";
        o << "// Helper для удобства - читать из u_InstanceModels[id]. Чисто косметика;\n";
        o << "// шейдер может писать u_InstanceModels[id] напрямую.\n";
        o << "#define GetInstanceModel(id) u_InstanceModels[(id)]\n\n";
    }

    o << "// --- End auto-injected -----------------------------------------------\n\n";
    return o.str();
}

} // namespace Fire2D::Shaderc
