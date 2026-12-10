#include "TestHarness.h"

#include <Fire2D/IO/Serialization/Iris.h>
#include <Fire2D/Scene/Serialization.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Scene/TextRenderer.h>
#include <Fire2D/UI/Button.h>
#include <Fire2D/UI/Image.h>
#include <Fire2D/UI/Text.h>
#include <Fire2D/UI/Toggle.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Serialization = Fire2D::IO::Serialization;
namespace Iris = Fire2D::IO::Serialization::Iris;
using namespace Fire2D;

namespace SceneGame {

class PlayerController : public Behaviour {
    FIRE2D_COMPONENT(PlayerController, Behaviour, "scene_tests.player_controller")
public:
    float speed = 1.0f;
    FIRE2D_SERIALIZE_FIELD(speed)
    int32_t health = 100;
    FIRE2D_SERIALIZE_FIELD(health)
    std::vector<int32_t> values{ 1, 2 };
    FIRE2D_SERIALIZE_FIELD(values)
    WeakRef<GameObject> target;
    FIRE2D_SERIALIZE_FIELD(target)
    PlayerController* linked = nullptr;
    FIRE2D_SERIALIZE_FIELD(linked)
    Serialization::AssetRef<Graphics::Texture> portrait;
    FIRE2D_SERIALIZE_FIELD(portrait)

    int attachCount = 0;
    int enableCount = 0;
    int updateCount = 0;
    bool attachSawData = false;

    void OnAttach() override {
        ++attachCount;
        attachSawData = speed == 8.0f && health == 42 && values == std::vector<int32_t>({ 7, 8, 9 }) &&
                        gameObject && gameObject->GetParent() != nullptr && target.Get() == gameObject->GetParent();
        Behaviour::OnAttach();
    }
    void OnEnable() override { ++enableCount; }
    void OnUpdate(float) override { ++updateCount; }
};

class EnemyObject : public GameObject {
    FIRE2D_GAME_OBJECT(EnemyObject, GameObject, "scene_tests.enemy_object")
public:
    int32_t score = 3;
    FIRE2D_SERIALIZE_FIELD(score)

    int initCount = 0;
    bool initSawData = false;

    void OnInit() override {
        ++initCount;
        initSawData = score == 55;
    }
};

class UnregisteredComponent : public Component {};

} // namespace SceneGame

namespace {

GameObject* FindRoot(Scene& scene, std::string_view name) {
    for (GameObject* root : scene.GetRootGameObjects())
        if (root->name == name) return root;
    return nullptr;
}

std::vector<uint8_t> SaveScene(Scene& scene, bool& ok) {
    Iris::Writer iris;
    Serialization::Writer& writer = iris;
    Serialization::Error error;
    ok = SceneSerializer::Write(scene, writer, error);
    CHECK_MSG(error.message.empty(), error.message.c_str());
    auto data = iris.TakeData();
    CHECK(ok && !data.empty());
    return data;
}

std::unique_ptr<Scene> LoadScene(std::span<const uint8_t> data, bool& ok) {
    Iris::Reader iris(data);
    Serialization::Reader& reader = iris;
    Serialization::Error error;
    auto scene = SceneSerializer::Read(reader, error);
    ok = scene != nullptr;
    CHECK_MSG(ok, error.message.c_str());
    return scene;
}

SceneGame::PlayerController* AddPlayer(GameObject& object) {
    return object.AddComponent<SceneGame::PlayerController>();
}

void TestSceneRoundTrip() {
    Test::Suite s("Scene/RoundTrip");
    CHECK(SceneGame::PlayerController::Fire2DSceneTypeRegistered);
    CHECK(SceneGame::EnemyObject::Fire2DSceneTypeRegistered);
    bool listedPlayer = false;
    bool listedEnemy = false;
    for (const auto& info : SceneTypeRegistry::Instance().RegisteredTypes()) {
        listedPlayer |= info.kind == SceneTypeKind::Component &&
                        info.id == SceneGame::PlayerController::Fire2DTypeId() &&
                        info.name == "scene_tests.player_controller";
        listedEnemy |= info.kind == SceneTypeKind::GameObject &&
                       info.id == SceneGame::EnemyObject::Fire2DTypeId();
    }
    CHECK(listedPlayer && listedEnemy);

    Scene scene;
    auto* root = scene.Instantiate<GameObject>();
    root->name = "Root";
    root->transform.localPosition = { 2.0f, 3.0f, 4.0f };

    auto* enemy = scene.Instantiate<SceneGame::EnemyObject>();
    enemy->name = "Enemy";
    enemy->score = 55;
    enemy->SetParent(root);
    enemy->transform.localPosition = { 5.0f, 6.0f, 7.0f };
    enemy->transform.localScale = { 2.0f, 3.0f, 4.0f };

    auto* player = AddPlayer(*enemy);
    player->speed = 8.0f;
    player->health = 42;
    player->values = { 7, 8, 9 };
    player->portrait.uri = "fres://Portraits/Hero";

    auto* disabled = AddPlayer(*root);
    disabled->SetEnabled(false);
    player->target = root;
    player->linked = disabled;
    disabled->target = enemy;
    disabled->linked = player;

    auto* inactive = scene.Instantiate<GameObject>();
    inactive->name = "Inactive";
    auto* inactivePlayer = AddPlayer(*inactive);
    inactive->SetActive(false);

    scene.Update(0.0f);
    bool writeOk = false;
    const auto data = SaveScene(scene, writeOk);
    CHECK(writeOk);

    bool readOk = false;
    auto loaded = LoadScene(data, readOk);
    CHECK(readOk && loaded);
    if (!loaded) return;
    loaded->Update(0.0f);

    auto* loadedRoot = FindRoot(*loaded, "Root");
    CHECK(loadedRoot != nullptr);
    CHECK(loadedRoot && loadedRoot->transform.localPosition.x == 2.0f);
    CHECK(loadedRoot && loadedRoot->GetChildren().size() == 1);
    if (!loadedRoot || loadedRoot->GetChildren().empty()) return;
    auto* loadedEnemy = dynamic_cast<SceneGame::EnemyObject*>(loadedRoot->GetChildren()[0]);
    CHECK(loadedEnemy != nullptr);
    if (!loadedEnemy) return;
    CHECK(loadedEnemy->name == "Enemy");
    CHECK(loadedEnemy->score == 55);
    CHECK(loadedEnemy->initCount == 1 && loadedEnemy->initSawData);
    CHECK(loadedEnemy->transform.localPosition.x == 5.0f);
    CHECK(loadedEnemy->transform.localScale.z == 4.0f);

    auto* loadedPlayer = loadedEnemy->GetComponent<SceneGame::PlayerController>();
    CHECK(loadedPlayer != nullptr);
    if (loadedPlayer) {
        CHECK(loadedPlayer->speed == 8.0f);
        CHECK(loadedPlayer->health == 42);
        CHECK(loadedPlayer->values == std::vector<int32_t>({ 7, 8, 9 }));
        CHECK(loadedPlayer->attachCount == 1);
        CHECK(loadedPlayer->attachSawData);
        CHECK(loadedPlayer->enableCount == 1);
        CHECK(loadedPlayer->updateCount == 1);
        CHECK(loadedPlayer->target.Get() == loadedRoot);
        CHECK(loadedPlayer->portrait.uri == "fres://Portraits/Hero");
    }

    auto* loadedDisabled = loadedRoot->GetComponent<SceneGame::PlayerController>();
    CHECK(loadedDisabled != nullptr);
    if (loadedDisabled) {
        CHECK(!loadedDisabled->IsEnabled());
        CHECK(loadedDisabled->attachCount == 1);
        CHECK(loadedDisabled->enableCount == 0);
        CHECK(loadedDisabled->updateCount == 0);
        CHECK(loadedDisabled->target.Get() == loadedEnemy);
        CHECK(loadedPlayer && loadedPlayer->linked == loadedDisabled);
        CHECK(loadedDisabled->linked == loadedPlayer);
    }

    auto* loadedInactive = FindRoot(*loaded, "Inactive");
    CHECK(loadedInactive != nullptr);
    if (loadedInactive) {
        auto* component = loadedInactive->GetComponent<SceneGame::PlayerController>();
        CHECK(component && !component->IsActiveAndEnabled());
        CHECK(component && component->enableCount == 0);
        CHECK(component && component->updateCount == 0);
    }

    const auto rewritten = SaveScene(*loaded, writeOk);
    CHECK(writeOk && rewritten == data);
}

void TestBuiltinUi() {
    Test::Suite s("Scene/BuiltinUi");
    CHECK(SceneTypeRegistry::Instance().Find(Serialization::TypeIdOf("fire2d.button")) != nullptr);
    CHECK(SceneTypeRegistry::Instance().Find(Serialization::TypeIdOf("fire2d.toggle")) != nullptr);

    Scene scene;
    auto* root = scene.Instantiate<GameObject>();
    root->name = "UI";
    auto addButton = [&](std::string_view name) {
        auto* object = scene.Instantiate<GameObject>();
        object->name = name;
        object->SetParent(root);
        return std::make_pair(object, object->AddComponent<UI::Button>());
    };
    auto [aObject, a] = addButton("A");
    auto [bObject, b] = addButton("B");
    auto* toggleObject = scene.Instantiate<GameObject>();
    toggleObject->name = "Toggle";
    toggleObject->SetParent(root);
    auto* toggle = toggleObject->AddComponent<UI::Toggle>();

    a->interactable = false;
    a->navigation.mode = UI::Navigation::Mode::Explicit;
    a->navigation.selectOnRight = b;
    b->navigation.selectOnLeft = a;
    toggle->isOn = true;
    toggle->normalColor = Color(0.2f, 0.4f, 0.6f, 0.8f);
    toggle->navigation.selectOnUp = a;

    bool writeOk = false;
    const auto data = SaveScene(scene, writeOk);
    bool readOk = false;
    auto loaded = LoadScene(data, readOk);
    CHECK(readOk && loaded);
    if (!loaded) return;
    loaded->Update(0.0f);
    auto* loadedRoot = FindRoot(*loaded, "UI");
    CHECK(loadedRoot && loadedRoot->GetChildren().size() == 3);
    if (!loadedRoot || loadedRoot->GetChildren().size() != 3) return;

    auto* loadedA = loadedRoot->GetChildren()[0]->GetComponent<UI::Button>();
    auto* loadedB = loadedRoot->GetChildren()[1]->GetComponent<UI::Button>();
    auto* loadedToggle = loadedRoot->GetChildren()[2]->GetComponent<UI::Toggle>();
    CHECK(loadedA && loadedB && loadedToggle);
    if (!loadedA || !loadedB || !loadedToggle) return;
    CHECK(!loadedA->interactable);
    CHECK(loadedA->navigation.mode == UI::Navigation::Mode::Explicit);
    CHECK(loadedA->navigation.selectOnRight.Get() == loadedB);
    CHECK(loadedB->navigation.selectOnLeft.Get() == loadedA);
    CHECK(loadedToggle->navigation.selectOnUp.Get() == loadedA);
    CHECK(loadedToggle->isOn);
    CHECK(loadedToggle->normalColor == Color(0.2f, 0.4f, 0.6f, 0.8f));
    CHECK(loadedA->targetGraphic == nullptr);
    CHECK(loadedToggle->checkmark == nullptr);
}

void TestAssetsAndRenderers() {
    Test::Suite s("Scene/AssetsAndRenderers");
    const auto* spriteType = Serialization::TypeRegistry::Instance().Find(Serialization::TypeIdOf("fire2d.sprite_renderer"));
    const auto fieldOrder = [spriteType](const char* name) {
        if (spriteType) {
            for (const auto& field : spriteType->fields)
                if (field.name == name) return field.order;
        }
        return std::size_t(-1);
    };
    CHECK(fieldOrder("sprite") < fieldOrder("color"));
    CHECK(fieldOrder("color") < fieldOrder("flipX"));
    CHECK(fieldOrder("flipX") < fieldOrder("flipY"));
    CHECK(fieldOrder("flipY") < fieldOrder("size"));

    AssetManager* previous = Assets::Current();
    struct RestoreAssets {
        AssetManager* previous;
        ~RestoreAssets() { Assets::SetCurrent(previous); }
    } restore{ previous };

    AssetManager assets;
    Assets::SetCurrent(&assets);
    auto texture = Graphics::Texture::White();
    assets.CacheTexture("tests.white", texture);
    auto clip = std::make_shared<AudioClip>();
    assets.CacheAudioClip("tests.clip", clip);
    {
        Iris::Writer writer;
        CHECK(writer.BeginObject());
        CHECK(Serialization::FieldAdapter<std::shared_ptr<AudioClip>>::Write(Iris::FieldIdOf("clip"), clip, writer));
        CHECK(writer.EndObject());
        const auto data = writer.TakeData();
        Iris::Reader reader(data);
        CHECK(reader.BeginObject());
        std::shared_ptr<AudioClip> loadedClip;
        CHECK(Serialization::FieldAdapter<std::shared_ptr<AudioClip>>::Read(Iris::FieldIdOf("clip"), loadedClip, reader) == Serialization::ReadStatus::Ok);
        CHECK(loadedClip == clip);
        CHECK(reader.EndObject());
        CHECK(reader.Finish());
    }

    Scene scene;
    auto* root = scene.Instantiate<GameObject>();
    root->name = "Assets";
    auto addChild = [&](std::string_view name) {
        auto* object = scene.Instantiate<GameObject>();
        object->name = name;
        object->SetParent(root);
        return object;
    };

    auto* image = addChild("Image")->AddComponent<UI::Image>();
    image->texture = texture;
    image->color = Color(0.1f, 0.2f, 0.3f, 0.4f);
    image->uvRect = { 0.1f, 0.2f, 0.5f, 0.6f };
    image->type = UI::Image::Type::Sliced;
    image->border = { 3.0f, 4.0f, 5.0f, 6.0f };
    image->fillCenter = false;
    image->pixelsPerUnitMultiplier = 1.5f;
    image->flipX = true;
    image->perspectiveStrength = 0.75f;

    Sprite spriteAsset;
    spriteAsset.name = "TestSprite";
    spriteAsset.uri = "tests.sprite";
    spriteAsset.texture = texture;
    spriteAsset.uvRect = { 0.0f, 0.25f, 0.5f, 0.75f };
    spriteAsset.pixelSize = { 64.0f, 32.0f };
    spriteAsset.pivot = { 0.25f, 0.75f };
    assets.RegisterSprite("tests.sprite", spriteAsset);

    auto* sprite = addChild("Sprite")->AddComponent<SpriteRenderer>();
    sprite->sprite = assets.GetSpriteAsset("tests.sprite");
    sprite->size = { 3.0f, 4.0f };
    sprite->flipX = true;
    sprite->sortingLayer = 2;
    sprite->sortingOrder = 7;
    sprite->renderLayer = 5;
    sprite->excludeFromPostFx = true;
    sprite->SetEnabled(false);

    auto* text = addChild("Text")->AddComponent<UI::Text>();
    text->text = "Hello";
    text->color = Color::Red();
    text->fontSize = 48.0f;
    text->alignH = UI::TextAlign::Right;
    text->richText = true;

    auto* worldText = addChild("WorldText")->AddComponent<TextRenderer>();
    worldText->text = "-42";
    worldText->fontSize = 0.75f;
    worldText->alignH = UI::TextAlign::Center;
    worldText->alignV = UI::VertAlign::Bottom;
    worldText->pixelSnap = false;

    bool writeOk = false;
    const auto data = SaveScene(scene, writeOk);
    CHECK(writeOk && !data.empty());
    bool readOk = false;
    auto loaded = LoadScene(data, readOk);
    CHECK(readOk && loaded);
    if (!loaded) return;
    loaded->Update(0.0f);
    auto* loadedRoot = FindRoot(*loaded, "Assets");
    CHECK(loadedRoot && loadedRoot->GetChildren().size() == 4);
    if (!loadedRoot || loadedRoot->GetChildren().size() != 4) return;

    auto* loadedImage = loadedRoot->GetChildren()[0]->GetComponent<UI::Image>();
    auto* loadedSprite = loadedRoot->GetChildren()[1]->GetComponent<SpriteRenderer>();
    auto* loadedText = loadedRoot->GetChildren()[2]->GetComponent<UI::Text>();
    auto* loadedWorldText = loadedRoot->GetChildren()[3]->GetComponent<TextRenderer>();
    CHECK(loadedImage && loadedSprite && loadedText && loadedWorldText);
    if (!loadedImage || !loadedSprite || !loadedText || !loadedWorldText) return;

    CHECK(loadedImage->texture.get() == texture.get());
    CHECK(loadedImage->color == Color(0.1f, 0.2f, 0.3f, 0.4f));
    CHECK(loadedImage->uvRect.x == 0.1f && loadedImage->uvRect.height == 0.6f);
    CHECK(loadedImage->type == UI::Image::Type::Sliced);
    CHECK(loadedImage->border == Math::Vec4(3.0f, 4.0f, 5.0f, 6.0f));
    CHECK(!loadedImage->fillCenter);
    CHECK(loadedImage->pixelsPerUnitMultiplier == 1.5f);
    CHECK(loadedImage->flipX);
    CHECK(loadedImage->perspectiveStrength == 0.75f);

    CHECK(loadedSprite->sprite != nullptr);
    CHECK(loadedSprite->sprite && loadedSprite->sprite->uri == "tests.sprite");
    CHECK(loadedSprite->sprite && loadedSprite->sprite->texture.get() == texture.get());
    CHECK(loadedSprite->size.x == 3.0f && loadedSprite->sprite->pivot.y == 0.75f);
    CHECK(loadedSprite->sprite->uvRect.width == 0.5f);
    CHECK(loadedSprite->flipX);
    CHECK(loadedSprite->sortingLayer == 2 && loadedSprite->sortingOrder == 7);
    CHECK(loadedSprite->renderLayer == 5);
    CHECK(loadedSprite->excludeFromPostFx);
    CHECK(!loadedSprite->IsEnabled());

    CHECK(loadedText->text == "Hello");
    CHECK(loadedText->color == Color::Red());
    CHECK(loadedText->fontSize == 48.0f);
    CHECK(loadedText->alignH == UI::TextAlign::Right);
    CHECK(loadedText->richText);
    CHECK(loadedText->font == nullptr);

    CHECK(loadedWorldText->text == "-42");
    CHECK(loadedWorldText->fontSize == 0.75f);
    CHECK(loadedWorldText->alignV == UI::VertAlign::Bottom);
    CHECK(!loadedWorldText->pixelSnap);
    CHECK(loadedWorldText->font == nullptr);

    {
        auto uncached = std::make_shared<AudioClip>();
        AssetManager empty;
        Assets::SetCurrent(&empty);
        Iris::Writer writer;
        CHECK(writer.BeginObject());
        CHECK(!Serialization::FieldAdapter<std::shared_ptr<AudioClip>>::Write(
            Iris::FieldIdOf("uncached"), uncached, writer));
        CHECK(writer.TakeData().empty());
    }
}

void TestCamera() {
    Test::Suite s("Scene/Camera");
    Scene scene;
    auto* object = scene.Instantiate<GameObject>();
    auto* camera = object->AddComponent<Camera>();
    camera->viewSize = 12.0f;
    camera->zoom = 1.75f;
    camera->projectionType = Graphics::BaseCamera::ProjectionType::Perspective;
    camera->fov = 0.8f;
    camera->nearClipPlane = 0.25f;
    camera->farClipPlane = 350.0f;
    camera->backgroundColor = Color::Hex(0x12345678);
    camera->allowHDR = true;
    camera->frustumCulling = false;

    bool writeOk = false;
    const auto data = SaveScene(scene, writeOk);
    CHECK(writeOk);
    bool readOk = false;
    auto loaded = LoadScene(data, readOk);
    CHECK(readOk && loaded);
    if (!loaded) return;
    loaded->Update(0.0f);
    auto* loadedCamera = loaded->FindComponentsOfType<Camera>().front();
    CHECK(loadedCamera != nullptr);
    if (!loadedCamera) return;
    CHECK(loadedCamera->viewSize == 12.0f);
    CHECK(loadedCamera->zoom == 1.75f);
    CHECK(loadedCamera->projectionType == Graphics::BaseCamera::ProjectionType::Perspective);
    CHECK(loadedCamera->fov == 0.8f);
    CHECK(loadedCamera->nearClipPlane == 0.25f && loadedCamera->farClipPlane == 350.0f);
    CHECK(loadedCamera->backgroundColor == Color::Hex(0x12345678));
    CHECK(loadedCamera->allowHDR && !loadedCamera->frustumCulling);
}

void TestUnknownTypesFailWithoutDataLoss() {
    Test::Suite s("Scene/UnknownTypes");
    {
        Scene scene;
        scene.Instantiate<GameObject>()->AddComponent<SceneGame::UnregisteredComponent>();
        Iris::Writer writer;
        Serialization::Error error;
        CHECK(!SceneSerializer::Write(scene, writer, error));
        CHECK(!error.message.empty());
        CHECK(writer.TakeData().empty());
    }
    {
        Iris::Writer writer;
        CHECK(writer.BeginObject());
        CHECK(writer.Write(Iris::FieldIdOf("format"), "fire2d.scene"));
        CHECK(writer.Write(Iris::FieldIdOf("version"), uint32_t(1)));
        CHECK(writer.BeginArray(Iris::FieldIdOf("objects")));
        CHECK(writer.BeginObject());
        CHECK(writer.Write(Iris::FieldIdOf("id"), Iris::ObjectId(1)));
        CHECK(writer.Write(Iris::FieldIdOf("type"), Iris::TypeIdOf("scene_tests.unknown")));
        CHECK(writer.Write(Iris::FieldIdOf("name"), "Unknown"));
        CHECK(writer.WriteObjectRef(Iris::FieldIdOf("parent"), 0));
        CHECK(writer.Write(Iris::FieldIdOf("active"), true));
        CHECK(writer.EndObject());
        CHECK(writer.EndArray());
        CHECK(writer.EndObject());
        const auto data = writer.TakeData();
        Iris::Reader reader(data);
        Serialization::Error error;
        auto scene = SceneSerializer::Read(reader, error);
        CHECK(!scene);
        CHECK(!error.message.empty());
    }
}

void TestMissingReference() {
    Test::Suite s("Scene/MissingReference");
    Iris::Writer writer;
    CHECK(writer.BeginObject());
    CHECK(writer.Write(Iris::FieldIdOf("format"), "fire2d.scene"));
    CHECK(writer.Write(Iris::FieldIdOf("version"), uint32_t(1)));
    CHECK(writer.BeginArray(Iris::FieldIdOf("objects")));
    CHECK(writer.BeginObject());
    CHECK(writer.Write(Iris::FieldIdOf("id"), Iris::ObjectId(1)));
    CHECK(writer.Write(Iris::FieldIdOf("type"), Serialization::TypeIdOf("fire2d.game_object")));
    CHECK(writer.Write(Iris::FieldIdOf("name"), "Root"));
    CHECK(writer.WriteObjectRef(Iris::FieldIdOf("parent"), 0));
    CHECK(writer.Write(Iris::FieldIdOf("active"), true));
    CHECK(writer.BeginArray(Iris::FieldIdOf("components")));
    CHECK(writer.BeginObject());
    CHECK(writer.Write(Iris::FieldIdOf("id"), Iris::ObjectId(2)));
    CHECK(writer.Write(Iris::FieldIdOf("type"), SceneGame::PlayerController::Fire2DTypeId()));
    CHECK(writer.Write(Iris::FieldIdOf("enabled"), true));
    CHECK(writer.BeginObject(Iris::FieldIdOf("data")));
    CHECK(writer.WriteObjectRef(Iris::FieldIdOf("target"), 999));
    CHECK(writer.EndObject());
    CHECK(writer.EndObject());
    CHECK(writer.EndArray());
    CHECK(writer.EndObject());
    CHECK(writer.EndArray());
    CHECK(writer.EndObject());
    const auto data = writer.TakeData();
    Iris::Reader reader(data);
    Serialization::Error error;
    auto scene = SceneSerializer::Read(reader, error);
    CHECK(!scene);
    CHECK_MSG(error.message == "object reference does not exist", error.message.c_str());
}

} // namespace

void RunSceneSerializationTests() {
    TestSceneRoundTrip();
    TestBuiltinUi();
    TestAssetsAndRenderers();
    TestCamera();
    TestUnknownTypesFailWithoutDataLoss();
    TestMissingReference();
}
