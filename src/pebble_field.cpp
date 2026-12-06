#include "nature/render/pebble_field.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdint>

#include "nature/core/math.hpp"

namespace natureview {
namespace {

constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr std::uint64_t kPebbleSalt = 0x2f7c1d95b4e80631ULL;

float unitHash(std::uint64_t value) {
    return static_cast<float>(mixBits(value) >> 40U) * (1.0F / 16777216.0F);
}

}  // namespace

static void appendTriangle(
    RenderMesh& mesh,
    const Vec3& a,
    const Vec3& b,
    const Vec3& c,
    float materialKind) {
    Vec3 normal = normalize(cross(b - a, c - a));
    if (normal.y < 0.0F) {
        normal = normal * -1.0F;
    }
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({a, normal, {materialKind, 0.0F}});
    mesh.vertices.push_back({b, normal, {materialKind, 0.0F}});
    mesh.vertices.push_back({c, normal, {materialKind, 0.0F}});
    mesh.indices.push_back(base);
    mesh.indices.push_back(base + 1);
    mesh.indices.push_back(base + 2);
}

RenderMesh createPebblePrototype() {
    RenderMesh mesh;
    constexpr int sides = 6;
    // Irregular rim radii give the stone an asymmetric silhouette.
    const float rimRadius[sides] = {
        0.52F, 0.46F, 0.55F, 0.48F, 0.44F, 0.53F,
    };
    for (int side = 0; side < sides; ++side) {
        const float angle0 = static_cast<float>(side) * 2.0F * std::numbers::pi_v<float> /
                             static_cast<float>(sides);
        const float angle1 = static_cast<float>(side + 1) * 2.0F * std::numbers::pi_v<float> /
                             static_cast<float>(sides);
        const Vec3 top0 = {std::cos(angle0) * rimRadius[side], 0.16F,
                           std::sin(angle0) * rimRadius[side]};
        const Vec3 top1 = {std::cos(angle1) * rimRadius[(side + 1) % sides], 0.16F,
                           std::sin(angle1) * rimRadius[(side + 1) % sides]};
        const Vec3 bottom0 = {top0.x * 0.86F, -0.14F, top0.z * 0.86F};
        const Vec3 bottom1 = {top1.x * 0.86F, -0.14F, top1.z * 0.86F};
        const Vec3 crown = {0.02F, 0.30F, -0.01F};
        const Vec3 keel = {-0.02F, -0.20F, 0.01F};
        appendTriangle(mesh, top0, crown, top1, 2.0F);
        appendTriangle(mesh, top0, top1, bottom0, 2.0F);
        appendTriangle(mesh, bottom0, top1, bottom1, 2.0F);
        appendTriangle(mesh, bottom0, keel, bottom1, 2.0F);
    }
    mesh.bounds = {{-0.6F, -0.25F, -0.6F}, {0.6F, 0.35F, 0.6F}};
    return mesh;
}

namespace {

float latticeNoise(std::uint64_t seed, float x, float z) {
    const int xi = static_cast<int>(std::floor(x));
    const int zi = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(xi);
    const float fz = z - static_cast<float>(zi);
    const auto smoothStep = [](float t) { return t * t * (3.0F - 2.0F * t); };
    const auto lattice = [&](int a, int b) {
        return unitHash(
            seed ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(a)) *
                    0x9e3779b97f4a7c15ULL) ^
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(b)) *
             0xc2b2ae3d27d4eb4fULL));
    };
    const float s = smoothStep(fx);
    const float t = smoothStep(fz);
    const float a = lattice(xi, zi) * (1.0F - s) + lattice(xi + 1, zi) * s;
    const float b = lattice(xi, zi + 1) * (1.0F - s) + lattice(xi + 1, zi + 1) * s;
    return a * (1.0F - t) + b * t;
}

}  // namespace

PebbleField buildPebbleField(
    const WorldDefinition& world,
    const CameraState& camera,
    PebbleFieldSettings settings) {
    PebbleField field;
    const float cell = std::max(settings.cellMeters, 0.05F);
    const float radius = std::max(settings.radiusMeters, 1.0F);
    field.radiusMeters = radius;

    const double originX = std::floor(
        (static_cast<double>(camera.position.x) - radius) / cell);
    const double originZ = std::floor(
        (static_cast<double>(camera.position.z) - radius) / cell);
    const auto cellCount = static_cast<std::int64_t>(
        std::ceil(2.0 * radius / cell) + 1.0);

    for (std::int64_t cellZ = 0; cellZ < cellCount; ++cellZ) {
        for (std::int64_t cellX = 0; cellX < cellCount; ++cellX) {
            const std::int64_t ix = static_cast<std::int64_t>(originX) + cellX;
            const std::int64_t iz = static_cast<std::int64_t>(originZ) + cellZ;
            const float x = (static_cast<float>(ix) + 0.5F) * cell;
            const float z = (static_cast<float>(iz) + 0.5F) * cell;
            const float dx = x - camera.position.x;
            const float dz = z - camera.position.z;
            if (std::sqrt(dx * dx + dz * dz) > radius) {
                continue;
            }

            const float halfWidth = world.riverHalfWidthAt(z);
            const float riverDistance = std::abs(x - world.riverXAt(z));
            const float beyondWater = riverDistance - halfWidth;

            float density = 0.0F;
            if (beyondWater > 0.2F && beyondWater < 9.0F) {
                // Wet gravel bar: dense, packed stones.
                density = settings.bankDensity *
                          (1.0F - smoothstep(6.0F, 9.0F, beyondWater));
            } else if (beyondWater >= 8.0F && beyondWater < 26.0F) {
                // Sparse stones thrown into the meadow edge.
                density = settings.meadowDensity *
                          (1.0F - smoothstep(16.0F, 26.0F, beyondWater));
            }
            if (density <= 0.0F) {
                continue;
            }

            // Gravel gathers in bars and riffles instead of an even scatter.
            const float cluster = 0.30F + 0.70F * latticeNoise(
                world.seed ^ 0x51abULL, x * 0.42F, z * 0.42F);
            density *= cluster;

            const float distanceToCamera = std::sqrt(dx * dx + dz * dz);
            const float edgeFade = smoothstep(radius, radius * 0.65F, distanceToCamera);
            density *= edgeFade;

            const std::uint64_t cellSeed =
                mixBits(world.seed ^ kPebbleSalt ^
                        (static_cast<std::uint64_t>(ix) << 32U) ^
                        static_cast<std::uint64_t>(iz));

            const float expected = density * cell * cell;
            int count = static_cast<int>(expected);
            if (unitHash(cellSeed ^ 0x11ULL) <
                expected - static_cast<float>(count)) {
                ++count;
            }
            count = std::min(count, 6);

            for (int index = 0; index < count; ++index) {
                const std::uint64_t seed = mixBits(
                    cellSeed ^ (static_cast<std::uint64_t>(index) + 1ULL) *
                                   0x9e3779b97f4a7c15ULL);
                const float px = (static_cast<float>(ix) +
                                  unitHash(seed ^ 0x21ULL)) * cell;
                const float pz = (static_cast<float>(iz) +
                                  unitHash(seed ^ 0x22ULL)) * cell;
                const float ground = terrainMeshHeightAt(
                    world,
                    px,
                    pz,
                    settings.terrainChunkMeters,
                    settings.terrainVerticesPerSide);
                const float water = world.riverHeightAt(pz);
                if (ground < water + 0.03F) {
                    continue;
                }
                // Mostly fine gravel; a couple of percent read as cobbles.
                const float sizeHash = unitHash(seed ^ 0x33ULL);
                const float cobble = unitHash(seed ^ 0x77ULL);
                const float scale = cobble < 0.05F
                    ? 0.075F + sizeHash * 0.10F
                    : 0.018F + sizeHash * sizeHash * 0.040F;
                const float relief =
                    (latticeNoise(world.seed ^ 0x2d9fULL, px * 1.9F, pz * 1.9F) -
                     0.5F) * 0.055F;
                field.pebbles.push_back({
                    // Prototype spans y in [-0.20, +0.30]; seat it so the
                    // stone sits on the surface instead of inside it.
                    {px, ground - scale * 0.06F + relief, pz},
                    scale,
                    unitHash(seed ^ 0x44ULL) * 2.0F * kPi,
                    (unitHash(seed ^ 0x55ULL) - 0.5F) * 0.5F,
                    unitHash(seed ^ 0x66ULL),
                    1.0F - smoothstep(0.5F, 4.0F, beyondWater),
                });
            }
        }
    }

    std::uint64_t fingerprint = kFnvOffset;
    hashCombine(fingerprint, world.fingerprint);
    hashCombine(fingerprint, static_cast<std::uint64_t>(field.pebbles.size()));
    for (const PebbleInstance& pebble : field.pebbles) {
        hashCombine(fingerprint, pebble.position.x);
        hashCombine(fingerprint, pebble.position.z);
        hashCombine(fingerprint, pebble.scaleMeters);
    }
    field.fingerprint = fingerprint;
    return field;
}

}  // namespace natureview
