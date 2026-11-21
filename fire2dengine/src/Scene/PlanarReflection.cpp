#include "Fire2D/Scene/PlanarReflection.h"

#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Scene/Camera.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

namespace {

bool HasSampler(const Graphics::Material& m, const std::string& name) {
    const Graphics::Shader* s = m.GetShader();
    if (!s) return false;
    for (const auto& sb : s->Samplers())
        if (sb.name == name) return true;
    return false;
}

} // namespace

void PlanarReflection::OnStart() {
    Scene* scene = gameObject ? gameObject->GetScene() : nullptr;
    if (!scene) return;
    auto* go = scene->Instantiate<GameObject>();
    go->name = "PlanarReflectionCamera";
    go->SetParent(gameObject);
    m_Camera = go->AddComponent<Camera>();
    m_Camera->onPreRender  = [this] { UpdateCamera(); };
    m_Camera->onPostRender = [this] { BuildPyramid(); };
    EnsureTexture();
}

void PlanarReflection::OnLateUpdate(float) {
    EnsureTexture();
    AssignToMaterials();
}

void PlanarReflection::EnsureTexture() {
    if (!m_Camera) return;
    const Graphics::BaseCamera* main = Graphics::MainCamera();
    if (!main || main == m_Camera) return;
    const float k = std::clamp(resolutionScale, 0.05f, 1.0f);
    const uint32_t w = std::max(1u, uint32_t(float(main->ViewportWidth()) * k));
    const uint32_t h = std::max(1u, uint32_t(float(main->ViewportHeight()) * k));
    const int levels = std::clamp(blurLevels, 0, 6);
    if (m_Texture && m_W == w && m_H == h && m_Levels == levels && m_Depth == depthTexture) return;
    Graphics::RenderTextureOptions o;
    o.colorFormat = hdr && Graphics::IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)
                  ? RHI::PixelFormat::RGBA16F : RHI::PixelFormat::RGBA8;
    o.hasDepth       = true;
    o.depthAsTexture = depthTexture;
    o.filter         = RHI::TextureFilter::Linear;
    o.debugName      = "PlanarReflection";
    m_Texture = Graphics::RenderTexture::Create(w, h, o);
    m_W = w;
    m_H = h;
    m_Levels = levels;
    m_Depth  = depthTexture;
    m_Camera->targetTexture = m_Texture;

    // Пирамида размытия: уровень i - вдвое меньше предыдущего.
    m_Pyramid.clear();
    Graphics::RenderTextureOptions po;
    po.colorFormat = o.colorFormat;
    po.filter      = RHI::TextureFilter::Linear;
    po.debugName   = "PlanarReflectionBlur";
    uint32_t lw = w, lh = h;
    for (int i = 0; i < levels; ++i) {
        lw = std::max(1u, lw / 2);
        lh = std::max(1u, lh / 2);
        m_Pyramid.push_back(Graphics::RenderTexture::Create(lw, lh, po));
    }
}

void PlanarReflection::BuildPyramid() {
    if (m_Pyramid.empty() || !m_Texture) return;
    if (!m_Downsample) {
        auto shader = Graphics::BuiltinShaders::Bloom();   // без keyword'ов - 13 выборок, вдвое меньше
        if (!shader) return;
        m_Downsample = std::make_shared<Graphics::Material>(shader);
    }
    Graphics::RenderTexture* src = m_Texture.get();
    for (auto& level : m_Pyramid) {
        if (!level) return;
        m_Downsample->SetVec4("_TexelSize", { 1.0f / float(src->Width()), 1.0f / float(src->Height()),
                                              float(src->Width()), float(src->Height()) });
        Graphics::Blit(*src, *level, *m_Downsample);
        src = level.get();
    }
}

void PlanarReflection::AssignToMaterials() {
    if (!m_Texture || !gameObject) return;
    auto tex = m_Texture->AsTexture();
    auto assign = [&](const std::shared_ptr<Graphics::Material>& m) {
        if (m && HasSampler(*m, textureName)) m->SetTexture(textureName, tex, 0);
    };
    // Параметры отражения - тем же материалам (поля без такого свойства - no-op).
    const Math::Vec3 n = Math::Normalize(gameObject->transform.up());
    const float      d = -Math::Dot(n, gameObject->transform.position());
    Math::Mat4 inv = Math::Mat4::Identity();
    if (m_Camera) inv = Math::Mat4::Inverse(m_Camera->ViewProjection());
    const RHI::IRenderDevice* dev = Graphics::CurrentDevice();
    const bool zeroToOne = dev && dev->ClipSpaceDepthZeroToOne();
    auto params = [&](const std::shared_ptr<Graphics::Material>& m) {
        if (!m || !HasSampler(*m, textureName)) return;
        for (int i = 0; i < int(m_Pyramid.size()); ++i)
            if (m_Pyramid[size_t(i)] && HasSampler(*m, textureName + std::to_string(i + 1)))
                m->SetTexture(textureName + std::to_string(i + 1), m_Pyramid[size_t(i)]->AsTexture(), 0);
        if (m_Depth && HasSampler(*m, textureName + "Depth"))
            m->SetTexture(textureName + "Depth", m_Texture->DepthAsTexture(), 0);
        for (int c = 0; c < 4; ++c)
            m->SetVec4(textureName + "InvVP" + std::to_string(c),
                       { inv(c, 0), inv(c, 1), inv(c, 2), inv(c, 3) });
        m->SetVec4(textureName + "Plane", { n.x, n.y, n.z, d });
        m->SetVec4(textureName + "Params", { zeroToOne ? 1.0f : 0.0f, float(m_Pyramid.size()),
                                             float(m_W), float(m_H) });
    };
    for (Renderer* r : gameObject->GetComponents<Renderer>()) {
        assign(r->material);
        params(r->material);
        if (auto* mr = dynamic_cast<MeshRenderer*>(r))
            for (const auto& m : mr->materials) { assign(m); params(m); }
    }
}

void PlanarReflection::UpdateCamera() {
    const Graphics::BaseCamera* main = Graphics::MainCamera();
    if (!m_Camera || !main || main == m_Camera || !gameObject) return;

    // Плоскость зеркала: dot(n, p) + d = 0, видимая сторона - по нормали.
    const Math::Vec3 n  = Math::Normalize(gameObject->transform.up());
    const Math::Vec3 p0 = gameObject->transform.position();
    const float      d  = -Math::Dot(n, p0);
    const Math::Mat4 mirror = Math::Mat4::Reflection({ n.x, n.y, n.z, d });

    // Двойник: тот же объектив, мир отражён плоскостью (вид = вид главной * R),
    // позиция - отражённая (u_CameraPos, сортировка, затухание огней).
    m_Camera->projectionType = main->projectionType;
    m_Camera->fov            = main->fov;
    m_Camera->nearClipPlane  = main->nearClipPlane;
    m_Camera->farClipPlane   = main->farClipPlane;
    m_Camera->zoom           = main->zoom;
    m_Camera->SetViewSize(main->ViewSize());
    m_Camera->backgroundColor      = main->backgroundColor;
    m_Camera->clearFlags           = main->clearFlags;
    m_Camera->transparencySortMode = main->transparencySortMode;
    m_Camera->cullingMask          = cullingMask;

    const Math::Vec3 eye = main->Position();
    const Math::Vec3 reflectedEye = eye - n * (2.0f * (Math::Dot(n, eye) + d));
    m_Camera->SetPosition(reflectedEye);
    m_Camera->SetRotation(main->Rotation());
    const Math::Mat4 view = main->View() * mirror;
    m_Camera->worldToCameraOverride = view;

    // Отсечение: плоскость (чуть выше зеркала) в пространстве камеры -
    // плоскости переводятся обратно-транспонированной матрицей вида.
    const Math::Vec4 planeWorld{ n.x, n.y, n.z, d - clipPlaneOffset };
    const Math::Vec4 planeCam = Math::Mat4::Inverse(view).Transposed() * planeWorld;
    m_Camera->projectionOverride.reset();
    m_Camera->projectionOverride = m_Camera->CalculateObliqueMatrix(planeCam);
}

} // namespace Fire2D
