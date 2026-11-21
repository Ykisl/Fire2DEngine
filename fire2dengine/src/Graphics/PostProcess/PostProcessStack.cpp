#include "Fire2D/Graphics/PostProcess/PostProcessStack.h"
#include "Fire2D/Core/ProfileScope.h"

#include "Fire2D/Graphics/PostProcess/PostBlitter.h"
#include "Fire2D/Graphics/PostProcess/PostProcessContext.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>

namespace Fire2D::Graphics {

namespace {

std::shared_ptr<RenderTexture> MakePostRT(uint32_t w, uint32_t h,
                                          RHI::PixelFormat fmt, uint32_t samples,
                                          const char* name) {
    RenderTextureOptions o;
    o.colorFormat = fmt;
    o.hasDepth    = false;                         // пост не нуждается в depth
    o.sampleCount = samples;
    o.filter      = RHI::TextureFilter::Linear;    // refraction/blur сэмплят со смещением
    o.wrap        = RHI::TextureWrap::ClampToEdge;
    o.debugName   = name;
    return RenderTexture::Create(w, h, o);
}

} // namespace

PostProcessStack::PostProcessStack()  = default;
PostProcessStack::~PostProcessStack() = default;

// --- Авторинг -------------------------------------------------------------

MaterialEffect* PostProcessStack::Add(std::shared_ptr<Material> mat, std::string name) {
    if (!mat) return nullptr;   // симметрично Add(PostEffect): no-op-ступень не заводим
    auto e = std::make_shared<MaterialEffect>(std::move(mat));
    e->SetName(std::move(name));
    auto* raw = e.get();
    m_Effects.push_back(std::move(e));
    return raw;
}

PostEffect* PostProcessStack::Add(std::shared_ptr<PostEffect> effect) {
    if (!effect) return nullptr;
    auto* raw = effect.get();
    m_Effects.push_back(std::move(effect));
    return raw;
}

void PostProcessStack::Remove(PostEffect* e) {
    for (auto it = m_Effects.begin(); it != m_Effects.end(); ++it) {
        if (it->get() == e) { m_Effects.erase(it); return; }
    }
}

PostEffect* PostProcessStack::Find(std::string_view name) const {
    for (auto& e : m_Effects) {
        if (e && std::string_view(e->Name()) == name) return e.get();
    }
    return nullptr;
}

void PostProcessStack::Clear() { m_Effects.clear(); }

// --- Порядок (по идентичности-указателю) ----------------------------------

std::shared_ptr<PostEffect> PostProcessStack::ExtractNode(PostEffect* e) {
    for (auto it = m_Effects.begin(); it != m_Effects.end(); ++it) {
        if (it->get() == e) {
            auto node = std::move(*it);
            m_Effects.erase(it);
            return node;
        }
    }
    return nullptr;
}

void PostProcessStack::MoveBefore(PostEffect* e, PostEffect* before) {
    if (!e || !before || e == before) return;   // null-anchor = no-op (не ToBack случайно)
    auto node = ExtractNode(e);
    if (!node) return;
    auto it = std::find_if(m_Effects.begin(), m_Effects.end(),
                           [before](auto& p) { return p.get() == before; });
    m_Effects.insert(it, std::move(node));   // before не найден (find_if→end) → в конец
}

void PostProcessStack::MoveAfter(PostEffect* e, PostEffect* after) {
    if (!e || !after || e == after) return;     // null-anchor = no-op (не ToBack случайно)
    auto node = ExtractNode(e);
    if (!node) return;
    auto it = std::find_if(m_Effects.begin(), m_Effects.end(),
                           [after](auto& p) { return p.get() == after; });
    if (it != m_Effects.end()) ++it;          // вставить ПОСЛЕ after
    m_Effects.insert(it, std::move(node));    // after не найден (it==end) → в конец
}

void PostProcessStack::ToFront(PostEffect* e) {
    auto node = ExtractNode(e);
    if (!node) return;
    m_Effects.insert(m_Effects.begin(), std::move(node));
}

void PostProcessStack::ToBack(PostEffect* e) {
    auto node = ExtractNode(e);
    if (!node) return;
    m_Effects.push_back(std::move(node));
}

// --- Запросы --------------------------------------------------------------

bool PostProcessStack::HasActiveEffects(const VolumeStack& volumes) const {
    for (auto& e : m_Effects) if (e && e->IsActive(volumes)) return true;
    return false;
}

std::size_t PostProcessStack::ActiveCount(const VolumeStack& volumes) const {
    std::size_t n = 0;
    for (auto& e : m_Effects) if (e && e->IsActive(volumes)) ++n;
    return n;
}

// --- Буферы / temp-пул ----------------------------------------------------

void PostProcessStack::InvalidateBuffers(uint32_t w, uint32_t h, RHI::PixelFormat fmt) {
    m_BufferA.reset();
    m_BufferB.reset();
    m_Temps.clear();          // temp-ключи зависят от (w,h,fmt)
    m_W = w; m_H = h; m_Fmt = fmt;
}

RenderTexture* PostProcessStack::EnsureBuffer(int index, uint32_t w, uint32_t h,
                                              RHI::PixelFormat fmt) {
    if (w != m_W || h != m_H || fmt != m_Fmt) {
        InvalidateBuffers(w, h, fmt);
    }
    std::shared_ptr<RenderTexture>& slot = (index == 0) ? m_BufferA : m_BufferB;
    if (!slot) {
        slot = MakePostRT(w, h, fmt, 1, index == 0 ? "PostBufferA" : "PostBufferB");
    }
    return slot.get();
}

std::shared_ptr<RenderTexture> PostProcessStack::AcquireTemp(
    uint32_t w, uint32_t h, RHI::PixelFormat fmt, uint32_t samples) {
    if (fmt == RHI::PixelFormat::Unknown) fmt = m_Fmt;
    for (auto& t : m_Temps) {
        if (!t.inUse && t.w == w && t.h == h && t.fmt == fmt && t.samples == samples) {
            t.inUse = true;
            return t.rt;
        }
    }
    auto rt = MakePostRT(w, h, fmt, samples, "PostTemp");
    if (!rt) return nullptr;
    m_Temps.push_back({ rt, w, h, fmt, samples, true });
    return rt;
}

// --- Execute --------------------------------------------------------------

PostProcessResult PostProcessStack::Execute(const std::shared_ptr<Texture>& sceneTex,
                                            uint32_t w, uint32_t h,
                                            RHI::PixelFormat workingFmt,
                                            bool sceneIsLinear,
                                            const VolumeStack& volumes,
                                            const std::shared_ptr<Texture>& maskTex,
                                            std::span<PostEffect* const> builtins) {
    // Активная цепочка (по порядку, отфильтрованная): эффекты движка, затем
    // стека. N мал - фильтруем каждый кадр, без dirty-cache (SetEnabled на
    // эффекте стек не наблюдает).
    std::vector<PostEffect*> active;
    active.reserve(builtins.size() + m_Effects.size());
    for (PostEffect* e : builtins) if (e && e->IsActive(volumes)) active.push_back(e);
    for (auto& e : m_Effects) if (e && e->IsActive(volumes)) active.push_back(e.get());

    // Цепочка сохраняет цвет-пространство (сэмплит и пишет в том же), поэтому
    // isLinear результата == sceneIsLinear на всех ветках.
    const PostProcessResult passthrough{ sceneTex, sceneIsLinear };
    if (active.empty()) return passthrough;

    // MainCamera-гард: Shader::Bind early-return'ит без камеры ДО записи UBO,
    // пост-шейдер прочитал бы СТАРЫЙ u_InvViewProj. Пропускаем post целиком.
    if (!MainCamera()) {
        if (!m_WarnedNoCamera) {
            FIRE2D_WARN("PostProcessStack::Execute: no MainCamera - пропускаю post "
                        "(прочитался бы stale u_InvViewProj)");
            m_WarnedNoCamera = true;
        }
        return passthrough;
    }
    m_WarnedNoCamera = false;

    if (!m_Blitter) m_Blitter = std::make_unique<PostBlitter>();

    std::shared_ptr<Texture> cur = sceneTex;
    for (std::size_t k = 0; k < active.size(); ++k) {
        RenderTexture* dst = EnsureBuffer(DestBufferIndex((int)k), w, h, workingFmt);
        if (!dst) {
            if (!m_WarnedAllocFail) {
                FIRE2D_WARN("PostProcessStack::Execute: post RT alloc failed - fallback "
                            "(сцена презентится без post)");
                m_WarnedAllocFail = true;
            }
            for (auto& t : m_Temps) t.inUse = false;
            return (k == 0) ? passthrough
                            : PostProcessResult{ cur, sceneIsLinear };
        }
        PostProcessContext ctx;
        ctx.m_Blitter    = m_Blitter.get();
        ctx.m_Stack      = this;
        ctx.m_Source     = cur;
        ctx.m_SceneColor = sceneTex;
        ctx.m_Mask       = maskTex;        // одна и та же маска на всех ступенях
        ctx.m_Dest       = dst;
        ctx.m_Volumes    = &volumes;
        ctx.m_Width      = w;
        ctx.m_Height     = h;
        ctx.m_Format     = workingFmt;
        {
            FIRE2D_PROFILE_SCOPE(active[k]->Name().empty() ? std::string_view("Effect") : std::string_view(active[k]->Name()));
            active[k]->Render(ctx);
        }
        cur = dst->AsTexture();   // вход следующей ступени (dst уже Resolve'нут в Blit)
        // temps эффекта - dead scratch после Render (его durable-выход =
        // destination(), ping-pong буфер); освобождаем для следующей ступени.
        for (auto& t : m_Temps) t.inUse = false;
    }

    m_WarnedAllocFail = false;                  // полный прогон удался
    return { cur, sceneIsLinear };              // цепочка сохранила цвет-пространство
}

} // namespace Fire2D::Graphics
