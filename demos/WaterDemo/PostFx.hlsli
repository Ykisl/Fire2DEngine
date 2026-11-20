// Fire2D post-fx helper - стандартный fullscreen VS + screen→world.
//
// Канонический хелпер для game-level post-эффектов. Копируй этот файл рядом
// со своим пост-шейдером и `#include "PostFx.hlsli"`. (Engine-wide shared
// include через search-path - задокументированный follow-up; пока копия рядом
// с шейдером.)
//
// Пост-шейдеры ДОЛЖНЫ использовать passthrough clip-space VS: fullscreen quad
// движкового PostProcessStack уже в NDC, поэтому НЕ умножаем на u_ViewProj.
// Стек держит камеру СЦЕНЫ главной во время post-проходов, поэтому built-in'ы
// EngineConstants (u_InvViewProj / u_Time / u_Resolution) валидны и отражают
// мир сцены - это и даёт screen→world для воды/искажений/world-space эффектов.

struct FullscreenVsIn {
    float3 pos   : POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;
};

struct FullscreenVsOut {
    float4 pos   : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;        // прокидывается - иначе COLOR-вход вырежется и
                                 // reflected vertex layout не совпадёт с quad'ом
};

FullscreenVsOut vert(FullscreenVsIn i) {
    FullscreenVsOut o;
    o.pos   = float4(i.pos, 1);   // a_Pos уже clip-space NDC
    o.uv    = i.uv;
    o.color = i.color;
    return o;
}

// Экранное UV [0,1] → мировая позиция (через built-in u_InvViewProj).
// Для ортокамеры w==1; делим на w для общности (зум/поворот/перспектива).
float2 PostUvToWorld(float2 uv) {
    float4 clip  = float4(TargetToScreenUV(uv) * 2.0 - 1.0, 0.0, 1.0);   // i.uv - UV таргета
    float4 world = mul(u_InvViewProj, clip);
    return world.xy / world.w;
}
