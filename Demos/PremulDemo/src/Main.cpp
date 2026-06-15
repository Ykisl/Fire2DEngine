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
        m_Cam.MakeMain();
        m_Straight = Assets::LoadTexture("fres://st/glow");
        m_Premul   = Assets::LoadTexture("fres://pm/glow");
        FIRE2D_INFO(std::string("glow textures loaded: straight.IsPremultiplied=") +
                    (m_Straight && m_Straight->IsPremultiplied() ? "1" : "0") +
                    "  premul.IsPremultiplied=" +
                    (m_Premul && m_Premul->IsPremultiplied() ? "1" : "0"));
    }

    void OnRender() override {
        m_Batch.Begin();
        auto draw = [&](const std::shared_ptr<Graphics::Texture>& t, Vec2 pos) {
            if (!t) return;
            Graphics::Sprite s;
            s.texture  = t;
            s.position = Vec3{ pos };
            s.size     = { 4.0f, 4.0f };   // крупно + linear-фильтр → край виден
            s.color    = Color::White();
            m_Batch.Draw(s);
        };
        draw(m_Straight, { -2.4f, 0.0f });   // ЛЕВО: straight → тёмная окантовка
        draw(m_Premul,   {  2.4f, 0.0f });   // ПРАВО: premul → чистый край
        m_Batch.End();
    }

private:
    Graphics::BaseCamera                 m_Cam;
    Graphics::SpriteBatch              m_Batch{ 16 };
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
        // Светлый фон - тёмная окантовка straight-версии хорошо видна.
        GetScene().clearColor = { 0.78f, 0.80f, 0.84f, 1.0f };
        Instantiate<PremulScene>();
    }
};

int main(int, char**) {
    PremulDemo demo;
    demo.Run();
    return 0;
}
