// ActionsDemo - система действий Fire2D:
//
//   * Игра спрашивает действия ("Move", "Jump", "Dash", "Pause"), а не клавиши:
//     одни и те же действия работают с клавиатуры и с любого геймпада.
//   * Подсказки внизу экрана сами переключаются на устройство, которым играют
//     ("Space" <-> "Cross" / "A" / "B" - по семейству геймпада).
//   * Пауза (Esc / Start): меню ходится стрелками, крестовиной и стиком,
//     Enter / Confirm - нажать, Esc / Cancel - назад. Мышь тоже работает.
//   * "Управление": переназначение любой привязки (клавиатура и геймпад - в
//     своих колонках), сохранение в persistentDataPath/controls.cfg,
//     сброс к умолчаниям.
//
// FIRE2D_ACTIONSDEMO_SHOT=<file.png> - открыть экран управления, снять кадр и выйти.

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/Image/PngEncode.h>
#include <Fire2D/Platform/PlatformPaths.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;
using namespace Fire2D::Input;

namespace {

const Color kPanel          = Color::Hex(0x10141FEE);
const Color kButton         = Color::Hex(0x2A3346FF);
const Color kButtonHover    = Color::Hex(0x3A4660FF);
const Color kButtonSelected = Color::Hex(0xE0913AFF);
const Color kButtonPressed  = Color::Hex(0xB06C22FF);
const Color kDim            = Color::Hex(0x8A93A8FF);

std::string ControlsPath() { return Platform::PersistentDataPath() + "/controls.cfg"; }

// Действия игры: один набор, привязки для клавиатуры и любого геймпада.
struct GameActions {
    InputActionMap map{ "Gameplay" };
    InputAction& move  = map.AddVector2("Move").BindVector(Key::W, Key::S, Key::A, Key::D)
                                                .Bind(GamepadControl::LeftStick);
    InputAction& jump  = map.AddButton("Jump").Bind(Key::Space).Bind(GamepadButton::South);
    InputAction& dash  = map.AddButton("Dash").Bind(Key::LShift).Bind(GamepadButton::RightShoulder);
    InputAction& pause = map.AddButton("Pause").Bind(Key::Escape).Bind(GamepadButton::Start);
};

// Меню: свой набор, включается только на паузе.
struct MenuActions {
    InputActionMap map{ "Menu" };
    InputAction& close = map.AddButton("Close").Bind(Key::Escape).Bind(GamepadButton::Start)
                                                 .Bind(GamepadControl::Cancel);
};

std::string SchemeText(const InputActionMap& map) {
    if (map.CurrentScheme() != InputScheme::Gamepad) return "Keyboard & Mouse";
    const Gamepad* pad = map.CurrentGamepad();
    return pad ? pad->Name() + " (" + GamepadDb::FamilyName(pad->Family()) + ")" : "Gamepad";
}

// ===========================================================================

class Director : public GameObject {
public:
    Director(std::shared_ptr<Graphics::Font> font, std::string shot)
        : m_Font(std::move(font)), m_Shot(std::move(shot)) {}

    void OnInit() override {
        m_Menu.map.Disable();
        LoadControls();

        // Игрок - квадрат; арена рисуется Debug-рамкой.
        m_Player = GetScene()->Instantiate<GameObject>();
        auto* sr = m_Player->AddComponent<SpriteRenderer>();
        sr->SetTexture(Graphics::Texture::White());
        sr->size = { 0.9f, 0.9f };
        sr->color = Color::Hex(0x4FC3F7FF);
        m_Sprite = sr;

        m_Events = GetScene()->Instantiate<EventSystem>();
        m_Canvas = GetScene()->Instantiate<Canvas>();
        m_Canvas->referenceResolution = { 1920.0f, 1080.0f };
        m_Canvas->matchWidthOrHeight  = 0.5f;

        m_Hud = MakeText(m_Canvas, "", { 30, 24 }, { 1860, 120 }, 34.0f, { 0, 0 }, TextAlign::Left, VertAlign::Bottom);
        m_Hud->richText = true;
        BuildPauseMenu();
        BuildControls();
        m_PausePanel->SetActive(false);
        m_ControlsPanel->SetActive(false);
    }

    void OnUpdate(float dt) override {
        m_Frame++;
        if (m_RebindFinished) {
            m_Rebind.reset();
            m_RebindFinished = false;
        }

        if (!m_Paused) {
            UpdateGameplay(dt);
            if (m_Actions.pause.IsPressed()) OpenPause();
        } else if (m_Menu.close.IsPressed()) {
            if (m_ControlsPanel->IsActiveSelf()) ShowPause();
            else Resume();
        }
        UpdateHud();
        if (m_ControlsPanel->IsActiveSelf()) RefreshCells();

        if (!m_Shot.empty()) {
            if (m_Frame == 20) OpenPause();
            if (m_Frame == 25) ShowControls();
            if (m_Frame == 45) TakeShot();
        }
    }

private:
    struct Cell {
        InputAction* action;
        int          binding;
        int          part;
        Text*        label;
    };

    // --- Игра --------------------------------------------------------------------
    void UpdateGameplay(float dt) {
        float speed = 6.0f;
        if (m_DashTime > 0.0f) {
            m_DashTime -= dt;
            speed *= 3.0f;
        }
        m_Pos = m_Pos + m_Actions.move.Vector() * speed * dt;
        m_Pos.x = std::clamp(m_Pos.x, -9.0f, 9.0f);
        m_Pos.y = std::clamp(m_Pos.y, -4.0f, 4.0f);

        if (m_Actions.jump.IsPressed() && m_JumpTime <= 0.0f) m_JumpTime = 0.45f;
        if (m_Actions.dash.IsPressed() && m_DashTime <= 0.0f) {
            m_DashTime = 0.18f;
            // Отдача на тот геймпад, которым нажали (клавиатура - без вибрации).
            if (Gamepad* pad = m_Actions.dash.LastGamepad()) pad->SetRumble(0.3f, 0.8f, 0.15f);
        }
        float hop = 0.0f;
        if (m_JumpTime > 0.0f) {
            m_JumpTime -= dt;
            hop = std::sin(3.14159f * (1.0f - std::max(m_JumpTime, 0.0f) / 0.45f)) * 1.6f;
        }
        m_Player->transform.SetPosition(m_Pos + Vec2{ 0.0f, hop });
        m_Sprite->color = m_DashTime > 0.0f ? Color::Hex(0xFFB74DFF) : Color::Hex(0x4FC3F7FF);
        Debug::DrawBox({ -9.6f, -4.6f, 19.2f, 9.2f }, Color::Hex(0x3A4258FF), 0.05f);
    }

    void UpdateHud() {
        auto prompt = [](const char* name, const InputAction& a) {
            return std::string("<color=#8A93A8>") + name + "</color> " + a.DisplayName() + "     ";
        };
        m_Hud->text = prompt("Move", m_Actions.move) + prompt("Jump", m_Actions.jump) +
                      prompt("Dash", m_Actions.dash) + prompt("Pause", m_Actions.pause) +
                      "<br><color=#8A93A8>Device:</color> " + SchemeText(m_Actions.map);
    }

    // --- Меню ----------------------------------------------------------------------
    void OpenPause() {
        m_Paused = true;
        m_Actions.map.Disable();       // игра не видит ввод меню
        m_Menu.map.Enable();           // зажатая Esc / Start не закроет сразу
        ShowPause();
    }

    void ShowPause() {
        m_ControlsPanel->SetActive(false);
        m_PausePanel->SetActive(true);
        m_Events->SetSelected(m_ResumeButton);
    }

    void ShowControls() {
        m_PausePanel->SetActive(false);
        m_ControlsPanel->SetActive(true);
        RefreshCells();
        m_Events->SetSelected(m_FirstCell);
    }

    void Resume() {
        m_Paused = false;
        m_PausePanel->SetActive(false);
        m_ControlsPanel->SetActive(false);
        m_Events->SetSelected(nullptr);
        m_Menu.map.Disable();
        m_Actions.map.Enable();        // Confirm, которым нажали "Resume", не станет прыжком
    }

    void BuildPauseMenu() {
        m_PausePanel = MakePanel({ 640, 560 });
        MakeText(m_PausePanel, "Paused", { 0, 200 }, { 600, 80 }, 64.0f);
        m_ResumeButton = MakeButton(m_PausePanel, "Resume", { 0, 60 }, { 420, 84 }, [this] { Resume(); });
        MakeButton(m_PausePanel, "Controls", { 0, -40 }, { 420, 84 }, [this] { ShowControls(); });
        MakeButton(m_PausePanel, "Quit", { 0, -140 }, { 420, 84 }, [this] { GetScene()->GetApplication()->Quit(); });
    }

    void BuildControls() {
        m_ControlsPanel = MakePanel({ 1320, 900 });
        MakeText(m_ControlsPanel, "Controls", { 0, 380 }, { 1200, 80 }, 60.0f);
        MakeText(m_ControlsPanel, "Enter / Confirm - rebind,  Esc - cancel or back", { 0, 320 }, { 1200, 50 },
                 30.0f, { 0.5f, 0.5f }, TextAlign::Center, VertAlign::Middle, kDim);
        MakeText(m_ControlsPanel, "Keyboard", { 0, 250 }, { 360, 50 }, 34.0f, { 0.5f, 0.5f },
                 TextAlign::Center, VertAlign::Middle, kDim);
        MakeText(m_ControlsPanel, "Gamepad", { 400, 250 }, { 360, 50 }, 34.0f, { 0.5f, 0.5f },
                 TextAlign::Center, VertAlign::Middle, kDim);

        struct Row { const char* name; InputAction* action; int kbPart; bool pad; };
        const Row rows[] = {
            { "Jump",       &m_Actions.jump,  0, true },
            { "Dash",       &m_Actions.dash,  0, true },
            { "Pause",      &m_Actions.pause, 0, true },
            { "Move Up",    &m_Actions.move,  0, true },     // геймпад: стик целиком
            { "Move Down",  &m_Actions.move,  1, false },
            { "Move Left",  &m_Actions.move,  2, false },
            { "Move Right", &m_Actions.move,  3, false },
        };
        float y = 175.0f;
        for (const Row& r : rows) {
            MakeText(m_ControlsPanel, r.name, { -420, y }, { 360, 64 }, 36.0f, { 0.5f, 0.5f },
                     TextAlign::Left, VertAlign::Middle);
            AddCell(*r.action, r.action->BindingIndex(InputScheme::KeyboardMouse), r.kbPart, { 0, y });
            if (r.pad) AddCell(*r.action, r.action->BindingIndex(InputScheme::Gamepad), 0, { 400, y });
            y -= 76.0f;
        }
        MakeButton(m_ControlsPanel, "Reset to defaults", { -200, -380 }, { 380, 76 }, [this] {
            m_Actions.map.ResetOverrides();
            SaveControls();
        });
        MakeButton(m_ControlsPanel, "Back", { 200, -380 }, { 380, 76 }, [this] { ShowPause(); });
    }

    void AddCell(InputAction& action, int binding, int part, Vec2 pos) {
        Text* label = nullptr;
        const size_t index = m_Cells.size();
        GameObject* go = MakeButton(m_ControlsPanel, "", pos, { 360, 64 }, [this, index] { StartRebind(index); }, &label);
        m_Cells.push_back({ &action, binding, part, label });
        if (!m_FirstCell) m_FirstCell = go;
    }

    void RefreshCells() {
        const Gamepad* pad = m_Actions.map.CurrentGamepad();
        for (size_t i = 0; i < m_Cells.size(); ++i) {
            const Cell& c = m_Cells[i];
            if (m_Rebind && m_RebindCell == i && m_Rebind->IsWaiting()) {
                c.label->text = m_Rebind->scheme == InputScheme::Gamepad ? "press a button..." : "press a key...";
                continue;
            }
            const InputBinding& b = c.action->Bindings()[size_t(c.binding)];
            c.label->text = ControlDisplayName(b.parts[c.part], pad) + (b.parts[c.part] == b.defaults[c.part] ? "" : " *");
        }
    }

    void StartRebind(size_t cell) {
        const Cell& c = m_Cells[cell];
        m_RebindCell = cell;
        m_Rebind = std::make_unique<InputRebind>(*c.action, c.binding, c.part);
        m_Rebind->onComplete = [this](InputControl) { SaveControls(); m_RebindFinished = true; };
        m_Rebind->onCancel   = [this] { m_RebindFinished = true; };
    }

    void LoadControls() {
        std::ifstream f(ControlsPath());
        if (!f) return;
        std::stringstream ss;
        ss << f.rdbuf();
        const int n = m_Actions.map.LoadOverrides(ss.str());
        FIRE2D_INFO("controls: " + std::to_string(n) + " overrides from " + ControlsPath());
    }

    void SaveControls() {
        std::ofstream(ControlsPath()) << m_Actions.map.SaveOverrides();
    }

    // --- UI-конструктор ------------------------------------------------------------------
    GameObject* MakePanel(Vec2 size) {
        auto* go = GetScene()->Instantiate<GameObject>();
        go->SetParent(m_Canvas);
        auto* rt = go->AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0.5f, 0.5f };
        rt->sizeDelta = size;
        go->AddComponent<Image>()->color = kPanel;
        return go;
    }

    Text* MakeText(GameObject* parent, const std::string& s, Vec2 pos, Vec2 size, float fontSize,
                   Vec2 anchor = { 0.5f, 0.5f }, TextAlign h = TextAlign::Center, VertAlign v = VertAlign::Middle,
                   Color color = Color::White()) {
        auto* go = GetScene()->Instantiate<GameObject>();
        go->SetParent(parent);
        auto* rt = go->AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = anchor;
        rt->anchoredPosition = pos;
        rt->sizeDelta = size;
        auto* t = go->AddComponent<Text>();
        t->font = m_Font;
        t->text = s;
        t->fontSize = fontSize;
        t->alignH = h;
        t->alignV = v;
        t->color = color;
        return t;
    }

    GameObject* MakeButton(GameObject* parent, const std::string& label, Vec2 pos, Vec2 size,
                           std::function<void()> onClick, Text** outLabel = nullptr) {
        auto* go = GetScene()->Instantiate<GameObject>();
        go->SetParent(parent);
        auto* rt = go->AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = rt->pivot = { 0.5f, 0.5f };
        rt->anchoredPosition = pos;
        rt->sizeDelta = size;
        auto* img = go->AddComponent<Image>();
        img->color = kButton;
        auto* b = go->AddComponent<Button>();
        b->targetGraphic = img;
        b->normalColor   = kButton;
        b->hoverColor    = kButtonHover;
        b->selectedColor = kButtonSelected;
        b->pressedColor  = kButtonPressed;
        b->onClick = std::move(onClick);

        Text* t = MakeText(go, label, { 0, 0 }, { 0, 0 }, 34.0f);
        auto* trt = t->gameObject->GetComponent<RectTransform>();
        trt->anchorMin = { 0, 0 };
        trt->anchorMax = { 1, 1 };
        if (outLabel) *outLabel = t;
        return go;
    }

    void TakeShot() {
        Application* app = GetScene()->GetApplication();
        const std::string path = m_Shot;
        app->CaptureBackbuffer([path, app](const Graphics::PixelReadback& r) {
            if (r.ok) {
                const auto png = IO::EncodePng(r.pixels.data(), r.width, r.height, 4);
                std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                            std::streamsize(png.size()));
            }
            app->Quit();
        });
    }

    std::shared_ptr<Graphics::Font> m_Font;
    std::string m_Shot;
    int         m_Frame = 0;

    GameActions m_Actions;
    MenuActions m_Menu;

    GameObject*     m_Player = nullptr;
    SpriteRenderer* m_Sprite = nullptr;
    Vec2            m_Pos{ 0.0f, 0.0f };
    float           m_JumpTime = 0.0f, m_DashTime = 0.0f;
    bool            m_Paused = false;

    EventSystem* m_Events = nullptr;
    Canvas*      m_Canvas = nullptr;
    Text*        m_Hud = nullptr;
    GameObject*  m_PausePanel = nullptr;
    GameObject*  m_ControlsPanel = nullptr;
    GameObject*  m_ResumeButton = nullptr;
    GameObject*  m_FirstCell = nullptr;

    std::vector<Cell>            m_Cells;
    std::unique_ptr<InputRebind> m_Rebind;
    size_t                       m_RebindCell = 0;
    bool                         m_RebindFinished = false;
};

class ActionsScene : public Scene {
public:
    explicit ActionsScene(std::string shot) : m_Shot(std::move(shot)) {}

    void OnLoad() override {
        auto* cam = Camera::CreateOrthographic(*this, 11.0f);
        cam->backgroundColor = Color::Hex(0x161B29FF);
        auto font = Assets::LoadFont("fres://Fonts/Ui");
        if (!font) FIRE2D_WARN("ActionsDemo: font missing (Windows-only TTF) - text is hidden");
        Instantiate<Director>(font, m_Shot);
    }
    void OnUnload() override {}

private:
    std::string m_Shot;
};

class ActionsDemo : public Application {
public:
    ActionsDemo() : Application(WindowDesc{ "Fire2D - ActionsDemo (input actions)", 1600, 900 }) {}

    void OnInit() override {
        Assets::MountFres("ActionsDemo.fres");
        const char* shot = std::getenv("FIRE2D_ACTIONSDEMO_SHOT");
        LoadScene(std::make_unique<ActionsScene>(shot ? shot : ""));
    }
};

} // namespace

int main(int, char**) {
    ActionsDemo demo;
    demo.Run();
    return 0;
}
