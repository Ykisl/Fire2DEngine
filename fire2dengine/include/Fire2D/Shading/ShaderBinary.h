#pragma once

// =========================================================================
// Бинарный формат .fgs
// =========================================================================
//
// Файл - поток байт little-endian, без выравнивания. Сериализация/
// десериализация - пошаговая, через хелперы Read/WriteU32 etc.
//
// Этот заголовок shared между Fire2DShaderc (writer) и runtime loader
// (reader). Если меняем формат - поднимаем kShaderBinaryVersion.
//
// Layout файла:
//
//   Header:
//     Magic       : "F2DSHADR"                          8 bytes
//     Version     : u32                                 4 bytes
//
//   ShaderName    : PascalString
//
//   Properties:
//     Count       : u32
//     For each:
//       Name        : PascalString
//       DisplayName : PascalString
//       Type        : u8  (PropertyType)
//       RangeMin    : f32  (только если Type=Range)
//       RangeMax    : f32  (только если Type=Range)
//       Default     : type-specific
//                       Float/Range: f32
//                       Color/Vector: 4 × f32
//                       Texture2D:   PascalString
//
//   SubShaders:
//     Count: u32
//     For each:
//       Tags: Count u32 + repeat { Key: PascalString, Val: PascalString }
//       Passes:
//         Count: u32
//         For each:
//           Name        : PascalString
//           RenderState : см. SerializedRenderState ниже
//           MaterialUbo : reflection (см. SerializedUboField[])
//           Samplers    : count + repeat { Name: PascalString, Unit: u32 }
//           Keywords    : count u32 + repeat PascalString
//                          (bit position = индекс; "_" keyword'ы пропущены)
//           Variants:
//             Count: u32
//             For each:
//               KeywordMask : u64 (биты - какие keywords активны)
//               TargetCount : u32
//               For each target:
//                 Target  : u8  (ShaderBinaryTarget)
//                 VertexBlob   : u32(size) + raw bytes
//                 FragmentBlob : u32(size) + raw bytes
//
//   Fallback: PascalString (пустая = нет fallback'а)
//
// PascalString : u32(byteLength) + raw bytes (без null-terminator'а)

#include <cstdint>

namespace Fire2D::Shading {

inline constexpr char     kShaderBinaryMagic[8] = { 'F','2','D','S','H','A','D','R' };
// v2: добавлен per-pass массив keyword'ов (mapping bit → name) перед списком
//     variants. Variants теперь - все 2^N комбинаций (cartesian product групп).
// v3: полная сериализация StencilState (ref/mask/ops), не только present-bit.
// v4: EngineConstants UBO расширен полем u_Time (vec4 в Unity-стиле).
//     Все .fgs v3 валидируют шейдеры с другим cbuffer layout - не
//     совместимы с runtime'ом, нужно переcompile'ить.
// v5: + u_DeltaTime, u_Resolution, u_SinTime, u_CosTime - расширенный набор
//     built-in переменных. Layout EngineConstants теперь 288 байт.
// v6: per-pass vertex layout (auto-reflected из SPIR-V). Runtime больше не
//     требует передавать StandardVertexLayout вручную.
// v7: метаданные для hot-reload - source .shader path и список зависимых
//     .hlsli файлов (абсолютные пути на build-машине). Записываются в конце
//     файла после fallback'а.
// v8: per-Texture2D-property options (Filter/Wrap/Mips) - для control'а как
//     default-текстура загружается через Assets::LoadTexture.
// v9: + u_InvViewProj (float4x4) в EngineConstants - inverse(ViewProj) для
//     screen→world в post-fx шейдерах. Layout EngineConstants теперь 352 байта.
//     Все v8 .fgs объявляют старый 288-байтный cbuffer против 352-байтного
//     backing-буфера → невалидны, пересобрать ассеты (Fire2DShaderc).
// v10: + u_CameraForward / u_CameraUp / u_NearFarFovAspect в EngineConstants
//     для Unity-like 3D-pipeline (Phase 1: perspective-камера, 3D-pos сцен).
//     Layout EngineConstants теперь 400 байт (offset 352/368/384). Также
//     встроенные Sprite/Line шейдеры теперь читают vec3 a_Pos вместо vec2 -
//     SpriteBatch/LineBatch перешли на StandardVertexLayout.
// v11: унификация Vertex2D + Vertex3D -> единый Graphics::Vertex (Vec3 pos +
//     Vec2 uv + Color). Встроенные fullscreen-NDC шейдеры (LinearPresent,
//     MaskResolve) перешли с float2 на float3 a_Pos - vertex-layout reflection
//     этих .fgs изменился (stride 32->36). EngineConstants НЕ менялся (400 б).
//     SDF_Text по-прежнему float2 (отдельный VertexSDFText с weight). Все v10
//     .fgs/.fres - перекукить (Fire2DShaderc; in-tree rebuild регенерит сам).
// v12: u_Model (per-draw MODEL matrix, Unity UNITY_MATRIX_M) appended to
//     EngineConstants (offset 400, 400->464 байт) - MeshRenderer теперь уважает
//     transform объекта. Batched sprite/line (world-baked verts) пишут identity.
//     Все .fgs/.fres - перекукить (in-tree rebuild регенерит сам).
// v13: цель DXIL (Direct3D 12, Shader Model 6.0, DXC) у каждого variant'а -
//     контейнер DXBC с подписью и входной сигнатурой (ISG1), по которой
//     D3D12-бэкенд строит input layout. Все .fgs/.fres - перекукить.
inline constexpr uint32_t kShaderBinaryVersion  = 13;

// Под какую платформу скомпилирован blob. Один pass может нести blob'ы под
// несколько targets - runtime выбирает соответствующий своему IRenderDevice.
enum class ShaderBinaryTarget : uint8_t {
    Unknown = 0,
    GLSL_ES_300 = 1,   // текущий бэкенд GLES3 / WebGL2
    GLSL_450    = 2,   // desktop OpenGL 4.5 (если когда-то добавим)
    SPIRV       = 3,   // Vulkan-ready SPIR-V
    MSL         = 4,   // Metal
    HLSL        = 5,   // Direct3D (текст HLSL SM 5.0 от SPIRV-Cross)
    DXIL        = 6,   // Direct3D 12 (байткод DXIL от DXC)
};

// Тип property - синхронизирован с Shaderc::PropertyType.
enum class SerializedPropertyType : uint8_t {
    Float     = 0,
    Range     = 1,
    Color     = 2,
    Vector    = 3,
    Texture2D = 4,
};

// Тип поля внутри MaterialConstants UBO. Используется runtime'ом для
// записи в правильный offset через SetFloat/SetVec4.
enum class SerializedUboFieldType : uint8_t {
    Float = 0,
    Vec2  = 1,
    Vec3  = 2,
    Vec4  = 3,
    Mat4  = 4,
};

// Vertex attribute formats. Зеркалит RHI::VertexFormat, сохранять в bin'е
// явно - чтобы при изменении RHI enum'а старые .bin не интерпретировались
// неверно.
enum class SerializedVertexFormat : uint8_t {
    Float32     = 0,
    Float32x2   = 1,
    Float32x3   = 2,
    Float32x4   = 3,
    UInt8x4Norm = 4,
    Int16x2Norm = 5,
};

// Texture sample options для default-текстуры (v8).
enum class SerializedTextureFilter : uint8_t { Linear = 0, Nearest = 1 };
enum class SerializedTextureWrap   : uint8_t {
    ClampToEdge    = 0,
    Repeat         = 1,
    MirroredRepeat = 2,
};

// Render state ровно повторяет RHI-enum'ы, но в bin-формате храним как
// строки → enum мапаются на стороне reader'а (динамически). Это позволит
// расширять enum'ы без поломки старых .bin (новые значения пишутся новыми
// строками; loader падает с понятным сообщением, не silently читает мусор).
//
// Чтобы файл оставался компактным, в .bin вместо строк храним u8-индексы.
// Маппинг u8 ↔ строка фиксирован ниже:

enum class SerializedBlendFactor : uint8_t {
    Zero=0, One=1,
    SrcAlpha=2, OneMinusSrcAlpha=3,
    DstAlpha=4, OneMinusDstAlpha=5,
    SrcColor=6, OneMinusSrcColor=7,
    DstColor=8, OneMinusDstColor=9,
};
enum class SerializedBlendOp : uint8_t {
    Add=0, Subtract=1, ReverseSubtract=2, Min=3, Max=4,
};
enum class SerializedCullMode : uint8_t {
    Off=0, Front=1, Back=2,
};
enum class SerializedCompareOp : uint8_t {
    Never=0, Less=1, LessEqual=2, Equal=3,
    NotEqual=4, GreaterEqual=5, Greater=6, Always=7,
};
enum class SerializedStencilOp : uint8_t {
    Keep=0, Zero=1, Replace=2,
    IncrementClamp=3, DecrementClamp=4, Invert=5,
    IncrementWrap=6, DecrementWrap=7,
};

} // namespace Fire2D::Shading
