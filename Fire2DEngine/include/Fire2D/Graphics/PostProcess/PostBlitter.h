#pragma once

#include "Fire2D/Fire2DExport.h"

#include <memory>

namespace Fire2D::Graphics {

class Texture;
class Material;
class Mesh;
class RenderTexture;

// Внутренний примитив post-пайплайна: владеет ОДНИМ fullscreen clip-space
// quad'ом ([-1,1] NDC) и блитит source-текстуру через материал в dst RT.
//
// V-инвариант (критично): используется СЫРОЙ Primitives::Quad + Mesh::Draw,
// НИКОГДА не SpriteBatch/SDFTextBatch (те применяют m_NeedsVFlip к top-down
// UV и внесли бы вертикальный флип). GLES3 RT-текстуры хранятся bottom-up,
// quad пары clip-bottom↔uv.v=0 → dst row N == src row N на каждой стадии,
// ориентация инвариантна при любом числе RT→RT блитов. Пост-шейдеры обязаны
// иметь passthrough clip-space VS (a_Pos уже NDC, без u_ViewProj).
class FIRE2D_EXPORT PostBlitter {
public:
    PostBlitter();
    ~PostBlitter();

    PostBlitter(const PostBlitter&)            = delete;
    PostBlitter& operator=(const PostBlitter&) = delete;

    // Биндит dst как render target, ставит mat._MainTex = src, рисует
    // fullscreen quad через mat, затем dst.Resolve() (no-op для non-MSAA).
    // mask (опц.) биндится как _PostFxMask по имени (как _MainTex) - шейдеры
    // без этого сэмплера игнорируют его (no-op в Material::Apply); nullptr →
    // не биндим (свойство остаётся на дефолте "black" = эффект везде).
    void Blit(const std::shared_ptr<Texture>& src, RenderTexture& dst, Material& mat,
              const std::shared_ptr<Texture>& mask = nullptr);

private:
    void EnsureQuad();
    std::shared_ptr<Mesh> m_Quad;   // общий FullscreenQuad() (см. Blit.h); strong-ref
};

} // namespace Fire2D::Graphics
