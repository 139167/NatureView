#include "metal_app.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "audio_engine.hpp"
#include "metal_shaders.hpp"
#include "nature/audio/soundscape.hpp"
#include "nature/core/math.hpp"
#include "nature/core/simulation.hpp"
#include "nature/render/preview_renderer.hpp"
#include "nature/render/grass_field.hpp"
#include "nature/render/pebble_field.hpp"
#include "nature/render/material_textures.hpp"
#include "nature/render/render_scene.hpp"
#include "nature/render/vegetation_scene.hpp"

namespace natureview::platform {
namespace {

struct alignas(16) Matrix4 {
    float values[16]{};
};

struct alignas(16) FrameUniforms {
    Matrix4 viewProjection;
    float cameraPosition[4]{};
    float sunDirection[4]{};
    float settings[4]{};
    float cameraRight[4]{};
    float cameraUp[4]{};
    float cameraForward[4]{};
    float skySettings[4]{};
    Matrix4 lightViewProjection;
    float shadowSettings[4]{};
    float windSettings[4]{};
    float waterSettings[4]{};
};

struct alignas(16) GpuTreeInstance {
    float positionAndHeight[4]{};
    float parameters[4]{};
};

struct alignas(16) GpuPebbleInstance {
    float positionScale[4]{};
    float parameters[4]{};
};

struct alignas(16) GpuGrassInstance {
    float positionHeight[4]{};
    float parameters[4]{};
    float colorParameters[4]{};
};

struct alignas(16) TonemapUniforms {
    float exposure = 0.0F;
    float bloomIntensity = 0.0F;
    float contrast = 1.0F;
    float saturation = 1.0F;
    float vignette = 0.0F;
    float shadowTint = 0.0F;
    float ambientOcclusion = 0.0F;
    float padding = 0.0F;
};

struct alignas(16) BloomPrefilterUniforms {
    float threshold = 0.0F;
    float softKnee = 0.0F;
    float padding[2]{};
};

struct alignas(16) BloomBlurUniforms {
    float parameters[4]{};
};

struct alignas(16) TaaUniforms {
    Matrix4 previousViewProjection;
    float parameters[4]{};  // x = blend, y/z = texel, w = reset
};

struct alignas(16) SsaoUniforms {
    float cameraPosition[4]{};
    float cameraRight[4]{};
    float cameraUp[4]{};
    float cameraForward[4]{};
    float parameters[4]{};
    float settings[4]{};
};

struct DrawRange {
    NSUInteger indexOffset = 0;
    NSUInteger indexCount = 0;
};

struct CombinedMesh {
    std::vector<RenderVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<DrawRange> terrainRanges;
    DrawRange riverRange;
};

float halton(std::uint32_t index, std::uint32_t base) {
    float result = 0.0F;
    float fraction = 1.0F;
    while (index > 0) {
        fraction /= static_cast<float>(base);
        result += fraction * static_cast<float>(index % base);
        index /= base;
    }
    return result;
}

Matrix4 multiply(const Matrix4& lhs, const Matrix4& rhs) {
    Matrix4 result;
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float value = 0.0F;
            for (int index = 0; index < 4; ++index) {
                value += lhs.values[index * 4 + row] *
                         rhs.values[column * 4 + index];
            }
            result.values[column * 4 + row] = value;
        }
    }
    return result;
}

Matrix4 perspective(
    float verticalFovRadians,
    float aspectRatio,
    float nearPlane,
    float farPlane) {
    const float focalLength = 1.0F / std::tan(verticalFovRadians * 0.5F);
    Matrix4 result;
    result.values[0] = focalLength / aspectRatio;
    result.values[5] = focalLength;
    result.values[10] = farPlane / (nearPlane - farPlane);
    result.values[11] = -1.0F;
    result.values[14] = (nearPlane * farPlane) / (nearPlane - farPlane);
    return result;
}

Matrix4 orthographic(
    float left,
    float right,
    float bottom,
    float top,
    float nearPlane,
    float farPlane) {
    Matrix4 result;
    result.values[0] = 2.0F / (right - left);
    result.values[5] = 2.0F / (top - bottom);
    result.values[10] = 1.0F / (nearPlane - farPlane);
    result.values[12] = -(right + left) / (right - left);
    result.values[13] = -(top + bottom) / (top - bottom);
    result.values[14] = nearPlane / (nearPlane - farPlane);
    result.values[15] = 1.0F;
    return result;
}

Matrix4 view(const Vec3& eye, const Vec3& target, const Vec3& up) {
    const Vec3 forward = normalize(target - eye);
    const Vec3 right = normalize(cross(up, forward));
    const Vec3 cameraUp = cross(forward, right);

    Matrix4 result;
    result.values[0] = right.x;
    result.values[4] = right.y;
    result.values[8] = right.z;
    result.values[12] = -dot(right, eye);
    result.values[1] = cameraUp.x;
    result.values[5] = cameraUp.y;
    result.values[9] = cameraUp.z;
    result.values[13] = -dot(cameraUp, eye);
    result.values[2] = -forward.x;
    result.values[6] = -forward.y;
    result.values[10] = -forward.z;
    result.values[14] = dot(forward, eye);
    result.values[15] = 1.0F;
    return result;
}

FrameUniforms frameUniforms(
    const NatureSimulation& simulation,
    float aspectRatio,
    float material,
    float fogDensity,
    float jitterX = 0.0F,
    float jitterY = 0.0F) {
    const CameraState& camera = simulation.camera();
    const EnvironmentState& environment = simulation.environment();
    const float elevation = environment.sunElevationDegrees * kPi / 180.0F;
    const float horizontal = std::cos(elevation);
    const Vec3 sun = normalize({
        horizontal * std::cos(environment.sunAzimuthRadians),
        std::sin(elevation),
        horizontal * std::sin(environment.sunAzimuthRadians),
    });

    Matrix4 projection = perspective(
        camera.verticalFovDegrees * kPi / 180.0F,
        aspectRatio,
        0.1F,
        8000.0F);
    // Sub-pixel jitter for temporal anti-aliasing (clip-space offset).
    projection.values[12] += jitterX;
    projection.values[13] += jitterY;
    const Matrix4 cameraView =
        view(camera.position, camera.position + camera.forward * 200.0F, {0.0F, 1.0F, 0.0F});

    FrameUniforms uniforms;
    uniforms.viewProjection = multiply(projection, cameraView);
    uniforms.cameraPosition[0] = camera.position.x;
    uniforms.cameraPosition[1] = camera.position.y;
    uniforms.cameraPosition[2] = camera.position.z;
    uniforms.cameraPosition[3] = 1.0F;
    uniforms.sunDirection[0] = sun.x;
    uniforms.sunDirection[1] = sun.y;
    uniforms.sunDirection[2] = sun.z;
    uniforms.sunDirection[3] = 0.0F;
    uniforms.settings[0] = material;
    uniforms.settings[1] = fogDensity;
    uniforms.settings[2] = static_cast<float>(simulation.elapsedSeconds());
    uniforms.settings[3] = environment.auroraActivity;

    const Vec3 worldUp = {0.0F, 1.0F, 0.0F};
    const Vec3 right = normalize(cross(worldUp, camera.forward));
    const Vec3 up = cross(camera.forward, right);
    uniforms.cameraRight[0] = right.x;
    uniforms.cameraRight[1] = right.y;
    uniforms.cameraRight[2] = right.z;
    uniforms.cameraUp[0] = up.x;
    uniforms.cameraUp[1] = up.y;
    uniforms.cameraUp[2] = up.z;
    uniforms.cameraForward[0] = camera.forward.x;
    uniforms.cameraForward[1] = camera.forward.y;
    uniforms.cameraForward[2] = camera.forward.z;
    uniforms.cameraForward[3] = 0.0F;
    uniforms.skySettings[0] =
        std::tan(camera.verticalFovDegrees * 0.5F * kPi / 180.0F);
    uniforms.skySettings[1] = aspectRatio;
    uniforms.skySettings[2] = environment.cloudCover;
    uniforms.skySettings[3] =
        smoothstep(-4.0F, 18.0F, environment.sunElevationDegrees);

    // Near-field slice: a tight shadow frustum around the camera gives
    // centimetre-scale texels instead of three-metre blocks that read as
    // ghost tree outlines on the bank.
    Vec3 lightFocus = camera.position + camera.forward * 45.0F;
    lightFocus.y += 2.0F;
    const Vec3 lightEye = lightFocus + sun * 420.0F;
    const Vec3 lightUp =
        std::abs(dot(sun, {0.0F, 1.0F, 0.0F})) > 0.96F
            ? Vec3{0.0F, 0.0F, 1.0F}
            : Vec3{0.0F, 1.0F, 0.0F};
    const Matrix4 lightView = view(lightEye, lightFocus, lightUp);
    const Matrix4 lightProjection =
        orthographic(-90.0F, 90.0F, -90.0F, 90.0F, 1.0F, 900.0F);
    uniforms.lightViewProjection = multiply(lightProjection, lightView);
    uniforms.shadowSettings[0] = 1.0F / 2048.0F;
    uniforms.shadowSettings[1] = 0.0015F;
    uniforms.shadowSettings[2] = 1.0F;
    uniforms.shadowSettings[3] = 1.0F;
    uniforms.windSettings[0] = environment.windDirectionRadians;
    uniforms.windSettings[1] =
        clamp(environment.windSpeedMetersPerSecond / 11.0F, 0.0F, 1.0F);
    uniforms.windSettings[2] = environment.gustFactor;
    uniforms.windSettings[3] = 0.0F;
    uniforms.waterSettings[0] = 0.0F;
    uniforms.waterSettings[1] = 0.1F;
    uniforms.waterSettings[2] = 8000.0F;
    uniforms.waterSettings[3] = 0.88F;
    return uniforms;
}

SsaoUniforms ssaoUniforms(
    const NatureSimulation& simulation,
    float aspectRatio) {
    const CameraState& camera = simulation.camera();
    const Vec3 right =
        normalize(cross({0.0F, 1.0F, 0.0F}, camera.forward));
    const Vec3 up = cross(camera.forward, right);
    constexpr float nearPlane = 0.1F;
    constexpr float farPlane = 8000.0F;

    SsaoUniforms uniforms;
    uniforms.cameraPosition[0] = camera.position.x;
    uniforms.cameraPosition[1] = camera.position.y;
    uniforms.cameraPosition[2] = camera.position.z;
    uniforms.cameraPosition[3] = 1.0F;
    uniforms.cameraRight[0] = right.x;
    uniforms.cameraRight[1] = right.y;
    uniforms.cameraRight[2] = right.z;
    uniforms.cameraUp[0] = up.x;
    uniforms.cameraUp[1] = up.y;
    uniforms.cameraUp[2] = up.z;
    uniforms.cameraForward[0] = camera.forward.x;
    uniforms.cameraForward[1] = camera.forward.y;
    uniforms.cameraForward[2] = camera.forward.z;
    uniforms.cameraForward[3] = 0.0F;
    uniforms.parameters[0] = nearPlane;
    uniforms.parameters[1] = farPlane;
    uniforms.parameters[2] =
        std::tan(camera.verticalFovDegrees * 0.5F * kPi / 180.0F);
    uniforms.parameters[3] = aspectRatio;
    uniforms.settings[0] = 7.0F;
    uniforms.settings[1] = 1.2F;
    uniforms.settings[2] = 0.006F;
    uniforms.settings[3] = 2.2F;
    return uniforms;
}


// ---------------------------------------------------------------------------
// Sea scene: a simplified "beyond the blue" set built from boxes. It replaces
// the valley world so the frame is dominated by water and sky.
// ---------------------------------------------------------------------------

void appendQuad(
    CombinedMesh& mesh,
    const Vec3& a,
    const Vec3& b,
    const Vec3& c,
    const Vec3& d,
    const Vec3& normal,
    float material,
    const Vec2& uvScale) {
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const Vec3 corners[4] = {a, b, c, d};
    for (const Vec3& corner : corners) {
        mesh.vertices.push_back({
            corner,
            normal,
            {corner.x * uvScale.x, corner.z * uvScale.z},
            material,
        });
    }
    mesh.indices.insert(
        mesh.indices.end(),
        {base, base + 1U, base + 2U, base, base + 2U, base + 3U});
}

void appendBox(
    CombinedMesh& mesh,
    const Vec3& center,
    const Vec3& halfExtent,
    float material) {
    const Vec3 min = {
        center.x - halfExtent.x,
        center.y - halfExtent.y,
        center.z - halfExtent.z,
    };
    const Vec3 max = {
        center.x + halfExtent.x,
        center.y + halfExtent.y,
        center.z + halfExtent.z,
    };
    const Vec2 uv = {0.05F, 0.05F};
    appendQuad(mesh, {min.x, max.y, min.z}, {max.x, max.y, min.z},
               {max.x, max.y, max.z}, {min.x, max.y, max.z},
               {0, 1, 0}, material, uv);
    appendQuad(mesh, {min.x, min.y, max.z}, {max.x, min.y, max.z},
               {max.x, min.y, min.z}, {min.x, min.y, min.z},
               {0, -1, 0}, material, uv);
    appendQuad(mesh, {min.x, min.y, min.z}, {max.x, min.y, min.z},
               {max.x, max.y, min.z}, {min.x, max.y, min.z},
               {0, 0, -1}, material, uv);
    appendQuad(mesh, {max.x, min.y, max.z}, {min.x, min.y, max.z},
               {min.x, max.y, max.z}, {max.x, max.y, max.z},
               {0, 0, 1}, material, uv);
    appendQuad(mesh, {min.x, min.y, max.z}, {min.x, min.y, min.z},
               {min.x, max.y, min.z}, {min.x, max.y, max.z},
               {-1, 0, 0}, material, uv);
    appendQuad(mesh, {max.x, min.y, min.z}, {max.x, min.y, max.z},
               {max.x, max.y, max.z}, {max.x, max.y, min.z},
               {1, 0, 0}, material, uv);
}

void appendCylinder(
    CombinedMesh& mesh,
    float centerX,
    float baseY,
    float centerZ,
    float radius,
    float height,
    int sides,
    float material) {
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int side = 0; side < sides; ++side) {
        const float a0 = static_cast<float>(side) / static_cast<float>(sides) *
                         2.0F * static_cast<float>(M_PI);
        const float x = centerX + std::cos(a0) * radius;
        const float z = centerZ + std::sin(a0) * radius;
        const Vec3 outward = {
            std::cos(a0),
            0.0F,
            std::sin(a0),
        };
        mesh.vertices.push_back(
            {{x, baseY, z}, outward, {static_cast<float>(side) / sides, 0.0F}, material});
        mesh.vertices.push_back(
            {{x, baseY + height, z}, outward, {static_cast<float>(side) / sides, 1.0F}, material});
    }
    for (int side = 0; side < sides; ++side) {
        const int next = (side + 1) % sides;
        const std::uint32_t a = base + static_cast<std::uint32_t>(side) * 2U;
        const std::uint32_t b = base + static_cast<std::uint32_t>(side) * 2U + 1U;
        const std::uint32_t c = base + static_cast<std::uint32_t>(next) * 2U;
        const std::uint32_t d = base + static_cast<std::uint32_t>(next) * 2U + 1U;
        mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, d});
    }
}

CombinedMesh buildSeaSceneMesh(const NatureSimulation& simulation) {
    CombinedMesh mesh;
    const CameraState& camera = simulation.camera();
    const float seaLevel = camera.position.y - 1.6F;
    const float spanStart = camera.position.z + 40.0F;
    const float spanEnd = camera.position.z + 1400.0F;

    // Sand floor under the water (a big quad; the terrain shader shades it).
    const float floorY = seaLevel - 7.0F;
    appendQuad(mesh, {-4000.0F, floorY, -4000.0F}, {4000.0F, floorY, -4000.0F},
               {4000.0F, floorY, 4000.0F}, {-4000.0F, floorY, 4000.0F},
               {0.0F, 1.0F, 0.0F}, 2.0F, {0.02F, 0.02F});

    // Bridge: deck + pillars, running away from the camera on the left.
    const float bridgeX = camera.position.x - 90.0F;
    const float deckY = seaLevel + 11.0F;
    appendBox(mesh, {bridgeX, deckY, (spanStart + spanEnd) * 0.5F},
              {7.0F, 1.0F, (spanEnd - spanStart) * 0.5F}, 2.0F);
    for (float z = spanStart; z < spanEnd; z += 46.0F) {
        appendBox(mesh, {bridgeX, seaLevel + 5.0F, z}, {3.2F, 6.0F, 2.2F}, 2.0F);
    }

    // Two train cars on the deck (static for now).
    appendBox(mesh, {bridgeX, deckY + 3.6F, camera.position.z + 190.0F},
              {3.0F, 2.6F, 16.0F}, 2.0F);
    appendBox(mesh, {bridgeX, deckY + 3.6F, camera.position.z + 226.0F},
              {3.0F, 2.6F, 16.0F}, 2.0F);

    // Lighthouse island on the right.
    const float lightX = camera.position.x + 150.0F;
    const float lightZ = camera.position.z + 420.0F;
    appendCylinder(mesh, lightX, seaLevel - 4.0F, lightZ, 34.0F, 12.0F, 14, 0.0F);
    appendCylinder(mesh, lightX, seaLevel + 8.0F, lightZ, 4.2F, 26.0F, 10, 2.0F);
    appendCylinder(mesh, lightX, seaLevel + 34.0F, lightZ, 5.4F, 2.0F, 10, 2.0F);

    // Water: one big quad, shaded by the water pass.
    const float waterY = seaLevel;
    const auto waterBase = static_cast<std::uint32_t>(mesh.vertices.size());
    const float waterExtent = 5000.0F;
    const Vec3 waterCorners[4] = {
        {camera.position.x - waterExtent, waterY, camera.position.z - waterExtent},
        {camera.position.x + waterExtent, waterY, camera.position.z - waterExtent},
        {camera.position.x + waterExtent, waterY, camera.position.z + waterExtent},
        {camera.position.x - waterExtent, waterY, camera.position.z + waterExtent},
    };
    for (const Vec3& corner : waterCorners) {
        mesh.vertices.push_back({
            corner,
            {0.0F, 1.0F, 0.0F},
            {corner.x * 0.01F, corner.z * 0.01F},
            1.0F,
        });
    }
    const NSUInteger waterFirstIndex = mesh.indices.size();
    mesh.indices.insert(
        mesh.indices.end(),
        {waterBase, waterBase + 2U, waterBase + 1U,
         waterBase, waterBase + 3U, waterBase + 2U});
    mesh.terrainRanges.push_back({0, waterFirstIndex});
    mesh.riverRange = {waterFirstIndex, 6};
    return mesh;
}

CombinedMesh combineMesh(const RenderScene& scene) {
    CombinedMesh combined;
    std::size_t vertexCount = scene.river.vertices.size();
    std::size_t indexCount = scene.river.indices.size();
    for (const TerrainChunk& chunk : scene.terrainChunks) {
        vertexCount += chunk.mesh.vertices.size();
        indexCount += chunk.mesh.indices.size();
    }
    combined.vertices.reserve(vertexCount);
    combined.indices.reserve(indexCount);
    combined.terrainRanges.reserve(scene.terrainChunks.size());

    for (const TerrainChunk& chunk : scene.terrainChunks) {
        const auto baseVertex = static_cast<std::uint32_t>(combined.vertices.size());
        const NSUInteger firstIndex = combined.indices.size();
        combined.vertices.insert(
            combined.vertices.end(),
            chunk.mesh.vertices.begin(),
            chunk.mesh.vertices.end());
        for (const std::uint32_t index : chunk.mesh.indices) {
            combined.indices.push_back(baseVertex + index);
        }
        combined.terrainRanges.push_back({
            firstIndex,
            static_cast<NSUInteger>(chunk.mesh.indices.size()),
        });
    }

    const auto riverBase = static_cast<std::uint32_t>(combined.vertices.size());
    const NSUInteger riverFirstIndex = combined.indices.size();
    combined.vertices.insert(
        combined.vertices.end(),
        scene.river.vertices.begin(),
        scene.river.vertices.end());
    for (const std::uint32_t index : scene.river.indices) {
        combined.indices.push_back(riverBase + index);
    }
    combined.riverRange = {
        riverFirstIndex,
        static_cast<NSUInteger>(scene.river.indices.size()),
    };
    return combined;
}

id<MTLLibrary> compileShaderLibrary(id<MTLDevice> device) {
    NSError* error = nil;
    NSString* source = [NSString stringWithUTF8String:kMetalShaderSource];
    id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&error];
    if (library == nil) {
        throw std::runtime_error(
            std::string("Metal shader compilation failed: ") +
            [[error localizedDescription] UTF8String]);
    }
    return library;
}

id<MTLRenderPipelineState> createPipeline(
    id<MTLDevice> device,
    id<MTLLibrary> library,
    NSString* label,
    NSString* vertexFunction,
    NSString* fragmentFunction,
    MTLPixelFormat colorFormat,
    MTLPixelFormat depthFormat,
    MTLVertexDescriptor* vertexDescriptor) {
    NSError* error = nil;
    MTLRenderPipelineDescriptor* descriptor =
        [[MTLRenderPipelineDescriptor alloc] init];
    descriptor.label = label;
    descriptor.vertexFunction = [library newFunctionWithName:vertexFunction];
    if (fragmentFunction != nil) {
        descriptor.fragmentFunction =
            [library newFunctionWithName:fragmentFunction];
    }
    descriptor.vertexDescriptor = vertexDescriptor;
    descriptor.colorAttachments[0].pixelFormat = colorFormat;
    descriptor.depthAttachmentPixelFormat = depthFormat;
    id<MTLRenderPipelineState> pipeline =
        [device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if (pipeline == nil) {
        throw std::runtime_error(
            std::string("Metal pipeline creation failed for ") +
            [label UTF8String] + ": " +
            [[error localizedDescription] UTF8String]);
    }
    return pipeline;
}

MTLVertexDescriptor* createTerrainVertexDescriptor() {
    MTLVertexDescriptor* vertexDescriptor = [[MTLVertexDescriptor alloc] init];
    vertexDescriptor.attributes[0].format = MTLVertexFormatFloat3;
    vertexDescriptor.attributes[0].offset = offsetof(RenderVertex, position);
    vertexDescriptor.attributes[0].bufferIndex = 0;
    vertexDescriptor.attributes[1].format = MTLVertexFormatFloat3;
    vertexDescriptor.attributes[1].offset = offsetof(RenderVertex, normal);
    vertexDescriptor.attributes[1].bufferIndex = 0;
    vertexDescriptor.attributes[2].format = MTLVertexFormatFloat2;
    vertexDescriptor.attributes[2].offset = offsetof(RenderVertex, uv);
    vertexDescriptor.attributes[2].bufferIndex = 0;
    vertexDescriptor.attributes[3].format = MTLVertexFormatFloat;
    vertexDescriptor.attributes[3].offset = offsetof(RenderVertex, auxiliary);
    vertexDescriptor.attributes[3].bufferIndex = 0;
    vertexDescriptor.layouts[0].stride = sizeof(RenderVertex);
    return vertexDescriptor;
}

void drainEvents() {
    while (true) {
        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                            untilDate:[NSDate distantPast]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
        if (event == nil) {
            return;
        }
        [NSApp sendEvent:event];
    }
}

bool writeCapturePpm(
    const std::filesystem::path& path,
    id<MTLBuffer> captureBuffer,
    NSUInteger width,
    NSUInteger height,
    NSUInteger bytesPerRow) {
    if (captureBuffer == nil || width == 0 || height == 0) {
        return false;
    }

    PreviewImage image;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.pixels.resize(static_cast<std::size_t>(width) * height);
    const auto* bytes =
        static_cast<const std::uint8_t*>(captureBuffer.contents);
    for (NSUInteger row = 0; row < height; ++row) {
        const std::uint8_t* source = bytes + row * bytesPerRow;
        for (NSUInteger column = 0; column < width; ++column) {
            const std::uint8_t* pixel = source + column * 4;
            image.pixels[static_cast<std::size_t>(row) * width + column] = {
                pixel[2],
                pixel[1],
                pixel[0],
            };
        }
    }

    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    return writePpm(path, image);
}

id<MTLTexture> createDepthTexture(
    id<MTLDevice> device,
    NSUInteger width,
    NSUInteger height) {
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                     width:width
                                    height:height
                                 mipmapped:NO];
    descriptor.usage =
        MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:descriptor];
}

id<MTLTexture> createSsaoTexture(
    id<MTLDevice> device,
    NSUInteger width,
    NSUInteger height) {
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                     width:width
                                    height:height
                                 mipmapped:NO];
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:descriptor];
}

id<MTLTexture> createHdrTexture(
    id<MTLDevice> device,
    NSUInteger width,
    NSUInteger height) {
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                     width:width
                                    height:height
                                 mipmapped:NO];
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:descriptor];
}

id<MTLDepthStencilState> createDepthState(id<MTLDevice> device, bool writeDepth) {
    MTLDepthStencilDescriptor* descriptor = [[MTLDepthStencilDescriptor alloc] init];
    descriptor.depthCompareFunction = writeDepth ? MTLCompareFunctionLess
                                                 : MTLCompareFunctionAlways;
    descriptor.depthWriteEnabled = writeDepth;
    return [device newDepthStencilStateWithDescriptor:descriptor];
}

id<MTLTexture> createShadowTexture(id<MTLDevice> device) {
    constexpr NSUInteger shadowSize = 2048;
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                     width:shadowSize
                                    height:shadowSize
                                 mipmapped:NO];
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:descriptor];
}

std::filesystem::path resolveAssetDirectory() {
    if (const char* override = std::getenv("NATUREVIEW_ASSET_DIR")) {
        if (*override != '\0') {
            return std::filesystem::path(override);
        }
    }
    @autoreleasepool {
        NSString* executable = [[NSBundle mainBundle] executablePath];
        if (executable != nil) {
            const std::filesystem::path bundleAssets =
                std::filesystem::path([executable UTF8String])
                    .parent_path()
                    .parent_path() /
                "assets";
            if (std::filesystem::exists(bundleAssets / "materials/runtime")) {
                return bundleAssets;
            }
        }
    }
    return std::filesystem::path(NATUREVIEW_ASSET_DIR);
}

id<MTLTexture> createMaterialTexture(
    id<MTLDevice> device,
    id<MTLCommandQueue> commandQueue,
    const Texture2DRgba8& source,
    MTLPixelFormat format) {
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:format
                                     width:source.width
                                    height:source.height
                                 mipmapped:YES];
    descriptor.usage = MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModeShared;
    id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor];
    if (texture == nil) {
        return nil;
    }
    [texture replaceRegion:MTLRegionMake2D(0, 0, source.width, source.height)
               mipmapLevel:0
                 withBytes:source.pixels.data()
               bytesPerRow:source.width * 4];
    id<MTLCommandBuffer> commandBuffer = [commandQueue commandBuffer];
    id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
    [blit generateMipmapsForTexture:texture];
    [blit endEncoding];
    [commandBuffer commit];
    [commandBuffer waitUntilCompleted];
    return texture;
}

}  // namespace

int runMetalApp(const MetalAppOptions& options) {
    if (options.width == 0 || options.height == 0) {
        std::cerr << "Metal window dimensions must be positive\n";
        return 2;
    }

    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [NSApp finishLaunching];

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil) {
            std::cerr << "No Metal device is available\n";
            return 1;
        }

        id<MTLCommandQueue> commandQueue = [device newCommandQueue];
        if (commandQueue == nil) {
            std::cerr << "Failed to create a Metal command queue\n";
            return 1;
        }

        const MTLPixelFormat colorFormat = MTLPixelFormatBGRA8Unorm_sRGB;
        const MTLPixelFormat hdrFormat = MTLPixelFormatRGBA16Float;
        const MTLPixelFormat depthFormat = MTLPixelFormatDepth32Float;
        id<MTLLibrary> shaderLibrary = compileShaderLibrary(device);
        MTLVertexDescriptor* terrainVertexDescriptor =
            createTerrainVertexDescriptor();
        id<MTLRenderPipelineState> terrainPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView terrain",
            @"terrainVertex",
            @"terrainFragment",
            hdrFormat,
            depthFormat,
            terrainVertexDescriptor);
        id<MTLRenderPipelineState> treePipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView instanced trees",
            @"treeVertex",
            @"terrainFragment",
            hdrFormat,
            depthFormat,
            terrainVertexDescriptor);
        id<MTLRenderPipelineState> pebblePipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView pebbles",
            @"pebbleVertex",
            @"pebbleFragment",
            hdrFormat,
            depthFormat,
            terrainVertexDescriptor);
        id<MTLRenderPipelineState> debugMirrorPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView debug mirror",
            @"tonemapVertex",
            @"debugMirrorFragment",
            colorFormat,
            MTLPixelFormatInvalid,
            nil);
        id<MTLRenderPipelineState> treeBillboardShadowPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView tree billboard shadows",
            @"treeBillboardShadowVertex",
            @"treeBillboardShadowFragment",
            MTLPixelFormatInvalid,
            depthFormat,
            nil);
        id<MTLRenderPipelineState> treeBillboardPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView tree billboards",
            @"treeBillboardVertex",
            @"treeBillboardFragment",
            hdrFormat,
            depthFormat,
            nil);
        id<MTLRenderPipelineState> grassCardPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView grass cards",
            @"grassCardVertex",
            @"grassCardFragment",
            hdrFormat,
            depthFormat,
            nil);
        id<MTLRenderPipelineState> grassPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView grass",
            @"grassVertex",
            @"grassFragment",
            hdrFormat,
            depthFormat,
            nil);
        id<MTLRenderPipelineState> shadowPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView shadow",
            @"shadowVertex",
            nil,
            MTLPixelFormatInvalid,
            depthFormat,
            terrainVertexDescriptor);
        id<MTLRenderPipelineState> skyPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView sky",
            @"skyVertex",
            @"skyFragment",
            hdrFormat,
            depthFormat,
            nil);
        id<MTLRenderPipelineState> taaPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView TAA resolve",
            @"tonemapVertex",
            @"taaFragment",
            hdrFormat,
            MTLPixelFormatInvalid,
            nil);
        id<MTLRenderPipelineState> tonemapPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView tonemap",
            @"tonemapVertex",
            @"tonemapFragment",
            colorFormat,
            MTLPixelFormatInvalid,
            nil);
        id<MTLRenderPipelineState> bloomPrefilterPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView bloom prefilter",
            @"tonemapVertex",
            @"bloomPrefilterFragment",
            hdrFormat,
            MTLPixelFormatInvalid,
            nil);
        id<MTLRenderPipelineState> bloomBlurPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView bloom blur",
            @"tonemapVertex",
            @"bloomBlurFragment",
            hdrFormat,
            MTLPixelFormatInvalid,
            nil);
        id<MTLRenderPipelineState> ssaoPipeline = createPipeline(
            device,
            shaderLibrary,
            @"NatureView SSAO",
            @"tonemapVertex",
            @"ssaoFragment",
            MTLPixelFormatR8Unorm,
            MTLPixelFormatInvalid,
            nil);
        id<MTLDepthStencilState> skyDepthState =
            createDepthState(device, false);
        id<MTLDepthStencilState> terrainDepthState =
            createDepthState(device, true);
        id<MTLTexture> shadowTexture = createShadowTexture(device);
        if (shadowTexture == nil) {
            std::cerr << "Failed to create the shadow map\n";
            return 1;
        }

        NatureSimulation simulation(options.seed, options.solarTimeSeconds);
        std::cerr << "Sun elevation: "
                  << simulation.environment().sunElevationDegrees
                  << " deg, azimuth: "
                  << simulation.environment().sunAzimuthRadians
                  << " rad\n";
        MaterialTextureSet materialTextures = loadMaterialTextureSet(
            resolveAssetDirectory() / "materials/runtime");
        if (materialTextures.grass.pixels.empty() ||
            materialTextures.rock.pixels.empty() ||
            materialTextures.bark.pixels.empty()) {
            std::cerr << "Warning: falling back to procedural material textures\n";
            materialTextures = generateMaterialTextures(options.seed, 256);
        }
        id<MTLTexture> grassTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.grass,
                MTLPixelFormatRGBA8Unorm_sRGB);
        id<MTLTexture> grassNormalTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.grassNormal,
                MTLPixelFormatRGBA8Unorm);
        id<MTLTexture> rockTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.rock,
                MTLPixelFormatRGBA8Unorm_sRGB);
        id<MTLTexture> rockNormalTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.rockNormal,
                MTLPixelFormatRGBA8Unorm);
        id<MTLTexture> barkTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.bark,
                MTLPixelFormatRGBA8Unorm_sRGB);
        id<MTLTexture> barkNormalTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.barkNormal,
                MTLPixelFormatRGBA8Unorm);
        id<MTLTexture> gravelTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.gravel,
                MTLPixelFormatRGBA8Unorm_sRGB);
        id<MTLTexture> gravelNormalTexture =
            createMaterialTexture(
                device,
                commandQueue,
                materialTextures.gravelNormal,
                MTLPixelFormatRGBA8Unorm);
        if (grassTexture == nil || grassNormalTexture == nil ||
            rockTexture == nil || rockNormalTexture == nil ||
            barkTexture == nil || barkNormalTexture == nil ||
            gravelTexture == nil || gravelNormalTexture == nil) {
            std::cerr << "Failed to upload material textures\n";
            return 1;
        }
        const Texture2DRgba8 grassSprite = loadRgbaImage(
            resolveAssetDirectory() / "foliage" / "grass_clump.rgba");
        id<MTLTexture> grassCardTexture =
            grassSprite.pixels.empty()
                ? nil
                : createMaterialTexture(
                      device,
                      commandQueue,
                      grassSprite,
                      MTLPixelFormatRGBA8Unorm_sRGB);
        if (grassCardTexture == nil) {
            std::cerr << "Warning: no grass sprite, keeping blade geometry\n";
        }
        const Texture2DRgba8 treeSprite = loadRgbaImage(
            resolveAssetDirectory() / "trees" / "fir_tree.rgba");
        id<MTLTexture> treeBillboardTexture =
            treeSprite.pixels.empty()
                ? nil
                : createMaterialTexture(
                      device,
                      commandQueue,
                      treeSprite,
                      MTLPixelFormatRGBA8Unorm_sRGB);
        if (treeBillboardTexture == nil) {
            std::cerr << "Warning: no tree sprite, keeping mesh trees\n";
        }
        constexpr double simulationFramesPerSecond = 60.0;
        const int prewarmFrames = static_cast<int>(
            std::ceil(options.prewarmSeconds * simulationFramesPerSecond));
        for (int frame = 0; frame < prewarmFrames; ++frame) {
            simulation.advance(1.0 / simulationFramesPerSecond);
        }
        const RenderScene scene = buildRenderScene(simulation.world());
        const CombinedMesh mesh =
            options.seaScene ? buildSeaSceneMesh(simulation)
                             : combineMesh(scene);
        const VegetationScene vegetation = options.seaScene
            ? VegetationScene{}
            : buildVegetationScene(simulation.world());
        // 0/1 = detailed conifer/broadleaf near the camera corridor,
        // 2/3 = silhouette prototypes for everything further away.
        std::array<std::vector<GpuTreeInstance>, 4> gpuTrees;
        gpuTrees[0].reserve(vegetation.instances.size() / 4);
        gpuTrees[1].reserve(vegetation.instances.size() / 8);
        for (const TreeInstance& tree : vegetation.instances) {
            GpuTreeInstance gpuTree;
            gpuTree.positionAndHeight[0] = tree.position.x;
            gpuTree.positionAndHeight[1] = tree.position.y;
            gpuTree.positionAndHeight[2] = tree.position.z;
            gpuTree.positionAndHeight[3] = tree.heightMeters;
            gpuTree.parameters[0] = tree.yawRadians;
            gpuTree.parameters[1] = tree.canopyRadiusMeters;
            gpuTree.parameters[2] = tree.windPhase;
            gpuTree.parameters[3] = tree.colorVariant;
            const float corridorDistance = std::abs(
                tree.position.x -
                (simulation.world().riverXAt(tree.position.z) + 34.0F));
            const bool near = corridorDistance < 420.0F;
            const std::size_t slot =
                static_cast<std::size_t>(tree.prototypeIndex) + (near ? 0U : 2U);
            gpuTrees[slot].push_back(gpuTree);
        }
        std::vector<GpuTreeInstance> gpuShrubs;
        gpuShrubs.reserve(vegetation.understory.size());
        for (const TreeInstance& shrub : vegetation.understory) {
            GpuTreeInstance gpuTree;
            gpuTree.positionAndHeight[0] = shrub.position.x;
            gpuTree.positionAndHeight[1] = shrub.position.y;
            gpuTree.positionAndHeight[2] = shrub.position.z;
            gpuTree.positionAndHeight[3] = shrub.heightMeters;
            gpuTree.parameters[0] = shrub.yawRadians;
            gpuTree.parameters[1] = shrub.canopyRadiusMeters;
            gpuTree.parameters[2] = shrub.windPhase;
            gpuTree.parameters[3] = shrub.colorVariant;
            gpuShrubs.push_back(gpuTree);
        }
        id<MTLBuffer> shrubInstanceBuffer =
            gpuShrubs.empty()
                ? nil
                : [device newBufferWithBytes:gpuShrubs.data()
                                      length:gpuShrubs.size() * sizeof(GpuTreeInstance)
                                     options:MTLResourceStorageModeShared];

        const RenderMesh pebblePrototype = createPebblePrototype();
        id<MTLBuffer> pebbleVertexBuffer = [device
            newBufferWithBytes:pebblePrototype.vertices.data()
                       length:pebblePrototype.vertices.size() * sizeof(RenderVertex)
                      options:MTLResourceStorageModeShared];
        id<MTLBuffer> pebbleIndexBuffer = [device
            newBufferWithBytes:pebblePrototype.indices.data()
                       length:pebblePrototype.indices.size() * sizeof(std::uint32_t)
                      options:MTLResourceStorageModeShared];
        constexpr NSUInteger pebbleCapacity = 260000;
        id<MTLBuffer> pebbleInstanceBuffer = [device
            newBufferWithLength:pebbleCapacity * sizeof(GpuPebbleInstance)
                        options:MTLResourceStorageModeShared];
        PebbleFieldSettings pebbleSettings;
        PebbleField pebbleField = options.seaScene
            ? PebbleField{}
            : buildPebbleField(
            simulation.world(), simulation.camera(), pebbleSettings);
        Vec3 pebbleCenter = simulation.camera().position;
        auto uploadPebbleField = [&](const PebbleField& field) {
            const NSUInteger count =
                std::min<NSUInteger>(field.pebbles.size(), pebbleCapacity);
            auto* destination =
                static_cast<GpuPebbleInstance*>([pebbleInstanceBuffer contents]);
            for (NSUInteger index = 0; index < count; ++index) {
                const PebbleInstance& pebble = field.pebbles[index];
                destination[index].positionScale[0] = pebble.position.x;
                destination[index].positionScale[1] = pebble.position.y;
                destination[index].positionScale[2] = pebble.position.z;
                destination[index].positionScale[3] = pebble.scaleMeters;
                destination[index].parameters[0] = pebble.yawRadians;
                destination[index].parameters[1] = pebble.tiltRadians;
                destination[index].parameters[2] = pebble.colorVariant;
                destination[index].parameters[3] = pebble.wetness;
            }
            return count;
        };
        NSUInteger pebbleInstanceCount = uploadPebbleField(pebbleField);

        GrassFieldSettings grassSettings;
        grassSettings.radiusMeters = 40.0F;
        grassSettings.cellMeters = 0.38F;
        grassSettings.bladesPerSquareMeter = 34.0F;
        GrassField grassField = options.seaScene
            ? GrassField{}
            : buildGrassField(
            simulation.world(), simulation.camera(), grassSettings);
        constexpr NSUInteger grassCapacity = 200000;
        id<MTLBuffer> grassInstanceBuffer = [device
            newBufferWithLength:grassCapacity * sizeof(GpuGrassInstance)
                        options:MTLResourceStorageModeShared];
        Vec3 grassCenter = simulation.camera().position;
        auto uploadGrassField = [&](const GrassField& field) {
            const NSUInteger count =
                std::min<NSUInteger>(field.blades.size(), grassCapacity);
            auto* destination =
                static_cast<GpuGrassInstance*>([grassInstanceBuffer contents]);
            for (NSUInteger index = 0; index < count; ++index) {
                const GrassBlade& blade = field.blades[index];
                destination[index].positionHeight[0] = blade.position.x;
                destination[index].positionHeight[1] = blade.position.y;
                destination[index].positionHeight[2] = blade.position.z;
                destination[index].positionHeight[3] = blade.heightMeters;
                destination[index].parameters[0] = blade.widthMeters;
                destination[index].parameters[1] = blade.yawRadians;
                destination[index].parameters[2] = blade.lean;
                destination[index].parameters[3] = blade.phase;
                destination[index].colorParameters[0] = blade.colorVariant;
                const float hash = std::abs(std::sin(
                    blade.position.x * 12.9898F +
                    blade.position.z * 78.233F) * 43758.5453F);
                const float fraction = hash - std::floor(hash);
                destination[index].colorParameters[1] =
                    std::floor(fraction * 3.0F);
                destination[index].colorParameters[2] =
                    (fraction - std::floor(fraction * 3.0F) / 3.0F) > 0.5F
                        ? 1.0F
                        : 0.0F;
                destination[index].colorParameters[3] = 0.0F;
            }
            return count;
        };
        NSUInteger grassInstanceCount = uploadGrassField(grassField);
        id<MTLBuffer> vertexBuffer = [device
            newBufferWithBytes:mesh.vertices.data()
                       length:mesh.vertices.size() * sizeof(RenderVertex)
                      options:MTLResourceStorageModeShared];
        id<MTLBuffer> indexBuffer = [device
            newBufferWithBytes:mesh.indices.data()
                       length:mesh.indices.size() * sizeof(std::uint32_t)
                      options:MTLResourceStorageModeShared];
        const std::array<const RenderMesh*, 4> treePrototypes = {
            &vegetation.prototypes[0],
            // The detailed broadleaf cards read poorly at close range, so the
            // near slot uses the silhouette until broadleaf geometry is rebuilt.
            &vegetation.distantPrototypes[1],
            &vegetation.distantPrototypes[0],
            &vegetation.distantPrototypes[1],
        };
        std::array<id<MTLBuffer>, 4> treeVertexBuffers = {nil, nil, nil, nil};
        std::array<id<MTLBuffer>, 4> treeIndexBuffers = {nil, nil, nil, nil};
        std::array<id<MTLBuffer>, 4> treeInstanceBuffers = {nil, nil, nil, nil};
        for (std::size_t type = 0; type < treePrototypes.size(); ++type) {
            const RenderMesh& prototype = *treePrototypes[type];
            if (prototype.vertices.empty() || prototype.indices.empty() ||
                gpuTrees[type].empty()) {
                continue;
            }
            treeVertexBuffers[type] = [device
                newBufferWithBytes:prototype.vertices.data()
                           length:prototype.vertices.size() * sizeof(RenderVertex)
                          options:MTLResourceStorageModeShared];
            treeIndexBuffers[type] = [device
                newBufferWithBytes:prototype.indices.data()
                           length:prototype.indices.size() * sizeof(std::uint32_t)
                          options:MTLResourceStorageModeShared];
            treeInstanceBuffers[type] = [device
                newBufferWithBytes:gpuTrees[type].data()
                           length:gpuTrees[type].size() * sizeof(GpuTreeInstance)
                          options:MTLResourceStorageModeShared];
        }
        if (vertexBuffer == nil || indexBuffer == nil ||
            (!options.seaScene &&
             (treeVertexBuffers[0] == nil || treeIndexBuffers[0] == nil ||
              treeInstanceBuffers[0] == nil ||
              treeVertexBuffers[1] == nil || treeIndexBuffers[1] == nil ||
              treeInstanceBuffers[1] == nil ||
              (!gpuTrees[2].empty() &&
               (treeVertexBuffers[2] == nil || treeIndexBuffers[2] == nil ||
                treeInstanceBuffers[2] == nil)) ||
              (!gpuTrees[3].empty() &&
               (treeVertexBuffers[3] == nil || treeIndexBuffers[3] == nil ||
                treeInstanceBuffers[3] == nil))))) {
            std::cerr << "Failed to upload render mesh\n";
            return 1;
        }

        const NSWindowStyleMask styleMask =
            NSWindowStyleMaskTitled |
            NSWindowStyleMaskClosable |
            NSWindowStyleMaskMiniaturizable |
            NSWindowStyleMaskResizable;
        NSWindow* window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(
                                    0.0,
                                    0.0,
                                    static_cast<CGFloat>(options.width),
                                    static_cast<CGFloat>(options.height))
                      styleMask:styleMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [window setTitle:@"NatureView"];
        [window center];

        CAMetalLayer* metalLayer = [CAMetalLayer layer];
        metalLayer.device = device;
        metalLayer.pixelFormat = colorFormat;
        metalLayer.framebufferOnly =
            (options.capturePath.empty() && options.captureSequenceFrames == 0)
                ? YES
                : NO;
        metalLayer.maximumDrawableCount = 2;

        NSView* contentView = [window contentView];
        contentView.wantsLayer = YES;
        contentView.layer = metalLayer;

        [window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        const SoundscapeDirector soundscapeDirector;
        MacAudioEngine audioEngine;
        bool audioStarted = false;
        if (options.audioEnabled) {
            audioStarted = audioEngine.start(
                soundscapeDirector.evaluate(
                    simulation.environment(),
                    simulation.camera(),
                    simulation.world()),
                options.seed);
            if (!audioStarted) {
                std::cerr << "Warning: continuing without audio output\n";
            }
        }

        dispatch_semaphore_t inFlight = dispatch_semaphore_create(1);
        id<MTLTexture> depthTexture = nil;
        id<MTLTexture> hdrTexture = nil;
        id<MTLTexture> reflectionColorHistory = nil;
        id<MTLTexture> reflectionDepthHistory = nil;
        id<MTLTexture> ssaoTexture = nil;
        id<MTLTexture> mirrorColor = nil;
        id<MTLTexture> mirrorDepth = nil;
        id<MTLTexture> taaResolved = nil;
        id<MTLTexture> taaHistory = nil;
        Matrix4 previousViewProjection{};
        bool taaReset = true;
        id<MTLTexture> bloomTextureA = nil;
        id<MTLTexture> bloomTextureB = nil;
        id<MTLCommandBuffer> lastCommandBuffer = nil;
        id<MTLBuffer> captureBuffer = nil;
        NSUInteger capturedBytesPerRow = 0;
        NSUInteger capturedWidth = 0;
        NSUInteger capturedHeight = 0;
        std::uint32_t renderedFrames = 0;
        __block double gpuSecondsTotal = 0.0;
        __block std::uint32_t gpuTimedFrames = 0;
        bool failed = false;
        auto previousFrameTime = std::chrono::steady_clock::now();

        while (options.frameLimit == 0 || renderedFrames < options.frameLimit) {
            @autoreleasepool {
                drainEvents();
                if (![window isVisible]) {
                    break;
                }

                const auto currentFrameTime = std::chrono::steady_clock::now();
                const double deltaSeconds = options.frameLimit == 0
                    ? std::min(
                          std::chrono::duration<double>(
                              currentFrameTime - previousFrameTime).count(),
                          0.25)
                    : (renderedFrames == 0 ? 0.0 : 1.0 / 60.0);
                previousFrameTime = currentFrameTime;
                simulation.advance(deltaSeconds);
                if (grassInstanceBuffer != nil) {
                    const Vec3 cameraPosition = simulation.camera().position;
                    const float offsetX = cameraPosition.x - grassCenter.x;
                    const float offsetZ = cameraPosition.z - grassCenter.z;
                    const float pebbleOffsetX = cameraPosition.x - pebbleCenter.x;
                    const float pebbleOffsetZ = cameraPosition.z - pebbleCenter.z;
                    if (pebbleOffsetX * pebbleOffsetX + pebbleOffsetZ * pebbleOffsetZ >
                        1.44F) {
                        pebbleField = buildPebbleField(
                            simulation.world(),
                            simulation.camera(),
                            pebbleSettings);
                        pebbleInstanceCount = uploadPebbleField(pebbleField);
                        pebbleCenter = cameraPosition;
                    }
                    if (offsetX * offsetX + offsetZ * offsetZ > 4.0F) {
                        grassField = buildGrassField(
                            simulation.world(),
                            simulation.camera(),
                            grassSettings);
                        grassInstanceCount = uploadGrassField(grassField);
                        grassCenter = cameraPosition;
                    }
                }
                if (audioStarted) {
                    audioEngine.update(
                        soundscapeDirector.evaluate(
                            simulation.environment(),
                            simulation.camera(),
                            simulation.world()));
                }

                const NSRect backingBounds = [contentView convertRectToBacking:contentView.bounds];
                metalLayer.drawableSize = backingBounds.size;

                const dispatch_time_t waitTime =
                    dispatch_time(DISPATCH_TIME_NOW, 1'000'000'000LL);
                if (dispatch_semaphore_wait(inFlight, waitTime) != 0) {
                    std::cerr << "Timed out waiting for a Metal frame\n";
                    failed = true;
                    break;
                }

                id<CAMetalDrawable> drawable = [metalLayer nextDrawable];
                if (drawable == nil) {
                    dispatch_semaphore_signal(inFlight);
                    std::this_thread::sleep_for(std::chrono::milliseconds(16));
                    continue;
                }

                const NSUInteger drawableWidth = drawable.texture.width;
                const NSUInteger drawableHeight = drawable.texture.height;
                if (depthTexture == nil ||
                    depthTexture.width != drawableWidth ||
                    depthTexture.height != drawableHeight) {
                    depthTexture =
                        createDepthTexture(device, drawableWidth, drawableHeight);
                }
                if (hdrTexture == nil ||
                    hdrTexture.width != drawableWidth ||
                    hdrTexture.height != drawableHeight) {
                    hdrTexture =
                        createHdrTexture(device, drawableWidth, drawableHeight);
                    reflectionColorHistory =
                        createHdrTexture(device, drawableWidth, drawableHeight);
                    reflectionDepthHistory =
                        createDepthTexture(device, drawableWidth, drawableHeight);
                    const NSUInteger bloomWidth =
                        std::max<NSUInteger>(1, drawableWidth / 2);
                    const NSUInteger bloomHeight =
                        std::max<NSUInteger>(1, drawableHeight / 2);
                    bloomTextureA =
                        createHdrTexture(device, bloomWidth, bloomHeight);
                    bloomTextureB =
                        createHdrTexture(device, bloomWidth, bloomHeight);
                    ssaoTexture =
                        createSsaoTexture(device, bloomWidth, bloomHeight);
                    mirrorColor = createHdrTexture(
                        device,
                        std::max<NSUInteger>(1, drawableWidth / 2),
                        std::max<NSUInteger>(1, drawableHeight / 2));
                    mirrorDepth = createDepthTexture(
                        device,
                        std::max<NSUInteger>(1, drawableWidth / 2),
                        std::max<NSUInteger>(1, drawableHeight / 2));
                    taaResolved =
                        createHdrTexture(device, drawableWidth, drawableHeight);
                    taaHistory =
                        createHdrTexture(device, drawableWidth, drawableHeight);
                    taaReset = true;
                }
                if (reflectionColorHistory == nil ||
                    reflectionDepthHistory == nil ||
                    ssaoTexture == nil ||
                    bloomTextureA == nil ||
                    bloomTextureB == nil) {
                    std::cerr << "Failed to create post-processing textures\n";
                    failed = true;
                    dispatch_semaphore_signal(inFlight);
                    break;
                }

                const float aspectRatio =
                    static_cast<float>(drawableWidth) / static_cast<float>(drawableHeight);
                const std::uint32_t jitterIndex = renderedFrames % 8U;
                float jitterX = 0.0F;
                float jitterY = 0.0F;
                if (options.capturePath.empty()) {
                    jitterX = (halton(jitterIndex + 1U, 2U) - 0.5F) * 2.0F /
                              static_cast<float>(drawableWidth);
                    jitterY = (halton(jitterIndex + 1U, 3U) - 0.5F) * 2.0F /
                              static_cast<float>(drawableHeight);
                }
                FrameUniforms terrainUniforms = frameUniforms(
                    simulation,
                    aspectRatio,
                    0.0F,
                    simulation.environment().fogDensityPerMeter,
                    jitterX,
                    jitterY);

                id<MTLCommandBuffer> commandBuffer = [commandQueue commandBuffer];
                MTLRenderPassDescriptor* shadowPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                shadowPass.depthAttachment.texture = shadowTexture;
                shadowPass.depthAttachment.loadAction = MTLLoadActionClear;
                shadowPass.depthAttachment.storeAction = MTLStoreActionStore;
                shadowPass.depthAttachment.clearDepth = 1.0;

                id<MTLRenderCommandEncoder> shadowEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:shadowPass];
                const MTLViewport shadowViewport{
                    0.0,
                    0.0,
                    2048.0,
                    2048.0,
                    0.0,
                    1.0,
                };
                [shadowEncoder setViewport:shadowViewport];
                [shadowEncoder setRenderPipelineState:shadowPipeline];
                [shadowEncoder setDepthStencilState:terrainDepthState];
                [shadowEncoder setCullMode:MTLCullModeNone];
                [shadowEncoder setVertexBuffer:vertexBuffer offset:0 atIndex:0];
                [shadowEncoder setVertexBytes:&terrainUniforms
                                       length:sizeof(terrainUniforms)
                                      atIndex:1];
                for (std::size_t chunkIndex = 0;
                     chunkIndex < mesh.terrainRanges.size();
                     ++chunkIndex) {
                    const DrawRange& range = mesh.terrainRanges[chunkIndex];
                    [shadowEncoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                              indexCount:range.indexCount
                                               indexType:MTLIndexTypeUInt32
                                             indexBuffer:indexBuffer
                                       indexBufferOffset:range.indexOffset *
                                                         sizeof(std::uint32_t)];
                }
                [shadowEncoder setRenderPipelineState:treeBillboardShadowPipeline];
                [shadowEncoder setVertexBytes:&terrainUniforms
                                      length:sizeof(terrainUniforms)
                                     atIndex:1];
                [shadowEncoder setFragmentTexture:treeBillboardTexture
                                          atIndex:10];
                for (std::size_t type = 0; type < gpuTrees.size(); ++type) {
                    if (gpuTrees[type].empty()) {
                        continue;
                    }
                    [shadowEncoder setVertexBuffer:treeInstanceBuffers[type]
                                            offset:0
                                           atIndex:2];
                    [shadowEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                      vertexStart:0
                                      vertexCount:6
                                    instanceCount:gpuTrees[type].size()];
                }
                if (shrubInstanceBuffer != nil) {
                    [shadowEncoder setVertexBuffer:shrubInstanceBuffer
                                            offset:0
                                           atIndex:2];
                    [shadowEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                      vertexStart:0
                                      vertexCount:6
                                    instanceCount:gpuShrubs.size()];
                }
                [shadowEncoder endEncoding];

                const std::vector<std::uint32_t> visibleChunks =
                    options.seaScene
                        ? std::vector<std::uint32_t>{0U}
                        : selectVisibleTerrainChunks(
                              scene,
                              simulation.camera(),
                              aspectRatio);

                // The mirror only needs the ground near the water for the bank
                // reflection; drawing the whole valley again doubles geometry.
                const std::vector<std::uint32_t> mirrorChunks =
                    selectVisibleTerrainChunks(
                        scene,
                        simulation.camera(),
                        aspectRatio,
                        260.0F);

                // Planar reflection: mirror the scene about the water plane.
                const float waterY = simulation.world().riverHeightAt(
                    simulation.camera().position.z);
                Matrix4 mirror;
                mirror.values[0] = 1.0F;
                mirror.values[5] = -1.0F;
                mirror.values[10] = 1.0F;
                mirror.values[13] = 2.0F * waterY;
                mirror.values[15] = 1.0F;
                FrameUniforms mirrorUniforms = frameUniforms(
                    simulation,
                    aspectRatio,
                    0.0F,
                    simulation.environment().fogDensityPerMeter,
                    jitterX,
                    jitterY);
                mirrorUniforms.viewProjection = multiply(
                    frameUniforms(
                        simulation,
                        aspectRatio,
                        0.0F,
                        simulation.environment().fogDensityPerMeter,
                        jitterX,
                        jitterY).viewProjection,
                    mirror);
                mirrorUniforms.waterSettings[3] = waterY;

                if (mirrorColor != nil && mirrorDepth != nil) {
                    MTLRenderPassDescriptor* mirrorPass =
                        [MTLRenderPassDescriptor renderPassDescriptor];
                    mirrorPass.colorAttachments[0].texture = mirrorColor;
                    mirrorPass.colorAttachments[0].loadAction =
                        MTLLoadActionClear;
                    mirrorPass.colorAttachments[0].storeAction =
                        MTLStoreActionStore;
                    mirrorPass.colorAttachments[0].clearColor =
                        MTLClearColorMake(0.0, 0.0, 0.0, 0.0);
                    mirrorPass.depthAttachment.texture = mirrorDepth;
                    mirrorPass.depthAttachment.loadAction = MTLLoadActionClear;
                    mirrorPass.depthAttachment.storeAction =
                        MTLStoreActionDontCare;
                    mirrorPass.depthAttachment.clearDepth = 1.0;
                    id<MTLRenderCommandEncoder> mirrorEncoder =
                        [commandBuffer
                            renderCommandEncoderWithDescriptor:mirrorPass];
                    const MTLViewport mirrorViewport{
                        0.0,
                        0.0,
                        static_cast<double>(mirrorColor.width),
                        static_cast<double>(mirrorColor.height),
                        0.0,
                        1.0,
                    };
                    [mirrorEncoder setViewport:mirrorViewport];
                    [mirrorEncoder setRenderPipelineState:terrainPipeline];
                    [mirrorEncoder setDepthStencilState:terrainDepthState];
                    [mirrorEncoder setCullMode:MTLCullModeNone];
                    [mirrorEncoder setVertexBuffer:vertexBuffer
                                            offset:0
                                           atIndex:0];
                    [mirrorEncoder setVertexBytes:&mirrorUniforms
                                           length:sizeof(mirrorUniforms)
                                          atIndex:1];
                    [mirrorEncoder setFragmentBytes:&mirrorUniforms
                                             length:sizeof(mirrorUniforms)
                                            atIndex:1];
                    [mirrorEncoder setFragmentTexture:shadowTexture atIndex:1];
                    [mirrorEncoder setFragmentTexture:grassTexture atIndex:4];
                    [mirrorEncoder setFragmentTexture:rockTexture atIndex:5];
                    [mirrorEncoder setFragmentTexture:barkTexture atIndex:6];
                    [mirrorEncoder setFragmentTexture:grassNormalTexture
                                              atIndex:7];
                    [mirrorEncoder setFragmentTexture:rockNormalTexture
                                              atIndex:8];
                    [mirrorEncoder setFragmentTexture:barkNormalTexture
                                              atIndex:9];
                    [mirrorEncoder setFragmentTexture:gravelTexture
                                              atIndex:10];
                    [mirrorEncoder setFragmentTexture:gravelNormalTexture
                                              atIndex:11];
                    for (const std::uint32_t chunkIndex : mirrorChunks) {
                        const DrawRange& range = mesh.terrainRanges[chunkIndex];
                        [mirrorEncoder
                            drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                       indexCount:range.indexCount
                                        indexType:MTLIndexTypeUInt32
                                      indexBuffer:indexBuffer
                                indexBufferOffset:range.indexOffset *
                                                  sizeof(std::uint32_t)];
                    }
                    [mirrorEncoder setRenderPipelineState:treeBillboardPipeline];
                    [mirrorEncoder setFragmentTexture:treeBillboardTexture
                                              atIndex:10];
                    for (std::size_t type = 0; type < gpuTrees.size(); ++type) {
                        if (gpuTrees[type].empty()) {
                            continue;
                        }
                        [mirrorEncoder setVertexBuffer:treeInstanceBuffers[type]
                                                offset:0
                                               atIndex:2];
                        [mirrorEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                          vertexStart:0
                                          vertexCount:6
                                        instanceCount:gpuTrees[type].size()];
                    }
                    [mirrorEncoder endEncoding];
                }

                MTLRenderPassDescriptor* pass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                MTLRenderPassColorAttachmentDescriptor* colorAttachment =
                    pass.colorAttachments[0];
                colorAttachment.texture = hdrTexture;
                colorAttachment.loadAction = MTLLoadActionDontCare;
                colorAttachment.storeAction = MTLStoreActionStore;
                pass.depthAttachment.texture = depthTexture;
                pass.depthAttachment.loadAction = MTLLoadActionClear;
                pass.depthAttachment.storeAction = MTLStoreActionStore;
                pass.depthAttachment.clearDepth = 1.0;

                id<MTLRenderCommandEncoder> encoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:pass];
                const MTLViewport viewport{
                    0.0,
                    0.0,
                    static_cast<double>(drawableWidth),
                    static_cast<double>(drawableHeight),
                    0.0,
                    1.0,
                };
                [encoder setViewport:viewport];

                [encoder setRenderPipelineState:skyPipeline];
                [encoder setDepthStencilState:skyDepthState];
                [encoder setFragmentBytes:&terrainUniforms
                                   length:sizeof(terrainUniforms)
                                  atIndex:1];
                [encoder setFragmentTexture:shadowTexture atIndex:1];
                [encoder setFragmentTexture:reflectionColorHistory atIndex:2];
                [encoder setFragmentTexture:reflectionDepthHistory atIndex:3];
                [encoder setFragmentTexture:grassTexture atIndex:4];
                [encoder setFragmentTexture:rockTexture atIndex:5];
                [encoder setFragmentTexture:barkTexture atIndex:6];
                [encoder setFragmentTexture:grassNormalTexture atIndex:7];
                [encoder setFragmentTexture:rockNormalTexture atIndex:8];
                [encoder setFragmentTexture:barkNormalTexture atIndex:9];
                [encoder setFragmentTexture:gravelTexture atIndex:10];
                [encoder setFragmentTexture:gravelNormalTexture atIndex:11];
                [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                            vertexStart:0
                            vertexCount:3];

                [encoder setRenderPipelineState:terrainPipeline];
                [encoder setDepthStencilState:terrainDepthState];
                [encoder setCullMode:MTLCullModeNone];
                [encoder setVertexBuffer:vertexBuffer offset:0 atIndex:0];
                [encoder setVertexBytes:&terrainUniforms
                                 length:sizeof(terrainUniforms)
                                atIndex:1];
                [encoder setFragmentBytes:&terrainUniforms
                                   length:sizeof(terrainUniforms)
                                  atIndex:1];

                for (const std::uint32_t chunkIndex : visibleChunks) {
                    const DrawRange& range = mesh.terrainRanges[chunkIndex];
                    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                       indexCount:range.indexCount
                                        indexType:MTLIndexTypeUInt32
                                      indexBuffer:indexBuffer
                                indexBufferOffset:range.indexOffset * sizeof(std::uint32_t)];
                }

                FrameUniforms treeUniforms = frameUniforms(
                    simulation,
                    aspectRatio,
                    2.0F,
                    simulation.environment().fogDensityPerMeter,
                    jitterX,
                    jitterY);
                [encoder setRenderPipelineState:treePipeline];
                [encoder setDepthStencilState:terrainDepthState];
                [encoder setCullMode:MTLCullModeNone];
                [encoder setVertexBytes:&treeUniforms
                                 length:sizeof(treeUniforms)
                                atIndex:1];
                [encoder setFragmentBytes:&treeUniforms
                                   length:sizeof(treeUniforms)
                                  atIndex:1];
                [encoder setFragmentTexture:shadowTexture atIndex:1];
                if (treeBillboardTexture != nil) {
                    [encoder setRenderPipelineState:treeBillboardPipeline];
                    [encoder setFragmentTexture:treeBillboardTexture atIndex:10];
                    for (std::size_t type = 0; type < gpuTrees.size(); ++type) {
                        if (gpuTrees[type].empty()) {
                            continue;
                        }
                        [encoder setVertexBuffer:treeInstanceBuffers[type]
                                          offset:0
                                         atIndex:2];
                        [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                                    vertexStart:0
                                    vertexCount:6
                                  instanceCount:gpuTrees[type].size()];
                    }
                    if (shrubInstanceBuffer != nil) {
                        [encoder setVertexBuffer:shrubInstanceBuffer
                                          offset:0
                                         atIndex:2];
                        [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                                    vertexStart:0
                                    vertexCount:6
                                  instanceCount:gpuShrubs.size()];
                    }
                } else {
                    for (std::size_t type = 0; type < treePrototypes.size(); ++type) {
                        if (gpuTrees[type].empty()) {
                            continue;
                        }
                        [encoder setVertexBuffer:treeVertexBuffers[type]
                                          offset:0
                                         atIndex:0];
                        [encoder setVertexBuffer:treeInstanceBuffers[type]
                                          offset:0
                                         atIndex:2];
                        [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                            indexCount:
                                                treePrototypes[type]->indices.size()
                                             indexType:MTLIndexTypeUInt32
                                           indexBuffer:treeIndexBuffers[type]
                                     indexBufferOffset:0
                                         instanceCount:gpuTrees[type].size()];
                    }
                }

                if (grassInstanceCount > 0) {
                    [encoder setRenderPipelineState:
                        grassCardTexture != nil ? grassCardPipeline
                                                : grassPipeline];
                    [encoder setDepthStencilState:terrainDepthState];
                    [encoder setCullMode:MTLCullModeNone];
                    [encoder setVertexBuffer:grassInstanceBuffer
                                      offset:0
                                     atIndex:0];
                    [encoder setVertexBytes:&treeUniforms
                                     length:sizeof(treeUniforms)
                                    atIndex:1];
                    [encoder setFragmentBytes:&treeUniforms
                                       length:sizeof(treeUniforms)
                                      atIndex:1];
                    [encoder setFragmentTexture:shadowTexture atIndex:1];
                    if (grassCardTexture != nil) {
                        [encoder setFragmentTexture:grassCardTexture
                                            atIndex:12];
                    }
                    [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                                vertexStart:0
                                vertexCount:18
                              instanceCount:grassInstanceCount];
                }

                if (pebbleInstanceCount > 0) {
                    [encoder setRenderPipelineState:pebblePipeline];
                    [encoder setDepthStencilState:terrainDepthState];
                    [encoder setCullMode:MTLCullModeNone];
                    [encoder setVertexBuffer:pebbleVertexBuffer
                                      offset:0
                                     atIndex:0];
                    [encoder setVertexBuffer:pebbleInstanceBuffer
                                      offset:0
                                     atIndex:2];
                    [encoder setVertexBytes:&treeUniforms
                                     length:sizeof(treeUniforms)
                                    atIndex:1];
                    [encoder setFragmentBytes:&treeUniforms
                                       length:sizeof(treeUniforms)
                                      atIndex:1];
                    [encoder setFragmentTexture:shadowTexture atIndex:1];
                    [encoder setFragmentTexture:gravelTexture atIndex:10];
                    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                        indexCount:pebblePrototype.indices.size()
                                         indexType:MTLIndexTypeUInt32
                                       indexBuffer:pebbleIndexBuffer
                                 indexBufferOffset:0
                                     instanceCount:pebbleInstanceCount];
                }

                [encoder endEncoding];

                id<MTLBlitCommandEncoder> historyEncoder =
                    [commandBuffer blitCommandEncoder];
                [historyEncoder copyFromTexture:hdrTexture
                                     toTexture:reflectionColorHistory];
                [historyEncoder copyFromTexture:depthTexture
                                     toTexture:reflectionDepthHistory];
                [historyEncoder endEncoding];
                MTLRenderPassDescriptor* waterPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                waterPass.colorAttachments[0].texture = hdrTexture;
                waterPass.colorAttachments[0].loadAction = MTLLoadActionLoad;
                waterPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                waterPass.depthAttachment.texture = depthTexture;
                waterPass.depthAttachment.loadAction = MTLLoadActionLoad;
                waterPass.depthAttachment.storeAction = MTLStoreActionDontCare;

                id<MTLRenderCommandEncoder> waterEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:waterPass];
                [waterEncoder setViewport:viewport];
                [waterEncoder setRenderPipelineState:terrainPipeline];
                [waterEncoder setDepthStencilState:terrainDepthState];
                [waterEncoder setCullMode:MTLCullModeNone];
                [waterEncoder setVertexBuffer:vertexBuffer offset:0 atIndex:0];
                [waterEncoder setFragmentTexture:shadowTexture atIndex:1];
                [waterEncoder setFragmentTexture:reflectionColorHistory atIndex:2];
                [waterEncoder setFragmentTexture:reflectionDepthHistory atIndex:3];
                [waterEncoder setFragmentTexture:grassTexture atIndex:4];
                [waterEncoder setFragmentTexture:rockTexture atIndex:5];
                [waterEncoder setFragmentTexture:barkTexture atIndex:6];
                [waterEncoder setFragmentTexture:grassNormalTexture atIndex:7];
                [waterEncoder setFragmentTexture:rockNormalTexture atIndex:8];
                [waterEncoder setFragmentTexture:barkNormalTexture atIndex:9];
                [waterEncoder setFragmentTexture:gravelTexture atIndex:10];
                [waterEncoder setFragmentTexture:gravelNormalTexture atIndex:11];
                [waterEncoder setFragmentTexture:mirrorColor atIndex:13];
                FrameUniforms riverUniforms = frameUniforms(
                    simulation,
                    aspectRatio,
                    1.0F,
                    simulation.environment().fogDensityPerMeter,
                    jitterX,
                    jitterY);
                riverUniforms.waterSettings[0] = 1.0F;
                [waterEncoder setVertexBytes:&riverUniforms
                                      length:sizeof(riverUniforms)
                                     atIndex:1];
                [waterEncoder setFragmentBytes:&riverUniforms
                                        length:sizeof(riverUniforms)
                                       atIndex:1];
                [waterEncoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                                         indexCount:mesh.riverRange.indexCount
                                          indexType:MTLIndexTypeUInt32
                                        indexBuffer:indexBuffer
                                  indexBufferOffset:mesh.riverRange.indexOffset *
                                                    sizeof(std::uint32_t)];
                [waterEncoder endEncoding];

                MTLRenderPassDescriptor* taaPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                taaPass.colorAttachments[0].texture = taaResolved;
                taaPass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                taaPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> taaEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:taaPass];
                [taaEncoder setViewport:viewport];
                [taaEncoder setRenderPipelineState:taaPipeline];
                [taaEncoder setFragmentTexture:hdrTexture atIndex:0];
                [taaEncoder setFragmentTexture:depthTexture atIndex:1];
                [taaEncoder setFragmentTexture:taaHistory atIndex:2];
                TaaUniforms taaUniforms;
                taaUniforms.previousViewProjection = previousViewProjection;
                taaUniforms.parameters[0] = 0.12F;
                taaUniforms.parameters[1] =
                    1.0F / static_cast<float>(drawableWidth);
                taaUniforms.parameters[2] =
                    1.0F / static_cast<float>(drawableHeight);
                taaUniforms.parameters[3] = taaReset ? 1.0F : 0.0F;
                [taaEncoder setFragmentBytes:&taaUniforms
                                      length:sizeof(taaUniforms)
                                     atIndex:0];
                [taaEncoder setFragmentBytes:&terrainUniforms
                                      length:sizeof(terrainUniforms)
                                     atIndex:1];
                [taaEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                               vertexStart:0
                               vertexCount:3];
                [taaEncoder endEncoding];

                id<MTLBlitCommandEncoder> taaBlit =
                    [commandBuffer blitCommandEncoder];
                [taaBlit copyFromTexture:taaResolved toTexture:taaHistory];
                [taaBlit endEncoding];
                previousViewProjection = terrainUniforms.viewProjection;
                taaReset = false;

                const MTLViewport bloomViewport{
                    0.0,
                    0.0,
                    static_cast<double>(bloomTextureA.width),
                    static_cast<double>(bloomTextureA.height),
                    0.0,
                    1.0,
                };

                MTLRenderPassDescriptor* ssaoPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                ssaoPass.colorAttachments[0].texture = ssaoTexture;
                ssaoPass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                ssaoPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> ssaoEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:ssaoPass];
                [ssaoEncoder setViewport:bloomViewport];
                [ssaoEncoder setRenderPipelineState:ssaoPipeline];
                [ssaoEncoder setFragmentTexture:reflectionDepthHistory atIndex:0];
                SsaoUniforms aoUniforms =
                    ssaoUniforms(simulation, aspectRatio);
                [ssaoEncoder setFragmentBytes:&aoUniforms
                                       length:sizeof(aoUniforms)
                                      atIndex:0];
                [ssaoEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                vertexStart:0
                                vertexCount:3];
                [ssaoEncoder endEncoding];

                MTLRenderPassDescriptor* prefilterPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                prefilterPass.colorAttachments[0].texture = bloomTextureA;
                prefilterPass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                prefilterPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> prefilterEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:prefilterPass];
                [prefilterEncoder setViewport:bloomViewport];
                [prefilterEncoder setRenderPipelineState:bloomPrefilterPipeline];
                [prefilterEncoder setFragmentTexture:taaResolved atIndex:0];
                BloomPrefilterUniforms prefilterUniforms;
                prefilterUniforms.threshold = 1.55F;
                prefilterUniforms.softKnee = 0.40F;
                [prefilterEncoder setFragmentBytes:&prefilterUniforms
                                            length:sizeof(prefilterUniforms)
                                           atIndex:0];
                [prefilterEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                     vertexStart:0
                                     vertexCount:3];
                [prefilterEncoder endEncoding];

                MTLRenderPassDescriptor* horizontalPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                horizontalPass.colorAttachments[0].texture = bloomTextureB;
                horizontalPass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                horizontalPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> horizontalEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:horizontalPass];
                [horizontalEncoder setViewport:bloomViewport];
                [horizontalEncoder setRenderPipelineState:bloomBlurPipeline];
                [horizontalEncoder setFragmentTexture:bloomTextureA atIndex:0];
                BloomBlurUniforms horizontalUniforms;
                horizontalUniforms.parameters[2] = 1.0F;
                [horizontalEncoder setFragmentBytes:&horizontalUniforms
                                             length:sizeof(horizontalUniforms)
                                            atIndex:0];
                [horizontalEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                      vertexStart:0
                                      vertexCount:3];
                [horizontalEncoder endEncoding];

                MTLRenderPassDescriptor* verticalPass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                verticalPass.colorAttachments[0].texture = bloomTextureA;
                verticalPass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                verticalPass.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> verticalEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:verticalPass];
                [verticalEncoder setViewport:bloomViewport];
                [verticalEncoder setRenderPipelineState:bloomBlurPipeline];
                [verticalEncoder setFragmentTexture:bloomTextureB atIndex:0];
                BloomBlurUniforms verticalUniforms;
                verticalUniforms.parameters[3] = 1.0F;
                [verticalEncoder setFragmentBytes:&verticalUniforms
                                           length:sizeof(verticalUniforms)
                                          atIndex:0];
                [verticalEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                     vertexStart:0
                                     vertexCount:3];
                [verticalEncoder endEncoding];

                MTLRenderPassDescriptor* compositePass =
                    [MTLRenderPassDescriptor renderPassDescriptor];
                compositePass.colorAttachments[0].texture = drawable.texture;
                compositePass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                compositePass.colorAttachments[0].storeAction = MTLStoreActionStore;

                id<MTLRenderCommandEncoder> compositeEncoder =
                    [commandBuffer renderCommandEncoderWithDescriptor:compositePass];
                [compositeEncoder setViewport:viewport];
                [compositeEncoder setRenderPipelineState:tonemapPipeline];
                [compositeEncoder setFragmentTexture:taaResolved atIndex:0];
                [compositeEncoder setFragmentTexture:bloomTextureA atIndex:1];
                [compositeEncoder setFragmentTexture:ssaoTexture atIndex:2];
                // Calibrated against a reference river-valley photograph: the
                // scene radiance was about 1.2 stops darker than the photo.
                const float exposure =
                    0.85F +
                    (1.0F - simulation.environment().cloudCover) * 0.08F +
                    simulation.environment().rainIntensity * 0.05F +
                    clamp(
                        (12.0F - simulation.environment().sunElevationDegrees) / 80.0F,
                        0.0F,
                        0.12F) +
                    (1.0F - smoothstep(
                                -4.0F,
                                18.0F,
                                simulation.environment().sunElevationDegrees)) *
                        1.60F;
                TonemapUniforms tonemapUniforms;
                tonemapUniforms.exposure = exposure;
                tonemapUniforms.bloomIntensity = 0.24F;
                tonemapUniforms.contrast = 1.12F;
                tonemapUniforms.saturation = 1.05F;
                tonemapUniforms.vignette = 0.16F;
                tonemapUniforms.shadowTint = 0.22F;
                tonemapUniforms.ambientOcclusion = 0.26F;
                [compositeEncoder setFragmentBytes:&tonemapUniforms
                                            length:sizeof(tonemapUniforms)
                                           atIndex:0];
                [compositeEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                     vertexStart:0
                                     vertexCount:3];
                [compositeEncoder endEncoding];

                if (std::getenv("NATUREVIEW_DEBUG_MIRROR") != nullptr &&
                    debugMirrorPipeline != nil &&
                    mirrorColor != nil) {
                    MTLRenderPassDescriptor* debugPass =
                        [MTLRenderPassDescriptor renderPassDescriptor];
                    debugPass.colorAttachments[0].texture = drawable.texture;
                    debugPass.colorAttachments[0].loadAction =
                        MTLLoadActionLoad;
                    debugPass.colorAttachments[0].storeAction =
                        MTLStoreActionStore;
                    id<MTLRenderCommandEncoder> debugEncoder =
                        [commandBuffer
                            renderCommandEncoderWithDescriptor:debugPass];
                    [debugEncoder setRenderPipelineState:debugMirrorPipeline];
                    [debugEncoder setFragmentTexture:mirrorColor atIndex:0];
                    const float debugViewport[2] = {
                        static_cast<float>(drawableWidth),
                        static_cast<float>(drawableHeight),
                    };
                    [debugEncoder setFragmentBytes:debugViewport
                                            length:sizeof(debugViewport)
                                           atIndex:0];
                    [debugEncoder drawPrimitives:MTLPrimitiveTypeTriangle
                                     vertexStart:0
                                     vertexCount:3];
                    [debugEncoder endEncoding];
                }

                if (!options.capturePath.empty() &&
                    renderedFrames + 1 == options.frameLimit) {
                    capturedWidth = drawableWidth;
                    capturedHeight = drawableHeight;
                    capturedBytesPerRow = drawableWidth * 4;
                    capturedBytesPerRow =
                        (capturedBytesPerRow + 255U) & ~NSUInteger{255U};
                    captureBuffer = [device
                        newBufferWithLength:capturedBytesPerRow * drawableHeight
                                   options:MTLResourceStorageModeShared];
                    id<MTLBlitCommandEncoder> blit =
                        [commandBuffer blitCommandEncoder];
                    [blit copyFromTexture:drawable.texture
                             sourceSlice:0
                             sourceLevel:0
                            sourceOrigin:MTLOriginMake(0, 0, 0)
                              sourceSize:MTLSizeMake(
                                             drawableWidth,
                                             drawableHeight,
                                             1)
                                toBuffer:captureBuffer
                       destinationOffset:0
                  destinationBytesPerRow:capturedBytesPerRow
                destinationBytesPerImage:capturedBytesPerRow * drawableHeight];
                    [blit endEncoding];
                }

                id<MTLBuffer> sequenceBuffer = nil;
                NSUInteger sequenceBytesPerRow = 0;
                if (options.captureSequenceFrames > 0) {
                    sequenceBytesPerRow =
                        (drawableWidth * 4U + 255U) & ~NSUInteger{255U};
                    sequenceBuffer = [device
                        newBufferWithLength:sequenceBytesPerRow * drawableHeight
                                   options:MTLResourceStorageModeShared];
                    id<MTLBlitCommandEncoder> sequenceBlit =
                        [commandBuffer blitCommandEncoder];
                    [sequenceBlit copyFromTexture:drawable.texture
                                      sourceSlice:0
                                      sourceLevel:0
                                     sourceOrigin:MTLOriginMake(0, 0, 0)
                                       sourceSize:MTLSizeMake(
                                                      drawableWidth,
                                                      drawableHeight,
                                                      1)
                                         toBuffer:sequenceBuffer
                                destinationOffset:0
                           destinationBytesPerRow:sequenceBytesPerRow
                      destinationBytesPerImage:
                          sequenceBytesPerRow * drawableHeight];
                    [sequenceBlit endEncoding];
                }

                [commandBuffer presentDrawable:drawable];
                [commandBuffer addCompletedHandler:^(
                    id<MTLCommandBuffer> completedBuffer) {
                    gpuSecondsTotal +=
                        completedBuffer.GPUEndTime - completedBuffer.GPUStartTime;
                    ++gpuTimedFrames;
                    dispatch_semaphore_signal(inFlight);
                }];
                [commandBuffer commit];

                if (sequenceBuffer != nil) {
                    [commandBuffer waitUntilCompleted];
                    std::ostringstream frameName;
                    frameName << options.sequencePrefix << std::setw(4)
                              << std::setfill('0') << renderedFrames << ".ppm";
                    if (!writeCapturePpm(
                            frameName.str(),
                            sequenceBuffer,
                            drawableWidth,
                            drawableHeight,
                            sequenceBytesPerRow)) {
                        std::cerr << "Failed to write sequence frame\n";
                        failed = true;
                        break;
                    }
                }

                lastCommandBuffer = commandBuffer;
                ++renderedFrames;
            }
            // nextDrawable already paces against the display; an extra sleep
            // here halved the achievable frame rate.
        }

        if (audioStarted) {
            audioEngine.stop();
        }

        if (lastCommandBuffer != nil) {
            [lastCommandBuffer waitUntilCompleted];
            if (lastCommandBuffer.status == MTLCommandBufferStatusError) {
                std::cerr << "Metal command buffer failed\n";
                failed = true;
            }
        }

        bool captureSucceeded = true;
        if (!options.capturePath.empty()) {
            captureSucceeded = writeCapturePpm(
                options.capturePath,
                captureBuffer,
                capturedWidth,
                capturedHeight,
                capturedBytesPerRow);
            if (!captureSucceeded) {
                std::cerr << "Failed to capture Metal frame\n";
                failed = true;
            }
        }

        std::cout << "metal_device=" << [[device name] UTF8String] << '\n'
                  << "seed=" << options.seed << '\n'
                  << "rendered_frames=" << renderedFrames << '\n'
                  << "audio_started=" << (audioStarted ? "true" : "false") << '\n'
                  << "simulation_seconds=" << simulation.elapsedSeconds() << '\n'
                  << "terrain_chunks=" << scene.terrainChunks.size() << '\n'
                  << "combined_vertices=" << mesh.vertices.size() << '\n'
                  << "combined_indices=" << mesh.indices.size() << '\n'
                  << "tree_instances=" << vegetation.instances.size() << '\n'
                  << "conifer_instances=" << gpuTrees[0].size() << '\n'
                  << "broadleaf_instances=" << gpuTrees[1].size() << '\n'
                  << "distant_conifer_instances=" << gpuTrees[2].size() << '\n'
                  << "distant_broadleaf_instances=" << gpuTrees[3].size() << '\n'
                  << "understory_instances=" << gpuShrubs.size() << '\n'
                  << "grass_instances=" << grassField.blades.size() << '\n'
                  << "pebble_instances=" << pebbleField.pebbles.size() << '\n'
                  << "tree_billboards=" << (treeBillboardTexture != nil ? "true" : "false") << '\n';
        if (gpuTimedFrames > 0) {
            std::cout << "gpu_frame_ms="
                      << (gpuSecondsTotal * 1000.0 /
                          static_cast<double>(gpuTimedFrames))
                      << '\n';
        }
        if (captureSucceeded && !options.capturePath.empty()) {
            std::cout << "capture=" << options.capturePath << '\n';
        }
        [window orderOut:nil];

        if (failed || renderedFrames == 0 || !captureSucceeded) {
            return 1;
        }
    }

    return 0;
}

}  // namespace natureview::platform
