#include "GameScripts.h"

#include "Fire2D/Scene/Serialization.h"

namespace SharedDemo {

class PlayerController : public Fire2D::Behaviour {
    FIRE2D_COMPONENT(PlayerController, Fire2D::Behaviour, "shared_demo.player_controller")
public:
    float speed = 1.0f;
    FIRE2D_SERIALIZE_FIELD(speed)
    int32_t health = 100;
    FIRE2D_SERIALIZE_FIELD(health)
    Fire2D::WeakRef<Fire2D::GameObject> target;
    FIRE2D_SERIALIZE_FIELD(target)

    bool attachSawData = false;

    void OnAttach() override {
        attachSawData = speed == 12.5f && health == 77 && gameObject && target.Get() == gameObject->GetParent();
        Fire2D::Behaviour::OnAttach();
    }
};

} // namespace SharedDemo

bool RegisterSharedDemoTypes() {
    return SharedDemo::PlayerController::Fire2DSceneTypeRegistered;
}

void CreateSharedDemoScene(Fire2D::Scene& scene) {
    using namespace Fire2D;
    auto* root = scene.Instantiate<GameObject>();
    root->name = "Root";
    auto* player = scene.Instantiate<GameObject>();
    player->name = "Player";
    player->SetParent(root);
    player->transform.localPosition = { 3.0f, 4.0f, 5.0f };

    auto* controller = player->AddComponent<SharedDemo::PlayerController>();
    controller->speed = 12.5f;
    controller->health = 77;
    controller->target = root;
}

bool ValidateSharedDemoScene(Fire2D::Scene& scene, std::string& error) {
    using namespace Fire2D;
    for (GameObject* root : scene.GetRootGameObjects()) {
        if (root->name != "Root" || root->GetChildren().size() != 1) continue;
        auto* controller = root->GetChildren()[0]->GetComponent<SharedDemo::PlayerController>();
        if (!controller) continue;
        if (controller->speed != 12.5f || controller->health != 77 || controller->target.Get() != root) {
            error = "serialized fields or object reference differ";
            return false;
        }
        if (!controller->attachSawData) {
            error = "OnAttach ran before the serialized fields were restored";
            return false;
        }
        if (controller->gameObject->transform.localPosition.x != 3.0f) {
            error = "transform differs";
            return false;
        }
        return true;
    }
    error = "PlayerController was not created by GameScripts";
    return false;
}
