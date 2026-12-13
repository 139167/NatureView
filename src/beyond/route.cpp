#include "nature/beyond/route.hpp"

#include <cmath>
#include <cstdint>

namespace natureview::beyond {
namespace {

float smoothstep(float edge0, float edge1, float value) {
    const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

float gauss(float value) {
    return std::exp(-value * value);
}

// Signed, repeatable rock displacement (JS joint()).
float joint(std::int32_t u, std::int32_t v) {
    std::uint32_t h = static_cast<std::uint32_t>(u) * 0x51c3074dU ^
                      static_cast<std::uint32_t>(v) * 0x6b8441e3U;
    h = (h ^ (h >> 15U)) * 0xe9846af7U;
    h ^= h >> 15U;
    return static_cast<float>(static_cast<std::int32_t>(h)) / 2147483648.0F;
}

}  // namespace

float relief(float x, float z) {
    const float u = std::floor(x);
    const float v = std::floor(z);
    const float a = x - u;
    const float b = z - v;
    const float s = a * a * (3.0F - 2.0F * a);
    const float t = b * b * (3.0F - 2.0F * b);
    const auto ui = static_cast<std::int32_t>(u);
    const auto vi = static_cast<std::int32_t>(v);
    const float nearValue =
        joint(ui, vi) * (1.0F - s) + joint(ui + 1, vi) * s;
    const float farValue =
        joint(ui, vi + 1) * (1.0F - s) + joint(ui + 1, vi + 1) * s;
    return nearValue + (farValue - nearValue) * t;
}

float trackZ(float s) {
    if (s < 0.0F) {
        return -660.0F * (1.0F - gauss(s / 955.0F));
    }
    return 48.0F * (1.0F - std::cos(s / 223.0F)) -
           27.0F * std::sin((s - 550.0F) / 89.0F) *
               smoothstep(480.0F, 700.0F, s);
}

float trackY(float s) {
    return 6.4F + 19.0F * smoothstep(550.0F, 1000.0F, s) +
           5.0F * smoothstep(1480.0F, 1600.0F, -s);
}

Vec3 route(float s) {
    return {-s, trackY(s), trackZ(s)};
}

Vec3 tangent(float s) {
    return normalize(route(s + 0.1F) - route(s - 0.1F));
}

Vec3 right(float s) {
    const Vec3 direction = tangent(s);
    return normalize({direction.z, 0.0F, -direction.x});
}

std::vector<float> pierStations() {
    std::vector<float> stations;
    stations.reserve(107);
    for (int index = 0; index < 107; ++index) {
        stations.push_back(-1473.0F + static_cast<float>(index) * kPierPitch);
    }
    return stations;
}

float shoreLine(float x) {
    const float s = -x;
    const float cliff = 64.0F + 18.0F * std::cos(s * 0.018F) +
                        8.0F * std::sin(s * 0.036F) +
                        2.5F * std::sin(s * 0.132F);
    const bool far = s < 0.0F;
    const float d = far ? kBridgeStart - s : s - kBridgeEnd;
    return trackZ(s) - cliff +
           (cliff + 48.0F) * (1.0F - smoothstep(-20.0F, 36.0F, d)) +
           255.0F * (1.0F - smoothstep(-64.0F, -5.0F, d)) +
           900.0F * (1.0F - smoothstep(-295.0F, -55.0F, d));
}

const std::vector<Island>& islands() {
    static const std::vector<Island> table = {
        {199.0F, 91.0F, 31.0F, 18.0F, 8.0F, -0.20F, 2.01F},
        {-985.0F, -1040.0F, 245.0F, 114.0F, 56.0F, -0.35F, 2.2F},
        {-1280.0F, -1000.0F, 230.0F, 122.0F, 71.0F, 0.49F, 1.2F},
        {530.0F, -1490.0F, 305.0F, 130.0F, 39.0F, -0.5F, 2.3F},
        {860.0F, -1550.0F, 272.0F, 115.0F, 70.0F, 0.19F, 3.5F},
        {1290.0F, -1350.0F, 273.0F, 174.0F, 35.0F, -0.30F, 1.1F},
        {1420.0F, 520.0F, 470.0F, 171.0F, 37.0F, -0.30F, 2.7F},
        {-1460.0F, 720.0F, 490.0F, 132.0F, 85.0F, 0.5F, 1.1F},
        {105.0F, 1730.0F, 315.0F, 200.0F, 75.0F, -0.35F, 3.5F},
    };
    return table;
}

float islandHeight(float x, float z, const Island& island) {
    const float dx = x - island.centerX;
    const float dz = z - island.centerZ;
    const float cosR = std::cos(island.rotation);
    const float sinR = std::sin(island.rotation);
    const float u = (dx * cosR - dz * sinR) / island.radiusX;
    const float v = (dx * sinR + dz * cosR) / island.radiusZ;
    const float angle = std::atan2(v, u);
    const float radial = std::hypot(u, v) *
        (1.0F + 0.12F * std::sin(5.0F * angle + island.seed) +
         0.09F * std::cos(3.0F * angle - island.seed) +
         0.025F * std::sin(angle * 14.0F));
    const float dome = std::max(0.0F, 1.0F - std::pow(radial, 1.53F));
    const float spurs = 0.77F +
        0.16F * std::cos(5.0F * u + 2.0F * v + island.seed) +
        0.10F * std::cos(9.0F * v - 3.0F * u - island.seed);
    const float detail =
        (std::sin(u * 38.0F + v * 21.0F) * std::sin(v * 35.0F) +
         0.6F * std::cos(u * 22.0F - v * 17.0F)) * 0.012F;
    const float mass =
        island.height *
            (std::pow(dome, 1.25F) * spurs +
             detail * smoothstep(0.0F, 0.22F, dome)) -
        (radial - 0.92F) * 8.0F - 2.5F;
    if (island.radiusX < 66.0F || radial > 1.06F) {
        return std::max(-27.0F, mass);
    }
    const float fold = 1.0F - std::abs(std::sin(
        5.0F * u + 3.0F * v + island.seed +
        relief(x * 0.012F, z * 0.012F)));
    const float ridge = fold * fold * island.height * 0.36F +
                        relief(x * 0.027F, z * 0.021F) * 7.0F +
                        relief(x * 0.094F, z * 0.067F) * 2.0F;
    return mass + ridge * smoothstep(0.0F, 0.31F, dome);
}

}  // namespace natureview::beyond
