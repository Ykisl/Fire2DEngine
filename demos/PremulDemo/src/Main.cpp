// Демо premultiplied-alpha: одна halo-prone текстура (ярко-жёлтый диск на
// ЧЁРНО-прозрачном фоне, мягкий alpha-край), запечённая дважды.
//
//   ЛЕВО  - straight-alpha .ftex (без флага). При linear-фильтрации мягкого
//           края straight-blend подмешивает чёрный RGB прозрачных текселей →
//           ТЁМНАЯ ОКАНТОВКА (halo) вокруг диска.
//   ПРАВО - premultiplied .ftex (флаг PremulAlpha → SpriteBatch ставит
//           premul-blend srcColor=One). RGB уже ×alpha, прозрачные тексели
//           вносят 0 → край ЧИСТЫЙ, без тёмного ореола.
//
// На светлом фоне разница в крае хорошо видна. Premul-нога независима от
// linear-пайплайна (тут linear OFF - изолируем именно premul-blend).

#include <Fire2D/Fire2D.h>

#include <memory>
#include <string>

using namespace Fire2D;
using namespace Fire2D::Math;

class PremulScene : public GameObject {
public:
    void OnStart() override {
        m_Cam.SetViewSize(6.0f);
        // Светлый фон - тёмная окантовка straight-версии хорошо видна.
        m_Cam.backgroundColor = { 0.78f, 0.80f, 0.84f, 1.0f };
        m_Cam.MakeMain();
        m_Straight = Assets::LoadTexture("fres://st/glow");
        m_Premul   = Assets::LoadTexture("fres://pm/glow");
        FIRE2D_INFO(std::string("glow textures loaded: straight.IsPremultiplied=") +
                    (m_Straight && m_Straight->IsPremultiplied() ? "1" : "0") +
                    "  premul.IsPremultiplied=" +
                    (m_Premul && m_Premul->IsPremultiplied() ? "1" : "0"));

        // Спавним по SpriteRenderer на каждую текстуру - заменяет рукописный
        // SpriteBatch + OnRender. Premul-флаг внутри Texture уважается батчем.
        SpawnQuad(m_Straight, { -2.4f, 0.0f });   // ЛЕВО: straight → тёмная окантовка
        SpawnQuad(m_Premul,   {  2.4f, 0.0f });   // ПРАВО: premul → чистый край
    }

private:
    void SpawnQuad(std::shared_ptr<Graphics::Texture> tex, Vec2 pos) {
        if (!tex) return;
        auto* go = GetScene()->Instantiate<GameObject>();
        auto* sr = go->AddComponent<SpriteRenderer>();
        sr->SetTexture(std::move(tex));
        sr->size    = { 4.0f, 4.0f };
        sr->color   = Color::White();
        go->transform.SetPosition(pos);
    }

    Graphics::BaseCamera                 m_Cam;
    std::shared_ptr<Graphics::Texture> m_Straight;
    std::shared_ptr<Graphics::Texture> m_Premul;
};

class PremulDemo : public Application {
public:
    PremulDemo()
        : Application(WindowDesc{
              "Fire2D - premul-alpha   LEFT = straight (dark halo)   RIGHT = premultiplied (clean)",
              1100, 560 }) {}

    void OnInit() override {
        Assets::MountFres("PremulDemo.fres");
        Instantiate<PremulScene>();
    }
};

int main(int, char**) {
    PremulDemo demo;
    demo.Run();
    return 0;
}
