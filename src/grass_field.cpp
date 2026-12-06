#include "nature/render/grass_field.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "nature/core/math.hpp"
#include "nature/core/noise.hpp"

namespace natureview {
namespace {

constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr std::uint64_t kGrassSalt = 0x4b8f2d61c3a7e095ULL;

float unitHash(std::uint64_t value) {
    return static_cast<float>(mixBits(value) >> 40U) * (1.0F / 16777216.0F);
}

float latticeHeight(
    const WorldDefinition& world,
    std::int64_t x,
    std::int64_t z,
    float cellSize,
    float halfWorld) {
    return world.sampleHeight(
        static_cast<float>(x) * cellSize - halfWorld,
        static_cast<float>(z) * cellSize - halfWorld);
}

}  // namespace

float terrainMeshHeightAt(
    const WorldDefinition& world,
    float x,
    float z,
    float chunkSizeMeters,
    std::uint32_t verticesPerSide) {
    if (verticesPerSide < 2 || chunkSizeMeters <= 0.0F) {
        return world.sampleHeight(x, z);
    }
    const float cellSize =
        chunkSizeMeters / static_cast<float>(verticesPerSide - 1);
    const float halfWorld = world.sizeMeters * 0.5F;
    const float gridX = (x + halfWorld) / cellSize;
    const float gridZ = (z + halfWorld) / cellSize;
    const double floorX = std::floor(static_cast<double>(gridX));
    const double floorZ = std::floor(static_cast<double>(gridZ));
    const auto x0 = static_cast<std::int64_t>(floorX);
    const auto z0 = static_cast<std::int64_t>(floorZ);
    const float fx = gridX - static_cast<float>(x0);
    const float fz = gridZ - static_cast<float>(z0);

    const float h00 = latticeHeight(world, x0, z0, cellSize, halfWorld);
    const float h10 = latticeHeight(world, x0 + 1, z0, cellSize, halfWorld);
    const float h01 = latticeHeight(world, x0, z0 + 1, cellSize, halfWorld);
    const float h11 = latticeHeight(world, x0 + 1, z0 + 1, cellSize, halfWorld);

    // The terrain mesh splits each quad along the (0,1)-(1,0) diagonal.
    if (fx + fz <= 1.0F) {
        return h00 + (h10 - h00) * fx + (h01 - h00) * fz;
    }
    return h11 + (h01 - h11) * (1.0F - fx) + (h10 - h11) * (1.0F - fz);
}

GrassField buildGrassField(
    const WorldDefinition& world,
    const CameraState& camera,
    GrassFieldSettings settings) {
    GrassField field;
    const float cell = std::max(settings.cellMeters, 0.2F);
    const float radius = std::max(settings.radiusMeters, 1.0F);
    field.radiusMeters = radius;

    const Noise2D meadowNoise(world.seed ^ 0x61c8a3d94f27b015ULL);
    const double originX = std::floor(
        (static_cast<double>(camera.position.x) - radius) / cell);
    const double originZ = std::floor(
        (static_cast<double>(camera.position.z) - radius) / cell);
    const auto cellCount = static_cast<std::int64_t>(
        std::ceil(2.0 * radius / cell) + 1.0);

    field.blades.reserve(static_cast<std::size_t>(
        settings.bladesPerSquareMeter * 3.14159265F * radius * radius));

    for (std::int64_t cellZ = 0; cellZ < cellCount; ++cellZ) {
        for (std::int64_t cellX = 0; cellX < cellCount; ++cellX) {
            const std::int64_t ix = static_cast<std::int64_t>(originX) + cellX;
            const std::int64_t iz = static_cast<std::int64_t>(originZ) + cellZ;
            const float x = (static_cast<float>(ix) + 0.5F) * cell;
            const float z = (static_cast<float>(iz) + 0.5F) * cell;
            const float dx = x - camera.position.x;
            const float dz = z - camera.position.z;
            const float distance = std::sqrt(dx * dx + dz * dz);
            if (distance > radius) {
                continue;
            }

            const std::uint64_t cellSeed =
                mixBits(world.seed ^ kGrassSalt ^
                        (static_cast<std::uint64_t>(ix) << 32U) ^
                        static_cast<std::uint64_t>(iz));
            const float meadow = meadowNoise.fbm(
                x * 0.0125F, z * 0.0125F, 3);
            const float edgeFade =
                smoothstep(radius, radius * 0.88F, distance);
            const float density = settings.bladesPerSquareMeter *
                                  (0.35F + 0.90F * clamp(0.5F + 0.5F * meadow, 0.0F, 1.0F)) *
                                  edgeFade;
            const float expected = density * cell * cell;
            const float fraction = unitHash(cellSeed ^ 0x11ULL);
            int bladeCount = static_cast<int>(expected);
            if (fraction < expected - static_cast<float>(bladeCount)) {
                ++bladeCount;
            }
            bladeCount = std::min(bladeCount, 4);

            for (int blade = 0; blade < bladeCount; ++blade) {
                const std::uint64_t bladeSeed =
                    mixBits(cellSeed ^ (static_cast<std::uint64_t>(blade) + 1ULL) *
                                            0x9e3779b97f4a7c15ULL);
                const float px = (static_cast<float>(ix) +
                                  unitHash(bladeSeed ^ 0x21ULL)) *
                                 cell;
                const float pz = (static_cast<float>(iz) +
                                  unitHash(bladeSeed ^ 0x22ULL)) *
                                 cell;
                const float groundHeight = terrainMeshHeightAt(
                    world,
                    px,
                    pz,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);

                const float riverDistance =
                    std::abs(px - world.riverXAt(pz));
                // Keep the gravel bank clear: grass starts a few metres
                // beyond the waterline.
                // The gravel bar occupies the first ~12 m; grass starts past it.
                if (riverDistance <
                    world.riverHalfWidthAt(pz) + 12.5F) {
                    continue;
                }
                if (groundHeight < world.riverHeightAt(pz) + 0.20F) {
                    continue;
                }
                if (groundHeight > 980.0F) {
                    continue;
                }

                constexpr float slopeStep = 1.1F;
                const float heightLeft = terrainMeshHeightAt(
                    world, px - slopeStep, pz,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);
                const float heightRight = terrainMeshHeightAt(
                    world, px + slopeStep, pz,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);
                const float heightSouth = terrainMeshHeightAt(
                    world, px, pz - slopeStep,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);
                const float heightNorth = terrainMeshHeightAt(
                    world, px, pz + slopeStep,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);
                const Vec3 normal = normalize({
                    heightLeft - heightRight,
                    2.0F * slopeStep,
                    heightSouth - heightNorth,
                });
                if (normal.y < 0.66F) {
                    continue;
                }

                const float bladeHeight =
                    (0.13F + unitHash(bladeSeed ^ 0x33ULL) * 0.22F) * edgeFade;
                if (bladeHeight < 0.02F) {
                    continue;
                }
                field.blades.push_back({
                    {px, groundHeight - 0.02F, pz},
                    bladeHeight,
                    0.016F + unitHash(bladeSeed ^ 0x44ULL) * 0.018F,
                    unitHash(bladeSeed ^ 0x55ULL) * 2.0F * kPi,
                    0.18F + unitHash(bladeSeed ^ 0x66ULL) * 0.55F,
                    unitHash(bladeSeed ^ 0x77ULL) * 2.0F * kPi,
                    unitHash(bladeSeed ^ 0x88ULL),
                });
            }
        }
    }

    std::uint64_t fingerprint = kFnvOffset;
    hashCombine(fingerprint, world.fingerprint);
    hashCombine(
        fingerprint,
        static_cast<std::uint64_t>(field.blades.size()));
    for (const GrassBlade& blade : field.blades) {
        hashCombine(fingerprint, blade.position.x);
        hashCombine(fingerprint, blade.position.y);
        hashCombine(fingerprint, blade.position.z);
        hashCombine(fingerprint, blade.heightMeters);
        hashCombine(fingerprint, blade.yawRadians);
    }
    field.fingerprint = fingerprint;
    return field;
}

}  // namespace natureview
