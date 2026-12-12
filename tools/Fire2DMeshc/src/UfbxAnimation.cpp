#include "UfbxAnimation.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace Fire2D::Meshc {

void CollectAnimation(const ufbx_scene& scene, const UfbxSkeleton& skeleton, ImportScene& out) {
    auto& animation=out.animation;
    animation.bones.resize(out.bones.size());
    std::unordered_set<const ufbx_node*> hierarchy;
    for (const auto* node : scene.nodes) {
        const int i=skeleton.BoneOf(node);
        if (i<0) continue;
        animation.bones[i]={node->typed_id,out.bones[i].parent};
        for (auto* p=node; p && hierarchy.insert(p).second; p=p->parent) {}
    }
    for (const auto* stack : scene.anim_stacks) {
        double first=std::numeric_limits<double>::infinity(), last=-first;
        for (const auto* layer : stack->layers) {
            for (const auto& prop : layer->anim_props) {
                if (!hierarchy.contains(ufbx_as_node(prop.element)) || !prop.anim_value) continue;
                for (auto* curve : prop.anim_value->curves) {
                    if (!curve || !curve->keyframes.count) continue;
                    first=std::min(first,curve->keyframes.data[0].time);
                    last=std::max(last,curve->keyframes.data[curve->keyframes.count-1].time);
                }
            }
        }
        if (first>last) continue;
        // Exporters sometimes omit the take span. Fall back to the keyed interval.
        if (stack->time_end>stack->time_begin) {
            first=stack->time_begin;
            last=stack->time_end;
        }
        if (!(last>first) || !std::isfinite(last-first)) continue;
        std::string name(stack->name.data,stack->name.length);
        if (name.empty()) name="Take "+std::to_string(stack->typed_id+1);
        animation.clips.push_back({name,stack->typed_id,first,last-first});
    }
}

namespace {
using ScenePtr=std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)>;
struct Sampler final : AnimationSampler {
    ScenePtr source{nullptr,ufbx_free_scene};
    std::vector<BoneBinding> bones;
    float scale=1;
    bool Sample(const AnimationClip& clip, double seconds, std::vector<BonePose>& pose) const override {
        if (!std::isfinite(seconds) || clip.stack>=source->anim_stacks.count || !(clip.duration>0)) return false;
        const auto* anim=source->anim_stacks.data[clip.stack]->anim;
        const double time=clip.start+std::clamp(seconds,0.,clip.duration);
        if (!anim || !std::isfinite(time)) return false;
        ScenePtr frame(ufbx_evaluate_scene(source.get(),anim,time,nullptr,nullptr),ufbx_free_scene);
        if (!frame) return false;
        // Match the bind pose conversion in UfbxSkeleton::Build, including
        // intervening non-bone parents, pivots, axis conversion and units.
        pose.resize(bones.size());
        for (size_t i=0;i<bones.size();++i) {
            const auto& binding=bones[i];
            if (binding.node>=frame->nodes.count) return false;
            auto local=frame->nodes.data[binding.node]->node_to_world;
            if (binding.parent>=0) {
                const auto* parent=frame->nodes.data[bones[binding.parent].node];
                const auto inverse=ufbx_matrix_invert(&parent->node_to_world);
                local=ufbx_matrix_mul(&inverse,&local);
            }
            const auto t=ufbx_matrix_to_transform(&local);
            auto& out=pose[i];
            for (int j=0;j<3;++j) {
                out.position[j]=float(t.translation.v[j])*scale;
                out.scale[j]=float(t.scale.v[j]);
                if (!std::isfinite(out.position[j]) || !std::isfinite(out.scale[j])) return false;
            }
            for (int j=0;j<4;++j) {
                out.rotation[j]=float(t.rotation.v[j]);
                if (!std::isfinite(out.rotation[j])) return false;
            }
        }
        return true;
    }
};
}

std::unique_ptr<AnimationSampler> OpenAnimation(const std::filesystem::path& source, float scale,
                                              const AnimationSet& animation, std::string& error) {
    ufbx_load_opts opts{};
    opts.target_axes=ufbx_axes_right_handed_y_up;
    opts.target_unit_meters=1;
    opts.space_conversion=UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    opts.ignore_geometry=true;
    opts.ignore_embedded=true;
    auto sampler=std::make_unique<Sampler>();
    ufbx_error why{};
    sampler->source.reset(ufbx_load_file(source.string().c_str(),&opts,&why));
    if (!sampler->source) {
        char msg[512];
        ufbx_format_error(msg,sizeof msg,&why);
        error=msg;
        return {};
    }
    for (size_t i=0;i<animation.bones.size();++i) {
        const auto& b=animation.bones[i];
        if (b.node>=sampler->source->nodes.count || b.parent < -1 || b.parent>=int(i)) {
            error="Skeleton changed. Refresh Assets.";
            return {};
        }
    }
    sampler->bones=animation.bones;
    sampler->scale=scale;
    return sampler;
}
} // namespace Fire2D::Meshc
