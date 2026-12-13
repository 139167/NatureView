#include "nature/beyond/route.hpp"

#include <algorithm>
#include <cmath>

namespace natureview::beyond {
namespace {

float clampf(float value, float low, float high) {
    return std::min(std::max(value, low), high);
}

float smoothstep(float edge0, float edge1, float value) {
    const float t = clampf((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

float gauss(float value) {
    return std::exp(-value * value);
}

struct Summit {
    float x;
    float z;
    float w;
    float d;
    float h;
    float cut;
    float cos;
    float sin;
    float rake;
    float cove;
};

// Limestone summits, ported verbatim from the reference summit table.
const Summit* summitTable(std::size_t& count) {
    static const Summit table[] = {
        {-1512.0F, 572.0F, 109.0F * 1.24F, 89.0F, 0.42F, 0.245F},
        {-1407.0F, 577.0F, 88.0F * 1.24F, 94.0F, -0.21F, 0.425F},
        {-1355.0F, 550.0F, 45.0F * 1.24F, 76.0F, 0.33F, 0.325F},
        {-1295.0F, 488.0F, 48.0F * 1.24F, 68.0F, -0.18F, 0.295F},
        {-1239.0F, 525.0F, 68.0F * 1.24F, 82.0F, 0.58F, 0.385F},
        {-1185.0F, 541.0F, 52.0F * 1.24F, 62.0F, -0.02F, 0.385F},
        {-1139.0F, 607.0F, 55.0F * 1.24F, 79.0F, -0.37F, 0.285F},
        {-1098.0F, 609.0F, 53.0F * 1.24F, 76.0F, -0.26F, 0.445F},
        {-1062.0F, 591.0F, 28.0F * 1.24F, 50.0F, -0.06F, 0.445F},
        {-1024.0F, 594.0F, 44.0F * 1.24F, 55.0F, 0.24F, 0.365F},
        {-1010.0F, 536.0F, 41.0F * 1.24F, 56.0F, -0.09F, 0.295F},
        {-981.0F, 669.0F, 66.0F * 1.24F, 76.0F, 0.11F, 0.315F},
        {-901.0F, 571.0F, 43.0F * 1.24F, 84.0F, 0.12F, 0.355F},
        {-859.0F, 551.0F, 58.0F * 1.24F, 66.0F, -0.16F, 0.395F},
        {-822.0F, 536.0F, 37.0F * 1.24F, 58.0F, 0.14F, 0.365F},
        {-774.0F, 570.0F, 56.0F * 1.24F, 71.0F, 0.12F, 0.235F},
        {-735.0F, 484.0F, 45.0F * 1.24F, 53.0F, 0.36F, 0.255F},
        {-698.0F, 475.0F, 44.0F * 1.24F, 55.0F, 0.56F, 0.375F},
        {-681.0F, 605.0F, 74.0F * 1.24F, 75.0F, -0.41F, 0.335F},
        {-604.0F, 578.0F, 59.0F * 1.24F, 79.0F, 0.14F, 0.255F},
        {-1115.0F, 822.0F, 105.0F * 1.24F, 81.0F, 0.38F, 0.325F},
        {-1260.0F, 798.0F, 96.0F * 1.24F, 84.0F, -0.17F, 0.315F},
        {-1350.0F, 772.0F, 118.0F * 1.24F, 98.0F, -0.8F, 0.335F},
        {-838.0F, 804.0F, 124.0F * 1.24F, 85.0F, 0.25F, 0.355F},
        {-1176.0F, 628.0F, 106.0F * 1.24F, 54.0F, -0.06F, 0.605F},
        {-947.0F, 634.0F, 107.0F * 1.24F, 51.0F, -0.28F, 0.465F},
        {-1090.0F, 518.0F, 61.0F * 1.24F, 32.0F, 0.41F, 0.515F},
        {-853.0F, 489.0F, 47.0F * 1.24F, 22.0F, -0.52F, 0.515F},
        {-752.0F, 635.0F, 96.0F * 1.24F, 62.0F, 0.11F, 0.515F},
        {-1286.0F, 618.0F, 129.0F * 1.24F, 51.0F, 0.19F, 0.455F},
        {-803.0F, 514.0F, 40.0F * 1.24F, 28.0F, 0.8F, 0.455F},
        {-1345.0F, 527.0F, 85.0F * 1.24F, 55.0F, 0.48F, 0.585F},
    };
    static Summit built[32];
    static bool initialised = false;
    if (!initialised) {
        for (std::size_t i = 0; i < 32; ++i) {
            built[i] = table[i];
            built[i].cos = std::cos(table[i].h);
            built[i].sin = std::sin(table[i].h);
            built[i].rake = std::sin(table[i].x * 0.32F);
            built[i].cove = std::cos(table[i].z * 0.49F);
            // table[i].h holds the bedding angle; the real height follows.
            built[i].h = 0.0F;
        }
        // The height lives in the seventh column of the JS table; rebuild it.
        const float heights[32] = {
            245.0F, 283.0F, 250.0F, 242.0F, 312.0F, 284.0F, 322.0F, 365.0F,
            337.0F, 350.0F, 254.0F, 311.0F, 299.0F, 329.0F, 274.0F, 260.0F,
            237.0F, 216.0F, 274.0F, 229.0F, 307.0F, 295.0F, 259.0F, 274.0F,
            288.0F, 279.0F, 242.0F, 245.0F, 233.0F, 273.0F, 232.0F, 215.0F,
        };
        for (std::size_t i = 0; i < 32; ++i) {
            built[i].h = heights[i];
        }
        initialised = true;
    }
    count = 32;
    return built;
}

float shelf(float period, float value) {
    const float f = value / period - std::floor(value / period);
    return (smoothstep(0.44F, 0.68F, f) - f) * period;
}

}  // namespace

float alpineHeight(float x, float z, float lowland) {
    if (x >= -395.0F || z <= 145.0F || lowland < 0.1F) {
        return lowland;
    }
    const float range = smoothstep(145.0F, 400.0F, z) *
                        smoothstep(10.0F, 42.0F, lowland) *
                        (1.0F - smoothstep(-648.0F, -395.0F, x)) *
                        smoothstep(-1850.0F, -1430.0F, x) *
                        (1.0F - smoothstep(826.0F, 1160.0F, z));
    if (range <= 0.0F) {
        return lowland;
    }
    const float meadow = relief(x * 0.009F, z * 0.011F) * 18.0F +
                         relief(x * 0.027F, z * 0.023F) * 4.0F +
                         relief(x * 0.055F, z * 0.043F) * 1.65F;
    const float px = x + relief(x * 0.019F, z * 0.016F) * 13.0F +
                     relief(x * 0.073F, z * 0.025F) * 4.0F +
                     relief(x * 0.195F, z * 0.097F) * 1.4F;
    const float pz = z + relief(x * 0.016F - 170.0F, z * 0.018F) * 13.0F +
                     relief(x * 0.063F, z * 0.029F) * 9.0F +
                     relief(x * 0.15F, z * 0.19F) * 2.0F;
    const float channel = relief(
        x * 0.027F + relief(x * 0.05F, z * 0.036F) * 0.23F,
        z * 0.021F);
    const float flutes = std::abs(relief(x * 0.073F, z * 0.049F)) * 13.0F +
                         std::abs(relief(x * 0.169F, z * 0.095F)) * 7.0F;
    float basin = lowland + meadow;
    float rock = 0.0F;
    std::size_t summitCount = 0;
    const Summit* summits = summitTable(summitCount);
    for (std::size_t i = 0; i < summitCount; ++i) {
        const Summit& t = summits[i];
        const float dx = px - t.x;
        const float dz = pz - t.z;
        if (std::abs(dx) > 378.0F || std::abs(dz) > 358.0F) {
            continue;
        }
        const float X = dx * t.cos + dz * t.sin;
        const float Z = dz * t.cos - dx * t.sin;
        const float dist = std::sqrt(X * X * 1.2F + Z * Z);
        const float base = 163.0F + (t.h - 270.0F) * 0.137F + 0.21F * t.w;
        basin = std::max(basin, base - 0.51F * dist);
        if (dist > t.w + t.d + 26.0F) {
            continue;
        }
        const float a = X / t.w;
        const float b = Z / t.d;
        const float radial = std::max(
            std::max(std::abs(a), std::abs(b)),
            std::max(std::abs(a * 0.84F + b * 0.74F),
                     std::abs(a * 0.72F - b * 0.83F)));
        if (radial > 1.34F) {
            continue;
        }
        const float d = std::max(0.0F, radial - t.cut) / (1.0F - t.cut);
        const float roof = t.h + 7.0F - 48.0F * std::abs(b - 0.24F * a) -
                           54.0F * std::abs(a) + 42.0F * a * t.rake +
                           18.0F * b * t.cove;
        const float wall = roof - (t.h - base - 4.0F) *
                                     std::pow(d, 0.83F - 0.17F * t.rake);
        rock = std::max(rock, wall);
    }
    const float stone = relief(px * 0.033F, pz * 0.034F) * 11.0F +
                        relief(x * 0.121F, z * 0.057F) * 5.0F +
                        relief(x * 0.241F, z * 0.177F) * 2.0F;
    const float layer = x * 0.136F - z * 0.128F +
                        relief(x * 0.019F, z * 0.03F) * 6.0F;
    const float edge = rock - 23.0F * std::abs(channel) + flutes + stone * 0.82F + layer;
    const float cliff = edge + shelf(34.0F, edge) * 0.48F +
                        shelf(13.0F, edge) * 0.31F - layer;
    const float apron = basin + stone * 0.32F + 6.0F * channel + flutes * 0.22F;
    const float hill = std::max(apron, cliff);
    return lowland + (hill - lowland) * range;
}

float mainlandHeight(float x, float z) {
    const float coast = shoreLine(x);
    const float inland = z - coast;
    const float foothills = 48.0F * gauss((z - 227.0F) / 122.0F) *
                            (0.7F + 0.28F * std::sin(x * 0.011F));
    const float ridges =
        79.0F * gauss((z - 407.0F) / 215.0F) *
            (0.74F + 0.21F * std::cos(x * 0.006F)) +
        42.0F * gauss((z - 567.0F) / 182.0F) *
            (0.71F + 0.27F * std::sin(x * 0.009F));
    const float roughness = std::sin(x * 0.087F + z * 0.055F) * 1.9F +
                            std::sin(x * 0.032F - z * 0.068F) * 2.6F +
                            std::sin(x * 0.22F - z * 0.13F) * 0.58F;
    const float hill = (foothills + ridges + roughness) *
                       smoothstep(0.0F, 125.0F, inland) *
                       (1.0F - 0.91F * smoothstep(590.0F, 1260.0F, x));
    float y = clampf(inland * 0.34F, -32.0F,
                     24.0F - 16.0F * smoothstep(590.0F, 1260.0F, x)) + hill;
    if (x > 1000.0F) {
        const float cape = trackZ(-x) + 157.0F + 42.0F * std::sin(x / 87.0F) +
                           13.0F * std::sin(x / 32.0F);
        y = std::min(y, (cape - z) * 0.30F);
    }
    const float s = -x;
    const float crossing = s < kBridgeStart ? kBridgeStart - s : s - kBridgeEnd;
    const float distance = std::abs(z - trackZ(s));
    if (crossing > 0.0F) {
        const float embankment =
            trackY(s) - 0.65F - std::max(0.0F, distance - 2.6F) * 0.12F;
        const float t =
            (1.0F - smoothstep(17.0F, 74.0F, distance)) *
            smoothstep(0.0F, 27.0F, crossing);
        y = y + (embankment - y) * t;
        if (distance < 7.0F) {
            y = std::min(y, trackY(s) - 0.54F);
        }
    } else if (distance < 7.0F) {
        y = std::min(y, trackY(s) - 2.0F);
    }
    return alpineHeight(x, z, y);
}

float terrainHeight(float x, float z) {
    float y = mainlandHeight(x, z);
    for (const Island& island : islands()) {
        if (std::abs(x - island.centerX) > island.radiusX * 1.7F ||
            std::abs(z - island.centerZ) > island.radiusZ * 2.3F) {
            continue;
        }
        y = std::max(y, islandHeight(x, z, island));
    }
    return y;
}

}  // namespace natureview::beyond
