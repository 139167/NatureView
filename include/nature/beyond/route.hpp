#pragma once

#include <cstddef>
#include <vector>

#include "nature/core/math.hpp"

// C++ port of the reference project's route/landscape modules
// (beyond-the-blue/src/route.js). The functions keep the same names and
// semantics so the two code bases can be compared side by side.
namespace natureview::beyond {

inline constexpr float kBridgeStart = -1480.0F;
inline constexpr float kBridgeEnd = 550.0F;
inline constexpr float kPierPitch = 19.0F;
inline constexpr float kTrackStart = -1600.0F;
inline constexpr float kTrackEnd = 1180.0F;

// Repeatable value noise used for rock displacement and terrain detail.
[[nodiscard]] float relief(float x, float z);

// Track centre line: the route leaves the far shore, sweeps offshore and
// climbs back to the headland.
[[nodiscard]] float trackZ(float s);
[[nodiscard]] float trackY(float s);
[[nodiscard]] Vec3 route(float s);
[[nodiscard]] Vec3 tangent(float s);
[[nodiscard]] Vec3 right(float s);

// Pier stations along the bridge.
[[nodiscard]] std::vector<float> pierStations();

// Where the coast meets the water for a given x.
[[nodiscard]] float shoreLine(float x);

struct Island {
    float centerX = 0.0F;
    float centerZ = 0.0F;
    float radiusX = 0.0F;
    float radiusZ = 0.0F;
    float height = 0.0F;
    float rotation = 0.0F;
    float seed = 0.0F;
};

[[nodiscard]] const std::vector<Island>& islands();
[[nodiscard]] float islandHeight(float x, float z, const Island& island);

// Mainland height field around the track, and the combined terrain height
// (mainland vs. island domes) that the reference uses for its ground mesh.
[[nodiscard]] float alpineHeight(float x, float z, float lowland);
[[nodiscard]] float mainlandHeight(float x, float z);
[[nodiscard]] float terrainHeight(float x, float z);

}  // namespace natureview::beyond
