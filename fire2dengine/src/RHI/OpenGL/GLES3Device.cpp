#include "RHI/OpenGL/GLES3Device.h"
#include "RHI/OpenGL/GLES3Shader.h"
#include "RHI/OpenGL/GLES3Buffer.h"
#include "RHI/OpenGL/GLES3Pipeline.h"
#include "RHI/OpenGL/GLES3Texture.h"
#include "RHI/OpenGL/GLES3RenderTarget.h"
#include "Fire2D/Core/Log.h"

#include <chrono>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <dwmapi.h>
#endif

// EXT_texture_filter_anisotropic - не всегда в glad-заголовке для GLES.
// Значения фиксированы спекой расширения.
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

namespace Fire2D::RHI {

// ---------------------------------------------------------------------------
// Перевод enum'ов RHI → GL
// ---------------------------------------------------------------------------

static GLenum ToGLShaderStage(ShaderStage s) {
    switch (s) {
        case ShaderStage::Vertex:   return GL_VERTEX_SHADER;
        case ShaderStage::Fragment: return GL_FRAGMENT_SHADER;
        case ShaderStage::Compute:  return 0; // GLES3.0 не имеет compute
    }
    return 0;
}

static GLenum ToGLBufferTarget(BufferUsage u) {
    switch (u) {
        case BufferUsage::Vertex:  return GL_ARRAY_BUFFER;
        case BufferUsage::Index:   return GL_ELEMENT_ARRAY_BUFFER;
        case BufferUsage::Uniform: return GL_UNIFORM_BUFFER;
        case BufferUsage::Storage: return GL_ARRAY_BUFFER;   // только хранится (трассировки в GL нет)
    }
    return GL_ARRAY_BUFFER;
}

static GLenum ToGLBufferAccess(BufferAccess a) {
    switch (a) {
        case BufferAccess::Static:  return GL_STATIC_DRAW;
        case BufferAccess::Dynamic: return GL_DYNAMIC_DRAW;
        case BufferAccess::Stream:  return GL_STREAM_DRAW;
    }
    return GL_STATIC_DRAW;
}

static GLenum ToGLPrimitive(PrimitiveType p) {
    switch (p) {
        case PrimitiveType::Triangles:     return GL_TRIANGLES;
        case PrimitiveType::TriangleStrip: return GL_TRIANGLE_STRIP;
        case PrimitiveType::Lines:         return GL_LINES;
        case PrimitiveType::LineStrip:     return GL_LINE_STRIP;
        case PrimitiveType::Points:        return GL_POINTS;
    }
    return GL_TRIANGLES;
}

static GLenum ToGLBlendFactor(BlendFactor f) {
    switch (f) {
        case BlendFactor::Zero:             return GL_ZERO;
        case BlendFactor::One:              return GL_ONE;
        case BlendFactor::SrcAlpha:         return GL_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::DstAlpha:         return GL_DST_ALPHA;
        case BlendFactor::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
        case BlendFactor::SrcColor:         return GL_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
        case BlendFactor::DstColor:         return GL_DST_COLOR;
        case BlendFactor::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
    }
    return GL_ONE;
}

static GLenum ToGLBlendOp(BlendOp o) {
    switch (o) {
        case BlendOp::Add:             return GL_FUNC_ADD;
        case BlendOp::Subtract:        return GL_FUNC_SUBTRACT;
        case BlendOp::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
        case BlendOp::Min:             return GL_MIN;
        case BlendOp::Max:             return GL_MAX;
    }
    return GL_FUNC_ADD;
}

static GLenum ToGLCompareOp(CompareOp c) {
    switch (c) {
        case CompareOp::Never:        return GL_NEVER;
        case CompareOp::Less:         return GL_LESS;
        case CompareOp::LessEqual:    return GL_LEQUAL;
        case CompareOp::Equal:        return GL_EQUAL;
        case CompareOp::NotEqual:     return GL_NOTEQUAL;
        case CompareOp::GreaterEqual: return GL_GEQUAL;
        case CompareOp::Greater:      return GL_GREATER;
        case CompareOp::Always:       return GL_ALWAYS;
    }
    return GL_LEQUAL;
}

static GLenum ToGLStencilOp(StencilOp o) {
    switch (o) {
        case StencilOp::Keep:           return GL_KEEP;
        case StencilOp::Zero:           return GL_ZERO;
        case StencilOp::Replace:        return GL_REPLACE;
        case StencilOp::IncrementClamp: return GL_INCR;
        case StencilOp::DecrementClamp: return GL_DECR;
        case StencilOp::Invert:         return GL_INVERT;
        case StencilOp::IncrementWrap:  return GL_INCR_WRAP;
        case StencilOp::DecrementWrap:  return GL_DECR_WRAP;
    }
    return GL_KEEP;
}

struct VertexFormatInfo {
    GLint   components;
    GLenum  type;
    GLboolean normalized;
    GLsizei size;
};

struct GLTextureFormat {
    GLenum internalFormat;
    GLenum format;
    GLenum type;
};

static GLTextureFormat ToGLTextureFormat(PixelFormat f) {
    switch (f) {
        case PixelFormat::R8:      return { GL_R8,       GL_RED,  GL_UNSIGNED_BYTE };
        case PixelFormat::RG8:     return { GL_RG8,      GL_RG,   GL_UNSIGNED_BYTE };
        case PixelFormat::RGB8:    return { GL_RGB8,     GL_RGB,  GL_UNSIGNED_BYTE };
        case PixelFormat::RGBA8:   return { GL_RGBA8,    GL_RGBA, GL_UNSIGNED_BYTE };
        case PixelFormat::RGBA8_SRGB: return { GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE };
        case PixelFormat::RGBA16F: return { GL_RGBA16F,  GL_RGBA, GL_HALF_FLOAT };
        case PixelFormat::RGBA32F: return { GL_RGBA32F,  GL_RGBA, GL_FLOAT };
        case PixelFormat::Depth24Stencil8:
            return { GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8 };
        // BPTC (EXT/ARB_texture_compression_bptc): format/type не используются.
        case PixelFormat::BC7:      return { 0x8E8C, GL_RGBA, GL_UNSIGNED_BYTE };   // COMPRESSED_RGBA_BPTC_UNORM
        case PixelFormat::BC7_SRGB: return { 0x8E8D, GL_RGBA, GL_UNSIGNED_BYTE };   // COMPRESSED_SRGB_ALPHA_BPTC_UNORM
        case PixelFormat::BC6H:     return { 0x8E8F, GL_RGB,  GL_UNSIGNED_BYTE };   // COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT
        default:                   return { GL_RGBA8,    GL_RGBA, GL_UNSIGNED_BYTE };
    }
}

static GLint ToGLFilter(TextureFilter f, bool useMipmaps) {
    if (useMipmaps) {
        return (f == TextureFilter::Nearest)
            ? GL_NEAREST_MIPMAP_LINEAR
            : GL_LINEAR_MIPMAP_LINEAR;
    }
    return (f == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;
}

static GLint ToGLWrap(TextureWrap w) {
    switch (w) {
        case TextureWrap::Repeat:         return GL_REPEAT;
        case TextureWrap::ClampToEdge:    return GL_CLAMP_TO_EDGE;
        case TextureWrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
    }
    return GL_CLAMP_TO_EDGE;
}

static VertexFormatInfo GetVertexFormatInfo(VertexFormat f) {
    switch (f) {
        case VertexFormat::Float32:     return { 1, GL_FLOAT,         GL_FALSE, 4  };
        case VertexFormat::Float32x2:   return { 2, GL_FLOAT,         GL_FALSE, 8  };
        case VertexFormat::Float32x3:   return { 3, GL_FLOAT,         GL_FALSE, 12 };
        case VertexFormat::Float32x4:   return { 4, GL_FLOAT,         GL_FALSE, 16 };
        case VertexFormat::UInt8x4Norm: return { 4, GL_UNSIGNED_BYTE, GL_TRUE,  4  };
        case VertexFormat::Int16x2Norm: return { 2, GL_SHORT,         GL_TRUE,  4  };
    }
    return { 0, GL_FLOAT, GL_FALSE, 0 };
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool GLES3Device::Initialize(const DeviceInitInfo& info) {
    const ProcLoaderFn loader = info.glProcLoader;
#ifdef FIRE2D_USE_GLAD
    if (!loader) { FIRE2D_ERROR("GLES3Device::Initialize: loader is null"); return false; }
    if (!gladLoadGLES2((GLADloadfunc)loader)) {
        FIRE2D_ERROR("gladLoadGLES2 failed");
        return false;
    }
#else
    (void)loader;
#endif

    // --- Query device caps once (GL context current here) -----------------
    {
        GLint maxTex = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
        if (maxTex > 0) m_MaxTextureSize = static_cast<uint32_t>(maxTex);

        // Scan extensions для anisotropic (GLES3-core путь: glGetStringi).
        GLint numExt = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numExt);
        for (GLint i = 0; i < numExt; ++i) {
            const char* ext = reinterpret_cast<const char*>(
                glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
            if (!ext) continue;
            if (std::strcmp(ext, "GL_EXT_texture_filter_anisotropic") == 0) m_HasAnisotropy = true;
            if (std::strcmp(ext, "GL_EXT_texture_compression_bptc") == 0 ||
                std::strcmp(ext, "GL_ARB_texture_compression_bptc") == 0) m_HasBptc = true;
        }
        if (m_HasAnisotropy) {
            GLfloat maxAniso = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
            if (maxAniso > 1.0f) m_MaxAnisotropy = maxAniso;
        }

        // Probe color-renderable RGBA16F (определяющий FBO-тест, не угадывание
        // по имени расширения): desktop GL → true (core 3.0+), GLES3/WebGL2 →
        // только с EXT_color_buffer_float. Linear post-цепочка берёт RGBA16F
        // когда true, иначе RGBA8_SRGB fallback (без banding-фикса, но работает).
        {
            GLuint tex = 0, fbo = 0;
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 4, 4, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            glGenFramebuffers(1, &fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
            m_FloatColorRenderable =
                (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &fbo);
            glDeleteTextures(1, &tex);
        }
    }

    InitTimers();
    m_Initialized = true;
    // Диагностика «чьим драйвером рисуем»: с ANGLE-фоллбэком vendor/renderer
    // отличаются от родного драйвера, и это первое, что нужно в багрепорте.
    {
        auto glStr = [](GLenum name) -> std::string {
            const auto* s = reinterpret_cast<const char*>(glGetString(name));
            return s ? s : "";
        };
        FIRE2D_INFO(std::string("GL_VENDOR='")     + glStr(GL_VENDOR) +
                    "' GL_RENDERER='"              + glStr(GL_RENDERER) +
                    "' GL_VERSION='"               + glStr(GL_VERSION) + "'");
    }
    FIRE2D_INFO(std::string("GLES3Device initialized (maxTexture=")
                + std::to_string(m_MaxTextureSize)
                + ", maxAnisotropy=" + std::to_string(m_MaxAnisotropy)
                + ", floatRT=" + (m_FloatColorRenderable ? "yes" : "no")
                + ", bptc=" + (m_HasBptc ? "yes" : "no") + ")");
    return true;
}

bool GLES3Device::SupportsTextureFormat(PixelFormat fmt) const {
    switch (fmt) {
        case PixelFormat::R8:
        case PixelFormat::RG8:
        case PixelFormat::RGB8:
        case PixelFormat::RGBA8:
        case PixelFormat::RGBA8_SRGB: // GL_SRGB8_ALPHA8 - core GLES3/WebGL2
        case PixelFormat::RGBA16F:   // sampleable в GLES3 core
        case PixelFormat::RGBA32F:   // linear-filter требует OES_texture_float_linear
            return true;
        case PixelFormat::BC7:
        case PixelFormat::BC7_SRGB:
        case PixelFormat::BC6H:
            return m_HasBptc;
        case PixelFormat::Unknown:
        default:
            return false;            // задел: compressed форматы - рантайм-проверка
    }
}

void GLES3Device::Shutdown() {
    if (m_Initialized) ShutdownTimers();
    m_Initialized = false;
    // Сбросить state cache: pipelines, которые могли быть переживут shutdown
    // (статические кэши и т.п.), при разрушении попытаются вызвать
    // NotifyPipelineDestroyed на уже мёртвом device - крэш.
    m_CurPipeline = nullptr;
    m_CurProgram  = 0;
}

// ---------------------------------------------------------------------------
// Frame timing
//
// На Windows используем DwmGetCompositionTimingInfo - это тот же VBLANK
// timestamp source что DXGI использует внутри. Возвращает QPC момента
// последнего VBLANK; преобразуем в секунды через QueryPerformanceFrequency.
// dt между двумя кадрами становится точно равен N*(1/refresh) - hardware
// anchored, без CPU clock jitter'а. Это закрывает gap "OpenGL не имеет
// present timing API" на Windows без переписывания backend'а.
//
// На Linux/Mac/Web fallback на base-class implementation (steady_clock).
// Будущие varианты:
//   - Linux X11: glXGetSyncValuesOML (если NVIDIA proprietary driver) или
//                presentation-time protocol (Wayland)
//   - macOS: CVDisplayLink callback timestamp
//   - Vulkan backend: VK_KHR_present_wait (правильное решение, не workaround)
// ---------------------------------------------------------------------------

double GLES3Device::GetTime() const {
#ifdef _WIN32
    if (!m_DwmProbed) {
        m_DwmProbed = true;
        LARGE_INTEGER freq;
        if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
            m_QpcFrequency = freq.QuadPart;
            DWM_TIMING_INFO probe = {};
            probe.cbSize = sizeof(probe);
            if (SUCCEEDED(DwmGetCompositionTimingInfo(NULL, &probe))) {
                m_DwmAvailable = true;
                FIRE2D_INFO("GLES3Device: DWM present timing available "
                            "(VBLANK-anchored, sub-microsecond accuracy)");
            }
        }
        if (!m_DwmAvailable) {
            FIRE2D_INFO("GLES3Device: DWM unavailable, "
                        "fallback to std::chrono::steady_clock");
        }
    }
    if (m_DwmAvailable) {
        DWM_TIMING_INFO info = {};
        info.cbSize = sizeof(info);
        if (SUCCEEDED(DwmGetCompositionTimingInfo(NULL, &info))) {
            // qpcVBlank - QPC ticks момента последнего VBLANK. Деление на
            // freq даёт секунды. Между двумя кадрами эта величина
            // изменяется на ровно N*qpcRefreshPeriod.
            const double tVblank = (double)info.qpcVBlank /
                                    (double)m_QpcFrequency;

            // Staleness check: при fullscreen independent flip композитору
            // нечего собирать - DWM простаивает и qpcVBlank ЗАМЕРЗАЕТ.
            // Замёрзший clock вешал pacing-spin в Application::Frame.
            // qpcVBlank и QueryPerformanceCounter - одна timebase, поэтому
            // сравнение и переключение бесшовные: метка старше ~50ms
            // (длиннее любого refresh-интервала вплоть до 24Hz) → отдаём
            // сырой QPC. dt теряет vblank-анкеровку, но в fullscreen её
            // даёт сам driver-vsync блокировкой swap'а.
            LARGE_INTEGER qpcNow;
            QueryPerformanceCounter(&qpcNow);
            const double tNow = (double)qpcNow.QuadPart /
                                 (double)m_QpcFrequency;

            // "Живость" метки - в периодах самой панели (DWM отдаёт
            // qpcRefreshPeriod), не абсолютным порогом: полуспящий DWM
            // (fullscreen + оверлеи) обновляет метку раз в 30-70ms, и при
            // пороге 50ms метка возрастом 40ms считалась живой - возврат
            // её СТАРОГО времени замораживал шкалу через monotonic guard
            // (полевой лог: zero-dt плато 12-43% за окно).
            const double refreshPeriod = (info.qpcRefreshPeriod > 0)
                ? (double)info.qpcRefreshPeriod / (double)m_QpcFrequency
                : 0.010;
            const double age = tNow - tVblank;
            m_DwmTimeLive = age < refreshPeriod * 1.25;   // телеметрия

            // Анкероваться к метке - только когда она ОЧЕНЬ свежая
            // (< 0.25 периода): метка всегда в прошлом, и re-anchor после
            // экстраполяции шагает НАЗАД на её возраст - monotonic guard
            // замораживал шкалу на этот шаг (полевой лог: zero-dt 10-18%
            // на каждом флапе extrapolated->live полуспящего DWM). Свежая
            // метка = шаг назад < 1.5ms, гасится незаметно; старая - сидим
            // на непрерывной экстраполяции.
            double t;
            if (age < refreshPeriod * 0.25) {
                t = tVblank;
                m_FreshVblank = tVblank;
                m_FreshQpc    = tNow;
            } else {
                // Композитор спит (fullscreen independent flip; может
                // флапать - оверлеи будят DWM). Продолжаем vblank-таймлайн
                // экстраполяцией QPC-дельтой от последней живой метки:
                // время непрерывно, без 50ms-скачков вперёд и замороженных
                // плато (полевой лог: zero-dt 4-26% + dt-выбросы 50-76ms
                // ровно на флапах dwmLive).
                t = (m_FreshQpc > 0.0)
                    ? m_FreshVblank + (tNow - m_FreshQpc)
                    : tNow;
            }

            // Monotonic guard: DWM обновляет структуру асинхронно с
            // composer-thread'ом - при опросе чаще refresh'а изредка
            // читается ревизия с qpcVBlank МЕНЬШЕ предыдущего. Время назад
            // идти не может - возвращаем максимум.
            if (t > m_LastDwmTime) {
                m_LastDwmTime = t;
            }
            return m_LastDwmTime;
        }
        // DWM может временно отказать (например при перезапуске composer'а
        // или смене monitor mode) - на ходу fall through на chrono.
        // ВАЖНО: chrono - другая timebase; смешивать значения нельзя.
        // m_DwmAvailable выключаем насовсем, Application::rawDt-clamp
        // съест разовый скачок.
        m_DwmAvailable = false;
        m_DwmTimeLive  = false;
        FIRE2D_WARN("GLES3Device: DWM timing lost, switching to steady_clock");
    }
#endif
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}

bool GLES3Device::IsFeatureSupported(DeviceFeature feature) const {
    switch (feature) {
        case DeviceFeature::Instancing:               // glDrawElementsInstanced - core GLES3
        case DeviceFeature::MultisampleRenderTargets: // renderbuffer multisample - core GLES3
        case DeviceFeature::DepthTexture:             // DEPTH24_STENCIL8 текстура - core GLES3
        case DeviceFeature::SharedDepthStencil:
            return true;
        case DeviceFeature::ColorRenderableFloat:
            return m_FloatColorRenderable;
        case DeviceFeature::AnisotropicFiltering:
            return m_MaxAnisotropy > 1.0f;
        case DeviceFeature::GpuTimestamps:            // EXT_disjoint_timer_query
            return m_HasTimers;
        case DeviceFeature::AccuratePresentTime:
#ifdef _WIN32
            if (!m_DwmProbed) (void)GetTime();   // probe ленивый - в GetTime
            return m_DwmAvailable;
#else
            return false;
#endif
        case DeviceFeature::SrgbBackbuffer:
        case DeviceFeature::RandomWriteTextures:
        case DeviceFeature::StorageBuffers:
        case DeviceFeature::RayTracing:
        case DeviceFeature::RayQuery:
        case DeviceFeature::Count:
            break;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Ресурсы
// ---------------------------------------------------------------------------

std::unique_ptr<IShader> GLES3Device::CreateShader(const ShaderDesc& desc) {
    if (!SupportsShaderFormat(desc.format)) {
        FIRE2D_ERROR("GLES3Device: unsupported shader format "
                     "(expected GLSL_ES_300)");
        return nullptr;
    }
    if (!desc.data || desc.size == 0) {
        FIRE2D_ERROR("GLES3Device::CreateShader: empty shader data");
        return nullptr;
    }
    GLenum type = ToGLShaderStage(desc.stage);
    if (!type) {
        FIRE2D_ERROR("GLES3Device::CreateShader: unsupported stage");
        return nullptr;
    }

    GLuint handle = glCreateShader(type);
    const GLchar* src = static_cast<const GLchar*>(desc.data);
    GLint len = (GLint)desc.size;
    glShaderSource(handle, 1, &src, &len);
    glCompileShader(handle);

    GLint ok = GL_FALSE;
    glGetShaderiv(handle, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint logLen = 0;
        glGetShaderiv(handle, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(logLen, '\0');
        glGetShaderInfoLog(handle, logLen, nullptr, log.data());
        FIRE2D_ERROR(std::string("Shader compile failed: ") + log);
        glDeleteShader(handle);
        return nullptr;
    }

    return std::make_unique<GLES3Shader>(desc.stage, desc.format, handle);
}

std::unique_ptr<IBuffer> GLES3Device::CreateBuffer(const BufferDesc& desc) {
    if (desc.size == 0) {
        FIRE2D_ERROR("GLES3Device::CreateBuffer: zero size");
        return nullptr;
    }

    GLuint handle = 0;
    glGenBuffers(1, &handle);
    GLenum target = ToGLBufferTarget(desc.usage);
    glBindBuffer(target, handle);
    glBufferData(target, (GLsizeiptr)desc.size, desc.initialData, ToGLBufferAccess(desc.access));

    return std::make_unique<GLES3Buffer>(desc.usage, desc.size, desc.stride, handle, target);
}

// Convention: engine-space pixel data - top-down (row 0 = top of image).
// GL native = bottom-up, поэтому на upload'е флипаем строки. Future Vulkan/D3D/
// Metal backend'ы не флипают (их native convention уже top-down), компенсируют
// через negative-viewport / projection-Y. См. Fire2D/IO/Image/PngDecode.h.
static uint32_t BppForPixelFormatGL(RHI::PixelFormat f) {
    switch (f) {
        case RHI::PixelFormat::R8:      return 1;
        case RHI::PixelFormat::RG8:     return 2;
        case RHI::PixelFormat::RGB8:    return 3;
        case RHI::PixelFormat::RGBA8:   return 4;
        case RHI::PixelFormat::RGBA8_SRGB: return 4;
        case RHI::PixelFormat::RGBA16F: return 8;
        case RHI::PixelFormat::RGBA32F: return 16;
        case RHI::PixelFormat::Depth24Stencil8: return 4; // RT-only (initialData=null)
        default:                         return 0;
    }
}

// Flip pixel rows top-down → bottom-up в новый буфер.
static std::vector<uint8_t> FlipForGLUpload(
    const void* src, uint32_t w, uint32_t h, uint32_t bpp)
{
    std::vector<uint8_t> out(static_cast<std::size_t>(w) * h * bpp);
    const auto* s = static_cast<const uint8_t*>(src);
    const std::size_t rowBytes = static_cast<std::size_t>(w) * bpp;
    for (uint32_t r = 0; r < h; ++r) {
        std::memcpy(out.data() + static_cast<std::size_t>(h - 1 - r) * rowBytes,
                    s + static_cast<std::size_t>(r) * rowBytes,
                    rowBytes);
    }
    return out;
}

std::unique_ptr<ITexture> GLES3Device::CreateTexture(const TextureDesc& desc) {
    if (desc.width == 0 || desc.height == 0) {
        FIRE2D_ERROR("GLES3Device::CreateTexture: zero dimensions");
        return nullptr;
    }

    auto fmt = ToGLTextureFormat(desc.format);
    const uint32_t bpp = BppForPixelFormatGL(desc.format);

    GLuint handle = 0;
    glGenTextures(1, &handle);
    glBindTexture(GL_TEXTURE_2D, handle);

    // Для не выровненных на 4 байта строк (R8, RGB8 с нечётной шириной).
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    bool hasMipChain = false;
    if (IsBlockCompressed(desc.format)) {
        // Блоки - как есть (переворот строк невозможен без перекодирования):
        // загрузчик подаёт их уже снизу вверх (FlipYBaked) или распаковывает сам.
        const uint32_t levels = desc.mipDataCount > 1 && desc.mipData ? desc.mipDataCount : 1;
        uint32_t w = desc.width, h = desc.height;
        for (uint32_t i = 0; i < levels; ++i) {
            const void* src = levels > 1 ? desc.mipData[i] : desc.initialData;
            glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)i, fmt.internalFormat, (GLsizei)w, (GLsizei)h, 0,
                                   (GLsizei)BlockCompressedBytes(w, h), src);
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
        }
        hasMipChain = levels > 1;
    } else if (desc.format==PixelFormat::RGBA16F && !desc.mipData && !desc.initialData && desc.mipDataCount>1) {
        glTexStorage2D(GL_TEXTURE_2D,desc.mipDataCount,fmt.internalFormat,desc.width,desc.height);
        hasMipChain=true;
    } else if (desc.mipDataCount > 1 && desc.mipData) {
        // Pre-baked mipchain - flip каждого уровня before upload.
        uint32_t w = desc.width;
        uint32_t h = desc.height;
        for (uint32_t i = 0; i < desc.mipDataCount; ++i) {
            const void* src = desc.mipData[i];
            std::vector<uint8_t> flipped;
            if (src && bpp > 0) {
                flipped = FlipForGLUpload(src, w, h, bpp);
                src = flipped.data();
            }
            glTexImage2D(GL_TEXTURE_2D, (GLint)i,
                         (GLint)fmt.internalFormat,
                         (GLsizei)w, (GLsizei)h, 0,
                         fmt.format, fmt.type, src);
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
        }
        hasMipChain = true;
    } else {
        const void* src = desc.initialData;
        std::vector<uint8_t> flipped;
        if (src && bpp > 0) {
            flipped = FlipForGLUpload(src, desc.width, desc.height, bpp);
            src = flipped.data();
        }
        glTexImage2D(GL_TEXTURE_2D, 0,
                     (GLint)fmt.internalFormat,
                     (GLsizei)desc.width, (GLsizei)desc.height, 0,
                     fmt.format, fmt.type, src);

        if (desc.generateMipmaps && desc.initialData) {
            glGenerateMipmap(GL_TEXTURE_2D);
            hasMipChain = true;
        }
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    ToGLFilter(desc.minFilter, hasMipChain));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                    ToGLFilter(desc.magFilter, false));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, ToGLWrap(desc.wrapU));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, ToGLWrap(desc.wrapV));

    return std::make_unique<GLES3Texture>(
        handle, desc.width, desc.height, desc.format, fmt.format, fmt.type);
}

std::unique_ptr<IPipeline> GLES3Device::CreatePipeline(const PipelineDesc& desc) {
    if (!desc.vertex || !desc.fragment) {
        FIRE2D_ERROR("GLES3Device::CreatePipeline: missing vertex or fragment shader");
        return nullptr;
    }

    auto* vs = static_cast<GLES3Shader*>(desc.vertex);
    auto* fs = static_cast<GLES3Shader*>(desc.fragment);

    GLuint program = glCreateProgram();
    glAttachShader(program, vs->Handle());
    glAttachShader(program, fs->Handle());
    glLinkProgram(program);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint logLen = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(logLen, '\0');
        glGetProgramInfoLog(program, logLen, nullptr, log.data());
        FIRE2D_ERROR(std::string("Program link failed: ") + log);
        glDeleteProgram(program);
        return nullptr;
    }
    glDetachShader(program, vs->Handle());
    glDetachShader(program, fs->Handle());

    // GLSL ES 3.0 не поддерживает `layout(binding=N) uniform Block`,
    // поэтому связываем uniform blocks с binding point'ами здесь.
    // Соглашение совпадает с Fire2DShaderc и Graphics::EngineConstants:
    //   EngineConstants   → binding 0
    //   MaterialConstants → binding 1
    //   InstanceConstants → binding 2 (GPU instancing - Phase 2)
    //   LightConstants    → binding 3 (освещение сцены - Light/RenderSettings)
    // Для шейдеров без какого-то из блоков (например VS, не читающий
    // MaterialConstants) индекс будет GL_INVALID_INDEX - вызов пропускается, no-op.
    {
        GLuint engineIdx = glGetUniformBlockIndex(program, "EngineConstants");
        if (engineIdx != GL_INVALID_INDEX) {
            glUniformBlockBinding(program, engineIdx, 0);
        }
        GLuint matIdx = glGetUniformBlockIndex(program, "MaterialConstants");
        if (matIdx != GL_INVALID_INDEX) {
            glUniformBlockBinding(program, matIdx, 1);
        }
        GLuint instIdx = glGetUniformBlockIndex(program, "InstanceConstants");
        if (instIdx != GL_INVALID_INDEX) {
            glUniformBlockBinding(program, instIdx, 2);
        }
        GLuint lightIdx = glGetUniformBlockIndex(program, "LightConstants");
        if (lightIdx != GL_INVALID_INDEX) {
            glUniformBlockBinding(program, lightIdx, 3);
        }
    }

    // Пересчитаем layout из RHI-формата в GL-описание один раз и сохраним
    // в pipeline. На каждый BindVertexBuffer будем применять сохранённые
    // атрибуты напрямую - без ненадёжного readback'а VAO-состояния.
    std::vector<GLAttribDesc> attribs;
    attribs.reserve(desc.vertexLayout.attributes.size());
    for (const auto& a : desc.vertexLayout.attributes) {
        auto info = GetVertexFormatInfo(a.format);
        attribs.push_back({
            a.location, info.components, info.type, info.normalized, a.offset,
        });
    }

    // VAO всё равно создаём - на него завязаны enable/disable атрибутов.
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);

    auto pipeline = std::make_unique<GLES3Pipeline>(
        program, vao, desc.primitive, ToGLPrimitive(desc.primitive),
        desc.state, desc.vertexLayout.stride, std::move(attribs));
    pipeline->SetOwner(this); // чтобы ~GLES3Pipeline мог обнулить m_CurPipeline
    return pipeline;
}

void GLES3Device::NotifyPipelineDestroyed(GLES3Pipeline* p) {
    if (m_CurPipeline == p) {
        m_CurPipeline = nullptr;
        m_CurProgram  = 0; // GLuint становится невалидным после glDeleteProgram
    }
}

std::unique_ptr<IRenderTarget> GLES3Device::CreateRenderTarget(const RenderTargetDesc& desc) {
    if (desc.width == 0 || desc.height == 0) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTarget: zero dimensions");
        return nullptr;
    }

    const GLsizei W = (GLsizei)desc.width;
    const GLsizei H = (GLsizei)desc.height;
    const GLsizei S = (GLsizei)(desc.sampleCount > 1 ? desc.sampleCount : 1);
    const bool   msaa = S > 1;

    // colorless: depth-only target (PixelFormat::Unknown) - напр. DepthGrab.
    const bool colorless = (desc.colorFormat == PixelFormat::Unknown);
    // depthAsTexture: sampleable depth/stencil текстура (single-sample only;
    // MSAA depth-текстуры не поддержаны - падаем на RB).
    const bool depthAsTex = desc.depthAsTexture && !msaa && (desc.hasDepth || desc.hasStencil);

    // Resolve-texture (для MSAA - конечный output, для non-MSAA - color прямой).
    std::unique_ptr<ITexture> colorTex;
    GLuint colorTexHandle = 0;
    if (!colorless) {
        TextureDesc colorDesc{};
        colorDesc.width     = desc.width;
        colorDesc.height    = desc.height;
        colorDesc.format    = desc.colorFormat;
        colorDesc.minFilter = desc.filter;
        colorDesc.magFilter = desc.filter;
        colorDesc.wrapU     = desc.wrap;
        colorDesc.wrapV     = desc.wrap;
        colorDesc.debugName = desc.debugName;
        colorTex = CreateTexture(colorDesc);
        if (!colorTex) {
            FIRE2D_ERROR("GLES3Device::CreateRenderTarget: color texture creation failed");
            return nullptr;
        }
        colorTexHandle = static_cast<GLES3Texture*>(colorTex.get())->Handle();
    }

    // Главный FBO. Если MSAA - color = multisample renderbuffer; иначе сразу
    // прикрепляем texture.
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorRb = 0;
    if (colorless) {
        // FBO без color attachment - явно отключаем draw/read color buffer
        // (иначе depth-only FBO неполноценен на части драйверов).
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
    } else if (msaa) {
        glGenRenderbuffers(1, &colorRb);
        glBindRenderbuffer(GL_RENDERBUFFER, colorRb);
        // Формат MSAA-renderbuffer'а ДОЛЖЕН совпадать с resolve-текстурой
        // (colorDesc.format = desc.colorFormat), иначе sRGB RT с MSAA
        // даёт mismatch (FBO-incomplete / неверный encode на blit). Раньше
        // хардкодилось GL_RGBA8 - работало пока RT были только RGBA8.
        const GLenum colorInternal = ToGLTextureFormat(desc.colorFormat).internalFormat;
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, S, colorInternal, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_RENDERBUFFER, colorRb);
    } else {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                GL_TEXTURE_2D, colorTexHandle, 0);
    }

    // Depth/stencil: sampleable текстура (depthAsTexture) ИЛИ renderbuffer.
    GLuint depthRb = 0;
    std::unique_ptr<ITexture> depthTex;
    if (depthAsTex) {
        TextureDesc dd{};
        dd.width = desc.width; dd.height = desc.height;
        dd.format    = PixelFormat::Depth24Stencil8;
        dd.minFilter = TextureFilter::Nearest;   // depth - point-sample (LINEAR не гарантирован)
        dd.magFilter = TextureFilter::Nearest;
        dd.wrapU = TextureWrap::ClampToEdge; dd.wrapV = TextureWrap::ClampToEdge;
        dd.debugName = desc.debugName;
        depthTex = CreateTexture(dd);
        if (!depthTex) {
            FIRE2D_ERROR("GLES3Device::CreateRenderTarget: depth texture creation failed");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &fbo);
            return nullptr;
        }
        const GLuint dh = static_cast<GLES3Texture*>(depthTex.get())->Handle();
        if (desc.depthCompare) {
            // Карта теней: sampler2DShadow сравнивает опорную глубину с texel'ом
            // (LEQUAL - 1 = освещено) и фильтрует результат билинейно - это
            // core GLES 3.0 / WebGL2 (LINEAR для сравнения разрешён всегда).
            glBindTexture(GL_TEXTURE_2D, dh);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                GL_TEXTURE_2D, dh, 0);
    } else if (desc.hasDepth || desc.hasStencil) {
        glGenRenderbuffers(1, &depthRb);
        glBindRenderbuffer(GL_RENDERBUFFER, depthRb);
        const GLenum fmt = desc.hasStencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24;
        if (msaa) glRenderbufferStorageMultisample(GL_RENDERBUFFER, S, fmt, W, H);
        else      glRenderbufferStorage           (GL_RENDERBUFFER,    fmt, W, H);
        const GLenum attach = desc.hasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, attach, GL_RENDERBUFFER, depthRb);
    }

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTarget: main FBO incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (depthRb)  glDeleteRenderbuffers(1, &depthRb);
        if (colorRb)  glDeleteRenderbuffers(1, &colorRb);
        glDeleteFramebuffers(1, &fbo);
        return nullptr;   // colorTex/depthTex авто-удаляются (unique_ptr)
    }

    // Resolve FBO - только для MSAA. Привязывает обычную (single-sample) texture
    // для последующего blit'а из multisample renderbuffer'а.
    GLuint resolveFbo = 0;
    if (msaa) {
        glGenFramebuffers(1, &resolveFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                GL_TEXTURE_2D, colorTexHandle, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            FIRE2D_ERROR("GLES3Device::CreateRenderTarget: resolve FBO incomplete");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &resolveFbo);
            if (depthRb) glDeleteRenderbuffers(1, &depthRb);
            if (colorRb) glDeleteRenderbuffers(1, &colorRb);
            glDeleteFramebuffers(1, &fbo);
            return nullptr;
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return std::make_unique<GLES3RenderTarget>(
        fbo, resolveFbo, colorRb, depthRb, std::move(colorTex),
        desc.width, desc.height, (uint32_t)S, /*ownsDepthRb=*/true,
        std::move(depthTex));
}

std::unique_ptr<IRenderTarget> GLES3Device::CreateRenderTargetSharingDepthStencil(
    const RenderTargetDesc& colorDesc, IRenderTarget* depthStencilSource) {
    if (!depthStencilSource) return nullptr;
    if (colorDesc.width == 0 || colorDesc.height == 0) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTargetSharingDepthStencil: zero dimensions");
        return nullptr;
    }
    const GLuint sharedRb = (GLuint)depthStencilSource->SharedDepthStencilHandle();
    if (sharedRb == 0) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTargetSharingDepthStencil: source has no depth/stencil");
        return nullptr;
    }
    // Single-sample only: заимствованный multisample RB + single-sample R8 color
    // дали бы FBO-incomplete. sceneRT non-MSAA by design (см. EnsureSceneRT).
    if (depthStencilSource->SampleCount() > 1) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTargetSharingDepthStencil: MSAA source не поддержан");
        return nullptr;
    }
    // Только single-sample (маска не MSAA - sceneRT тоже non-MSAA by design).
    // Color attachment - обычно R8 (1-канальная маска).
    TextureDesc colorTexDesc{};
    colorTexDesc.width     = colorDesc.width;
    colorTexDesc.height    = colorDesc.height;
    colorTexDesc.format    = colorDesc.colorFormat;
    colorTexDesc.minFilter = colorDesc.filter;
    colorTexDesc.magFilter = colorDesc.filter;
    colorTexDesc.wrapU     = colorDesc.wrap;
    colorTexDesc.wrapV     = colorDesc.wrap;
    colorTexDesc.debugName = colorDesc.debugName;
    auto colorTex = CreateTexture(colorTexDesc);
    if (!colorTex) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTargetSharingDepthStencil: color texture failed");
        return nullptr;
    }
    const GLuint colorTexHandle = static_cast<GLES3Texture*>(colorTex.get())->Handle();

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                            GL_TEXTURE_2D, colorTexHandle, 0);
    // Заимствуем тот же depth24-stencil8 renderbuffer что и source-RT - так
    // stencil-test видит метки, записанные в scene-проходе.
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                               GL_RENDERBUFFER, sharedRb);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        FIRE2D_ERROR("GLES3Device::CreateRenderTargetSharingDepthStencil: FBO incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo);
        return nullptr;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // depthRb = sharedRb, но ownsDepthRb=false → деструктор его НЕ удалит.
    return std::make_unique<GLES3RenderTarget>(
        fbo, /*resolveFbo=*/0, /*colorRb=*/0, /*depthRb=*/sharedRb,
        std::move(colorTex), colorDesc.width, colorDesc.height, /*samples=*/1,
        /*ownsDepthRb=*/false);
}

// ---------------------------------------------------------------------------
// Состояние
// ---------------------------------------------------------------------------

void GLES3Device::SetViewport(const Viewport& vp) {
    glViewport(vp.x, vp.y, vp.width, vp.height);
}

void GLES3Device::BindRenderTarget(IRenderTarget* rt) {
    if (!rt) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
    auto* gl = static_cast<GLES3RenderTarget*>(rt);
    glBindFramebuffer(GL_FRAMEBUFFER, gl->Handle());
    // Auto-viewport под размер RT. Пользователь может перезаписать через
    // SetViewport если хочет sub-rect.
    glViewport(0, 0, (GLint)gl->Width(), (GLint)gl->Height());
}

void GLES3Device::ResolveRenderTarget(IRenderTarget* rt) {
    if (!rt) return;
    auto* gl = static_cast<GLES3RenderTarget*>(rt);
    if (gl->SampleCount() <= 1 || gl->ResolveHandle() == 0) return;  // no-op

    const GLint w = (GLint)gl->Width();
    const GLint h = (GLint)gl->Height();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, gl->Handle());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gl->ResolveHandle());
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GLES3Device::BlitColor(IRenderTarget* src, IRenderTarget* dst) {
    if (!src || !dst) return;
    auto* s = static_cast<GLES3RenderTarget*>(src);
    auto* d = static_cast<GLES3RenderTarget*>(dst);
    const GLint sw = (GLint)s->Width(), sh = (GLint)s->Height();
    const GLint dw = (GLint)d->Width(), dh = (GLint)d->Height();
    // Ориентацию НЕ переворачиваем (src bottom-left -> dst bottom-left): grab
    // остаётся в той же framebuffer-системе координат, что и scene-RT, поэтому
    // water-шейдер сэмплит его прямым screen-UV (clip.xy/w*0.5+0.5) без flip'а.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s->Handle());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d->Handle());
    glBlitFramebuffer(0, 0, sw, sh, 0, 0, dw, dh, GL_COLOR_BUFFER_BIT,
                      (sw == dw && sh == dh) ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GLES3Device::BlitDepth(IRenderTarget* src, IRenderTarget* dst) {
    if (!src || !dst) return;
    auto* s = static_cast<GLES3RenderTarget*>(src);
    auto* d = static_cast<GLES3RenderTarget*>(dst);
    const GLint sw = (GLint)s->Width(), sh = (GLint)s->Height();
    const GLint dw = (GLint)d->Width(), dh = (GLint)d->Height();
    // Depth-blit: ТОЛЬКО GL_NEAREST, размеры обязаны совпадать (scaling depth
    // запрещён спекой), depth-форматы src/dst обязаны совпадать (оба
    // DEPTH24_STENCIL8 - см. EnsureSceneRT depthMode + DepthGrab). Не совпали ->
    // GL_INVALID_OPERATION (тихо игнорируется, depth остаётся пустым).
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s->Handle());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d->Handle());
    glBlitFramebuffer(0, 0, sw, sh, 0, 0, dw, dh, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GLES3Device::SetClearColor(const Fire2D::Color& c) {
    glClearColor(c.r, c.g, c.b, c.a);
}

void GLES3Device::Clear(uint32_t flags) {
    GLbitfield mask = 0;
    if (flags & ClearFlag_Color)   mask |= GL_COLOR_BUFFER_BIT;
    if (flags & ClearFlag_Depth)   mask |= GL_DEPTH_BUFFER_BIT;
    if (flags & ClearFlag_Stencil) mask |= GL_STENCIL_BUFFER_BIT;
    if (!mask) return;

    // glClear(GL_DEPTH_BUFFER_BIT) гейтится через glDepthMask: если предыдущий
    // state оставил write-маску GL_FALSE (напр. UI/overlay-пасс с zwrite off в
    // конце кадра), очистка depth была бы замаскирована в no-op - depth-буфер
    // сцены не очистился бы между кадрами, opaque-3D накапливал бы stale-глубину
    // (тот же класс бага, что у stencil-write-маски в ApplyStencilState).
    // Форсим запись на время clear'а и восстанавливаем прежнюю маску.
    GLboolean prevDepthMask = GL_TRUE;
    if (flags & ClearFlag_Depth) {
        glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);
        glDepthMask(GL_TRUE);
    }
    glClear(mask);
    if (flags & ClearFlag_Depth) glDepthMask(prevDepthMask);
}

void GLES3Device::ReadPixelsRGBA8(uint32_t x, uint32_t y, uint32_t w, uint32_t h, void* out) {
    if (!out || w == 0 || h == 0) return;
    glReadPixels((GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h,
                 GL_RGBA, GL_UNSIGNED_BYTE, out);
}

bool GLES3Device::ReadPixelsFromTarget(IRenderTarget* rt, uint32_t x, uint32_t y,
                                       uint32_t w, uint32_t h, void* out) {
    if (!rt || !out || w == 0 || h == 0) return false;
    auto* gl = static_cast<GLES3RenderTarget*>(rt);
    // Float color: glReadPixels(GL_RGBA, GL_UNSIGNED_BYTE) на float-FBO в GLES3/
    // WebGL2 не гарантирован - не выдаём мусор, честно false.
    if (auto* ct = gl->ColorTexture()) {
        const PixelFormat f = ct->Format();
        if (f == PixelFormat::RGBA16F || f == PixelFormat::RGBA32F) return false;
    }
    // MSAA: читаем РЕЗОЛВ-FBO (single-sample); glReadPixels на multisample-FBO =
    // GL_INVALID_OPERATION. Caller обязан был ResolveRenderTarget заранее.
    const GLuint fbo = (gl->SampleCount() > 1 && gl->ResolveHandle() != 0)
                       ? gl->ResolveHandle() : gl->Handle();
    GLint prev = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels((GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h,
                 GL_RGBA, GL_UNSIGNED_BYTE, out);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev);
    return true;
}

void GLES3Device::ApplyBlendState(const BlendState& bs) {
    if (bs.enabled) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(
            ToGLBlendFactor(bs.srcColor), ToGLBlendFactor(bs.dstColor),
            ToGLBlendFactor(bs.srcAlpha), ToGLBlendFactor(bs.dstAlpha));
        glBlendEquationSeparate(ToGLBlendOp(bs.opColor), ToGLBlendOp(bs.opAlpha));
    } else {
        glDisable(GL_BLEND);
    }
}

void GLES3Device::ApplyCullState(const CullState& cs) {
    if (cs.mode == CullMode::Off) {
        glDisable(GL_CULL_FACE);
        return;
    }
    glEnable(GL_CULL_FACE);
    glCullFace(cs.mode == CullMode::Front ? GL_FRONT : GL_BACK);
    const bool ccw = (cs.frontFace == FrontFace::CCW) != m_InvertCulling;
    glFrontFace(ccw ? GL_CCW : GL_CW);
}

void GLES3Device::SetInvertCulling(bool invert) {
    if (m_InvertCulling == invert) return;
    m_InvertCulling = invert;
    if (m_CurPipeline) ApplyCullState(m_CurPipeline->State().cull);
}

void GLES3Device::ApplyDepthState(const DepthState& ds) {
    if (ds.testEnabled) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(ToGLCompareOp(ds.compare));
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthMask(ds.writeEnabled ? GL_TRUE : GL_FALSE);
}

void GLES3Device::ApplyStencilState(const StencilState& ss) {
    if (!ss.enabled) {
        glDisable(GL_STENCIL_TEST);
        // Восстановить дефолтную write-маску (GL default 0xFF). Иначе если
        // предыдущий state оставил writeMask=0 (напр. stencil-TEST резолв-квад),
        // последующий glClear(GL_STENCIL_BUFFER_BIT) был бы замаскирован в
        // no-op - stencil сцены не очистился бы между кадрами.
        glStencilMask(0xFFu);
        return;
    }
    glEnable(GL_STENCIL_TEST);

    // Front-face: glStencilFuncSeparate(GL_FRONT, ...); тот же для back.
    glStencilFuncSeparate(GL_FRONT,
        ToGLCompareOp(ss.front.compare), ss.reference, ss.readMask);
    glStencilOpSeparate(GL_FRONT,
        ToGLStencilOp(ss.front.failOp),
        ToGLStencilOp(ss.front.depthFailOp),
        ToGLStencilOp(ss.front.passOp));

    glStencilFuncSeparate(GL_BACK,
        ToGLCompareOp(ss.back.compare), ss.reference, ss.readMask);
    glStencilOpSeparate(GL_BACK,
        ToGLStencilOp(ss.back.failOp),
        ToGLStencilOp(ss.back.depthFailOp),
        ToGLStencilOp(ss.back.passOp));

    glStencilMask(ss.writeMask);
}

// ---------------------------------------------------------------------------
// Draw
// ---------------------------------------------------------------------------

void GLES3Device::BindPipeline(IPipeline* pipeline) {
    auto* p = static_cast<GLES3Pipeline*>(pipeline);
    if (!p) return;
    glUseProgram(p->Program());
    glBindVertexArray(p->VAO());
    m_CurPipeline  = p;
    m_CurProgram   = p->Program();
    m_CurPrimitive = p->GLPrimitive();

    const RenderState& s = p->State();
    ApplyBlendState  (s.blend);
    ApplyCullState   (s.cull);
    ApplyDepthState  (s.depth);
    ApplyStencilState(s.stencil);
}

GLint GLES3Device::UniformLoc(const char* name) {
    if (!m_CurProgram || !name) return -1;
    return glGetUniformLocation(m_CurProgram, name);
}

void GLES3Device::SetUniform1i(const char* name, int32_t v) {
    GLint loc = UniformLoc(name);
    if (loc >= 0) glUniform1i(loc, v);
}

void GLES3Device::BindVertexBuffer(IBuffer* buffer) {
    auto* b = static_cast<GLES3Buffer*>(buffer);
    if (!b || !m_CurPipeline) return;

    glBindBuffer(GL_ARRAY_BUFFER, b->Handle());

    // Настраиваем атрибуты по сохранённому в pipeline описанию.
    // glVertexAttribPointer связывает атрибут с текущим GL_ARRAY_BUFFER
    // (который мы только что привязали к этому VBO). Шаг - буфера (меш знает
    // свою вершину), без него - конвейера.
    const GLsizei stride = (GLsizei)(b->Stride() ? b->Stride() : m_CurPipeline->Stride());
    for (const auto& a : m_CurPipeline->Attribs()) {
        glEnableVertexAttribArray(a.location);
        glVertexAttribPointer(
            a.location, a.components, a.type, a.normalized,
            stride, (const void*)(uintptr_t)a.offset);
    }
}

void GLES3Device::BindTexture(uint32_t unit, ITexture* texture) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    if (texture) {
        auto* t = static_cast<GLES3Texture*>(texture);
        glBindTexture(GL_TEXTURE_2D, t->Handle());
    } else {
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void GLES3Device::BindIndexBuffer(IBuffer* buffer, IndexFormat format) {
    auto* b = static_cast<GLES3Buffer*>(buffer);
    if (!b) return;
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->Handle());
    m_IndexType = (format == IndexFormat::UInt16) ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
}

void GLES3Device::BindUniformBuffer(uint32_t binding, IBuffer* buffer) {
    auto* b = static_cast<GLES3Buffer*>(buffer);
    if (!b) { glBindBufferBase(GL_UNIFORM_BUFFER, binding, 0); return; }
    // glBindBufferBase подвязывает весь буфер целиком к binding point.
    // Шейдер с `layout(binding = N) uniform Block {...};` будет читать отсюда.
    glBindBufferBase(GL_UNIFORM_BUFFER, binding, b->Handle());
}

void GLES3Device::Draw(uint32_t vertexCount, uint32_t firstVertex) {
    glDrawArrays(m_CurPrimitive, (GLint)firstVertex, (GLsizei)vertexCount);
}

void GLES3Device::DrawIndexed(uint32_t indexCount, uint32_t firstIndex) {
    size_t byteOffset = firstIndex * (m_IndexType == GL_UNSIGNED_SHORT ? 2 : 4);
    glDrawElements(m_CurPrimitive, (GLsizei)indexCount, m_IndexType,
                   (const void*)byteOffset);
}

void GLES3Device::DrawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
                                        uint32_t firstIndex, uint32_t baseInstance) {
    // GLES3.0 не поддерживает baseInstance (это core 4.2 / glDrawElementsInstancedBaseInstance).
    // На нашем таргете baseInstance=0 - норма; high-level Graphics::DrawMeshInstanced
    // эмулирует chunked offset через UBO update (subset Mat4'ов) вместо baseInstance.
    (void)baseInstance;
    size_t byteOffset = firstIndex * (m_IndexType == GL_UNSIGNED_SHORT ? 2 : 4);
    glDrawElementsInstanced(m_CurPrimitive, (GLsizei)indexCount, m_IndexType,
                             (const void*)byteOffset, (GLsizei)instanceCount);
}

void GLES3Device::SetVertexAttribDivisor(uint32_t location, uint32_t divisor) {
    glVertexAttribDivisor((GLuint)location, (GLuint)divisor);
}

// ---------------------------------------------------------------------------

std::unique_ptr<IRenderDevice> CreateGLES3Device() {
    return std::make_unique<GLES3Device>();
}

} // namespace Fire2D::RHI
