#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/OccluderStencil.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/BlendState.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Math/Math.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Graphics {
using namespace Math;

SpriteBatch::SpriteBatch(uint32_t maxSpritesPerBatch)
    : m_MaxSprites(std::min<uint32_t>(maxSpritesPerBatch, 16383))
{
    // 16383 - предел для uint16 индексов (последний = 16383*4+3 = 65535).
    m_VertCPU.resize(m_MaxSprites * 4);
}

SpriteBatch::~SpriteBatch() = default;

void SpriteBatch::SetMaterial(std::shared_ptr<Material> material) {
    m_Material = std::move(material);
}

void SpriteBatch::EnsureInitialized() {
    if (m_Initialized) return;

    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("SpriteBatch: no active render device");
        return;
    }

    // Cache device V-flip flag. Engine convention: uvRect.y в top-down V
    // (PNG-natural). На GL/GLES backend'е texture pixels flip'аются на upload
    // → нужна compensation `gl.v = 1 - top_down.v`. На Vulkan/D3D/Metal flip
    // не происходит, uvRect.y передаётся в shader напрямую.
    m_NeedsVFlip = device->IsYFlipped();

    // --- Материал по умолчанию ------------------------------------------
    // Общий кэшированный Sprite built-in (один pipeline на все батчи).
    // RenderState (alpha-blend и т.п.) приходит из самого .shader-файла;
    // Material сам подхватит property defaults (_Tint=(1,1,1,1) и т.п.).
    if (!m_Material) {
        auto shader = BuiltinShaders::Sprite();
        if (!shader) {
            FIRE2D_ERROR("SpriteBatch: built-in Sprite shader unavailable");
            return;
        }
        m_Material = std::make_shared<Material>(shader);
    }

    // --- Vertex buffer (динамический) -----------------------------------
    {
        RHI::BufferDesc vb{};
        vb.usage       = RHI::BufferUsage::Vertex;
        vb.access      = RHI::BufferAccess::Dynamic;
        vb.size        = m_VertCPU.size() * sizeof(Vertex);
        vb.initialData = nullptr;
        vb.debugName   = "spritebatch.vbo";
        m_VB = device->CreateBuffer(vb);
    }

    // --- Index buffer (статический, предзаполненный 6 индексами на quad)
    {
        std::vector<uint16_t> idx(m_MaxSprites * 6);
        for (uint32_t i = 0; i < m_MaxSprites; ++i) {
            const uint16_t base = (uint16_t)(i * 4);
            idx[i * 6 + 0] = base + 0;
            idx[i * 6 + 1] = base + 1;
            idx[i * 6 + 2] = base + 2;
            idx[i * 6 + 3] = base + 0;
            idx[i * 6 + 4] = base + 2;
            idx[i * 6 + 5] = base + 3;
        }

        RHI::BufferDesc ib{};
        ib.usage       = RHI::BufferUsage::Index;
        ib.access      = RHI::BufferAccess::Static;
        ib.size        = idx.size() * sizeof(uint16_t);
        ib.initialData = idx.data();
        ib.debugName   = "spritebatch.ibo";
        m_IB = device->CreateBuffer(ib);
    }

    m_Initialized = true;
}

Material* SpriteBatch::EnsureOccluderAlphaMaterial() {
    if (!m_OccluderAlphaMaterial) {
        auto shader = BuiltinShaders::Sprite();
        if (!shader) return nullptr;
        m_OccluderAlphaMaterial = std::make_shared<Material>(shader);
        m_OccluderAlphaMaterial->EnableKeyword("ALPHA_TEST");  // discard при alpha < _Cutoff
        // _Cutoff=0.5 (вместо shader-дефолта 0.1) общий для ВСЕХ per-pixel
        // occluder'ов батча - per-sprite cutoff невозможен без ломки батчинга;
        // нужен особый порог → используй кастомный sr->material со своим _Cutoff.
        m_OccluderAlphaMaterial->SetFloat("_Cutoff", 0.5f);
    }
    return m_OccluderAlphaMaterial.get();
}

void SpriteBatch::Begin() {
    EnsureInitialized();
    m_InBatch     = true;
    m_Count       = 0;
    m_RunActive   = false;
    m_CurTexture  = nullptr;
    m_CurOccluder = false;
    m_CurMaterial = nullptr;
}

void SpriteBatch::End() {
    if (!m_InBatch) return;
    Flush();
    m_InBatch = false;
}

void SpriteBatch::Flush() {
    if (m_Count == 0 || !m_Initialized) return;

    auto* device = CurrentDevice();
    if (!device) return;

    // Эффективный материал run'а: per-sprite override (Sprite::material) или
    // batch-дефолт (built-in Sprite / SetMaterial). m_CurMaterial выставлен на
    // старте run'а; fallback на m_Material для безопасности.
    Material* mat = m_CurMaterial ? m_CurMaterial.get() : m_Material.get();
    if (!mat) return;

    // Привязать текущую текстуру к материалу (custom-материал получает текстуру
    // спрайта в _MainTex - как built-in Sprite).
    if (m_CurTexture) {
        mat->SetTexture("_MainTex", m_CurTexture, 0);
    }

    // Scene-color grab → `_SceneColor` для refraction/water-материалов. Биндим
    // ТОЛЬКО на кастом-материалы (built-in Sprite/occluder его не объявляют, и
    // не пиним grab-текстуру в shared cached-материал) и ТОЛЬКО когда grab есть
    // в этом кадре. Bind-by-name - no-op для шейдера без `_SceneColor` sampler
    // (тот же контракт, что у `_MainTex`/`_PostFxMask`).
    if (mat != m_Material.get() && mat != m_OccluderAlphaMaterial.get()) {
        // Биндим ВСЕГДА (с Black-фоллбэком при отсутствии grab'а) - иначе при
        // транзиентном пропадании grab'а (RT-alloc fail на ресайзе) кастом-
        // материал держал бы текстуру прошлого кадра (stale, возможно не того
        // размера). Та же логика, что у _PostFxMask в PostBlitter.
        const auto& sceneColor = SceneColorTexture();
        mat->SetTexture("_SceneColor", sceneColor ? sceneColor : Texture::Black(), 1);
        // _CameraDepthTexture (Unity): opaque-depth для soft particles / depth-
        // fog. Тот же контракт (bind-by-name, no-op без сэмплера). Дефолт "far"
        // = White (depth 1.0 → ничто не ближе). unit 2 (0=_MainTex, 1=_SceneColor).
        const auto& camDepth = CameraDepthTexture();
        mat->SetTexture("_CameraDepthTexture", camDepth ? camDepth : Texture::White(), 2);
    }

    // Загрузить CPU-буфер в GPU один раз - он переиспользуется всеми pass'ами.
    const size_t bytes = (size_t)m_Count * 4 * sizeof(Vertex);
    m_VB->Update(m_VertCPU.data(), bytes, 0);

    // Premultiplied-alpha текстура (флаг PremulAlpha в .ftex) → premul-blend
    // (srcColor=One вместо SrcAlpha): корректное компоновка без тёмной
    // окантовки по краям alpha. Весь батч = одна текстура (flush на её смене),
    // поэтому premul-ность постоянна для батча.
    // ТОЛЬКО на batch-дефолтном built-in Sprite материале (обычном или ALPHA_TEST-
    // варианте для per-pixel occluder'ов) - это движковое удобство для встроенного
    // шейдера. Кастом-материал управляет blend сам (baked в его .shader:
    // additive/custom) - не клобберим его, даже если _MainTex premultiplied.
    const bool premul = (mat == m_Material.get() || mat == m_OccluderAlphaMaterial.get())
                     && m_CurTexture && m_CurTexture->IsPremultiplied();

    // Multi-pass loop: для встроенного Sprite shader pass всего один,
    // но если пользователь подсунет multi-pass material - отрисуем все.
    const uint32_t passes = mat->PassCount();
    for (uint32_t p = 0; p < passes; ++p) {
        mat->ApplyPass(p);
        // ApplyPass биндит pipeline → ставит baked straight-blend шейдера.
        // Override ПОСЛЕ него; сбросится следующим BindPipeline (next Flush/
        // material) - per-draw, без утечки в другие батчи.
        if (premul) {
            RHI::BlendState b;
            b.enabled  = true;
            b.srcColor = RHI::BlendFactor::One;
            b.dstColor = RHI::BlendFactor::OneMinusSrcAlpha;
            b.srcAlpha = RHI::BlendFactor::One;
            b.dstAlpha = RHI::BlendFactor::OneMinusSrcAlpha;
            device->SetBlendState(b);
        }
        // Post-fx occluder stencil per run (flush-key m_CurOccluder). ТОЛЬКО
        // occluder-run'ы включают stencil-write (fixed-function, поверх baked
        // pipeline-stencil). Обычные run'ы stencil НЕ трогают: ApplyPass выше уже
        // применил baked-state шейдера (stencil disabled), поэтому legacy/no-post
        // путь байт-идентичен прежнему - никакого лишнего GL-state.
        if (m_CurOccluder) device->SetStencilState(OccluderStencilWrite());
        device->BindVertexBuffer(m_VB.get());
        device->BindIndexBuffer(m_IB.get(), RHI::IndexFormat::UInt16);
        device->DrawIndexed(m_Count * 6);
    }
    // Явный сброс override после occluder-run'а (зеркало Mesh::DrawMultiPass) -
    // не полагаемся на implicit reset следующего BindPipeline.
    if (m_CurOccluder) device->SetStencilState(StencilDisabled());

    m_Count = 0;
    // Закрыть run, чтобы следующий Draw начал новый и корректно подхватил
    // текстуру/материал/occluder (раньше после Flush состояние оставалось
    // старым, и батч после первой смены рендерился под чужим _MainTex).
    m_RunActive   = false;
    m_CurTexture  = nullptr;
    m_CurOccluder = false;
    m_CurMaterial = nullptr;
}

void SpriteBatch::Draw(const Sprite& s) {
    if (!m_InBatch) return;
    EnsureInitialized();
    if (!m_Initialized) return;   // нет device - не строим device-зависимые материалы (incl ALPHA_TEST)

    // Эффективный материал спрайта: per-sprite override, иначе batch-дефолт.
    // Per-pixel occluder (Sprite::occluderAlphaTest, без кастом-материала) →
    // built-in ALPHA_TEST-материал: discard прозрачных фрагментов → они не пишут
    // occluder-stencil → маска по форме спрайта. Identity материала = flush-key,
    // поэтому alpha-occluder'ы автоматически идут отдельным run'ом. Если ALPHA_TEST-
    // материал не создался - fallback на whole-quad (m_Material), graceful.
    const bool alphaOcc = s.excludeFromPostFx && s.occluderAlphaTest && !s.material;
    if (alphaOcc) EnsureOccluderAlphaMaterial();
    const std::shared_ptr<Material>& eff =
        s.material                                ? s.material
      : (alphaOcc && m_OccluderAlphaMaterial)     ? m_OccluderAlphaMaterial
                                                  : m_Material;
    // Occluder: per-instance флаг ИЛИ material-флаг (унифицировано с Mesh::Draw,
    // который смотрит Material::IsPostFxOccluder). Постоянен внутри run'а
    // (материал - flush-key, текстура тоже).
    const bool occ = s.excludeFromPostFx || (eff && eff->IsPostFxOccluder());

    // Flush-key: смена текстуры, occluder-метки ИЛИ материала (либо переполнение).
    // Все три должны быть постоянны внутри run'а - на run ставится единый
    // материал (Flush) и единый stencil-state. m_RunActive - явный признак
    // открытого run'а (НЕ перегружаем m_CurTexture==null: спрайт с null-текстурой
    // - валидный draw white-quad'а через public Draw, и его материал/occluder
    // тоже должны быть flush-key).
    if ((m_RunActive && (m_CurTexture != s.texture
                         || occ != m_CurOccluder
                         || eff.get() != m_CurMaterial.get()))
        || m_Count >= m_MaxSprites) {
        Flush();
    }
    if (!m_RunActive) {
        m_CurTexture  = s.texture;
        m_CurOccluder = occ;
        m_CurMaterial = eff;
        m_RunActive   = true;
    }

    // Локальные координаты углов относительно pivot (в мировых единицах).
    const Vec2 pivot = s.size * s.origin;
    const Vec2 bl = { -pivot.x,             -pivot.y             };
    const Vec2 br = {  s.size.x - pivot.x,  -pivot.y             };
    const Vec2 tr = {  s.size.x - pivot.x,   s.size.y - pivot.y  };
    const Vec2 tl = { -pivot.x,              s.size.y - pivot.y  };

    // Углы quad'а - Vec3 (per-corner Z). Спрайт - настоящий world-space quad-меш
    // (Unity-parity): углы строятся в мире, проекцию делает реальная камера
    // (u_ViewProj в Sprite-шейдере, ortho или perspective).
    Vec3 cBL, cBR, cTR, cTL;

    const Math::Quat& q   = s.rotation;
    const float       spZ = s.position.z;
    // Quat fast-path detection. q.x == q.y == 0 → чистый Z-rotation (либо
    // identity если ещё и z==0). Доминирующий случай для 2D-сцен.
    const bool pureZ = (q.x == 0.0f && q.y == 0.0f);

    if (pureZ) {
        // Pure-Z (включая identity): cos/sin из quat-компонент напрямую через
        // double-angle: q = (0, 0, sin(θ/2), cos(θ/2)) → cos(θ) = w²-z²,
        // sin(θ) = 2wz. Никакого std::cos/sin вообще. Identity (z=0, w=1) →
        // c=1, sn=0 → чистый translate. Z плоский (= spZ) - 2D в XY-плоскости.
        const float c  = q.w * q.w - q.z * q.z;
        const float sn = 2.0f * q.w * q.z;
        auto xform = [&](Vec2 p) -> Vec3 {
            return { c * p.x - sn * p.y + s.position.x,
                     sn * p.x + c * p.y + s.position.y,
                     spZ };
        };
        cBL = xform(bl);
        cBR = xform(br);
        cTR = xform(tr);
        cTL = xform(tl);
    } else if (s.perspectiveStrength > 0.0f) {
        // LEGACY opt-in (perspectiveStrength > 0): camera-agnostic CPU fake-
        // perspective divide для дешёвого card-flip/coin-spin под ORTHO-камерой.
        // Плоский Z (= spZ). Байт-идентично прежнему поведению. Дефолт ps=0 →
        // этот путь НЕ берётся (см. ветку ниже - настоящая 3D-геометрия).
        const float ps = s.perspectiveStrength;
        auto project3D = [&](Vec2 p) -> Vec3 {
            const Vec3 local{ p.x, p.y, spZ };
            const Vec3 rot   = q * local;   // Quat::operator*(Vec3) - rotate
            float denom = 1.0f + rot.z * ps;
            if (denom < 0.05f) denom = 0.05f;
            const float f = 1.0f / denom;
            return { rot.x * f + s.position.x, rot.y * f + s.position.y, spZ };
        };
        cBL = project3D(bl);
        cBR = project3D(br);
        cTR = project3D(tr);
        cTL = project3D(tl);
    } else {
        // НАСТОЯЩАЯ world-space 3D-геометрия (дефолт, Unity SpriteRenderer):
        // угол = position + q * localOffset, с реальным per-vertex Z. Камера
        // (u_ViewProj) сама даёт перспективу/foreshorten под любым ракурсом -
        // поворот спрайта И поворот камеры складываются корректно. Никакого
        // CPU-фейка. local offset берётся в плоскости спрайта (z=0).
        auto world3D = [&](Vec2 p) -> Vec3 {
            const Vec3 rot = q * Vec3{ p.x, p.y, 0.0f };
            return { rot.x + s.position.x, rot.y + s.position.y, rot.z + spZ };
        };
        cBL = world3D(bl);
        cBR = world3D(br);
        cTR = world3D(tr);
        cTL = world3D(tl);
    }

    // uvRect интерпретируется в **top-down V** convention (engine-wide):
    //   uvRect.y       = top edge of cell (где cellY=0 → top of PNG)
    //   uvRect.y + h   = bottom edge of cell
    //
    // m_NeedsVFlip (cached из device->IsYFlipped()):
    //   - GL/GLES: true. Texture flip'нута на upload → GPU bottom-up.
    //     Compensate: gl.v = 1 - top_down.v.
    //   - Vulkan/D3D/Metal: false. GPU остаётся top-down, передаём uvRect.y
    //     напрямую.
    // ПРИМЕЧАНИЕ: RenderTexture-view (color attachment) сэмплится ЭТИМ ЖЕ путём
    // без спецобработки - RT рендерится в native-ориентации backend'а (на GL
    // world-top → high rows → texture v=1), РОВНО как uploaded-текстура после
    // flip-on-upload (top → v=1). Обе хранятся одинаково относительно конвенции
    // backend'а → один и тот же flip даёт upright. Проверено RenderTests
    // RenderTextureOrientation (round-trip сохраняет ориентацию).
    float u0 = s.uvRect.Left();
    float u1 = s.uvRect.Right();
    float vTop, vBot;
    if (m_NeedsVFlip) {
        vTop = 1.0f - s.uvRect.y;                       // sprite top
        vBot = 1.0f - (s.uvRect.y + s.uvRect.height);   // sprite bottom
    } else {
        vTop = s.uvRect.y;                              // sprite top
        vBot = s.uvRect.y + s.uvRect.height;            // sprite bottom
    }
    if (s.flipX) std::swap(u0, u1);
    if (s.flipY) std::swap(vTop, vBot);

    // Linear-пайплайн: единственная граница записи цвета спрайтов в GPU
    // (SpriteRenderer/particles/tilemap/scene все идут сюда). Toggle OFF → no-op.
    const Fire2D::Color col = ColorPipeline::ToRender(s.color);

    // Углы несут собственный Z (per-vertex). Pure-Z/legacy путь → плоский Z=spZ
    // (как раньше); настоящая 3D-геометрия → реальный Z от поворота. Depth-sort
    // (Scene::Render) сортирует по transform.position().z (центр спрайта) -
    // Unity-parity painter-sort; opaque-материал (zwrite on) разрешает overlap
    // per-pixel на GPU.
    Vertex* v = &m_VertCPU[m_Count * 4];
    v[0] = { cBL, { u0, vBot }, col };
    v[1] = { cBR, { u1, vBot }, col };
    v[2] = { cTR, { u1, vTop }, col };
    v[3] = { cTL, { u0, vTop }, col };
    ++m_Count;
}

void SpriteBatch::Draw(const std::shared_ptr<Texture>& texture,
                       Vec2 position, Vec2 size,
                       Fire2D::Color color, float rotation)
{
    Sprite s;
    s.texture  = texture;
    s.position = Vec3{ position };   // explicit Vec2→Vec3 (z=0 default)
    s.size     = size;
    s.color    = color;
    // Low-level convenience: float rotation - 2D Z-axis angle в радианах.
    s.rotation = Quat::FromAxisAngle(Vec3{ 0.0f, 0.0f, 1.0f }, rotation);
    Draw(s);
}

} // namespace Fire2D::Graphics
