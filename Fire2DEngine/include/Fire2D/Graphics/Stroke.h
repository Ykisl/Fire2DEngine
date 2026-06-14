#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LineJoin.h"

#include <memory>

namespace Fire2D::Graphics {

class Material;
class Texture;

// Stroke - параметры обводки для Shape'а в ShapeRenderer / LineBatch.
// Соответствует CSS-style stroke в SVG / Canvas2D.
//
// Простой кейс - белая линия thickness=0.05, Miter:
//   Stroke{}
//
// Color gradient (start → end):
//   Stroke{ .color = Color::Red(), .endColor = Color::Yellow() }
//
// Tiled texture (rope / wire / road / electric arc):
//   auto ropeTex = Assets::LoadTexture("rope.png");
//   Stroke{ .texture = ropeTex, .tileLength = 0.5f, .thickness = 0.2f }
//   // → текстура повторяется каждые 0.5 world units вдоль длины
//
// Custom material (анимированные эффекты, glow, distortion):
//   auto laserMat = std::make_shared<Material>(laserShader);
//   laserMat->SetFloat("u_Scroll", time);
//   Stroke{ .material = laserMat, .thickness = 0.3f }
struct Stroke {
    Fire2D::Color color         = Fire2D::Color::White();
    Fire2D::Color endColor      = Fire2D::Color::White();   // gradient end; = color if no gradient
    float         thickness     = 0.05f;
    LineJoin      join          = LineJoin::Miter;
    float         miterLimit    = 10.0f;
    int           roundSegments = 6;

    // --- Texture / material ----------------------------------------------
    // Опциональная материал-override. Если задан - игнорирует texture/color
    // в свою пользу (caller отвечает за binding всех uniform'ов на material'е).
    std::shared_ptr<Material> material;

    // Опциональная текстура - sampled как `_MainTex` в default Line shader'е.
    // Игнорируется если material set. UV.U идёт вдоль линии, V - поперёк.
    std::shared_ptr<Texture>  texture;

    // tileLength == 0 → stretch (UV.U = 0..1 на всю длину polyline). >0 →
    // tile каждые tileLength world units (UV.U = arcLength / tileLength).
    // Для tiling нужна texture с WrapMode::Repeat - иначе ClampToEdge размажет.
    float                     tileLength = 0.0f;
};

} // namespace Fire2D::Graphics
