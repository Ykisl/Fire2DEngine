#include "ForwardLightGrid.h"
#include "Fire2D/Scene/Light.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Frustum.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/LightManager.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Fire2D {

Light* Light::CreateDirectional(Scene& scene, const Math::Quat& rotation, Color color, float intensity) {
    auto* go = scene.Instantiate<GameObject>();
    go->name = "Directional Light";
    go->transform.SetRotation(rotation);
    auto* l = go->AddComponent<Light>();
    l->type      = LightType::Directional;
    l->color     = color;
    l->intensity = intensity;
    return l;
}

Light* Light::CreatePoint(Scene& scene, Math::Vec3 position, float range, Color color, float intensity) {
    auto* go = scene.Instantiate<GameObject>();
    go->name = "Point Light";
    go->transform.SetPosition(position);
    auto* l = go->AddComponent<Light>();
    l->type      = LightType::Point;
    l->range     = range;
    l->color     = color;
    l->intensity = intensity;
    return l;
}

bool Light::IsActiveAndEnabled() const {
    return m_Enabled && gameObject && gameObject->IsActiveInHierarchy();
}

void Light::OnAttach() {
    Component::OnAttach();
    if (m_Enabled && gameObject && gameObject->IsActiveInHierarchy()) RegisterIntoManager();
}

void Light::SetEnabled(bool v) {
    if (v == m_Enabled) return;
    m_Enabled = v;
    if (!gameObject || !gameObject->IsActiveInHierarchy()) return;   // подождёт SetActive(true)
    if (v) RegisterIntoManager();
    else   UnregisterFromManager();
}

void Light::OnHierarchyActivityChanged(bool nowActive) {
    if (!m_Enabled) return;
    if (nowActive) RegisterIntoManager();
    else           UnregisterFromManager();
}

void Light::RegisterIntoManager() {
    if (m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (!sc) return;
    sc->LightMgr().Register(this);
    m_Registered = true;
}

void Light::UnregisterFromManager() {
    if (!m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (sc) sc->LightMgr().Unregister(this);
    m_Registered = false;
}

// --- Упаковка в LightConstants ----------------------------------------------

namespace {

Math::Vec4 ToVec4(Math::Vec3 v, float w) { return { v.x, v.y, v.z, w }; }

Math::Vec4 RenderColor(Color c, float scale) {
    const Color r = Graphics::ColorPipeline::ToRender(c);
    return { r.r * scale, r.g * scale, r.b * scale, 1.0f };
}

// A spot occupies a spherical sector. Its maximum projection onto each
// inward plane normal bounds every point in the sector, including the apex.
bool IntersectsLight(const Math::Frustum& view,Math::Vec3 pos,Math::Vec3 fwd,float range,const Light& l) {
    const bool spot=l.type==LightType::Spot;
    const float half=spot ? std::clamp(l.spotAngle,1.f,179.f)*.5f*Math::Deg2Rad : 0.f;
    const float c=std::cos(half),s=std::sin(half);
    for (const auto& plane:view.planes) {
        const float distance=plane.SignedDistance(pos);
        if (distance>=0.f) continue;
        if (distance < -range) return false;
        if (!spot) continue;
        const float dot=std::clamp(Math::Dot(plane.normal,fwd),-1.f,1.f);
        if (dot<c) {
            const float support=std::max(0.f,dot*c+std::sqrt(std::max(0.f,1-dot*dot))*s);
            if (distance+range*support < -1e-5f) return false;
        }
    }
    return true;
}

} // namespace

Graphics::LightConstantsLayout BuildLightConstants(std::span<Light* const> lights,
                                                   const RenderSettings& settings,
                                                   Math::Vec3 cameraPos, float renderAlpha,
                                                   const ShadowFrameData* shadows,
                                                   const Math::Frustum* view, RenderStats* stats) {
    return BuildViewLights(lights,settings,cameraPos,renderAlpha,shadows,view,stats,nullptr);
}

Graphics::LightConstantsLayout BuildViewLights(std::span<Light* const> lights,
    const RenderSettings& settings, Math::Vec3 cameraPos, float renderAlpha,
    const ShadowFrameData* shadows, const Math::Frustum* view, RenderStats* stats,
    ForwardLightGrid* grid) {
    Graphics::LightConstantsLayout out{};

    const float amb = std::max(settings.ambientIntensity, 0.0f);
    out.u_AmbientSky = RenderColor(settings.ambientSkyColor, amb);
    if (settings.ambientMode == AmbientMode::Flat) {
        out.u_AmbientEquator = out.u_AmbientSky;
        out.u_AmbientGround  = out.u_AmbientSky;
    } else {
        out.u_AmbientEquator = RenderColor(settings.ambientEquatorColor, amb);
        out.u_AmbientGround  = RenderColor(settings.ambientGroundColor,  amb);
    }

    if (settings.ambientMode==AmbientMode::Skybox) {
        const auto sky=settings.ResolveSkybox();
        if (const auto* probe=sky.texture ? sky.texture->EnvironmentProbe() : nullptr) {
            const float gain=amb*std::exp2(std::clamp(sky.exposure,-12.f,12.f));
            auto tint=sky.tint*gain;
            const float angle=sky.rotation*0.01745329252f;
            for (size_t i=0;i<probe->coefficients.size();++i) {
                const auto& c=probe->coefficients[i];
                out.u_EnvironmentSH[i]={c.x*tint.x,c.y*tint.y,c.z*tint.z,0};
            }
            out.u_EnvironmentSH[0].w=1;
            out.u_EnvironmentSH[1].w=std::cos(angle);
            out.u_EnvironmentSH[2].w=std::sin(angle);
        }
    }

    struct Item {
        const Light* light;
        Math::Vec3 pos, fwd;
        float distanceSq, importance;
        size_t order;
    };
    std::vector<Item> items;
    items.reserve(lights.size());
    int active=0;
    for (const Light* l : lights) {
        if (!l || !l->IsActiveAndEnabled() || !l->gameObject->IsAlive() || !(l->intensity>0)) continue;
        ++active;
        const bool directional=l->type==LightType::Directional;
        const auto pos=l->gameObject->RenderPosition(renderAlpha);
        const auto fwd=Math::Normalize(l->gameObject->RenderRotation(renderAlpha)*Math::Vec3{0,0,-1});
        const float range=std::max(l->range,1e-4f);
        if (!directional && view && !IntersectsLight(*view,pos,fwd,range,*l)) continue;

        const float d2=directional ? 0.f : Math::LengthSq(pos-cameraPos);
        const auto rgb=RenderColor(l->color,l->intensity);
        // Coverage saturates inside the light volume. A small nearby lamp
        // should not outrank a bright area of the scene just by distance.
        const float r2=range*range;
        const float coverage=directional ? 1.f : r2/(d2+r2);
        const float score=std::max({rgb.x,rgb.y,rgb.z})*coverage;
        items.push_back({l,pos,fwd,std::isfinite(d2) ? d2 : std::numeric_limits<float>::max(),
                         std::isfinite(score) ? score : 0.f,items.size()});
    }
    const size_t count=std::min(items.size(),size_t(Graphics::kMaxLights));
    if (stats) {
        stats->activeLights=active;
        stats->culledLights=active-int(items.size());
        stats->selectedLights=int(count);
        stats->droppedLights=int(items.size()-count);
    }
    const size_t budget = grid ? std::min(items.size(),size_t(kForwardPlusLimit)) : count;
    if (count<items.size()) {
        auto rank=[&](const Item& light) {
            if (shadows && shadows->cascadeCount && shadows->light==light.light) return 2;
            return light.light->type==LightType::Directional ? 1 : 0;
        };
        std::partial_sort(items.begin(),items.begin()+budget,items.end(),[&](const Item& a,const Item& b){
            if (rank(a)!=rank(b)) return rank(a)>rank(b);
            if (a.importance!=b.importance) return a.importance>b.importance;
            return a.order<b.order;
        });
        items.resize(budget);
        static bool warned=false;
        if (!warned && !grid) {
            warned=true;
            FIRE2D_WARN("Light: forward light budget exceeded, selecting the highest priority sources");
        }
    }
    // Preserve the established shader order (directional first, then nearest).
    std::sort(items.begin(),items.begin()+count,[](const Item& a,const Item& b) {
        const bool da=a.light->type==LightType::Directional, db=b.light->type==LightType::Directional;
        if (da!=db) return da;
        if (a.distanceSq!=b.distanceSq) return a.distanceSq<b.distanceSq;
        return a.order<b.order;
    });

    if (grid) {
        grid->lights.clear();
        grid->lights.reserve(budget);
    }
    int n = 0;
    for (const Item& it : items) {
        const Light& l = *it.light;
        ForwardLightGrid::LightData data{};
        data.color   = RenderColor(l.color, l.intensity);
        data.color.w = std::max(l.volumetricIntensity, 0.0f);   // множитель в тумане
        if (l.type == LightType::Directional) {
            data.position    = ToVec4(-it.fwd, 0.0f);   // направление НА свет
            data.attenuation = { 0.0f, 0.0f, 1.0f, 0.0f };
        } else {
            const float range = std::max(l.range, 1e-4f);
            data.position = ToVec4(it.pos, 1.0f);
            float spotScale = 0.0f, spotOffset = 1.0f;
            if (l.type == LightType::Spot) {
                const float outer = std::clamp(l.spotAngle, 1.0f, 179.0f) * 0.5f * Math::Deg2Rad;
                const float inner = std::clamp(l.innerSpotAngle, 0.0f, l.spotAngle) * 0.5f * Math::Deg2Rad;
                const float cosOuter = std::cos(outer);
                const float cosInner = std::cos(inner);
                spotScale  = 1.0f / std::max(cosInner - cosOuter, 1e-4f);
                spotOffset = -cosOuter * spotScale;
                data.axis = ToVec4(-it.fwd, 0.0f);
            }
            data.attenuation = { 1.0f / (range * range), spotScale, spotOffset, 0.0f };
        }
        if (grid) grid->lights.push_back(data);
        if (n >= Graphics::kMaxLights) continue;
        out.u_LightPosition[n] = data.position;
        out.u_LightAttenuation[n] = data.attenuation;
        out.u_LightSpotDir[n] = data.axis;
        out.u_LightColor[n] = data.color;
        if (shadows && shadows->light == it.light && shadows->cascadeCount > 0) {
            out.u_ShadowParams = { float(n + 1), std::clamp(shadows->strength, 0.0f, 1.0f),
                                   float(shadows->cascadeCount), shadows->soft ? 1.0f : 0.0f };
            out.u_ShadowAtlasTexel = shadows->atlasTexel;
            out.u_ShadowFade       = shadows->fade;
            for (int c = 0; c < Graphics::kMaxShadowCascades; ++c) {
                out.u_CascadeSpheres[c] = shadows->spheres[size_t(c)];
                out.u_ShadowMatrix[c]   = shadows->matrices[size_t(c)];
            }
        }
        ++n;
    }
    out.u_LightCount = { float(n), 0.0f, 0.0f, 0.0f };
    return out;
}

} // namespace Fire2D
