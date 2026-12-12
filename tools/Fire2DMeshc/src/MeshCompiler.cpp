#include <Fire2D/Tools/MeshCompiler.h>
#include "ImportScene.h"
#include "MeshWriter.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace Fire2D::Meshc {
bool CompileMesh(const std::filesystem::path& source, float scale, CompiledMesh& result, std::string& error) {
    error.clear();
    if (!(scale>0) || !std::isfinite(scale)) { error="Invalid model scale"; return false; }
    ImportOptions options;
    options.scale = scale;
    ImportScene scene;
    auto ext = source.extension().string();
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext==".obj" || ext==".fbx") {
        options.keepHierarchy = ext==".fbx";
        if (!ImportUfbx(source,options,scene,&error)) {
            if (error.empty()) error="Cannot import "+source.filename().string();
            return false;
        }
    } else if (ext==".glb" || ext==".gltf") {
        if (!ImportGltf(source,options,scene)) { error="Cannot import glTF"; return false; }
    } else { error="Unsupported model format"; return false; }
    WriteOptions output;
    output.embedTextures = true;
    WriteStats stats;
    CompiledMesh compiled;
    if (!BuildFmesh(scene,source,output,compiled.bytes,stats)) {
        error="Cannot build mesh. Check for empty or invalid geometry.";
        return false;
    }
    if (!scene.nodes.empty()) {
        // BuildFmesh skips empty materials and preserves each bucket's corner order.
        std::vector<uint32_t> slots(scene.triangles.size());
        uint32_t next=0;
        for (size_t i=0;i<slots.size();++i)
            if (!scene.triangles[i].empty()) slots[i]=next++;
        for (auto& node : scene.nodes)
            for (auto& range : node.ranges) range.slot=slots[range.slot];
        compiled.nodes=std::move(scene.nodes);
    }
    compiled.animation = std::move(scene.animation);
    compiled.dependencies = std::move(scene.dependencies);
    result = std::move(compiled);
    return true;
}
}
