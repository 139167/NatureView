#include <cmath>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

#include "metal_app.hpp"

namespace {

void printUsage(std::ostream& output) {
    output << "Usage: natureview_metal [--smoke] [--frames N] "
              "[--seconds N] [--seed N] [--width N] [--height N] "
              "[--time HOURS] [--capture FILE.ppm] [--capture-sequence N] "
              "[--sequence-prefix PATH] [--mute]\n";
}

}  // namespace

int main(int argc, char** argv) {
    natureview::platform::MetalAppOptions options;

    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help") {
            printUsage(std::cout);
            return EXIT_SUCCESS;
        }
        if (argument == "--smoke") {
            if (options.frameLimit == 0) {
                options.frameLimit = 3;
            }
            continue;
        }
        if (argument == "--sea") {
            options.seaScene = true;
            continue;
        }
        if (argument == "--mute") {
            options.audioEnabled = false;
            continue;
        }
        if (index + 1 >= argc) {
            std::cerr << "Missing value for " << argument << '\n';
            return 2;
        }

        try {
            if (argument == "--frames") {
                options.frameLimit = static_cast<std::uint32_t>(std::stoul(argv[++index]));
            } else if (argument == "--width") {
                options.width = static_cast<std::uint32_t>(std::stoul(argv[++index]));
            } else if (argument == "--height") {
                options.height = static_cast<std::uint32_t>(std::stoul(argv[++index]));
            } else if (argument == "--seconds") {
                options.prewarmSeconds = std::stod(argv[++index]);
            } else if (argument == "--time") {
                options.solarTimeSeconds = std::stod(argv[++index]) * 3600.0;
            } else if (argument == "--seed") {
                options.seed = std::stoull(argv[++index]);
            } else if (argument == "--capture-sequence") {
                options.captureSequenceFrames =
                    static_cast<std::uint32_t>(std::stoul(argv[++index]));
            } else if (argument == "--sequence-prefix") {
                options.sequencePrefix = argv[++index];
            } else if (argument == "--capture") {
                options.capturePath = argv[++index];
            } else {
                std::cerr << "Unknown argument: " << argument << '\n';
                return 2;
            }
        } catch (const std::exception&) {
            std::cerr << "Invalid value for " << argument << '\n';
            return 2;
        }
    }

    if (options.solarTimeSeconds >= 0.0 &&
        (options.solarTimeSeconds > 86400.0)) {
        std::cerr << "--time must be between 0 and 24\n";
        return 2;
    }
    if (!std::isfinite(options.prewarmSeconds) ||
        options.prewarmSeconds < 0.0 ||
        options.prewarmSeconds > 3600.0) {
        std::cerr << "--seconds must be between 0 and 3600\n";
        return 2;
    }
    if (!options.capturePath.empty() && options.frameLimit == 0) {
        options.frameLimit = 1;
    }
    if (options.captureSequenceFrames > 0) {
        options.frameLimit = options.captureSequenceFrames;
    }

    try {
        return natureview::platform::runMetalApp(options);
    } catch (const std::exception& error) {
        std::cerr << "Metal application failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
