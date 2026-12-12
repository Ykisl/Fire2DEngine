#pragma once
#include "Fire2D/Scene/Renderer.h"

namespace Fire2D {

// Both render passes use this stable ordering. Depth is camera-dependent.
// Larger keys draw later within a pass.
struct RendererOrder {
    static constexpr int TransparentQueue = 2500;
    int layer;
    int order;
    float depth;
    int objectIndex;

    RendererOrder(const Renderer& r, float depthKey, int index)
        : layer(r.sortingLayer), order(r.sortingOrder), depth(depthKey), objectIndex(index) {}

    bool operator<(const RendererOrder& other) const {
        if (layer != other.layer) return layer < other.layer;
        if (order != other.order) return order < other.order;
        if (depth != other.depth) return depth < other.depth;
        return objectIndex < other.objectIndex;
    }
};

} // namespace Fire2D
