#pragma once

#include <cstdint>
#include <string>

namespace natureview::platform {

struct MetalAppOptions {
    std::uint64_t seed = 139167;
    std::uint32_t width = 1280;
    std::uint32_t height = 720;
    std::uint32_t frameLimit = 0;
    double prewarmSeconds = 0.0;
    double solarTimeSeconds = -1.0;
    bool audioEnabled = true;
    bool seaScene = false;
    std::string capturePath;
    std::uint32_t captureSequenceFrames = 0;
    std::string sequencePrefix = "build/sequence/frame-";
};

int runMetalApp(const MetalAppOptions& options);

}  // namespace natureview::platform
