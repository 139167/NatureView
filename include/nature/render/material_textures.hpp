#pragma once

#include <filesystem>
#include <cstdint>
#include <vector>

namespace natureview {

struct Texture2DRgba8 {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] std::uint64_t fingerprint() const;
};

struct MaterialTextureSet {
    Texture2DRgba8 grass;
    Texture2DRgba8 grassNormal;
    Texture2DRgba8 rock;
    Texture2DRgba8 rockNormal;
    Texture2DRgba8 bark;
    Texture2DRgba8 barkNormal;
    Texture2DRgba8 gravel;
    Texture2DRgba8 gravelNormal;
};

[[nodiscard]] MaterialTextureSet generateMaterialTextures(
    std::uint64_t seed,
    std::uint32_t size = 256);

[[nodiscard]] Texture2DRgba8 loadPpm(const std::filesystem::path& path);

// Minimal RGBA8 container ("NVRG" magic + width + height + top-down RGBA
// bytes) so alpha-cutout foliage sprites stay independent of a PNG decoder.
[[nodiscard]] Texture2DRgba8 loadRgbaImage(const std::filesystem::path& path);

[[nodiscard]] MaterialTextureSet loadMaterialTextureSet(
    const std::filesystem::path& directory);

}  // namespace natureview
