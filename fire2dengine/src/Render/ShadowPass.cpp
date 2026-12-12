#include "Fire2D/Render/ShadowPass.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/InstanceConstants.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "../Scene/BuiltinPassDraw.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/OccluderStencil.h"   // StencilDisabled
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/ShadowCascades.h"
#include "Fire2D/Graphics/ShadowMap.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Frustum.h"
#include "Fire2D/RHI/ClearFlags.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <typeinfo>
#include <vector>

namespace Fire2D::Render {

namespace {

// Первый включённый направленный свет с тенями (порядок регистрации).
const Light* FindShadowLight(Scene& scene) {
    scene.LightMgr().Compact();
    for (const Light* l : scene.LightMgr().Active()) {
        if (!l || !l->IsActiveAndEnabled() || !l->gameObject || !l->gameObject->IsAlive()) continue;
        if (l->type != LightType::Directional || l->shadows == LightShadows::None) continue;
        if (l->intensity <= 0.0f || l->shadowStrength <= 0.0f) continue;
        return l;
    }
    return nullptr;
}

struct Caster {
    Renderer*                   renderer;
    std::optional<Math::Bounds> bounds;
    Graphics::Mesh* mesh=nullptr;
    bool twoSided=false;
    Math::Mat4 model{};
};

// Only opaque built-in depth draws have identical inputs apart from the
// transform. Leave custom passes, cutouts, skinned and multi-slot meshes alone.
void PrepareInstance(Caster& c) {
    if (typeid(*c.renderer)!=typeid(MeshRenderer)) return;
    auto& r=static_cast<MeshRenderer&>(*c.renderer);
    auto* mesh=r.mesh.get();
    if (!mesh || mesh->SubMeshCount()!=1 || !mesh->IndexBuffer() || !mesh->VertexBuffer() ||
        !detail::CanDrawBuiltinPassWith(*mesh)) return;
    auto* source=r.MaterialFor(0);
    if (!source || source->RenderQueue()>=2500 || source->IsKeywordEnabled("ALPHA_TEST") ||
        source->FindPass(Graphics::ShaderLightMode::ShadowCaster)>=0) return;
    const auto* shader=source->GetShader();
    const int forward=shader ? shader->FindPass(Graphics::ShaderLightMode::Forward) : -1;
    c.twoSided=r.shadowCastingMode==ShadowCastingMode::TwoSided ||
        (forward>=0 && shader->PassCullMode(uint32_t(forward))==RHI::CullMode::Off);
    c.mesh=mesh;
    c.model=r.LocalToWorldMatrix();
}

void CollectCasters(Scene& scene,std::vector<Caster>& out,bool instancing) {
    scene.RendererMgr().Compact();
    out.clear();
    for (Renderer* r : scene.RendererMgr().Active()) {
        if (!r || !r->IsEnabled() || !r->gameObject || !r->gameObject->IsAlive()) continue;
        if (!r->gameObject->IsActiveInHierarchy()) continue;
        if (r->shadowCastingMode == ShadowCastingMode::Off || !r->CanCastShadows()) continue;
        out.push_back({ r, r->WorldBounds() });
        if (instancing) PrepareInstance(out.back());
    }
    if (instancing) {
        std::stable_sort(out.begin(),out.end(),[](const Caster& a,const Caster& b) {
            if (a.mesh!=b.mesh) return std::less<Graphics::Mesh*>{}(a.mesh,b.mesh);
            return a.twoSided<b.twoSided;
        });
    }
}

// Отбрасыватели каскада: объект задевает бесконечный цилиндр вдоль луча
// света вокруг каскада (сечение ортокамеры - квадрат halfSize, описанный
// круг - halfSize * sqrt(2)). Остальные тень в этот каскад не бросят ни при
// какой глубине - не растягивают её и не рисуются.
void CascadeCasters(const std::vector<Caster>& casters, Math::Vec3 center,
                    Math::Vec3 lightForward, float halfSize,std::vector<const Caster*>& out) {
    out.clear();
    const float radius = halfSize * 1.4143f;
    for (const Caster& c : casters) {
        if (c.bounds) {
            const Math::Vec3 v    = c.bounds->center - center;
            const Math::Vec3 perp = v - lightForward * Math::Dot(v, lightForward);
            const float      r    = Math::Length(c.bounds->extents);
            if (Math::Dot(perp, perp) > (radius + r) * (radius + r)) continue;
        }
        out.push_back(&c);
    }
}

// Половина глубины ортокамеры каскада: сфера + отбрасыватели вдоль луча
// (тень от объекта вне сферы, но между светом и ней, не должна пропасть).
float DepthHalfRange(const std::vector<const Caster*>& casters, Math::Vec3 center,
                     Math::Vec3 lightForward, float halfSize) {
    float range = halfSize;
    for (const Caster* cp : casters) {
        const Caster& c = *cp;
        if (!c.bounds) continue;
        const Math::Vec3 e = c.bounds->extents;
        const float d  = Math::Dot(c.bounds->center - center, lightForward);
        const float pe = std::abs(lightForward.x) * e.x + std::abs(lightForward.y) * e.y
                       + std::abs(lightForward.z) * e.z;
        range = std::max(range, std::max(std::abs(d - pe), std::abs(d + pe)));
    }
    return range * 1.01f + 0.01f;
}

} // namespace

struct ShadowPass::Scratch {
    std::vector<Caster> casters;
    std::vector<const Caster*> local;
    std::vector<Math::Mat4> models;
    std::shared_ptr<Graphics::Material> materials[2];

    void Draw(const Math::Frustum& frustum,float alpha,ShadowStats::Cascade& stats) {
        std::erase_if(local,[&](const Caster* c){return c->bounds && !frustum.Intersects(*c->bounds);});
        stats.casters=uint32_t(local.size());
        for (size_t first=0;first<local.size();) {
            const Caster& c=*local[first];
            size_t end=first+1;
            if (c.mesh) {
                while (end<local.size() && local[end]->mesh==c.mesh && local[end]->twoSided==c.twoSided) ++end;
            }
            if (end-first>1 && Graphics::InstanceConstantsUbo()) {
                auto& material=materials[c.twoSided];
                if (!material) {
                    auto shader=Graphics::BuiltinShaders::ShadowCaster(c.twoSided);
                    if (shader && shader->KeywordBit("INSTANCING_ON"))
                        material=std::make_shared<Graphics::Material>(shader);
                }
                if (material) {
                    models.clear();
                    for (size_t k=first;k<end;++k) models.push_back(local[k]->model);
                    Graphics::DrawMeshInstanced(*c.mesh,0,*material,models);
                    const auto chunk=Graphics::kMaxInstancesPerBatch;
                    stats.batched+=uint32_t(models.size());
                    stats.batches+=uint32_t((models.size()+chunk-1)/chunk);
                    first=end;
                    continue;
                }
            }
            for (;first<end;++first) local[first]->renderer->RenderShadowCaster(alpha);
        }
    }
};
ShadowPass::ShadowPass() : m_Scratch(std::make_unique<Scratch>()) {}
ShadowPass::~ShadowPass() = default;

void ShadowPass::Invalidate() {
    m_Stats={};
    m_Scratch->materials[0].reset();
    m_Scratch->materials[1].reset();
    m_Atlas.reset();
    m_AtlasW = m_AtlasH = 0;
}

void ShadowPass::Render(Scene& scene, Graphics::BaseCamera* camera, uint32_t viewW, uint32_t viewH) {
    scene.m_ShadowFrame = {};
    m_Stats={};
    RHI::IRenderDevice* device = Graphics::CurrentDevice();
    if (!device) return;
    // Пустая карта - и когда теней нет, и на время прохода (атлас - цель, не вход).
    Graphics::SetGlobalTexture(Graphics::kShadowMapTextureName, Graphics::EmptyShadowMap());

    const Light* sun = camera ? FindShadowLight(scene) : nullptr;
    if (!sun) return;
    auto& casters=m_Scratch->casters;
    CollectCasters(scene,casters,device->IsFeatureSupported(RHI::DeviceFeature::Instancing));

    const RenderSettings& rs = scene.renderSettings;
    Graphics::ShadowCascadeSettings cs;
    cs.shadowDistance = rs.shadowDistance;
    cs.cascadeCount   = rs.shadowCascades;
    cs.resolution     = std::clamp<uint32_t>(rs.shadowResolution, 128u, 8192u);
    cs.splits[0] = rs.shadowCascades == 2 ? rs.shadowCascade2Split : rs.shadowCascade4Split.x;
    cs.splits[1] = rs.shadowCascade4Split.y;
    cs.splits[2] = rs.shadowCascade4Split.z;

    const float      alpha     = Graphics::RenderAlpha();
    const Math::Quat lightRot  = sun->gameObject->RenderRotation(alpha);
    const Math::Vec3 lightFwd  = Math::Normalize(lightRot * Math::Vec3{ 0.0f, 0.0f, -1.0f });

    camera->SetViewport(viewW, viewH);   // aspect кадра (камера ещё не рисовала)
    std::array<Graphics::ShadowCascade, Graphics::kMaxShadowCascades> cascades{};
    const int count = Graphics::ComputeShadowCascades(*camera, lightRot, cs, cascades);
    const Graphics::ShadowAtlasLayout layout = Graphics::MakeShadowAtlasLayout(count, cs.resolution);

    if (!m_Atlas || m_AtlasW != layout.Width() || m_AtlasH != layout.Height()) {
        Graphics::RenderTextureOptions o;
        o.colorFormat    = RHI::PixelFormat::Unknown;   // только глубина
        o.hasDepth       = true;
        o.depthAsTexture = true;
        o.depthCompare   = true;
        o.filter         = RHI::TextureFilter::Linear;
        o.debugName      = "ShadowAtlas";
        m_Atlas  = Graphics::RenderTexture::Create(layout.Width(), layout.Height(), o);
        m_AtlasW = layout.Width();
        m_AtlasH = layout.Height();
        if (!m_Atlas) { m_AtlasW = m_AtlasH = 0; return; }
    }

    Graphics::BaseCamera* savedMain = Graphics::MainCamera();
    device->BindRenderTarget(m_Atlas->Handle());
    device->SetStencilState(Graphics::StencilDisabled());
    RHI::DepthState ds;
    ds.testEnabled  = true;
    ds.writeEnabled = true;
    ds.compare      = RHI::CompareOp::LessEqual;
    device->SetDepthState(ds);
    device->Clear(RHI::ClearFlag_Depth);

    const bool zeroToOne = device->ClipSpaceDepthZeroToOne();
    ShadowFrameData frame;
    frame.light        = sun;
    frame.strength     = sun->shadowStrength;
    frame.soft         = sun->shadows == LightShadows::Soft;
    frame.cascadeCount = count;
    m_Stats.count=count;

    Graphics::BaseCamera lightCam;
    for (int c = 0; c < count; ++c) {
        const Graphics::ShadowCascade& sc = cascades[size_t(c)];
        lightCam.SetViewport(layout.tile, layout.tile);
        lightCam.SetOrthographic(sc.halfSize * 2.0f);
        auto& local=m_Scratch->local;
        CascadeCasters(casters, sc.center, lightFwd, sc.halfSize,local);
        lightCam.farClipPlane = DepthHalfRange(local, sc.center, lightFwd, sc.halfSize);
        lightCam.SetRotation(lightRot);
        lightCam.SetPosition(sc.center);
        Graphics::SetMainCamera(&lightCam);   // u_ViewProj = камера света каскада
        device->SetViewport(layout.TileViewport(c));

        // Константы отбрасывателя: луч и сдвиг против acne в мировых единицах
        // (параметры света - в текселях этого каскада). По нормали - на
        // диагональ текселя; мягкая тень берёт выборки за +-1 тексель - сдвиг
        // на радиус фильтра больше (как URP).
        const float kernel = frame.soft ? 2.5f : 1.0f;
        Graphics::LightConstantsLayout lc{};
        lc.u_ShadowCasterLight = { -lightFwd.x, -lightFwd.y, -lightFwd.z, 0.0f };
        lc.u_ShadowCasterBias  = { sun->shadowBias * sc.texelSize * kernel,
                                   sun->shadowNormalBias * sc.texelSize * 1.41421356f * kernel,
                                   0.0f, 0.0f };
        Graphics::UploadLightConstants(lc);

        m_Scratch->Draw(lightCam.ViewFrustum(),alpha,m_Stats.cascades[size_t(c)]);

        frame.spheres[size_t(c)]  = { sc.center.x, sc.center.y, sc.center.z,
                                      sc.selectRadius * sc.selectRadius };
        frame.matrices[size_t(c)] = layout.ClipToAtlas(c, zeroToOne) * lightCam.ViewProjection();
    }

    Graphics::SetMainCamera(savedMain);
    device->BindRenderTarget(nullptr);

    const float w = float(layout.Width()), h = float(layout.Height());
    frame.atlasTexel = { 1.0f / w, 1.0f / h, w, h };
    const float fadeEnd   = std::max(cs.shadowDistance, 1e-3f);
    const float fadeStart = fadeEnd * 0.9f;
    frame.fade = { 1.0f / (fadeEnd - fadeStart), -fadeStart / (fadeEnd - fadeStart), 0.0f, 0.0f };

    scene.m_ShadowFrame = frame;
    Graphics::SetGlobalTexture(Graphics::kShadowMapTextureName, m_Atlas->DepthAsTexture());
}

} // namespace Fire2D::Render
