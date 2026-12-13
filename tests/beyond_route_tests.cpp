#include <cmath>
#include <cstdlib>
#include <iostream>

#include "nature/beyond/route.hpp"

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    using namespace natureview::beyond;

    // The route starts at the origin with the track a few metres above water.
    expect(std::abs(route(0.0F).x) < 1e-4F, "route x starts at zero");
    expect(std::abs(route(0.0F).y - 6.4F) < 1e-3F, "track height starts at 6.4");
    expect(std::abs(route(0.0F).z) < 1e-3F, "route z starts at zero");

    // The bridge sweeps offshore: far out the track sits near -660 m.
    expect(trackZ(-3000.0F) < -640.0F, "offshore sweep reaches the far water");

    // Pier stations cover the bridge with a fixed pitch.
    const std::vector<float> stations = pierStations();
    expect(stations.size() == 107, "107 pier stations");
    expect(std::abs(stations[1] - stations[0] - kPierPitch) < 1e-3F,
           "pier pitch is constant");

    // Relief is a signed, bounded noise.
    for (int i = 0; i < 500; ++i) {
        const float value = relief(static_cast<float>(i) * 1.7F,
                                   static_cast<float>(i) * -3.1F);
        expect(value >= -1.0F && value <= 1.0F, "relief stays in [-1, 1]");
    }

    // Island centres rise above the sea, their rims drop below it.
    for (const Island& island : islands()) {
        expect(islandHeight(island.centerX, island.centerZ, island) > 0.0F,
               "island centre is above water");
        expect(islandHeight(island.centerX + island.radiusX * 2.4F,
                            island.centerZ,
                            island) < 0.0F,
               "island rim falls below water");
    }

    // The shore line stays well in front of the track.
    expect(shoreLine(120.0F) > trackZ(120.0F) - 200.0F,
           "shore line is below the track");

    std::cout << "beyond_route_tests passed\n";
    return 0;
}
