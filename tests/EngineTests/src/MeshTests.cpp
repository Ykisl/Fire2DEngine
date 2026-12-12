// MeshTests - 3D-модели и освещение без GPU:
//   * запечённая модель (.fmesh) <-> IO::ModelData: чтение (валидный blob +
//     битые варианты), запись (чтение -> запись = исходные байты);
//   * фикстуры, которые при билде кукает НАСТОЯЩИЙ Fire2DMeshc из glTF / OBJ /
//     FBX (tests/EngineTests/meshes -> FIRE2D_TEST_MESH_OUT): иерархия, оси и
//     единицы, UV, материалы, текстуры (встроенные / ссылки), обход граней;
//   * Math::Bounds;
//   * Light + LightManager + BuildLightConstants (упаковка UBO освещения);
//   * MeshRenderer: материалы по сабмешам, очередь;
//   * reflection built-in SimpleLit (layout = VertexLit, keywords).
// GPU-часть (Mesh::Create, освещённые пиксели) - в RenderTests.

#include "TestHarness.h"

#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Math/Frustum.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/IO/Mesh/ModelSerialization.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/LightManager.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/IO/Shader/ShaderSerialization.h"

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
    mat.baseColorTexture = mat.metallicRoughnessTexture = mat.occlusionTexture = mat.emissionTexture = -1;
    mat.normalTexture = -1;
    mat.normalScale = 1.0f;
    mat.occlusionStrength = 1.0f;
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
    IO::ModelData m; return IO::ReadModelData(b.data(), b.size(), m);
}

// Чтение файла фикстуры; false - нет файла или он битый.
bool Load(const std::vector<uint8_t>& blob, IO::ModelData& m) {
    return !blob.empty() && IO::ReadModelData(blob.data(), blob.size(), m);
}

// Каждый треугольник CCW снаружи: геометрическая нормаль смотрит туда же, куда
// нормали вершин (иначе отсечение задних граней съело бы модель).
bool WindingMatchesNormals(const IO::MeshData& m) {
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const auto& a = m.vertices[m.indices[t]];
        const auto& b = m.vertices[m.indices[t + 1]];
        const auto& c = m.vertices[m.indices[t + 2]];
        const Math::Vec3 g = Math::Cross(b.position - a.position, c.position - a.position);
        if (Math::Dot(g, a.normal + b.normal + c.normal) <= 0.0f) return false;
    }
    return true;
}

bool AllNormalsUnit(const IO::MeshData& m) {
    for (const auto& v : m.vertices)
        if (std::fabs(Math::Length(v.normal) - 1.0f) > 1e-4f) return false;
    return true;
}

} // namespace

void RunMeshTests() {
    Test::Suite s("Mesh3D");

    // ---------- VertexLit == FmeshVertex, layout ----------
    {
        CHECK(sizeof(Graphics::VertexLit) == 64);
        const RHI::VertexLayout l = Graphics::VertexLitLayout();
        CHECK(l.stride == 64);
        CHECK(l.attributes.size() == 5);
        if (l.attributes.size() == 5) {
            CHECK(l.attributes[1].offset == 12);   // normal
            CHECK(l.attributes[2].offset == 24);   // uv
            CHECK(l.attributes[3].offset == 32);   // color
            CHECK(l.attributes[4].offset == 48);   // tangent - последним: шейдер без него читает начало вершины
        }
    }

    // ---------- ReadModelData / WriteModelData: валидный + битые ----------
    {
        auto good = MakeTriangleFmesh();
        IO::ModelData m;
        std::string why;
        CHECK(IO::ReadModelData(good.data(), good.size(), m, &why));
        CHECK(m.mesh.vertices.size() == 3 && m.mesh.indices.size() == 3);
        CHECK(m.mesh.indices[2] == 2);
        CHECK(m.materials.size() == 1 && m.materials[0].name == "Mat0");
        CHECK(m.mesh.vertices[1].position.x == 1.0f);
        CHECK(m.subMeshMaterials.size() == 1 && m.bones.empty() && m.mesh.uv2.empty());
        // Чтение -> запись даёт тот же файл байт в байт (раскладка, выравнивание, пул строк).
        CHECK(IO::WriteModelData(m) == good);
        // Битые данные не пишутся (с причиной).
        IO::ModelData bad = m;
        bad.mesh.indices[1] = 7;
        CHECK(IO::WriteModelData(bad, &why).empty() && why.find("index") != std::string::npos);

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
        IO::ModelData m;
        CHECK(Load(ReadBytes(Out("Hierarchy.fmesh")), m));
        if (!m.mesh.vertices.empty()) {
            const IO::MeshData& mesh = m.mesh;
            // Parent T(1,0,0) * Child S(2): квад (-0.5..0.5) -> x 0..2, y -1..1;
            // треугольник без материала -> отдельный сабмеш "Default".
            CHECK(mesh.vertices.size() == 7);
            CHECK(mesh.indices.size() == 9);
            CHECK(mesh.subMeshes.size() == 2);
            CHECK(m.materials.size() == 2);
            CHECK_NEAR(mesh.bounds.Min().x, 0.0, 1e-5);
            CHECK_NEAR(mesh.bounds.Max().x, 3.0, 1e-5);
            CHECK_NEAR(mesh.bounds.Min().z, -2.0, 1e-5);
            const auto& tr = mesh.vertices[mesh.indices[2]];   // верх-право квада
            CHECK_NEAR(tr.position.x, 2.0, 1e-5);
            CHECK_NEAR(tr.position.y, 1.0, 1e-5);
            CHECK_NEAR(tr.uv.y, 0.0, 1e-6);                    // glTF UV уже top-down
            const auto& t0 = mesh.vertices[mesh.indices[mesh.subMeshes[1].indexStart]];
            CHECK_NEAR(t0.normal.y, 1.0, 1e-5);                // плоская нормаль +Y достроена

            const IO::ModelMaterial& red = m.materials[m.subMeshMaterials[0]];
            CHECK(red.name == "Red");
            CHECK_NEAR(red.baseColor.r, 0.7354, 2e-3);         // linear 0.5 -> sRGB
            CHECK_NEAR(red.smoothness, 0.75, 1e-5);            // 1 - roughness 0.25
            CHECK_NEAR(red.specular, 0.5, 1e-6);
            CHECK(red.baseColorTexture == 0);
            CHECK(m.textures.size() == 1);
            if (m.textures.size() == 1) {
                const IO::ModelTexture& t = m.textures[0];
                CHECK(t.IsEmbedded() && t.bytes.size() == 75);  // data-URI PNG вшит
                CHECK(t.bytes.size() >= 4 && std::memcmp(t.bytes.data(), "\x89PNG", 4) == 0);
            }
            CHECK(m.materials[1].name == "Default");
            CHECK(WindingMatchesNormals(mesh));
            CHECK(AllNormalsUnit(mesh));
        }
    }

    // ---------- OBJ + MTL: два материала, внешняя текстура - ссылка ----------
    {
        IO::ModelData m;
        const auto blob = ReadBytes(Out("Cube.fmesh"));
        CHECK(Load(blob, m));
        if (!m.mesh.vertices.empty()) {
            const IO::MeshData& mesh = m.mesh;
            CHECK(mesh.vertices.size() == 24);     // 6 граней x 4 (разные нормали)
            CHECK(mesh.indices.size() == 36);
            CHECK(mesh.subMeshes.size() == 2);
            CHECK(mesh.subMeshes.size() == 2 && mesh.subMeshes[0].indexCount == 24);   // 4 боковые грани "Side"
            CHECK(mesh.subMeshes.size() == 2 && mesh.subMeshes[1].indexCount == 12);   // верх+низ "Cap"
            const IO::ModelMaterial& side = m.materials[0];
            const IO::ModelMaterial& cap  = m.materials[1];
            CHECK(side.name == "Side");
            CHECK(cap.name == "Cap");
            CHECK_NEAR(cap.baseColor.b, 1.0, 1e-6);
            CHECK(cap.baseColorTexture == -1);
            CHECK_NEAR(side.specular, 0.0, 1e-6);  // без Ks - матовый
            CHECK(side.baseColorTexture == 0);
            if (m.textures.size() == 1) {
                CHECK(!m.textures[0].IsEmbedded());
                CHECK(m.textures[0].path == "Tex/checker.png");
            }
            CHECK_NEAR(mesh.vertices[0].uv.y, 1.0, 1e-6);   // OBJ vt 0 0 -> top-down v = 1
            CHECK_NEAR(mesh.bounds.Max().y, 0.5, 1e-6);
            CHECK(WindingMatchesNormals(mesh));
            CHECK(AllNormalsUnit(mesh));
            CHECK(IO::WriteModelData(m) == blob);           // запись == кук импортёра
        }
        // --embed-textures: тот же PNG вшит байт-в-байт.
        IO::ModelData e;
        CHECK(Load(ReadBytes(Out("Cube_embed.fmesh")), e));
        if (e.textures.size() == 1) {
            const auto png = ReadBytes(Src("Tex/checker.png"));
            CHECK(e.textures[0].bytes == png);
        }
    }

    // ---------- glTF PBR: карты metallic-roughness / occlusion / emission / нормалей ----------
    {
        IO::ModelData m;
        const auto blob = ReadBytes(Out("PbrMaps.fmesh"));
        CHECK(Load(blob, m));
        CHECK(m.materials.size() == 2 && m.textures.size() == 4);
        if (m.materials.size() == 2 && m.textures.size() == 4) {
            const IO::ModelMaterial& pbr   = m.materials[0];
            const IO::ModelMaterial& plain = m.materials[1];
            CHECK(pbr.name == "Pbr" && plain.name == "Plain");
            CHECK_MSG(pbr.physicallyBased && plain.physicallyBased, "glTF materials are PBR");
            CHECK(pbr.baseColorTexture >= 0 && pbr.metallicRoughnessTexture >= 0 && pbr.emissionTexture >= 0);
            CHECK_MSG(pbr.occlusionTexture == pbr.metallicRoughnessTexture,
                      "packed ORM: one texture for metallic-roughness and occlusion");
            CHECK_NEAR(pbr.occlusionStrength, 0.5, 1e-6);
            CHECK_NEAR(pbr.metallic, 1.0, 1e-6);
            CHECK_NEAR(pbr.smoothness, 0.5, 1e-6);
            CHECK_NEAR(pbr.emission.r, 1.0, 1e-6);
            CHECK_MSG(pbr.normalTexture >= 0 && pbr.normalTexture != pbr.baseColorTexture, "glTF normalTexture");
            CHECK_NEAR(pbr.normalScale, 0.75, 1e-6);
            CHECK(plain.baseColorTexture == -1 && plain.metallicRoughnessTexture == -1 &&
                  plain.occlusionTexture == -1 && plain.emissionTexture == -1 && plain.normalTexture == -1);
            CHECK_NEAR(plain.occlusionStrength, 1.0, 1e-6);
            CHECK_NEAR(plain.normalScale, 1.0, 1e-6);
            // Квад в XY, U вправо, V вниз (сверху вниз): тангент +X, битангент - +Y.
            bool tangentsOk = !m.mesh.vertices.empty();
            for (const auto& v : m.mesh.vertices)
                tangentsOk = tangentsOk && std::fabs(v.tangent.x - 1.0f) < 1e-5f && std::fabs(v.tangent.y) < 1e-5f
                          && std::fabs(v.tangent.z) < 1e-5f && v.tangent.w == 1.0f;
            CHECK_MSG(tangentsOk, "Fire2DMeshc: MikkTSpace tangents (+X, w = +1) in the vertices");
            for (const auto& t : m.textures) CHECK(t.IsEmbedded());
            CHECK_MSG(IO::WriteModelData(m) == blob, ".fmesh v4: PBR fields and tangents survive read -> write");
        }
        // FBX (Phong / Lambert из Blender) - не PBR -> SimpleLit.
        IO::ModelData fbx;
        CHECK(Load(ReadBytes(Out("Skinned.fmesh")), fbx));
        for (const auto& mat : fbx.materials) CHECK_MSG(!mat.physicallyBased, "Phong FBX material is not PBR");
    }

    // ---------- FBX (ASCII): Z-up + сантиметры -> Y-up + метры ----------
    {
        IO::ModelData m;
        CHECK(Load(ReadBytes(Out("ZUpCentimeters.fmesh")), m));
        if (m.mesh.vertices.size() == 3) {
            const IO::MeshData& mesh = m.mesh;
            const auto& a = mesh.vertices[mesh.indices[0]];
            const auto& b = mesh.vertices[mesh.indices[1]];
            const auto& c = mesh.vertices[mesh.indices[2]];
            CHECK_NEAR(b.position.x, 1.0, 1e-5);   // 100 см по X -> 1 м
            CHECK_NEAR(c.position.y, 1.0, 1e-5);   // 100 см по Z (вверх) -> 1 м по Y
            CHECK_NEAR(c.position.z, 0.0, 1e-5);
            CHECK_NEAR(a.normal.z, 1.0, 1e-5);     // -Y (к зрителю в Z-up) -> +Z
            CHECK_NEAR(a.uv.y, 1.0, 1e-6);         // FBX UV bottom-up -> top-down
            CHECK_NEAR(c.uv.y, 0.0, 1e-6);
            const IO::ModelMaterial& mat = m.materials[0];
            CHECK(mat.name == "Green");
            CHECK_NEAR(mat.baseColor.g, 1.0, 1e-6);
            CHECK_NEAR(mat.specular, 0.0, 1e-6);   // Lambert
            CHECK(WindingMatchesNormals(mesh));
        } else {
            CHECK_MSG(false, "ZUpCentimeters.fmesh: 3 vertices");
        }
        IO::ModelData s2;
        CHECK(Load(ReadBytes(Out("ZUpCentimeters_x2.fmesh")), s2));
        CHECK_NEAR(s2.mesh.bounds.Max().x, 2.0, 1e-5);   // --scale 2
        CHECK_NEAR(s2.mesh.bounds.Max().y, 2.0, 1e-5);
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

        // A wide, bright local source outranks the nearest dim ones.
        Light::CreatePoint(scene, {25, 0, 0}, 40.f, Color::White(), 10.f);
        RenderStats stats;
        lc = BuildLightConstants(scene.LightMgr().Active(), {}, {}, 0.f, nullptr, nullptr, &stats);
        CHECK_NEAR(lc.u_LightPosition[Graphics::kMaxLights - 1].x, 25.0, 1e-6);
        CHECK(stats.activeLights == 21 && stats.droppedLights == 5 && stats.culledLights == 0);
    }
    {
        // The visible part of a sphere matters even when its center is offscreen.
        Scene scene;
        Graphics::BaseCamera camera;
        camera.SetViewport(512, 512);
        camera.SetPosition({0, 0, 0});
        camera.SetOrthographic(10.f);
        const auto view = camera.ViewFrustum();
        Light::CreatePoint(scene, {6.99f, 0, -2}, 2.f);
        Light::CreatePoint(scene, {7.01f, 0, -2}, 2.f);
        RenderStats stats;
        const auto lc = BuildLightConstants(scene.LightMgr().Active(), {}, {}, 0.f, nullptr, &view, &stats);
        CHECK(stats.selectedLights == 1 && stats.culledLights == 1 && stats.droppedLights == 0);
        CHECK_NEAR(lc.u_LightPosition[0].x, 6.99, 1e-5);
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
        IO::ShaderData litData;
        const bool litOk = IO::ReadShaderData(Shading::kShader_SimpleLit, Shading::kShader_SimpleLit_Size, litData);
        CHECK(litOk);
        const IO::ShaderData* lit = litOk ? &litData : nullptr;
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
            int grids = 0;
            uint32_t units = 0;
            for (const auto& sampler : pass.samplers) {
                if (sampler.name == "_ForwardLights") ++grids;
                CHECK(sampler.unit < 16);
                if (sampler.unit >= 16) continue;
                const uint32_t bit = 1u << sampler.unit;
                CHECK((units & bit) == 0);
                units |= bit;
            }
            CHECK(grids == 1);
            for (const char* p : { "_Tint", "_Metallic", "_Smoothness", "_Specular", "_EmissionColor", "_Cutoff" }) {
                bool has = false;
                for (const auto& prop : lit->properties) if (prop.name == p) has = true;
                CHECK_MSG(has, p);
            }
        }
    }
}
