#include "Fire2D/Scene/Serialization/AssetAdapters.h"
#include "Fire2D/Scene/Serialization/BuiltinAdapters.h"
#include "Fire2D/Scene/Serialization/SceneTypeRegistry.h"
#include "Fire2D/Scene/Camera.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Scene/RenderSettings.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/SpriteRenderer.h"
#include "Fire2D/Scene/TextRenderer.h"
#include "Fire2D/UI/Button.h"
#include "Fire2D/UI/Image.h"
#include "Fire2D/UI/Selectable.h"
#include "Fire2D/UI/Text.h"
#include "Fire2D/UI/Toggle.h"

namespace Fire2D::IO::Serialization {
template<> struct FieldAdapter<Fire2D::SkyboxMaterial> {
    static bool Write(FieldId id,const SkyboxMaterial& value,Writer& writer) {
        return writer.WriteAssetRef(id,value.uri);
    }
    static ReadStatus Read(FieldId id,SkyboxMaterial& value,Reader& reader) {
        std::string key;
        auto status=reader.ReadAssetRef(id,key);
        if (status!=ReadStatus::Ok) return status;
        value={key,{}};
        if (auto* manager=Fire2D::Assets::Current(); manager && !key.empty())
            value.material=manager->LoadMaterial(key);
        return status;
    }
};

template<> struct FieldAdapter<Fire2D::EnvironmentMap> {
    static bool Write(FieldId id, const EnvironmentMap& value, Writer& writer) {
        return writer.WriteAssetRef(id, value.uri);
    }
    static ReadStatus Read(FieldId id, EnvironmentMap& value, Reader& reader) {
        std::string key;
        const auto status = reader.ReadAssetRef(id, key);
        if (status != ReadStatus::Ok) return status;
        value = {key, {}};
        if (auto* manager = Fire2D::Assets::Current(); manager && !key.empty())
            value.texture = manager->LoadTexture(key);
        return status;
    }
};
}

namespace Fire2D {

using IO::Serialization::TypeIdOf;

namespace {

bool RegisterPhysics2D() {
    auto& fields=TypeRegistry::Instance();
    auto& scene=SceneTypeRegistry::Instance();
    const auto body=TypeIdOf("fire2d.body2d"), rigid=TypeIdOf("fire2d.rigidbody2d");
    const auto collider=TypeIdOf("fire2d.collider2d"), box=TypeIdOf("fire2d.box_collider2d");
    const auto circle=TypeIdOf("fire2d.circle_collider2d");
    bool ok=fields.RegisterType<Body2D>(body,"Body2D");
    ok &= fields.RegisterField(body,"velocity",&Body2D::velocity);
    ok &= fields.RegisterEnumField(body,"interpolation",&Body2D::interpolation,0,{
        {"None",static_cast<int64_t>(BodyInterpolation::None)},
        {"Interpolate",static_cast<int64_t>(BodyInterpolation::Interpolate)}});
    ok &= fields.RegisterType<Rigidbody2D,Body2D>(rigid,"Rigidbody2D",body);
    ok &= fields.RegisterField(rigid,"mass",&Rigidbody2D::mass);
    ok &= fields.RegisterField(rigid,"isKinematic",&Rigidbody2D::isKinematic);
    ok &= fields.RegisterField(rigid,"useGravity",&Rigidbody2D::useGravity);
    ok &= fields.RegisterField(rigid,"gravity",&Rigidbody2D::gravity);
    ok &= fields.RegisterField(rigid,"linearDrag",&Rigidbody2D::linearDrag);
    ok &= fields.RegisterField(rigid,"angularVelocity",&Rigidbody2D::angularVelocity);
    ok &= fields.RegisterField(rigid,"angularDrag",&Rigidbody2D::angularDrag);
    ok &= fields.RegisterField(rigid,"inertia",&Rigidbody2D::inertia);
    ok &= fields.RegisterField(rigid,"restitution",&Rigidbody2D::restitution);
    ok &= fields.RegisterField(rigid,"useCCD",&Rigidbody2D::useCCD);
    ok &= fields.RegisterField(rigid,"ccdMinSpeed",&Rigidbody2D::ccdMinSpeed);
    ok &= scene.RegisterComponentFactory<Rigidbody2D>(rigid,"Rigidbody2D");

    ok &= fields.RegisterType<Collider>(collider,"Collider2D");
    ok &= fields.RegisterField(collider,"isTrigger",&Collider::isTrigger);
    ok &= fields.RegisterField(collider,"offset",&Collider::offset);
    ok &= fields.RegisterField(collider,"friction",&Collider::friction);
    ok &= fields.RegisterType<BoxCollider,Collider>(box,"BoxCollider2D",collider);
    ok &= fields.RegisterField(box,"size",&BoxCollider::size);
    ok &= scene.RegisterComponentFactory<BoxCollider>(box,"BoxCollider2D");
    ok &= fields.RegisterType<CircleCollider,Collider>(circle,"CircleCollider2D",collider);
    ok &= fields.RegisterField(circle,"radius",&CircleCollider::radius);
    ok &= scene.RegisterComponentFactory<CircleCollider>(circle,"CircleCollider2D");
    return ok;
}

bool RegisterNavigation() {
    using UI::Navigation;
    auto& registry = TypeRegistry::Instance();
    const TypeId id = TypeIdOf("fire2d.navigation");
    bool ok = registry.RegisterType<Navigation>(id, "Navigation");
    ok &= registry.RegisterEnumField(id, "mode", &Navigation::mode, 0, {
        { "None", static_cast<int64_t>(Navigation::Mode::None) },
        { "Automatic", static_cast<int64_t>(Navigation::Mode::Automatic) },
        { "Horizontal", static_cast<int64_t>(Navigation::Mode::Horizontal) },
        { "Vertical", static_cast<int64_t>(Navigation::Mode::Vertical) },
        { "Explicit", static_cast<int64_t>(Navigation::Mode::Explicit) },
    });
    ok &= registry.RegisterField(id, "selectOnUp", &Navigation::selectOnUp);
    ok &= registry.RegisterField(id, "selectOnDown", &Navigation::selectOnDown);
    ok &= registry.RegisterField(id, "selectOnLeft", &Navigation::selectOnLeft);
    ok &= registry.RegisterField(id, "selectOnRight", &Navigation::selectOnRight);
    return ok;
}

bool RegisterSelectable() {
    using UI::Selectable;
    const TypeId id = TypeIdOf("fire2d.selectable");
    bool ok = TypeRegistry::Instance().RegisterType<Selectable>(id, "Selectable");
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "interactable", &Selectable::interactable);
    ok &= fields.RegisterField(id, "targetGraphic", &Selectable::targetGraphic);
    ok &= fields.RegisterField(id, "normalColor", &Selectable::normalColor);
    ok &= fields.RegisterField(id, "hoverColor", &Selectable::hoverColor);
    ok &= fields.RegisterField(id, "pressedColor", &Selectable::pressedColor);
    ok &= fields.RegisterField(id, "selectedColor", &Selectable::selectedColor);
    ok &= fields.RegisterField(id, "disabledColor", &Selectable::disabledColor);
    ok &= fields.RegisterField(id, "navigation", &Selectable::navigation);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Selectable>(id, "Selectable");
    return ok;
}

bool RegisterButton() {
    using UI::Button;
    const TypeId id = TypeIdOf("fire2d.button");
    bool ok = TypeRegistry::Instance().RegisterType<Button, UI::Selectable>(
        id, "Button", TypeIdOf("fire2d.selectable"));
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Button>(id, "Button");
    return ok;
}

bool RegisterToggle() {
    using UI::Toggle;
    const TypeId id = TypeIdOf("fire2d.toggle");
    bool ok = TypeRegistry::Instance().RegisterType<Toggle, UI::Selectable>(
        id, "Toggle", TypeIdOf("fire2d.selectable"));
    ok &= TypeRegistry::Instance().RegisterField(id, "isOn", &Toggle::isOn);
    ok &= TypeRegistry::Instance().RegisterField(id, "checkmark", &Toggle::checkmark);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Toggle>(id, "Toggle");
    return ok;
}

bool RegisterBehaviourAndGraphic() {
    bool ok = TypeRegistry::Instance().RegisterType<Behaviour>(TypeIdOf("fire2d.behaviour"), "Behaviour");
    ok &= TypeRegistry::Instance().RegisterType<UI::Graphic, Behaviour>(
        TypeIdOf("fire2d.graphic"), "Graphic", TypeIdOf("fire2d.behaviour"));
    return ok;
}

bool RegisterImage() {
    using UI::Image;
    const TypeId id = TypeIdOf("fire2d.image");
    bool ok = TypeRegistry::Instance().RegisterType<Image, UI::Graphic>(
        id, "Image", TypeIdOf("fire2d.graphic"));
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "texture", &Image::texture);
    ok &= fields.RegisterField(id, "color", &Image::color);
    ok &= fields.RegisterField(id, "uvRect", &Image::uvRect);
    ok &= fields.RegisterEnumField(id, "type", &Image::type, 0, {
        { "Simple", static_cast<int64_t>(Image::Type::Simple) },
        { "Sliced", static_cast<int64_t>(Image::Type::Sliced) },
    });
    ok &= fields.RegisterField(id, "border", &Image::border);
    ok &= fields.RegisterField(id, "fillCenter", &Image::fillCenter);
    ok &= fields.RegisterField(id, "pixelsPerUnitMultiplier", &Image::pixelsPerUnitMultiplier);
    ok &= fields.RegisterField(id, "flipX", &Image::flipX);
    ok &= fields.RegisterField(id, "flipY", &Image::flipY);
    ok &= fields.RegisterField(id, "perspectiveStrength", &Image::perspectiveStrength);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Image>(id, "Image");
    return ok;
}

bool RegisterText() {
    using UI::Text;
    const TypeId id = TypeIdOf("fire2d.text");
    bool ok = TypeRegistry::Instance().RegisterType<Text, UI::Graphic>(
        id, "Text", TypeIdOf("fire2d.graphic"));
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "font", &Text::font);
    ok &= fields.RegisterField(id, "text", &Text::text);
    ok &= fields.RegisterField(id, "color", &Text::color);
    ok &= fields.RegisterField(id, "fontSize", &Text::fontSize);
    ok &= fields.RegisterField(id, "alignH", &Text::alignH);
    ok &= fields.RegisterField(id, "alignV", &Text::alignV);
    ok &= fields.RegisterField(id, "richText", &Text::richText);
    ok &= fields.RegisterField(id, "pixelSnap", &Text::pixelSnap);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Text>(id, "Text");
    return ok;
}

bool RegisterRenderSettings() {
    const TypeId id = TypeIdOf("fire2d.render_settings");
    auto& fields = TypeRegistry::Instance();
    bool ok = fields.RegisterType<RenderSettings>(id, "RenderSettings");
    ok &= fields.RegisterEnumField(id, "ambientMode", &RenderSettings::ambientMode, 0, {
        { "Trilight", static_cast<int64_t>(AmbientMode::Trilight) },
        { "Flat", static_cast<int64_t>(AmbientMode::Flat) },
        { "Skybox", static_cast<int64_t>(AmbientMode::Skybox) },
    });
    ok &= fields.RegisterField(id, "ambientSkyColor", &RenderSettings::ambientSkyColor);
    ok &= fields.RegisterField(id, "ambientEquatorColor", &RenderSettings::ambientEquatorColor);
    ok &= fields.RegisterField(id, "ambientGroundColor", &RenderSettings::ambientGroundColor);
    ok &= fields.RegisterField(id, "ambientIntensity", &RenderSettings::ambientIntensity);
    ok &= fields.RegisterField(id, "shadowDistance", &RenderSettings::shadowDistance);
    ok &= fields.RegisterField(id, "shadowCascades", &RenderSettings::shadowCascades);
    ok &= fields.RegisterField(id, "shadowResolution", &RenderSettings::shadowResolution);
    ok &= fields.RegisterField(id, "shadowCascade2Split", &RenderSettings::shadowCascade2Split);
    ok &= fields.RegisterEnumField(id, "reflectionMode", &RenderSettings::reflectionMode, 0, {
        {"Skybox", static_cast<int64_t>(ReflectionMode::Skybox)},
        {"Custom", static_cast<int64_t>(ReflectionMode::Custom)},
        {"Off", static_cast<int64_t>(ReflectionMode::Off)},
    });
    ok &= fields.RegisterField(id, "reflectionMap", &RenderSettings::reflectionMap);
    ok &= fields.RegisterField(id, "reflectionIntensity", &RenderSettings::reflectionIntensity);
    ok &= fields.RegisterField(id, "highQualityReflections", &RenderSettings::highQualityReflections);
    ok &= fields.RegisterField(id, "skyboxMaterial", &RenderSettings::skyboxMaterial);
    ok &= fields.RegisterField(id, "skybox", &RenderSettings::skybox);
    ok &= fields.RegisterField(id, "skyboxTint", &RenderSettings::skyboxTint);
    ok &= fields.RegisterField(id, "skyboxExposure", &RenderSettings::skyboxExposure);
    ok &= fields.RegisterField(id, "skyboxRotation", &RenderSettings::skyboxRotation);
    ok &= fields.RegisterField(id, "shadowCascade4Split", &RenderSettings::shadowCascade4Split);
    return ok;
}

bool RegisterCamera() {
    const TypeId baseId = TypeIdOf("fire2d.base_camera");
    const TypeId id = TypeIdOf("fire2d.camera");
    bool ok = TypeRegistry::Instance().RegisterType<Graphics::BaseCamera>(baseId, "BaseCamera");
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(baseId, "viewSize", &Graphics::BaseCamera::viewSize);
    ok &= fields.RegisterField(baseId, "zoom", &Graphics::BaseCamera::zoom);
    ok &= fields.RegisterEnumField(baseId, "projectionType", &Graphics::BaseCamera::projectionType, 0, {
        { "Orthographic", static_cast<int64_t>(Graphics::BaseCamera::ProjectionType::Orthographic) },
        { "Perspective", static_cast<int64_t>(Graphics::BaseCamera::ProjectionType::Perspective) },
    });
    ok &= fields.RegisterField(baseId, "fov", &Graphics::BaseCamera::fov);
    ok &= fields.RegisterField(baseId, "nearClipPlane", &Graphics::BaseCamera::nearClipPlane);
    ok &= fields.RegisterField(baseId, "farClipPlane", &Graphics::BaseCamera::farClipPlane);
    using Clear = Graphics::CameraClearFlags;
    ok &= fields.RegisterEnumField(baseId, "clearFlags", &Graphics::BaseCamera::clearFlags, 0, {
        {"Skybox", static_cast<int64_t>(Clear::Skybox)},
        {"Solid Color", static_cast<int64_t>(Clear::SolidColor)},
        {"Depth Only", static_cast<int64_t>(Clear::Depth)},
        {"Nothing", static_cast<int64_t>(Clear::Nothing)},
    });
    ok &= fields.RegisterField(baseId, "backgroundColor", &Graphics::BaseCamera::backgroundColor);
    ok &= fields.RegisterField(baseId, "allowHDR", &Graphics::BaseCamera::allowHDR);
    ok &= fields.RegisterField(baseId, "allowMSAA", &Graphics::BaseCamera::allowMSAA);
    ok &= fields.RegisterField(baseId, "cullingMask", &Graphics::BaseCamera::cullingMask);
    ok &= fields.RegisterField(baseId, "frustumCulling", &Graphics::BaseCamera::frustumCulling);
    ok &= TypeRegistry::Instance().RegisterType<Camera, Graphics::BaseCamera>(id, "Camera", baseId);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Camera>(id, "Camera");
    return ok;
}

bool RegisterLight() {
    const TypeId id = TypeIdOf("fire2d.light");
    auto& fields = TypeRegistry::Instance();
    bool ok = fields.RegisterType<Light>(id, "Light");
    ok &= fields.RegisterEnumField(id, "type", &Light::type, 0, {
        { "Directional", static_cast<int64_t>(LightType::Directional) },
        { "Point", static_cast<int64_t>(LightType::Point) },
        { "Spot", static_cast<int64_t>(LightType::Spot) },
    });
    ok &= fields.RegisterField(id, "color", &Light::color);
    ok &= fields.RegisterField(id, "intensity", &Light::intensity);
    ok &= fields.RegisterField(id, "range", &Light::range);
    ok &= fields.RegisterField(id, "spotAngle", &Light::spotAngle);
    ok &= fields.RegisterField(id, "innerSpotAngle", &Light::innerSpotAngle);
    ok &= fields.RegisterField(id, "volumetricIntensity", &Light::volumetricIntensity);
    ok &= fields.RegisterEnumField(id, "shadows", &Light::shadows, 0, {
        { "None", static_cast<int64_t>(LightShadows::None) },
        { "Hard", static_cast<int64_t>(LightShadows::Hard) },
        { "Soft", static_cast<int64_t>(LightShadows::Soft) },
    });
    ok &= fields.RegisterField(id, "shadowStrength", &Light::shadowStrength);
    ok &= fields.RegisterField(id, "shadowBias", &Light::shadowBias);
    ok &= fields.RegisterField(id, "shadowNormalBias", &Light::shadowNormalBias);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<Light>(id, "Light");
    return ok;
}

bool RegisterRenderer() {
    const TypeId id = TypeIdOf("fire2d.renderer");
    bool ok = TypeRegistry::Instance().RegisterType<Renderer>(id, "Renderer");
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "material", &Renderer::material);
    ok &= fields.RegisterField(id, "sortingLayer", &Renderer::sortingLayer);
    ok &= fields.RegisterField(id, "sortingOrder", &Renderer::sortingOrder);
    ok &= fields.RegisterField(id, "renderLayer", &Renderer::renderLayer);
    ok &= fields.RegisterEnumField(id, "shadowCastingMode", &Renderer::shadowCastingMode, 0, {
        { "Off", static_cast<int64_t>(ShadowCastingMode::Off) },
        { "On", static_cast<int64_t>(ShadowCastingMode::On) },
        { "Two Sided", static_cast<int64_t>(ShadowCastingMode::TwoSided) },
        { "Shadows Only", static_cast<int64_t>(ShadowCastingMode::ShadowsOnly) },
    });
    ok &= fields.RegisterField(id, "receiveShadows", &Renderer::receiveShadows);
    return ok;
}

bool RegisterMeshRenderer() {
    const TypeId id = TypeIdOf("fire2d.mesh_renderer");
    auto& fields = TypeRegistry::Instance();
    bool ok = fields.RegisterType<MeshRenderer, Renderer>(id, "MeshRenderer", TypeIdOf("fire2d.renderer"));
    ok &= fields.RegisterField(id, "mesh", &MeshRenderer::mesh);
    ok &= fields.RegisterField(id, "materials", &MeshRenderer::materials);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<MeshRenderer>(id, "MeshRenderer");
    return ok;
}

bool RegisterSpriteRenderer() {
    const TypeId id = TypeIdOf("fire2d.sprite_renderer");
    bool ok = TypeRegistry::Instance().RegisterType<SpriteRenderer, Renderer>(
        id, "SpriteRenderer", TypeIdOf("fire2d.renderer"));
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "sprite", &SpriteRenderer::sprite);
    ok &= fields.RegisterField(id, "color", &SpriteRenderer::color);
    ok &= fields.RegisterField(id, "flipX", &SpriteRenderer::flipX);
    ok &= fields.RegisterField(id, "flipY", &SpriteRenderer::flipY);
    ok &= fields.RegisterField(id, "size", &SpriteRenderer::size);
    ok &= fields.RegisterField(id, "excludeFromPostFx", &SpriteRenderer::excludeFromPostFx);
    ok &= fields.RegisterField(id, "occluderAlphaTest", &SpriteRenderer::occluderAlphaTest);
    ok &= fields.RegisterField(id, "perspectiveStrength", &SpriteRenderer::perspectiveStrength);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<SpriteRenderer>(id, "SpriteRenderer");
    return ok;
}

bool RegisterTextRenderer() {
    const TypeId id = TypeIdOf("fire2d.text_renderer");
    bool ok = TypeRegistry::Instance().RegisterType<TextRenderer, Renderer>(
        id, "TextRenderer", TypeIdOf("fire2d.renderer"));
    auto& fields = TypeRegistry::Instance();
    ok &= fields.RegisterField(id, "font", &TextRenderer::font);
    ok &= fields.RegisterField(id, "text", &TextRenderer::text);
    ok &= fields.RegisterField(id, "color", &TextRenderer::color);
    ok &= fields.RegisterField(id, "fontSize", &TextRenderer::fontSize);
    ok &= fields.RegisterField(id, "alignH", &TextRenderer::alignH);
    ok &= fields.RegisterField(id, "alignV", &TextRenderer::alignV);
    ok &= fields.RegisterField(id, "richText", &TextRenderer::richText);
    ok &= fields.RegisterField(id, "pixelSnap", &TextRenderer::pixelSnap);
    ok &= SceneTypeRegistry::Instance().RegisterComponentFactory<TextRenderer>(id, "TextRenderer");
    return ok;
}

} // namespace

void RegisterBuiltinSceneTypes() {
    static const bool registered = [] {
        bool ok = SceneTypeRegistry::Instance().RegisterGameObject<GameObject>(
            TypeIdOf("fire2d.game_object"), "GameObject");
        ok &= RegisterNavigation();
        ok &= RegisterSelectable();
        ok &= RegisterButton();
        ok &= RegisterToggle();
        ok &= RegisterBehaviourAndGraphic();
        ok &= RegisterPhysics2D();
        ok &= RegisterRenderSettings();
        ok &= RegisterCamera();
        ok &= RegisterLight();
        ok &= RegisterImage();
        ok &= RegisterText();
        ok &= RegisterRenderer();
        ok &= RegisterSpriteRenderer();
        ok &= RegisterMeshRenderer();
        ok &= RegisterTextRenderer();
        return ok;
    }();
    (void)registered;
}

} // namespace Fire2D
