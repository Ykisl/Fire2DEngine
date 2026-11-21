#include "Fire2D/Graphics/LensFlareData.h"

namespace Fire2D::Graphics {

std::shared_ptr<LensFlareData> LensFlareData::Spotlight() {
    auto d = std::make_shared<LensFlareData>();
    auto add = [&](LensFlareElement e) { d->elements.push_back(e); };
    LensFlareElement e;

    // Ядро источника и засветка вокруг: горячее белое пятно + широкий холодный ореол.
    e = {}; e.shape = LensFlareShape::Glow; e.color = HDRColor(Color::Hex(0xFFFFFFFF), 4.0f);
    e.size = 0.025f; e.softness = 0.2f;                                  add(e);
    e = {}; e.shape = LensFlareShape::Glow; e.color = HDRColor(Color::Hex(0xDDE6FFFF), 0.0f);
    e.size = 0.18f; e.softness = 0.9f;                                   add(e);
    e = {}; e.shape = LensFlareShape::Glow; e.color = HDRColor(Color::Hex(0xB8C8FFFF), -3.0f);
    e.size = 0.8f; e.softness = 1.0f;                                    add(e);   // вуаль на весь кадр
    // Лучи звезды - тонкие, мягкие.
    e = {}; e.shape = LensFlareShape::Starburst; e.color = HDRColor(Color::Hex(0xFFFFFFFF), -1.5f);
    e.size = 0.2f; e.rays = 18; e.rotation = 8.0f;                       add(e);
    // Анаморфная полоса (синеватая, как у анаморфного объектива).
    e = {}; e.shape = LensFlareShape::Streak; e.color = HDRColor(Color::Hex(0x6E9CFFFF), -1.0f);
    e.size = 0.014f; e.aspect = 60.0f;                                   add(e);
    e = {}; e.shape = LensFlareShape::Streak; e.color = HDRColor(Color::Hex(0xBFD2FFFF), 0.0f);
    e.size = 0.005f; e.aspect = 80.0f;                                   add(e);
    // Призраки диафрагмы на оси через центр кадра.
    struct Ghost { float pos, size; uint32_t hex; float stops; };
    const Ghost ghosts[] = {
        { 0.45f, 0.03f, 0x9AF0FFFF, -4.0f }, { 0.78f, 0.05f, 0xFF9AD8FF, -4.5f },
        { 1.25f, 0.08f, 0x9AFFB8FF, -4.8f }, { 1.55f, 0.025f, 0xFFE09AFF, -3.8f },
        { 1.85f, 0.12f, 0x9AB8FFFF, -5.2f }, { 2.25f, 0.04f, 0xFFB09AFF, -4.4f },
    };
    for (const Ghost& g : ghosts) {
        e = {}; e.shape = LensFlareShape::Polygon; e.color = HDRColor(Color::Hex(g.hex), g.stops);
        e.position = g.pos; e.size = g.size; e.sides = 6; e.softness = 0.45f; e.chromatic = 0.05f;
        e.rotation = 12.0f;
        add(e);
    }
    // Гало - еле заметное радужное кольцо вокруг центра кадра.
    e = {}; e.shape = LensFlareShape::Ring; e.color = HDRColor(Color::Hex(0xFFFFFFFF), -10.0f);
    e.position = 1.0f; e.size = 0.38f; e.ringWidth = 0.1f; e.softness = 0.8f; e.chromatic = 0.03f;
    add(e);
    return d;
}

} // namespace Fire2D::Graphics
