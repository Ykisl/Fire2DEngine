#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Mesh/MeshData.h"

namespace Fire2D::Graphics::Primitives {

// Geometry in model space, before GPU upload. Also usable by tools without a device.
FIRE2D_EXPORT IO::MeshData LitCubeData(
    Math::Vec3 halfSize = { 0.5f, 0.5f, 0.5f },
    Fire2D::Color color = Fire2D::Color::White());
FIRE2D_EXPORT IO::MeshData LitSphereData(
    float radius = 0.5f, uint32_t segments = 32, uint32_t rings = 16,
    Fire2D::Color color = Fire2D::Color::White());
FIRE2D_EXPORT IO::MeshData LitPlaneData(
    Math::Vec2 size = { 10.0f, 10.0f },
    Fire2D::Color color = Fire2D::Color::White(),
    Math::Vec2 tiles = { 1.0f, 1.0f });
FIRE2D_EXPORT IO::MeshData LitQuadData(
    Math::Vec2 size = { 1.0f, 1.0f },
    Fire2D::Color color = Fire2D::Color::White(),
    Math::Vec2 tiles = { 1.0f, 1.0f });

} // namespace Fire2D::Graphics::Primitives
