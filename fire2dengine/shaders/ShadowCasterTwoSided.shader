// Встроенный отбрасыватель тени обеими сторонами граней (cull Off): материалы
// с `cull Off` (одежда, листья) и ShadowCastingMode::TwoSided.
// Логика - ShadowCaster.hlsli.

shader "ShadowCasterTwoSided" {

    properties {
        _MainTex ("Base Map",     2D)          = "white"
        _Tint    ("Base Color",   Color)       = (1, 1, 1, 1)
        _Cutoff  ("Alpha Cutoff", Range(0, 1)) = 0.5
    }

    subshader {
        tags { "Queue" = "Geometry" }

        pass {
            cull   Off
            ztest  LessEqual
            zwrite on

            hlslprogram {
                #pragma vertex   vert
                #pragma fragment frag
                #pragma multi_compile _ ALPHA_TEST
                #pragma multi_compile _ INSTANCING_ON

                #include "ShadowCaster.hlsli"
            }
        }
    }
}
