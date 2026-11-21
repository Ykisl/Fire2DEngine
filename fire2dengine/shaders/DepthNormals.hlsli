// Встроенный проход глубины и нормалей (Render::DepthNormalsPass) - общая часть
// DepthNormals / DepthNormalsTwoSided (отличаются только `cull`).
//
// Вершины - VertexLit (модели .fmesh, Primitives::Lit*, SkinnedMeshRenderer).
// Цвет - нормаль в пространстве камеры (xyz * 0.5 + 0.5), повёрнутая к камере
// (двусторонние грани); глубина - обычная, как у непрозрачного прохода.
// ALPHA_TEST - вырез как у материала-источника: _MainTex.a * _Tint.a < _Cutoff.

struct VsIn {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD0;
    float4 color  : COLOR;
};

struct VsOut {
    float4 pos        : SV_POSITION;
    float2 uv         : TEXCOORD0;
    float3 normalVS   : TEXCOORD1;
    float3 positionVS : TEXCOORD2;
};

VsOut vert(VsIn i) {
    float4 positionWS = mul(u_Model, float4(i.pos, 1.0));
    float3 normalWS   = ObjectToWorldNormal(u_Model, i.normal);
    VsOut o;
    o.pos        = mul(u_ViewProj, positionWS);
    o.uv         = i.uv;
    o.normalVS   = mul((float3x3)u_View, normalWS);
    o.positionVS = mul(u_View, positionWS).xyz;
    return o;
}

float4 frag(VsOut i) : SV_TARGET {
#ifdef ALPHA_TEST
    clip(_MainTex.Sample(_MainTex_sampler, i.uv).a * _Tint.a - _Cutoff);
#endif
    float3 n = normalize(i.normalVS);
    // К камере: обратная сторона двусторонней грани (и нормаль, сглаженная мимо
    // силуэта) затеняется со стороны, которую видно.
    if (dot(n, i.positionVS) > 0.0) n = -n;
    return float4(n * 0.5 + 0.5, 1.0);
}
