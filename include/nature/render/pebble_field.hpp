#pragma once

#include <cstdint>
#include <vector>

#include "nature/core/camera.hpp"
#include "nature/core/world.hpp"
#include "nature/render/grass_field.hpp"
#include "nature/render/render_scene.hpp"

namespace natureview {

// A single stone on the gravel bank. Scaled in metres.
struct PebbleInstance {
    Vec3 position;
    float scaleMeters = 0.0F;
    float yawRadians = 0.0F;
    float tiltRadians = 0.0F;
    float colorVariant = 0.0F;
    float wetness = 0.0F;
};

struct PebbleFieldSettings {
    float radiusMeters = 22.0F;
    float cellMeters = 0.12F;
    float bankDensity = 110.0F;    // stones per square metre on the wet bank
    float meadowDensity = 1.6F;   // sparse stones scattered into the meadow
    float terrainChunkMeters = 500.0F;
    std::uint32_t terrainVerticesPerSide = 33;
};

struct PebbleField {
    std::vector<PebbleInstance> pebbles;
    float radiusMeters = 0.0F;
    std::uint64_t fingerprint = 0;
};

// Low-poly stone prototype in unit space (roughly one metre across).
[[nodiscard]] RenderMesh createPebblePrototype();

[[nodiscard]] PebbleField buildPebbleField(
    const WorldDefinition& world,
    const CameraState& camera,
    PebbleFieldSettings settings = {});

}  // namespace natureview
