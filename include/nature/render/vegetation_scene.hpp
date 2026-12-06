#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "nature/core/world.hpp"
#include "nature/render/render_scene.hpp"

namespace natureview {

struct TreeInstance {
    Vec3 position;
    float heightMeters = 0.0F;
    float canopyRadiusMeters = 0.0F;
    float yawRadians = 0.0F;
    float windPhase = 0.0F;
    float colorVariant = 0.0F;
    std::uint32_t prototypeIndex = 0;
};

struct VegetationSettings {
    float spacingMeters = 15.0F;
    float treeLineMeters = 1020.0F;
    float minimumSlopeNormalY = 0.38F;
};

struct VegetationScene {
    std::array<RenderMesh, 2> prototypes;
    // Cheap silhouettes used once a tree is far from the camera corridor.
    std::array<RenderMesh, 2> distantPrototypes;
    std::vector<TreeInstance> instances;
    // Young conifers and riparian shrubs that give the tree line depth.
    std::vector<TreeInstance> understory;
    std::uint64_t fingerprint = 0;
};

[[nodiscard]] VegetationScene buildVegetationScene(
    const WorldDefinition& world,
    VegetationSettings settings = {});

}  // namespace natureview
