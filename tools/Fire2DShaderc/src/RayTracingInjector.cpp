#include "RayTracingInjector.h"
#include "HlslInjector.h"

#include <regex>
#include <sstream>

namespace Fire2D::Shaderc {

namespace {

bool Mentions(std::string_view source, std::initializer_list<std::string_view> tokens) {
    for (std::string_view t : tokens)
        if (source.find(t) != std::string_view::npos) return true;
    return false;
}

// Данные сцены движка (RayTracingAccelerationStructure) и GetHitSurface.
void AppendSceneData(std::ostream& o) {
    o << "struct RayTracingInstanceData {   // экземпляр TLAS = сабмеш рендерера\n";
    o << "    uint geometry;        // запись _RayTracingGeometries\n";
    o << "    uint material;        // запись _RayTracingMaterials\n";
    o << "    uint subMesh;\n";
    o << "    uint flags;\n";
    o << "};\n";
    o << "struct RayTracingGeometryData {\n";
    o << "    uint vertexBuffer;    // индекс в _RayTracingBuffers\n";
    o << "    uint indexBuffer;     // 0xFFFFFFFF - без индексов\n";
    o << "    uint firstIndex;\n";
    o << "    uint flags;           // бит 0 - 16-битные индексы\n";
    o << "    uint vertexStride;\n";
    o << "    int  normalOffset;    // байт от начала вершины, -1 - нет\n";
    o << "    int  uvOffset;\n";
    o << "    int  colorOffset;\n";
    o << "};\n";
    o << "struct RayTracingMaterialData {\n";
    o << "    float4 baseColor;\n";
    o << "    float4 emission;\n";
    o << "    float  metallic;\n";
    o << "    float  smoothness;\n";
    o << "    float  specular;\n";
    o << "    int    baseMap;       // индекс в _RayTracingTextures, -1 - нет\n";
    o << "    float  alphaCutoff;\n";
    o << "    uint   flags;\n";
    o << "    float2 _pad;\n";
    o << "};\n";
    o << "StructuredBuffer<RayTracingInstanceData> _RayTracingInstances  : register(t1, space1);\n";
    o << "StructuredBuffer<RayTracingGeometryData> _RayTracingGeometries : register(t2, space1);\n";
    o << "StructuredBuffer<RayTracingMaterialData> _RayTracingMaterials  : register(t3, space1);\n";
    o << "ByteAddressBuffer _RayTracingBuffers[]  : register(t0, space2);\n";
    o << "Texture2D         _RayTracingTextures[] : register(t0, space3);\n";
    o << "SamplerState      _RayTracingSampler    : register(s0, space1);\n\n";

    o << "struct HitSurface {\n";
    o << "    float3 positionWS;\n";
    o << "    float3 normalWS;      // интерполированная нормаль вершин (нет - нормаль грани)\n";
    o << "    float3 faceNormalWS;  // нормаль треугольника\n";
    o << "    bool   frontFace;     // луч попал в лицевую сторону\n";
    o << "    float2 uv;\n";
    o << "    float4 color;         // цвет вершин\n";
    o << "    float4 baseColor;     // материал * текстура * цвет вершин\n";
    o << "    float3 emission;\n";
    o << "    float  metallic;\n";
    o << "    float  smoothness;\n";
    o << "    float  specular;\n";
    o << "    float  alphaCutoff;\n";
    o << "    uint   instanceIndex; // InstanceIndex() - запись _RayTracingInstances\n";
    o << "    uint   subMesh;\n";
    o << "};\n";
    o << "uint3 _F2D_LoadTriangle(RayTracingGeometryData g, uint primitive) {\n";
    o << "    uint first = g.firstIndex + primitive * 3;\n";
    o << "    if (g.indexBuffer == 0xFFFFFFFFu) return uint3(first, first + 1, first + 2);\n";
    o << "    ByteAddressBuffer ib = _RayTracingBuffers[NonUniformResourceIndex(g.indexBuffer)];\n";
    o << "    if ((g.flags & 1u) == 0) return ib.Load3(first * 4);\n";
    o << "    uint offset = first * 2, aligned = offset & ~3u;\n";
    o << "    uint2 w = ib.Load2(aligned);\n";
    o << "    return offset == aligned ? uint3(w.x & 0xFFFF, w.x >> 16, w.y & 0xFFFF)\n";
    o << "                             : uint3(w.x >> 16, w.y & 0xFFFF, w.y >> 16);\n";
    o << "}\n";
    o << "HitSurface GetHitSurface(BuiltInTriangleIntersectionAttributes attr) {\n";
    o << "    HitSurface s;\n";
    o << "    s.instanceIndex = InstanceIndex();\n";
    o << "    RayTracingInstanceData inst = _RayTracingInstances[s.instanceIndex];\n";
    o << "    RayTracingGeometryData geo  = _RayTracingGeometries[inst.geometry];\n";
    o << "    RayTracingMaterialData mat  = _RayTracingMaterials[inst.material];\n";
    o << "    s.subMesh = inst.subMesh;\n";
    o << "    ByteAddressBuffer vb = _RayTracingBuffers[NonUniformResourceIndex(geo.vertexBuffer)];\n";
    o << "    uint3  v = _F2D_LoadTriangle(geo, PrimitiveIndex()) * geo.vertexStride;\n";
    o << "    float3 b = float3(1.0 - attr.barycentrics.x - attr.barycentrics.y, attr.barycentrics.xy);\n";
    o << "    float3 p0 = asfloat(vb.Load3(v.x)), p1 = asfloat(vb.Load3(v.y)), p2 = asfloat(vb.Load3(v.z));\n";
    o << "    float3x3 worldToObject = (float3x3)WorldToObject3x4();\n";
    o << "    s.faceNormalWS = normalize(mul(cross(p1 - p0, p2 - p0), worldToObject));\n";
    o << "    s.normalWS = s.faceNormalWS;\n";
    o << "    if (geo.normalOffset >= 0) {\n";
    o << "        uint3 o = v + (uint)geo.normalOffset;\n";
    o << "        float3 n = asfloat(vb.Load3(o.x)) * b.x + asfloat(vb.Load3(o.y)) * b.y + asfloat(vb.Load3(o.z)) * b.z;\n";
    o << "        s.normalWS = normalize(mul(n, worldToObject));\n";
    o << "    }\n";
    o << "    s.uv = float2(0.0, 0.0);\n";
    o << "    if (geo.uvOffset >= 0) {\n";
    o << "        uint3 o = v + (uint)geo.uvOffset;\n";
    o << "        s.uv = asfloat(vb.Load2(o.x)) * b.x + asfloat(vb.Load2(o.y)) * b.y + asfloat(vb.Load2(o.z)) * b.z;\n";
    o << "    }\n";
    o << "    s.color = float4(1.0, 1.0, 1.0, 1.0);\n";
    o << "    if (geo.colorOffset >= 0) {\n";
    o << "        uint3 o = v + (uint)geo.colorOffset;\n";
    o << "        s.color = asfloat(vb.Load4(o.x)) * b.x + asfloat(vb.Load4(o.y)) * b.y + asfloat(vb.Load4(o.z)) * b.z;\n";
    o << "    }\n";
    o << "    s.frontFace  = HitKind() == HIT_KIND_TRIANGLE_FRONT_FACE;\n";
    o << "    s.positionWS = WorldRayOrigin() + WorldRayDirection() * RayTCurrent();\n";
    o << "    float4 albedo = mat.baseColor * s.color;\n";
    o << "    if (mat.baseMap >= 0)\n";
    o << "        albedo *= _RayTracingTextures[NonUniformResourceIndex(mat.baseMap)].SampleLevel(_RayTracingSampler, s.uv, 0);\n";
    o << "    s.baseColor   = albedo;\n";
    o << "    s.emission    = mat.emission.rgb;\n";
    o << "    s.metallic    = mat.metallic;\n";
    o << "    s.smoothness  = mat.smoothness;\n";
    o << "    s.specular    = mat.specular;\n";
    o << "    s.alphaCutoff = mat.alphaCutoff;\n";
    o << "    return s;\n";
    o << "}\n\n";
}

// Луч камеры через пиксель: строка 0 выхода - верх кадра (как текстура D3D12),
// глубина clip [0, 1] (D3D12). Ортокамера - параллельные лучи.
void AppendCameraRay(std::ostream& o) {
    o << "RayDesc GenerateCameraRay(uint2 pixel, uint2 size) {\n";
    o << "    float2 ndc = (float2(pixel) + 0.5) / float2(size) * 2.0 - 1.0;\n";
    o << "    ndc.y = -ndc.y;\n";
    o << "    float4 nearP = mul(u_InvViewProj, float4(ndc, 0.0, 1.0));\n";
    o << "    float4 farP  = mul(u_InvViewProj, float4(ndc, 1.0, 1.0));\n";
    o << "    nearP.xyz /= nearP.w;\n";
    o << "    farP.xyz  /= farP.w;\n";
    o << "    float3 d = farP.xyz - nearP.xyz;\n";
    o << "    RayDesc ray;\n";
    o << "    ray.Origin    = nearP.xyz;\n";
    o << "    ray.TMin      = 0.0;\n";
    o << "    ray.TMax      = length(d);\n";
    o << "    ray.Direction = d / ray.TMax;\n";
    o << "    return ray;\n";
    o << "}\n\n";
}

} // namespace

std::string BuildRayTracingHlslPrefix(std::string_view source) {
    std::ostringstream o;
    o << "#line 1 \"<auto-injected>\"\n";
    o << "// --- Auto-injected by Fire2DShaderc (ray tracing) ----------------------\n";
    AppendPrecisionAliases(o);
    AppendEngineConstants(o, "b0, space1");
    if (NeedsCameraDepthHelpers(source)) AppendCameraDepthHelpers(o);
    if (NeedsSpaceHelpers(source))       AppendSpaceHelpers(o);
    if (NeedsLightConstants(source))     AppendLightConstants(o, "b1, space1");

    // Сцена движка - если шейдер не объявил это имя сам (тогда оно в space0).
    static const std::regex ownScene(R"(RaytracingAccelerationStructure\s+_RaytracingAccelerationStructure\b)");
    const std::string text(source);
    if (Mentions(source, { "_RaytracingAccelerationStructure" }) && !std::regex_search(text, ownScene))
        o << "RaytracingAccelerationStructure _RaytracingAccelerationStructure : register(t0, space1);\n\n";
    if (Mentions(source, { "GetHitSurface", "HitSurface", "_RayTracingInstances", "_RayTracingGeometries",
                           "_RayTracingMaterials", "_RayTracingBuffers", "_RayTracingTextures", "_RayTracingSampler",
                           "RayTracingInstanceData", "RayTracingGeometryData", "RayTracingMaterialData" }))
        AppendSceneData(o);
    if (Mentions(source, { "GenerateCameraRay" })) AppendCameraRay(o);

    o << "// --- End auto-injected -----------------------------------------------\n\n";
    return o.str();
}

} // namespace Fire2D::Shaderc
