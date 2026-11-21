// Встроенный отбрасыватель тени (Render::ShadowPass) - общая часть
// ShadowCaster / ShadowCasterTwoSided (отличаются только `cull`).
//
// Вершины - VertexLit (модели .fmesh, Primitives::Lit*, SkinnedMeshRenderer).
// Позиция - u_Model; ShadowCasterPositionCS (инжект Fire2DShaderc) сдвигает
// её от света и внутрь по нормали (u_ShadowCasterBias) и переводит в clip
// камеры света каскада (u_ViewProj).
// ALPHA_TEST - вырез как у материала-источника: _MainTex.a * _Tint.a < _Cutoff
// (движок копирует их из материала с включённым ALPHA_TEST).

struct VsIn {
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD0;
    float4 color  : COLOR;
};

struct VsOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VsOut vert(VsIn i) {
    float3 positionWS = mul(u_Model, float4(i.pos, 1.0)).xyz;
    float3 normalWS   = ObjectToWorldNormal(u_Model, i.normal);
    VsOut o;
    o.pos = ShadowCasterPositionCS(positionWS, normalWS);
    o.uv  = i.uv;
    return o;
}

void frag(VsOut i) {
#ifdef ALPHA_TEST
    clip(_MainTex.Sample(_MainTex_sampler, i.uv).a * _Tint.a - _Cutoff);
#endif
}
