// Встроенный проход глубины и нормалей для двусторонних материалов (cull Off).
// Логика - DepthNormals.hlsli (нормаль поворачивается к камере).

shader "DepthNormalsTwoSided" {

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

                #include "DepthNormals.hlsli"
            }
        }
    }
}
