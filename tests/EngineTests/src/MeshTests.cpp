// MeshTests - 3D-модели и освещение без GPU:
//   * .fmesh: ParseFmesh (валидный blob + битые варианты);
//   * фикстуры, которые при билде кукает НАСТОЯЩИЙ Fire2DMeshc из glTF / OBJ /
//     FBX (tests/EngineTests/meshes -> FIRE2D_TEST_MESH_OUT): иерархия, оси и
//     единицы, UV, материалы, текстуры (встроенные / ссылки), обход граней;
//   * Math::Bounds;
//   * Light + LightManager + BuildLightConstants (упаковка UBO освещения);
//   * MeshRenderer: материалы по сабмешам, очередь;
//   * reflection built-in SimpleLit (layout = VertexLit, keywords).
// GPU-часть (Mesh::FromFmesh, освещённые пиксели) - в RenderTests.

#include "TestHarness.h"

#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/IO/Mesh/Fmesh.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/LightManager.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Shading/ShaderAsset.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace Fire2D::Shading {
    extern const std::uint8_t kShader_SimpleLit[]; extern const std::size_t kShader_SimpleLit_Size;
}

using namespace Fire2D;

namespace {

std::vector<uint8_t> ReadBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}

#if defined(FIRE2D_TEST_MESH_SRC) && defined(FIRE2D_TEST_MESH_OUT)
#define FIRE2D_HAS_MESH_FIXTURES 1
std::string Src(const char* name) { return std::string(FIRE2D_TEST_MESH_SRC) + "/" + name; }
std::string Out(const char* name) { return std::string(FIRE2D_TEST_MESH_OUT) + "/" + name; }
#endif

// Минимальный валидный .fmesh: один треугольник, один материал, без текстур.
std::vector<uint8_t> MakeTriangleFmesh() {
    IO::FmeshVertex v[3] = {};
    const float pos[3][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
    for (int i = 0; i < 3; ++i) {
        std::memcpy(v[i].position, pos[i], sizeof pos[i]);
        v[i].normal[2] = 1.0f;
        for (float& c : v[i].color) c = 1.0f;
    }
    const uint16_t idx[4] = { 0, 1, 2, 0 };   // 3 индекса + выравнивание
    IO::FmeshSubMesh sm{ 0, 3, 0, 0 };
    IO::FmeshMaterial mat{};
    mat.nameOffset = 0; mat.nameLength = 4;
    for (float& c : mat.baseColor) c = 1.0f;
    mat.baseColorTexture = -1;
    const char names[] = "Mat0";

    std::vector<uint8_t> b(sizeof(IO::FmeshHeader));
    IO::FmeshHeader h{};
    std::memcpy(h.magic, IO::kFmeshBinaryMagic, 4);
    h.version = IO::kFmeshBinaryVersion;
    h.vertexCount = 3; h.vertexStride = sizeof(IO::FmeshVertex);
    h.indexCount = 3; h.subMeshCount = 1; h.materialCount = 1;
    h.boundsMax[0] = 1; h.boundsMax[1] = 1;
    auto put = [&](const void* p, size_t n) {
        const auto* c = static_cast<const uint8_t*>(p); b.insert(b.end(), c, c + n);
    };
    h.vertexOffset   = uint32_t(b.size()); put(v, sizeof v);
    h.indexOffset    = uint32_t(b.size()); put(idx, sizeof idx);
    h.subMeshOffset  = uint32_t(b.size()); put(&sm, sizeof sm);
    h.materialOffset = uint32_t(b.size()); put(&mat, sizeof mat);
    h.textureOffset  = uint32_t(b.size());
    h.stringsOffset  = uint32_t(b.size()); h.stringsSize = 4; put(names, 4);
    h.dataOffset     = uint32_t(b.size());
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

template<typename T>
void Patch(std::vector<uint8_t>& b, size_t offset, T value) { std::memcpy(b.data() + offset, &value, sizeof value); }

IO::FmeshHeader HeaderOf(const std::vector<uint8_t>& b) {
    IO::FmeshHeader h; std::memcpy(&h, b.data(), sizeof h); return h;
}

bool Parses(const std::vector<uint8_t>& b) {
    IO::FmeshView v; return IO::ParseFmesh(b.data(), b.size(), v);
}

float Len(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// Каждый треугольник CCW снаружи: геометрическая нормаль смотрит туда же, куда
// нормали вершин (иначе отсечение задних граней съело бы модель).
bool WindingMatchesNormals(const IO::FmeshView& v) {
    for (uint32_t t = 0; t + 2 < v.header.indexCount; t += 3) {
        const IO::FmeshVertex a = v.Vertex(v.Index(t)), b = v.Vertex(v.Index(t + 1)), c = v.Vertex(v.Index(t + 2));
        const float e1[3] = { b.position[0] - a.position[0], b.position[1] - a.position[1], b.position[2] - a.position[2] };
        const float e2[3] = { c.position[0] - a.position[0], c.position[1] - a.position[1], c.position[2] - a.position[2] };
        const float g[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        const float n[3] = { a.normal[0] + b.normal[0] + c.normal[0], a.normal[1] + b.normal[1] + c.normal[1],
                             a.normal[2] + b.normal[2] + c.normal[2] };
        if (g[0] * n[0] + g[1] * n[1] + g[2] * n[2] <= 0.0f) return false;
    }
    return true;
}

bool AllNormalsUnit(const IO::FmeshView& v) {
    for (uint32_t i = 0; i < v.header.vertexCount; ++i)
        if (std::fabs(Len(v.Vertex(i).normal) - 1.0f) > 1e-4f) return false;
    return true;
}

} // namespace

void RunMeshTests() {
    Test::Suite s("Mesh3D");

    // ---------- VertexLit == FmeshVertex, layout ----------
    {
        CHECK(sizeof(Graphics::VertexLit) == 48);
        const RHI::VertexLayout l = Graphics::VertexLitLayout();
        CHECK(l.stride == 48);
        CHECK(l.attributes.size() == 4);
        if (l.attributes.size() == 4) {
            CHECK(l.attributes[1].offset == 12);   // normal
            CHECK(l.attributes[2].offset == 24);   // uv
            CHECK(l.attributes[3].offset == 32);   // color
        }
    }

    // ---------- ParseFmesh: валидный + битые ----------
    {
        auto good = MakeTriangleFmesh();
        IO::FmeshView v;
        const char* why = nullptr;
        CHECK(IO::ParseFmesh(good.data(), good.size(), v, &why));
        CHECK(v.header.vertexCount == 3 && v.header.indexCount == 3);
        CHECK(!v.IndexU32());
        CHECK(v.Index(2) == 2);
        CHECK(v.MaterialName(v.Material(0)) == "Mat0");
        CHECK(v.Vertex(1).position[0] == 1.0f);

        CHECK(!Parses(std::vector<uint8_t>(good.begin(), good.begin() + 40)));      // короче header
        { auto b = good; b[0] = 'X';                                    CHECK(!Parses(b)); }   // magic
        { auto b = good; Patch<uint16_t>(b, 4, 99);                     CHECK(!Parses(b)); }   // version
        { auto b = good; Patch<uint32_t>(b, 12, 36);                    CHECK(!Parses(b)); }   // stride
        { auto b = good; Patch<uint32_t>(b, 16, 4);                     CHECK(!Parses(b)); }   // indices % 3
        const IO::FmeshHeader h = HeaderOf(good);
        { auto b = good; Patch<uint16_t>(b, h.indexOffset + 2, 7);      CHECK(!Parses(b)); }   // индекс >= vertexCount
        { auto b = good; Patch<uint32_t>(b, h.subMeshOffset + 4, 6);    CHECK(!Parses(b)); }   // сабмеш за буфером
        { auto b = good; Patch<uint32_t>(b, h.subMeshOffset + 8, 1);    CHECK(!Parses(b)); }   // материал сабмеша
        { auto b = good; Patch<int32_t>(b, h.materialOffset + 52, 0);   CHECK(!Parses(b)); }   // текстура без таблицы
        { auto b = good; Patch<uint32_t>(b, h.materialOffset + 4, 99);  CHECK(!Parses(b)); }   // имя за пулом строк
        { auto b = good; Patch<uint32_t>(b, 56, uint32_t(b.size()));    CHECK(!Parses(b)); }   // вершины за концом
    }

#ifdef FIRE2D_HAS_MESH_FIXTURES
    // ---------- glTF: иерархия, плоские нормали, sRGB, встроенная текстура ----------
    {
        auto blob = ReadBytes(Out("Hierarchy.fmesh"));
        IO::FmeshView v;
        CHECK(IO::ParseFmesh(blob.data(), blob.size(), v));
        if (!blob.empty() && IO::ParseFmesh(blob.data(), blob.size(), v)) {
            // Parent T(1,0,0) * Child S(2): квад (-0.5..0.5) -> x 0..2, y -1..1;
            // треугольник без материала -> отдельный сабмеш "Default".
            CHECK(v.header.vertexCount == 7);
            CHECK(v.header.indexCount == 9);
            CHECK(v.header.subMeshCount == 2);
            CHECK(v.header.materialCount == 2);
            CHECK_NEAR(v.header.boundsMin[0], 0.0, 1e-5);
            CHECK_NEAR(v.header.boundsMax[0], 3.0, 1e-5);
            CHECK_NEAR(v.header.boundsMin[2], -2.0, 1e-5);
            const IO::FmeshVertex tr = v.Vertex(v.Index(2));   // верх-право квада
            CHECK_NEAR(tr.position[0], 2.0, 1e-5);
            CHECK_NEAR(tr.position[1], 1.0, 1e-5);
            CHECK_NEAR(tr.uv[1], 0.0, 1e-6);                   // glTF UV уже top-down
            const IO::FmeshSubMesh tri = v.SubMesh(1);
            const IO::FmeshVertex t0 = v.Vertex(v.Index(tri.indexStart));
            CHECK_NEAR(t0.normal[1], 1.0, 1e-5);               // плоская нормаль +Y достроена

            const IO::FmeshMaterial red = v.Material(v.SubMesh(0).materialIndex);
            CHECK(v.MaterialName(red) == "Red");
            CHECK_NEAR(red.baseColor[0], 0.7354, 2e-3);        // linear 0.5 -> sRGB
            CHECK_NEAR(red.smoothness, 0.75, 1e-5);            // 1 - roughness 0.25
            CHECK_NEAR(red.specular, 0.5, 1e-6);
            CHECK(red.baseColorTexture == 0);
            CHECK(v.header.textureCount == 1);
            if (v.header.textureCount == 1) {
                const IO::FmeshTexture t = v.Texture(0);
                CHECK(t.dataSize == 75);                       // data-URI PNG вшит
                CHECK(std::memcmp(v.TextureData(t), "\x89PNG", 4) == 0);
            }
            CHECK(v.MaterialName(v.Material(1)) == "Default");
            CHECK(WindingMatchesNormals(v));
            CHECK(AllNormalsUnit(v));
        }
    }

    // ---------- OBJ + MTL: два материала, внешняя текстура - ссылка ----------
    {
        auto blob = ReadBytes(Out("Cube.fmesh"));
        IO::FmeshView v;
        CHECK(IO::ParseFmesh(blob.data(), blob.size(), v));
        if (!blob.empty() && IO::ParseFmesh(blob.data(), blob.size(), v)) {
            CHECK(v.header.vertexCount == 24);    // 6 граней x 4 (разные нормали)
            CHECK(v.header.indexCount == 36);
            CHECK(v.header.subMeshCount == 2);
            CHECK(v.SubMesh(0).indexCount == 24); // 4 боковые грани "Side"
            CHECK(v.SubMesh(1).indexCount == 12); // верх+низ "Cap"
            const IO::FmeshMaterial side = v.Material(0), cap = v.Material(1);
            CHECK(v.MaterialName(side) == "Side");
            CHECK(v.MaterialName(cap) == "Cap");
            CHECK_NEAR(cap.baseColor[2], 1.0, 1e-6);
            CHECK(cap.baseColorTexture == -1);
            CHECK_NEAR(side.specular, 0.0, 1e-6); // без Ks - матовый
            CHECK(side.baseColorTexture == 0);
            if (v.header.textureCount == 1) {
                const IO::FmeshTexture t = v.Texture(0);
                CHECK(t.dataSize == 0);
                CHECK(v.TexturePath(t) == "Tex/checker.png");
            }
            CHECK_NEAR(v.Vertex(0).uv[1], 1.0, 1e-6);   // OBJ vt 0 0 -> top-down v = 1
            CHECK_NEAR(v.header.boundsMax[1], 0.5, 1e-6);
            CHECK(WindingMatchesNormals(v));
            CHECK(AllNormalsUnit(v));
        }
        // --embed-textures: тот же PNG вшит байт-в-байт.
        auto emb = ReadBytes(Out("Cube_embed.fmesh"));
        IO::FmeshView e;
        CHECK(IO::ParseFmesh(emb.data(), emb.size(), e));
        if (!emb.empty() && IO::ParseFmesh(emb.data(), emb.size(), e) && e.header.textureCount == 1) {
            const auto png = ReadBytes(Src("Tex/checker.png"));
            const IO::FmeshTexture t = e.Texture(0);
            CHECK(t.dataSize == png.size());
            CHECK(t.dataSize == png.size() && std::memcmp(e.TextureData(t), png.data(), png.size()) == 0);
        }
    }

    // ---------- FBX (ASCII): Z-up + сантиметры -> Y-up + метры ----------
    {
        auto blob = ReadBytes(Out("ZUpCentimeters.fmesh"));
        IO::FmeshView v;
        CHECK(IO::ParseFmesh(blob.data(), blob.size(), v));
        if (!blob.empty() && IO::ParseFmesh(blob.data(), blob.size(), v)) {
            CHECK(v.header.vertexCount == 3);
            const IO::FmeshVertex a = v.Vertex(v.Index(0)), b = v.Vertex(v.Index(1)), c = v.Vertex(v.Index(2));
            CHECK_NEAR(b.position[0], 1.0, 1e-5);   // 100 см по X -> 1 м
            CHECK_NEAR(c.position[1], 1.0, 1e-5);   // 100 см по Z (вверх) -> 1 м по Y
            CHECK_NEAR(c.position[2], 0.0, 1e-5);
            CHECK_NEAR(a.normal[2], 1.0, 1e-5);     // -Y (к зрителю в Z-up) -> +Z
            CHECK_NEAR(a.uv[1], 1.0, 1e-6);         // FBX UV bottom-up -> top-down
            CHECK_NEAR(c.uv[1], 0.0, 1e-6);
            const IO::FmeshMaterial m = v.Material(0);
            CHECK(v.MaterialName(m) == "Green");
            CHECK_NEAR(m.baseColor[1], 1.0, 1e-6);
            CHECK_NEAR(m.specular, 0.0, 1e-6);       // Lambert
            CHECK(WindingMatchesNormals(v));
        }
        auto scaled = ReadBytes(Out("ZUpCentimeters_x2.fmesh"));
        IO::FmeshView s2;
        CHECK(IO::ParseFmesh(scaled.data(), scaled.size(), s2));
        if (!scaled.empty() && IO::ParseFmesh(scaled.data(), scaled.size(), s2)) {
            CHECK_NEAR(s2.header.boundsMax[0], 2.0, 1e-5);   // --scale 2
            CHECK_NEAR(s2.header.boundsMax[1], 2.0, 1e-5);
        }
    }
#endif

    // ---------- Math::Bounds ----------
    {
        Math::Bounds b = Math::Bounds::FromMinMax({ -1, 0, -2 }, { 1, 2, 2 });
        CHECK(b.center == (Math::Vec3{ 0, 1, 0 }));
        CHECK(b.Size() == (Math::Vec3{ 2, 2, 4 }));
        CHECK(b.Contains({ 0.5f, 1.9f, -1.9f }));
        CHECK(!b.Contains({ 0, 2.1f, 0 }));
        b.Encapsulate(Math::Vec3{ 3, -1, 0 });
        CHECK(b.Max().x == 3.0f && b.Min().y == -1.0f);
        CHECK(b.Intersects(Math::Bounds::FromMinMax({ 2.5f, 0, 0 }, { 4, 1, 1 })));
        CHECK(!b.Intersects(Math::Bounds::FromMinMax({ 3.5f, 0, 0 }, { 4, 1, 1 })));

        // Поворот 90° вокруг Y + масштаб 2: x-экстент 1 уходит в z.
        const Math::Bounds box = Math::Bounds::FromMinMax({ -1, -0.5f, -0.25f }, { 1, 0.5f, 0.25f });
        const Math::Mat4 m = Math::Mat4::Translation({ 10, 0, 0 })
                           * Math::Quat::AngleAxis(90.0f, { 0, 1, 0 }).ToMat4()
                           * Math::Mat4::Scale({ 2, 2, 2 });
        const Math::Bounds w = box.Transformed(m);
        CHECK_NEAR(w.center.x, 10.0, 1e-5);
        CHECK_NEAR(w.extents.x, 0.5, 1e-5);   // z 0.25 * 2
        CHECK_NEAR(w.extents.y, 1.0, 1e-5);
        CHECK_NEAR(w.extents.z, 2.0, 1e-5);   // x 1 * 2
    }

    // ---------- Light: регистрация + упаковка LightConstants ----------
    {
        Scene scene;
        auto* sunGo = scene.Instantiate<GameObject>();
        sunGo->transform.SetRotation(Math::Quat::Euler(-90.0f, 0.0f, 0.0f));   // светит вниз
        auto* sun = sunGo->AddComponent<Light>();
        sun->color = Color{ 1.0f, 1.0f, 0.5f, 1.0f };
        sun->intensity = 2.0f;

        Light* point = Light::CreatePoint(scene, { 3, 0, 0 }, 5.0f, Color::Red(), 2.0f);
        Light* spot  = Light::CreatePoint(scene, { -10, 0, 0 }, 4.0f);
        spot->type = LightType::Spot;
        spot->spotAngle = 60.0f;
        spot->innerSpotAngle = 30.0f;

        CHECK(scene.LightMgr().Size() == 3);

        RenderSettings rs;
        rs.ambientMode = AmbientMode::Flat;
        rs.ambientSkyColor = Color{ 0.5f, 0.25f, 1.0f, 1.0f };
        rs.ambientIntensity = 0.5f;
        auto lc = BuildLightConstants(scene.LightMgr().Active(), rs, { 0, 0, 0 }, 0.0f);
        CHECK_NEAR(lc.u_LightCount.x, 3.0, 0);
        // Directional первым; позиция = направление НА свет (вверх), w = 0.
        CHECK_NEAR(lc.u_LightPosition[0].y, 1.0, 1e-5);
        CHECK_NEAR(lc.u_LightPosition[0].w, 0.0, 0);
        CHECK_NEAR(lc.u_LightColor[0].x, 2.0, 1e-6);
        CHECK_NEAR(lc.u_LightColor[0].z, 1.0, 1e-6);
        CHECK_NEAR(lc.u_LightAttenuation[0].x, 0.0, 0);   // без затухания
        // Point ближе к камере, чем spot.
        CHECK_NEAR(lc.u_LightPosition[1].x, 3.0, 1e-6);
        CHECK_NEAR(lc.u_LightPosition[1].w, 1.0, 0);
        CHECK_NEAR(lc.u_LightColor[1].x, 2.0, 1e-6);
        CHECK_NEAR(lc.u_LightColor[1].y, 0.0, 1e-6);
        CHECK_NEAR(lc.u_LightAttenuation[1].x, 1.0 / 25.0, 1e-7);
        CHECK_NEAR(lc.u_LightAttenuation[1].y, 0.0, 0);   // не spot: конус = 1
        CHECK_NEAR(lc.u_LightAttenuation[1].z, 1.0, 0);
        // Spot: конус 60/30 -> cosOuter = cos30, cosInner = cos15.
        const double cosO = std::cos(30.0 * 3.14159265358979 / 180.0), cosI = std::cos(15.0 * 3.14159265358979 / 180.0);
        CHECK_NEAR(lc.u_LightAttenuation[2].y, 1.0 / (cosI - cosO), 1e-2);
        CHECK_NEAR(lc.u_LightAttenuation[2].z, -cosO / (cosI - cosO), 1e-2);
        CHECK_NEAR(lc.u_LightSpotDir[2].z, 1.0, 1e-5);   // forward -Z -> на свет +Z
        // Ambient Flat: один цвет * intensity во всех трёх.
        CHECK_NEAR(lc.u_AmbientSky.x, 0.25, 1e-6);
        CHECK_NEAR(lc.u_AmbientGround.z, 0.5, 1e-6);
        CHECK_NEAR(lc.u_AmbientEquator.y, 0.125, 1e-6);

        // Выключенный источник не участвует; включение возвращает.
        point->SetEnabled(false);
        CHECK(scene.LightMgr().Size() == 2);
        lc = BuildLightConstants(scene.LightMgr().Active(), rs, { 0, 0, 0 }, 0.0f);
        CHECK_NEAR(lc.u_LightCount.x, 2.0, 0);
        point->SetEnabled(true);
        CHECK(scene.LightMgr().Size() == 3);
        point->gameObject->SetActive(false);
        CHECK(scene.LightMgr().Size() == 2);
        point->gameObject->SetActive(true);
        CHECK(scene.LightMgr().Size() == 3);

        // Трилайт: свои цвета; linear-пайплайн линеаризует author-цвета.
        RenderSettings tri;
        tri.ambientSkyColor = Color{ 0.5f, 0.5f, 0.5f, 1.0f };
        tri.ambientGroundColor = Color{ 0.0f, 0.0f, 0.0f, 1.0f };
        Graphics::ColorPipeline::SetLinearEnabled(true);
        lc = BuildLightConstants(scene.LightMgr().Active(), tri, { 0, 0, 0 }, 0.0f);
        Graphics::ColorPipeline::SetLinearEnabled(false);
        CHECK_NEAR(lc.u_AmbientSky.x, 0.214, 2e-3);       // sRGB 0.5 -> linear
        CHECK_NEAR(lc.u_AmbientGround.x, 0.0, 1e-6);

        // Удаление объекта снимает источник с учёта.
        spot->gameObject->Destroy();
        scene.Update(0.016f);
        scene.LightMgr().Compact();
        CHECK(scene.LightMgr().Size() == 2);
    }
    {
        // Больше kMaxLights: остаются ближайшие к камере.
        Scene scene;
        for (int i = 0; i < 20; ++i)
            Light::CreatePoint(scene, { float(i + 1), 0, 0 }, 3.0f);
        auto lc = BuildLightConstants(scene.LightMgr().Active(), RenderSettings{}, { 0, 0, 0 }, 0.0f);
        CHECK_NEAR(lc.u_LightCount.x, double(Graphics::kMaxLights), 0);
        CHECK_NEAR(lc.u_LightPosition[0].x, 1.0, 1e-6);
        CHECK_NEAR(lc.u_LightPosition[Graphics::kMaxLights - 1].x, 16.0, 1e-6);
    }

    // ---------- MeshRenderer: материалы по сабмешам ----------
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* mr = go->AddComponent<MeshRenderer>();
        auto fallback = std::make_shared<Graphics::Material>(nullptr);
        auto first    = std::make_shared<Graphics::Material>(nullptr);
        fallback->SetRenderQueue(3000);
        first->SetRenderQueue(2000);
        CHECK(mr->MaterialFor(0) == nullptr);
        mr->material = fallback;
        CHECK(mr->MaterialFor(3) == fallback.get());
        mr->materials = { first, nullptr };
        CHECK(mr->MaterialFor(0) == first.get());
        CHECK(mr->MaterialFor(1) == fallback.get());   // null слот -> общий
        CHECK(mr->MaterialFor(2) == fallback.get());   // за концом -> общий
        CHECK(mr->RenderQueue() == 2000);              // по первому сабмешу
        go->transform.SetPosition(Math::Vec3{ 4, 5, 6 });
        const Math::Bounds b = mr->Bounds();           // без меша - точка объекта
        CHECK(b.center == (Math::Vec3{ 4, 5, 6 }));
    }

    // ---------- SimpleLit: reflection = VertexLit, keywords ----------
    {
        auto lit = Shading::ParseShaderBinary(Shading::kShader_SimpleLit, Shading::kShader_SimpleLit_Size);
        CHECK(lit.has_value());
        if (lit && !lit->subShaders.empty() && !lit->subShaders[0].passes.empty()) {
            CHECK(lit->name == "SimpleLit");
            const auto& pass = lit->subShaders[0].passes[0];
            const RHI::VertexLayout ref = Graphics::VertexLitLayout();
            CHECK(pass.vertexLayout.stride == ref.stride);
            CHECK(pass.vertexLayout.attributes.size() == ref.attributes.size());
            for (size_t i = 0; i < ref.attributes.size() && i < pass.vertexLayout.attributes.size(); ++i) {
                CHECK(pass.vertexLayout.attributes[i].offset == ref.attributes[i].offset);
                CHECK(pass.vertexLayout.attributes[i].format == ref.attributes[i].format);
            }
            bool inst = false, alpha = false;
            for (const auto& k : pass.keywords) {
                if (k == "INSTANCING_ON") inst = true;
                if (k == "ALPHA_TEST")    alpha = true;
            }
            CHECK(inst && alpha);
            for (const char* p : { "_Tint", "_Metallic", "_Smoothness", "_Specular", "_EmissionColor", "_Cutoff" }) {
                bool has = false;
                for (const auto& prop : lit->properties) if (prop.name == p) has = true;
                CHECK_MSG(has, p);
            }
        }
    }
}
