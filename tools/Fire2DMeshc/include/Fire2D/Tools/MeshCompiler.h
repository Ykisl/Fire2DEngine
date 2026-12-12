#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Fire2D::Meshc {
inline constexpr char CacheVersion[] = "mesh-3";

// Static FBX hierarchy in parent-first order. Ranges index the compiled
// submeshes, so sharing a material does not merge separate editor objects.
// World poses are rigid: scale and shear remain baked in the payload.
struct NodeRange {
    uint32_t slot, first, count;
};
struct CompiledNode {
    std::string name;
    int parent=-1;
    float position[3]{};
    float rotation[4]{0,0,0,1};
    std::vector<NodeRange> ranges;
};
// Source animation stays outside .fmesh. The host can cache the take list and
// load curves only while a model is being inspected.
struct AnimationClip {
    std::string name;
    uint32_t stack=0;
    double start=0, duration=0;
};
struct BoneBinding {
    uint32_t node;
    int parent;
};
struct AnimationSet {
    std::vector<BoneBinding> bones;
    std::vector<AnimationClip> clips;
};
struct BonePose {
    float position[3], rotation[4], scale[3];
};
class AnimationSampler {
public:
    virtual ~AnimationSampler() = default;
    virtual bool Sample(const AnimationClip& clip, double seconds, std::vector<BonePose>& pose) const = 0;
};
std::unique_ptr<AnimationSampler> OpenAnimation(const std::filesystem::path& source, float scale,
                                              const AnimationSet& animation, std::string& error);

struct CompiledMesh {
    AnimationSet animation;
    std::vector<uint8_t> bytes;
    std::vector<CompiledNode> nodes;
    std::vector<std::filesystem::path> dependencies;
};

// Compile a source model to a self-contained .fmesh payload in memory.
bool CompileMesh(const std::filesystem::path& source, float scale, CompiledMesh& result, std::string& error);
}
