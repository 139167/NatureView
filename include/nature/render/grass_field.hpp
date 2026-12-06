#pragma once

#include <cstdint>
#include <vector>

#include "nature/core/camera.hpp"
#include "nature/core/world.hpp"

namespace natureview {

// A single grass blade placed directly on the rendered terrain surface.
struct GrassBlade {
    Vec3 position;
    float heightMeters = 0.0F;
    float widthMeters = 0.0F;
    float yawRadians = 0.0F;
    float lean = 0.0F;
    float phase = 0.0F;
    float colorVariant = 0.0F;
};

struct GrassFieldSettings {
    float radiusMeters = 52.0F;
    float cellMeters = 0.62F;
    float bladesPerSquareMeter = 5.0F;
    // Terrain mesh sampling contract: blades are pushed onto the exact
    // triangles the renderer draws, not the smoother height field.
    float terrainChunkMeters = 500.0F;
    std::uint32_t terrainVerticesPerSide = 33;
};

struct GrassField {
    std::vector<GrassBlade> blades;
    float radiusMeters = 0.0F;
    std::uint64_t fingerprint = 0;
};

// Height of the terrain mesh triangle under (x, z). Exposed so the grass field
// and the terrain share one surface definition.
[[nodiscard]] float terrainMeshHeightAt(
    const WorldDefinition& world,
    float x,
    float z,
    float chunkSizeMeters,
    std::uint32_t verticesPerSide);

[[nodiscard]] GrassField buildGrassField(
    const WorldDefinition& world,
    const CameraState& camera,
    GrassFieldSettings settings = {});

}  // namespace natureview
