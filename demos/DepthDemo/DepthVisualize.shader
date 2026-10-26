// DepthVisualize - debug post-fx: показывает ТОЛЬКО глубину сцены в grayscale.
//
// Заменяет финальный экран визуализацией `_CameraDepthTexture` (игнорирует
// _MainTex/сцену). Linear01Depth -> grayscale: near светлее, far темнее.
// Тоглится в DepthDemo клавишей 2 (включается как post-effect через
// Application::AddPostEffect + PostEffect::SetEnabled).
//
// `_CameraDepthTexture` биндит движок (depthTextureMode=Depth); Linear01Depth
// инжектит Fire2DShaderc (из u_NearFarFovAspect, backend-независимо).

shader "DepthVisualize" {

    properties {
        _MainTex            ("Scene",        2D) = "white" {}   // engine-driven (не используется)
        _CameraDepthTexture ("Camera Depth", 2D) = "white" {}   // engine-driven (depth-grab)
    }

    subshader {
        pass {
            cull   Off
            zwrite off

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag

                #include "PostFx.hlsli"   // passthrough clip-space VS (fullscreen quad)

                float4 frag(FullscreenVsOut i) : SV_TARGET {
                    float raw = _CameraDepthTexture.Sample(_CameraDepthTexture_sampler, i.uv).r;
                    float lin = Linear01Depth(raw);   // 0 = near, 1 = far
                    float g   = 1.0 - lin;            // near светлее, far темнее (читаемее)
                    return float4(g, g, g, 1.0);
                }
            }
        }
    }
}
