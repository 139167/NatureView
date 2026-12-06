#include "nature/core/world.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "nature/core/noise.hpp"

namespace natureview {
namespace {

constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr float kWorldSizeMeters = 6000.0F;
constexpr std::uint32_t kTerrainResolution = 257;
constexpr std::uint32_t kRiverSampleCount = 513;

float seedUnit(std::uint64_t seed, std::uint64_t salt) {
    const std::uint64_t value = mixBits(seed ^ salt);
    return static_cast<float>(value >> 40U) * (1.0F / 16777216.0F);
}

struct RiverGeometry {
    float x = 0.0F;
    float waterHeight = 0.0F;
};

class RiverRule {
public:
    explicit RiverRule(std::uint64_t seed)
        : phaseA_(seedUnit(seed, 0x41a7c93d2e5f886bULL) * 2.0F * kPi),
          phaseB_(seedUnit(seed, 0x8f13d9276bb41ac5ULL) * 2.0F * kPi),
          phaseC_(seedUnit(seed, 0xcf364e17a9b80521ULL) * 2.0F * kPi) {}

    [[nodiscard]] RiverGeometry at(float z) const {
        const float normalizedZ = z / (kWorldSizeMeters * 0.5F);
        const float x =
            150.0F * std::sin(normalizedZ * 1.7F + phaseA_) +
            58.0F * std::sin(normalizedZ * 3.9F + phaseB_);
        const float waterHeight =
            18.0F + normalizedZ * 4.0F +
            1.4F * std::sin(z * 0.0027F + phaseC_);
        return {x, waterHeight};
    }

private:
    float phaseA_;
    float phaseB_;
    float phaseC_;
};


class HeightField {
public:
    HeightField(std::vector<float>& heights, std::uint32_t resolution)
        : heights_(heights), resolution_(resolution) {}

    [[nodiscard]] float sample(float gridX, float gridZ) const {
        const float maxIndex = static_cast<float>(resolution_ - 1);
        const float x = clamp(gridX, 0.0F, maxIndex);
        const float z = clamp(gridZ, 0.0F, maxIndex);
        const auto x0 = static_cast<std::uint32_t>(x);
        const auto z0 = static_cast<std::uint32_t>(z);
        const std::uint32_t x1 = std::min(x0 + 1, resolution_ - 1);
        const std::uint32_t z1 = std::min(z0 + 1, resolution_ - 1);
        const float fx = x - static_cast<float>(x0);
        const float fz = z - static_cast<float>(z0);
        const float south = lerp(at(x0, z0), at(x1, z0), fx);
        const float north = lerp(at(x0, z1), at(x1, z1), fx);
        return lerp(south, north, fz);
    }

    [[nodiscard]] Vec2 gradient(float gridX, float gridZ) const {
        const float left = sample(gridX - 1.0F, gridZ);
        const float right = sample(gridX + 1.0F, gridZ);
        const float south = sample(gridX, gridZ - 1.0F);
        const float north = sample(gridX, gridZ + 1.0F);
        return {(right - left) * 0.5F, (north - south) * 0.5F};
    }

    void deposit(float gridX, float gridZ, float amount) {
        const float maxIndex = static_cast<float>(resolution_ - 1);
        const float x = clamp(gridX, 0.0F, maxIndex);
        const float z = clamp(gridZ, 0.0F, maxIndex);
        const auto x0 = static_cast<std::uint32_t>(x);
        const auto z0 = static_cast<std::uint32_t>(z);
        const std::uint32_t x1 = std::min(x0 + 1, resolution_ - 1);
        const std::uint32_t z1 = std::min(z0 + 1, resolution_ - 1);
        const float fx = x - static_cast<float>(x0);
        const float fz = z - static_cast<float>(z0);
        at(x0, z0) += amount * (1.0F - fx) * (1.0F - fz);
        at(x1, z0) += amount * fx * (1.0F - fz);
        at(x0, z1) += amount * (1.0F - fx) * fz;
        at(x1, z1) += amount * fx * fz;
    }

    void erodeBrush(float gridX, float gridZ, float amount) {
        constexpr int radius = 2;
        constexpr float falloff = 2.0F;
        float weightSum = 0.0F;
        for (int offsetZ = -radius; offsetZ <= radius; ++offsetZ) {
            for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
                const float distance = std::sqrt(
                    static_cast<float>(offsetX * offsetX + offsetZ * offsetZ));
                weightSum += std::max(0.0F, falloff - distance);
            }
        }
        if (weightSum <= 0.0F) {
            return;
        }
        for (int offsetZ = -radius; offsetZ <= radius; ++offsetZ) {
            for (int offsetX = -radius; offsetX <= radius; ++offsetX) {
                const float distance = std::sqrt(
                    static_cast<float>(offsetX * offsetX + offsetZ * offsetZ));
                const float weight = std::max(0.0F, falloff - distance);
                if (weight <= 0.0F) {
                    continue;
                }
                const int x = static_cast<int>(gridX) + offsetX;
                const int z = static_cast<int>(gridZ) + offsetZ;
                if (x < 0 || z < 0 ||
                    x >= static_cast<int>(resolution_) ||
                    z >= static_cast<int>(resolution_)) {
                    continue;
                }
                at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(z)) -=
                    amount * weight / weightSum;
            }
        }
    }

private:
    [[nodiscard]] float& at(std::uint32_t x, std::uint32_t z) {
        return heights_[static_cast<std::size_t>(z) * resolution_ + x];
    }
    [[nodiscard]] float at(std::uint32_t x, std::uint32_t z) const {
        return heights_[static_cast<std::size_t>(z) * resolution_ + x];
    }

    std::vector<float>& heights_;
    std::uint32_t resolution_;
};

// Droplet-based hydraulic erosion: every drop follows the gradient, picks up
// sediment where it accelerates and drops it where the slope flattens. The
// result is the dendritic gully/ridge structure real mountain slopes have.
template <typename SpawnAllowed>
void erodeHeights(
    std::vector<float>& heights,
    std::uint32_t resolution,
    std::uint64_t seed,
    SpawnAllowed spawnAllowed) {
    HeightField field(heights, resolution);
    std::uint64_t randomState = mixBits(seed ^ 0x9f4b2d8c1e7305a7ULL);
    auto nextUnit = [&randomState]() {
        randomState = mixBits(randomState + 0x9e3779b97f4a7c15ULL);
        return static_cast<float>(randomState >> 40U) * (1.0F / 16777216.0F);
    };

    constexpr int dropletCount = 90000;
    constexpr int maxSteps = 40;
    constexpr float inertia = 0.06F;
    constexpr float capacityFactor = 2.4F;
    constexpr float erodeSpeed = 0.28F;
    constexpr float depositSpeed = 0.30F;
    constexpr float evaporate = 0.015F;
    constexpr float gravity = 6.0F;
    constexpr float minSlope = 0.01F;
    const float maxIndex = static_cast<float>(resolution - 1);

    for (int droplet = 0; droplet < dropletCount; ++droplet) {
        float positionX = nextUnit() * (maxIndex - 2.0F) + 1.0F;
        float positionZ = nextUnit() * (maxIndex - 2.0F) + 1.0F;
        if (!spawnAllowed(positionX, positionZ)) {
            continue;
        }
        Vec2 direction{0.0F, 0.0F};
        float speed = 1.0F;
        float water = 1.0F;
        float sediment = 0.0F;

        for (int step = 0; step < maxSteps; ++step) {
            const Vec2 gradient = field.gradient(positionX, positionZ);
            const float height = field.sample(positionX, positionZ);
            direction = {direction.x * inertia - gradient.x * (1.0F - inertia),
                         direction.z * inertia - gradient.z * (1.0F - inertia)};
            const float magnitude =
                std::sqrt(direction.x * direction.x + direction.z * direction.z);
            if (magnitude < 1.0e-6F) {
                break;
            }
            direction = {direction.x / magnitude, direction.z / magnitude};

            const float nextX = positionX + direction.x;
            const float nextZ = positionZ + direction.z;
            if (nextX < 1.0F || nextZ < 1.0F ||
                nextX >= maxIndex - 1.0F || nextZ >= maxIndex - 1.0F) {
                break;
            }
            const float nextHeight = field.sample(nextX, nextZ);
            const float heightDelta = nextHeight - height;
            const float capacity =
                std::max(-heightDelta, minSlope) * speed * water * capacityFactor;

            if (sediment > capacity || heightDelta > 0.0F) {
                const float deposit = heightDelta > 0.0F
                    ? std::min(heightDelta, sediment)
                    : (sediment - capacity) * depositSpeed;
                sediment -= deposit;
                field.deposit(positionX, positionZ, deposit);
            } else {
                const float amount =
                    std::min((capacity - sediment) * erodeSpeed, -heightDelta);
                field.erodeBrush(positionX, positionZ, amount);
                sediment += amount;
            }

            speed = std::sqrt(std::max(
                0.0F, speed * speed + heightDelta * gravity));
            water *= (1.0F - evaporate);
            positionX = nextX;
            positionZ = nextZ;
            if (water < 0.01F) {
                break;
            }
        }
    }

    for (float& height : heights) {
        height = clamp(height, -20.0F, 2600.0F);
    }
}

}  // namespace

float WorldDefinition::sampleHeight(float x, float z) const {
    if (heights.empty() || resolution < 2 || sizeMeters <= 0.0F) {
        return 0.0F;
    }

    const float halfSize = sizeMeters * 0.5F;
    const float normalizedX = clamp((x + halfSize) / sizeMeters, 0.0F, 1.0F);
    const float normalizedZ = clamp((z + halfSize) / sizeMeters, 0.0F, 1.0F);
    const float gridX = normalizedX * static_cast<float>(resolution - 1);
    const float gridZ = normalizedZ * static_cast<float>(resolution - 1);

    const auto x0 = static_cast<std::uint32_t>(gridX);
    const auto z0 = static_cast<std::uint32_t>(gridZ);
    const auto x1 = std::min(x0 + 1, resolution - 1);
    const auto z1 = std::min(z0 + 1, resolution - 1);
    const float weightX = gridX - static_cast<float>(x0);
    const float weightZ = gridZ - static_cast<float>(z0);

    const auto heightAt = [this](std::uint32_t px, std::uint32_t pz) {
        return heights[static_cast<std::size_t>(pz) * resolution + px];
    };

    const float south = lerp(heightAt(x0, z0), heightAt(x1, z0), weightX);
    const float north = lerp(heightAt(x0, z1), heightAt(x1, z1), weightX);
    return lerp(south, north, weightZ);
}

float WorldDefinition::riverXAt(float z) const {
    if (river.empty()) {
        return 0.0F;
    }

    const float normalized = clamp((z + sizeMeters * 0.5F) / sizeMeters, 0.0F, 1.0F);
    const float position = normalized * static_cast<float>(river.size() - 1);
    const auto index = static_cast<std::size_t>(position);
    const auto nextIndex = std::min(index + 1, river.size() - 1);
    return lerp(river[index].center.x, river[nextIndex].center.x,
                position - static_cast<float>(index));
}

float WorldDefinition::riverHeightAt(float z) const {
    if (river.empty()) {
        return 0.0F;
    }

    const float normalized = clamp((z + sizeMeters * 0.5F) / sizeMeters, 0.0F, 1.0F);
    const float position = normalized * static_cast<float>(river.size() - 1);
    const auto index = static_cast<std::size_t>(position);
    const auto nextIndex = std::min(index + 1, river.size() - 1);
    return lerp(river[index].waterHeight, river[nextIndex].waterHeight,
                position - static_cast<float>(index));
}

float WorldDefinition::riverHalfWidthAt(float z) const {
    return 22.0F + 4.0F * std::sin(z * 0.0061F);
}

WorldDefinition generateHeroWorld(std::uint64_t seed) {
    WorldDefinition world;
    world.seed = seed;
    world.sizeMeters = kWorldSizeMeters;
    world.latitudeDegrees = 64.0F;
    world.resolution = kTerrainResolution;
    world.heights.resize(static_cast<std::size_t>(kTerrainResolution) * kTerrainResolution);
    world.river.resize(kRiverSampleCount);

    const RiverRule riverRule(seed);
    const Noise2D elevationNoise(seed ^ 0x73b7c91a5e4d820fULL);
    const Noise2D ridgeNoise(seed ^ 0xe1694d2a8c5073b1ULL);
    const Noise2D detailNoise(seed ^ 0x1c8a6e93d725b40fULL);
    const float halfSize = kWorldSizeMeters * 0.5F;
    const float cellSize = kWorldSizeMeters / static_cast<float>(kTerrainResolution - 1);

    float waterLevelSum = 0.0F;
    for (std::size_t index = 0; index < world.river.size(); ++index) {
        const float amount = static_cast<float>(index) /
                             static_cast<float>(world.river.size() - 1);
        const float z = -halfSize + amount * kWorldSizeMeters;
        const RiverGeometry geometry = riverRule.at(z);
        world.river[index] = {{geometry.x, z}, geometry.waterHeight};
        waterLevelSum += geometry.waterHeight;
    }
    world.waterLevelMeters = waterLevelSum / static_cast<float>(world.river.size());

    for (std::uint32_t row = 0; row < kTerrainResolution; ++row) {
        const float z = -halfSize + static_cast<float>(row) * cellSize;
        const RiverGeometry river = riverRule.at(z);

        for (std::uint32_t column = 0; column < kTerrainResolution; ++column) {
            const float x = -halfSize + static_cast<float>(column) * cellSize;
            const float distanceToRiver = std::abs(x - river.x);
            const float valley = smoothstep(45.0F, 1850.0F, distanceToRiver);
            const float broadElevation = elevationNoise.fbm(x * 0.00048F, z * 0.00048F, 5);
            const float ridge =
                1.0F - std::abs(ridgeNoise.fbm(x * 0.00082F, z * 0.00082F, 4));
            const float detail =
                detailNoise.fbm(x * 0.0036F, z * 0.0036F, 4) * 32.0F +
                detailNoise.fbm(x * 0.016F + 31.0F, z * 0.016F - 17.0F, 3) * 2.2F;

            const float mountain = std::pow(valley, 1.28F) * 760.0F;
            const float ridgeline = std::pow(valley, 2.15F) * ridge * 760.0F;
            // Carve the channel only inside the river, so the banks stand at
            // or above the waterline instead of leaving a dry sunken apron.
            const float channelWidth = 22.0F + 4.0F * std::sin(z * 0.0061F);
            const float channel = -3.6F * (1.0F - smoothstep(
                channelWidth * 0.45F,
                channelWidth + 2.0F,
                distanceToRiver));
            const float broadVariation = broadElevation * 80.0F * (0.12F + 0.88F * valley);
            const float localVariation = detail * (0.08F + 0.92F * valley);

            const auto index = static_cast<std::size_t>(row) * kTerrainResolution + column;
            world.heights[index] =
                river.waterHeight + channel + mountain + ridgeline + broadVariation +
                localVariation;
        }
    }

    // Erode the slopes, then keep the river corridor exactly as generated so
    // the waterline still meets the river mesh. The blend makes the transition
    // from the smooth valley floor to the eroded mountains continuous.
    const std::vector<float> smoothHeights = world.heights;
    erodeHeights(
        world.heights,
        kTerrainResolution,
        seed,
        [](float, float) { return true; });
    for (std::uint32_t row = 0; row < kTerrainResolution; ++row) {
        const float z = -halfSize + static_cast<float>(row) * cellSize;
        const RiverGeometry river = riverRule.at(z);
        for (std::uint32_t column = 0; column < kTerrainResolution; ++column) {
            const float x = -halfSize + static_cast<float>(column) * cellSize;
            const float distanceToRiver = std::abs(x - river.x);
            const float blend = smoothstep(75.0F, 210.0F, distanceToRiver);
            const auto index =
                static_cast<std::size_t>(row) * kTerrainResolution + column;
            world.heights[index] = lerp(
                smoothHeights[index], world.heights[index], blend);
        }
    }

    std::uint64_t fingerprint = kFnvOffset;
    hashCombine(fingerprint, seed);
    hashCombine(fingerprint, world.latitudeDegrees);
    hashCombine(fingerprint, static_cast<std::uint64_t>(kTerrainResolution));
    for (const float height : world.heights) {
        hashCombine(fingerprint, height);
    }
    for (const RiverSample& sample : world.river) {
        hashCombine(fingerprint, sample.center.x);
        hashCombine(fingerprint, sample.center.z);
        hashCombine(fingerprint, sample.waterHeight);
    }
    world.fingerprint = fingerprint;

    return world;
}

}  // namespace natureview
