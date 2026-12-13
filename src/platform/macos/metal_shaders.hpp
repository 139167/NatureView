#pragma once

namespace natureview::platform {

inline constexpr const char* kMetalShaderSource = R"METAL(
#include <metal_stdlib>
using namespace metal;

struct VertexIn {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float2 uv [[attribute(2)]];
    float auxiliary [[attribute(3)]];
};

struct Uniforms {
    float4x4 viewProjection;
    float4 cameraPosition;
    float4 sunDirection;
    float4 settings;
    float4 cameraRight;
    float4 cameraUp;
    float4 cameraForward;
    float4 skySettings;
    float4x4 lightViewProjection;
    float4 shadowSettings;
    float4 windSettings;
    float4 waterSettings;
};

struct TonemapUniforms {
    float exposure;
    float bloomIntensity;
    float contrast;
    float saturation;
    float vignette;
    float shadowTint;
    float ambientOcclusion;
    float padding;
};

struct BloomPrefilterUniforms {
    float threshold;
    float softKnee;
    float padding[2];
};

struct BloomBlurUniforms {
    float4 parameters;
};

struct TaaUniforms {
    float4x4 previousViewProjection;
    float4 parameters;
};

struct SsaoUniforms {
    float4 cameraPosition;
    float4 cameraRight;
    float4 cameraUp;
    float4 cameraForward;
    float4 parameters;
    float4 settings;
};

struct VertexOut {
    float4 position [[position]];
    float3 worldPosition;
    float3 normal;
    float2 uv;
    float auxiliary;
};

struct SkyOut {
    float4 position [[position]];
    float2 ndc;
};

struct TonemapOut {
    float4 position [[position]];
};

struct ShadowOut {
    float4 position [[position]];
};

struct TreeShadowOut {
    float4 position [[position]];
    float3 worldPosition;
    float materialKind;
};

struct TreeInstance {
    float4 positionAndHeight;
    float4 parameters;
};

struct TreeTransform {
    float3 position;
    float3 normal;
};

float hash21(float2 position)
{
    float2 point = fract(position * float2(123.34, 345.45));
    point += dot(point, point + 34.345);
    return fract(point.x * point.y);
}

float valueNoise(float2 position)
{
    float2 cell = floor(position);
    float2 local = fract(position);
    float2 weight = local * local * (3.0 - 2.0 * local);
    float lower = mix(hash21(cell), hash21(cell + float2(1.0, 0.0)), weight.x);
    float upper = mix(hash21(cell + float2(0.0, 1.0)),
                      hash21(cell + float2(1.0, 1.0)), weight.x);
    return mix(lower, upper, weight.y);
}

float fbm(float2 position)
{
    float value = 0.0;
    float amplitude = 0.5;
    for (int octave = 0; octave < 4; ++octave) {
        value += valueNoise(position) * amplitude;
        position = position * 2.03 + float2(17.3, 9.1);
        amplitude *= 0.5;
    }
    return value;
}

float terrainMicroHeight(float2 position)
{
    return fbm(position * 0.16 + float2(3.7, 11.9)) * 0.75 +
           valueNoise(position * 0.62 + float2(5.3, 2.1)) * 0.25;
}

float cloudField(float2 position, float time)
{
    float2 motion = float2(time * 0.0014, time * 0.0006);
    float broad = fbm(position * 0.55 + motion);
    float detail = fbm(position * 1.75 - motion * 1.4 + float2(7.7, 3.1));
    return broad * 0.78 + detail * 0.32;
}

float cloudDensity(
    float2 position,
    float time,
    float coverage)
{
    float field = cloudField(position, time);
    float threshold = mix(0.58, 0.34, saturate(coverage));
    return smoothstep(threshold - 0.02, threshold + 0.15, field);
}

float cloudShadowVisibility(
    float2 worldPosition,
    float time,
    float coverage)
{
    float density = cloudDensity(worldPosition * 0.0014, time, coverage);
    return 1.0 - density * 0.34;
}

float leafCardMask(float3 worldPosition)
{
    float2 coordinates = float2(
        dot(worldPosition.xz, float2(0.83, 0.55)),
        worldPosition.y * 1.9);
    float broad = valueNoise(coordinates * 4.2 + float2(3.4, 8.7));
    float fine = valueNoise(coordinates * 11.7 + float2(13.1, 2.2));
    return saturate((broad + fine * 0.55) / 1.55);
}

vertex VertexOut terrainVertex(
    VertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    VertexOut out;
    out.position = uniforms.viewProjection * float4(in.position, 1.0);
    out.worldPosition = in.position;
    out.normal = in.normal;
    out.uv = in.uv;
    out.auxiliary = in.auxiliary;
    return out;
}

vertex ShadowOut shadowVertex(
    VertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    ShadowOut out;
    out.position = uniforms.lightViewProjection * float4(in.position, 1.0);
    return out;
}

TreeTransform transformTree(
    VertexIn in,
    TreeInstance instance,
    constant Uniforms& uniforms)
{
    float yaw = instance.parameters.x;
    float radius = instance.parameters.y;
    float phase = instance.parameters.z;
    float3 local = float3(
        in.position.x * radius,
        in.position.y * instance.positionAndHeight.w,
        in.position.z * radius);
    float cosine = cos(yaw);
    float sine = sin(yaw);
    float3 rotated = float3(
        local.x * cosine - local.z * sine,
        local.y,
        local.x * sine + local.z * cosine);
    float3 normal = normalize(float3(
        in.normal.x * cosine - in.normal.z * sine,
        in.normal.y,
        in.normal.x * sine + in.normal.z * cosine));

    float3 worldPosition = instance.positionAndHeight.xyz + rotated;
    float windDirection = uniforms.windSettings.x;
    float2 wind = float2(cos(windDirection), sin(windDirection));
    float2 crossWind = float2(-wind.y, wind.x);
    float heightWeight = pow(saturate(in.position.y), 1.7);
    float windStrength =
        uniforms.windSettings.y * saturate(uniforms.windSettings.z);
    float oscillation = sin(
        uniforms.settings.z * 1.35 +
        phase +
        dot(worldPosition.xz, float2(0.006, 0.004)));
    float bend =
        heightWeight * instance.positionAndHeight.w *
        (0.025 + windStrength * 0.090);
    worldPosition.xz +=
        wind * bend * (0.65 + oscillation * 0.35) +
        crossWind * bend * oscillation * 0.24;

    TreeTransform result;
    result.position = worldPosition;
    result.normal = normal;
    return result;
}

vertex VertexOut treeVertex(
    VertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    constant TreeInstance* instances [[buffer(2)]],
    uint instanceID [[instance_id]])
{
    TreeInstance instance = instances[instanceID];
    TreeTransform transformed = transformTree(in, instance, uniforms);
    VertexOut out;
    out.position =
        uniforms.viewProjection * float4(transformed.position, 1.0);
    out.worldPosition = transformed.position;
    out.normal = transformed.normal;
    out.uv = float2(in.uv.x, instance.parameters.w);
    out.auxiliary = in.position.y;
    return out;
}

vertex TreeShadowOut treeShadowVertex(
    VertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    constant TreeInstance* instances [[buffer(2)]],
    uint instanceID [[instance_id]])
{
    TreeInstance instance = instances[instanceID];
    TreeTransform transformed = transformTree(in, instance, uniforms);
    TreeShadowOut out;
    out.position =
        uniforms.lightViewProjection * float4(transformed.position, 1.0);
    out.worldPosition = transformed.position;
    out.materialKind = in.uv.x;
    return out;
}

fragment void treeShadowFragment(TreeShadowOut in [[stage_in]])
{
    if (in.materialKind > 1.5 &&
        leafCardMask(in.worldPosition) < 0.53) {
        discard_fragment();
    }
}

vertex SkyOut skyVertex(uint vertexID [[vertex_id]])
{
    float2 positions[3] = {
        float2(-1.0, -1.0),
        float2(3.0, -1.0),
        float2(-1.0, 3.0),
    };
    SkyOut out;
    out.position = float4(positions[vertexID], 1.0, 1.0);
    out.ndc = positions[vertexID];
    return out;
}

// Direct sunlight after atmospheric extinction: warm and dim near the
// horizon, neutral and bright when high in the sky.
float3 sunRadiance(float3 sunDirection, float haze)
{
    float airMass = 1.0 / max(sunDirection.y + 0.05, 0.05);
    float3 transmittance =
        exp(-float3(0.050, 0.120, 0.270) * airMass * (1.0 + haze * 0.35));
    // Below the horizon the red channel still transmits; without this fade
    // the sun keeps raking the slopes orange long after sunset.
    float aboveHorizon = smoothstep(-0.045, 0.020, sunDirection.y);
    return transmittance * 3.0 * aboveHorizon;
}

// Sky dome colour for a ray direction: a physically-plausible gradient that
// turns warm near the horizon at low sun and scatters forward around it.
float3 skyDome(
    float3 ray,
    float3 sunDirection,
    float daylight,
    float cloud)
{
    float height = saturate(ray.y);
    float sunElevation = asin(clamp(sunDirection.y, -1.0, 1.0));
    float golden = 1.0 - smoothstep(0.09, 0.52, sunElevation);

    const float3 rayDirection = normalize(ray);
    const float2 horizontal =
        normalize(rayDirection.xz + float2(0.0001, 0.0001));
    const float2 sunHorizontal =
        normalize(sunDirection.xz + float2(0.0001, 0.0001));
    const float sunSide = saturate(dot(horizontal, sunHorizontal) * 0.5 + 0.5);
    // Only the sun side of the horizon turns warm; the anti-solar half stays
    // blue so the dome keeps the colour separation a real sky has.
    const float horizonWarm = golden * pow(sunSide, 6.0) * 0.75;

    const float3 zenith = mix(
        float3(0.006, 0.042, 0.300),
        float3(0.018, 0.060, 0.280),
        golden);
    const float3 horizon = mix(
        float3(0.080, 0.220, 0.500),
        float3(0.620, 0.400, 0.200),
        horizonWarm);
    float3 color = mix(horizon, zenith, pow(height, mix(0.62, 0.36, golden)));

    float towardsSun = saturate(dot(rayDirection, sunDirection));
    color += horizon * horizonWarm * pow(towardsSun, 6.0) * 0.30;
    color += float3(1.0, 0.74, 0.44) * pow(towardsSun, 14.0) * 0.20 * golden;
    color *= mix(0.015, 1.0, daylight);

    const float3 overcast = float3(0.30, 0.32, 0.335) * max(daylight, 0.03);
    return mix(color, overcast, cloud * 0.10);
}

// Hemispherical ambient light: sky above, warm ground bounce below.
float3 skyAmbient(
    float3 normal,
    float3 sunDirection,
    float daylight,
    float cloud)
{
    float up = 0.5 + 0.5 * normal.y;
    float3 sky = skyDome(
        normalize(float3(normal.x, abs(normal.y) + 0.35, normal.z)),
        sunDirection,
        daylight,
        cloud);
    float3 bounce = float3(0.10, 0.085, 0.055) *
                    sunRadiance(sunDirection, 0.6) * 0.30;
    // A dim moon/airglow term so night scenes read without the sun.
    float3 moon = float3(0.075, 0.095, 0.150) *
                  (1.0 - saturate(daylight));
    return mix(bounce, sky, up) * 3.0 + moon;
}

// Aerial perspective with height falloff, blended toward the sky colour in
// the view direction so distant ridges dissolve into the same atmosphere.
float3 aerialPerspective(
    float3 color,
    float3 worldPosition,
    float3 cameraPosition,
    float3 sunDirection,
    float daylight,
    float cloud)
{
    float distanceToCamera = length(worldPosition - cameraPosition);
    float height =
        0.5 * (max(worldPosition.y, 0.0) + max(cameraPosition.y, 0.0));
    float density = 0.00024 * exp(-height / 760.0);
    float amount = 1.0 - exp(-density * distanceToCamera);
    float3 viewDirection = normalize(worldPosition - cameraPosition);
    float3 haze = skyDome(viewDirection, sunDirection, daylight, cloud);
    return mix(color, haze, amount);
}

float3 skyRadiance(
    float3 ray,
    float3 sunDirection,
    float cloud,
    float daylight,
    float auroraActivity,
    float time)
{
    float3 color = skyDome(ray, sunDirection, daylight, cloud);

    float solar = saturate(dot(ray, sunDirection));
    float disk = smoothstep(0.99965, 0.99988, solar) * 1.0;
    color += float3(1.0, 0.67, 0.34) * disk * daylight;

    float night = 1.0 - daylight;
    float clear = 1.0 - smoothstep(0.35, 0.80, cloud);
    float2 celestial = float2(
        atan2(ray.x, ray.z),
        asin(clamp(ray.y, -1.0, 1.0)));
    float2 starGrid = celestial * float2(120.0, 64.0);
    float2 starCell = floor(starGrid);
    float2 starLocal = fract(starGrid) - 0.5;
    float starHash = hash21(starCell);
    float star =
        smoothstep(0.996, 0.9995, starHash) *
        (1.0 - smoothstep(0.02, 0.12, length(starLocal))) *
        smoothstep(0.02, 0.18, ray.y);
    star *= 0.72 + 0.28 * sin(time * 0.7 + starHash * 47.0);
    color += float3(0.72, 0.82, 1.0) * star * night * clear * 0.55;

    float azimuth = atan2(ray.x, ray.z);
    float vertical =
        smoothstep(0.012, 0.070, ray.y) *
        (1.0 - smoothstep(0.62, 0.94, ray.y));
    float2 horizontalDirection =
        normalize(ray.xz + float2(0.0001, 0.0001));
    float northMask = smoothstep(-0.35, 0.45, horizontalDirection.y);
    float3 auroraEmission = float3(0.0);
    if (auroraActivity > 0.001 && night > 0.01 && clear > 0.01) {
        constexpr int layerCount = 6;
        for (int layer = 0; layer < layerCount; ++layer) {
            float layerAmount =
                (static_cast<float>(layer) + 0.5) / static_cast<float>(layerCount);
            float planeHeight = 0.10 + layerAmount * 0.58;
            float planeScale = min(
                planeHeight / max(ray.y, 0.025),
                80.0);
            float2 plane = ray.xz * planeScale;

            float warp = fbm(
                plane * 0.055 +
                float2(time * 0.004, layerAmount * 1.7));
            float broadWave = 0.5 + 0.5 * sin(
                azimuth * 4.1 +
                warp * 3.4 +
                layerAmount * 0.9 +
                time * 0.011);
            float broadCurtain = smoothstep(
                0.42,
                0.74,
                broadWave * 0.72 + warp * 0.48);

            float ribbonDetail = fbm(float2(
                plane.x * 0.15 + time * 0.018,
                plane.y * 0.10 - layerAmount * 2.3));
            float ribbonWave = 0.5 + 0.5 * sin(
                azimuth * 22.0 +
                ribbonDetail * 7.0 +
                layerAmount * 1.4 +
                time * 0.017);
            float ribbon = saturate(
                pow(ribbonWave, 2.4) *
                    (0.35 + ribbonDetail * 1.2) +
                0.07);
            float density =
                broadCurtain * ribbon *
                (1.0 - layerAmount * 0.42);
            float3 layerColor = mix(
                float3(0.035, 0.86, 0.36),
                float3(0.36, 0.07, 0.74),
                saturate(layerAmount * 0.82 + ray.y * 0.24));
            auroraEmission += layerColor * density;
        }
    }
    color += auroraEmission * vertical * northMask * night * clear *
             auroraActivity * 0.45;

    float cloudPlaneScale = min(0.85 / max(ray.y, 0.08), 12.0);
    float2 cloudPlane = ray.xz * cloudPlaneScale;
    float cloudField = cloudDensity(cloudPlane * 0.32, time, cloud);
    // Keep clouds broken into shapes instead of a uniform veil.
    float cloudLayer = smoothstep(0.30, 0.85, cloudField);
    float cloudLayerFade =
        smoothstep(0.045, 0.13, ray.y) *
        (1.0 - smoothstep(0.68, 0.94, ray.y));
    cloudLayer *= cloudLayerFade;
    float cloudLighting =
        daylight * (0.55 + 0.45 * saturate(sunDirection.y + 0.20));
    float3 cloudDayColor = mix(
        float3(1.0, 0.95, 0.90),
        float3(1.0, 0.62, 0.36),
        saturate(1.0 - sunDirection.y * 3.2));
    float3 cloudColor = mix(
        float3(0.010, 0.014, 0.020),
        cloudDayColor,
        cloudLighting);
    float cloudSunScatter =
        pow(saturate(dot(ray, sunDirection)), 7.0) * daylight;
    cloudColor += float3(1.0, 0.70, 0.42) * cloudSunScatter * 0.48;
    cloudColor *= 0.68 + cloudLayer * 0.32;
    color = mix(color, cloudColor, cloudLayer * 0.45);
    return color;
}

float3 reconstructWaterDepth(
    float2 uv,
    float depth,
    constant Uniforms& uniforms)
{
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float tangent = uniforms.skySettings.x;
    float aspect = uniforms.skySettings.y;
    float3 ray = normalize(
        uniforms.cameraForward.xyz +
        uniforms.cameraRight.xyz * ndc.x * tangent * aspect +
        uniforms.cameraUp.xyz * ndc.y * tangent);
    float nearPlane = uniforms.waterSettings.y;
    float farPlane = uniforms.waterSettings.z;
    float viewZ =
        -(nearPlane * farPlane) /
        (farPlane + depth * (nearPlane - farPlane));
    float forwardAmount = max(dot(ray, uniforms.cameraForward.xyz), 0.05);
    return uniforms.cameraPosition.xyz + ray * (-viewZ / forwardAmount);
}

float3 screenSpaceReflection(
    float3 origin,
    float3 reflectedDirection,
    constant Uniforms& uniforms,
    texture2d<float> sceneColor,
    depth2d<float> sceneDepth)
{
    constexpr sampler colorSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear);
    constexpr sampler depthSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::nearest);
    if (uniforms.waterSettings.x < 0.5) {
        return skyRadiance(
            reflectedDirection,
            normalize(uniforms.sunDirection.xyz),
            uniforms.skySettings.z,
            uniforms.skySettings.w,
            uniforms.settings.w,
            uniforms.settings.z);
    }

    float stepSize = 0.6;
    float travelled = 0.3;
    for (int step = 0; step < 34; ++step) {
        travelled += stepSize;
        stepSize *= 1.13;
        float3 position = origin + reflectedDirection * travelled;
        float4 clip = uniforms.viewProjection * float4(position, 1.0);
        if (clip.w <= 0.0) {
            break;
        }
        float2 uv = float2(
            clip.x / clip.w * 0.5 + 0.5,
            0.5 - clip.y / clip.w * 0.5);
        if (any(uv < 0.0) || any(uv > 1.0)) {
            break;
        }
        float sampledDepth = sceneDepth.sample(depthSampler, uv);
        if (sampledDepth >= 0.9999) {
            continue;
        }
        // World-space thickness: robust against the non-linear depth buffer
        // and fine enough to catch the far bank instead of only the sky.
        float3 scenePosition =
            reconstructWaterDepth(uv, sampledDepth, uniforms);
        float rayDistance = length(position - uniforms.cameraPosition.xyz);
        float sceneDistance = length(scenePosition - uniforms.cameraPosition.xyz);
        float thickness = rayDistance - sceneDistance;
        if (thickness >= 0.0 && thickness < 3.5) {
            float edgeFade =
                smoothstep(0.0, 0.08, uv.x) *
                (1.0 - smoothstep(0.92, 1.0, uv.x)) *
                smoothstep(0.0, 0.08, uv.y) *
                (1.0 - smoothstep(0.92, 1.0, uv.y));
            float3 skyFallback = skyRadiance(
                reflectedDirection,
                normalize(uniforms.sunDirection.xyz),
                uniforms.skySettings.z,
                uniforms.skySettings.w,
                uniforms.settings.w,
                uniforms.settings.z);
            return mix(
                skyFallback,
                sceneColor.sample(colorSampler, uv).rgb,
                edgeFade);
        }
    }
    return skyRadiance(
        reflectedDirection,
        normalize(uniforms.sunDirection.xyz),
        uniforms.skySettings.z,
        uniforms.skySettings.w,
        uniforms.settings.w,
        uniforms.settings.z);
}

fragment float4 skyFragment(
    SkyOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    float3 forward = normalize(uniforms.cameraForward.xyz);
    float3 right = normalize(uniforms.cameraRight.xyz);
    float3 up = normalize(uniforms.cameraUp.xyz);
    float tangent = uniforms.skySettings.x;
    float aspect = uniforms.skySettings.y;
    float cloud = uniforms.skySettings.z;
    float daylight = uniforms.skySettings.w;
    float3 ray = normalize(
        forward + right * (in.ndc.x * tangent * aspect) + up * (in.ndc.y * tangent));

    float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    float3 color = skyRadiance(
        ray,
        sunDirection,
        cloud,
        daylight,
        uniforms.settings.w,
        uniforms.settings.z);
    return float4(color, 1.0);
}

vertex TonemapOut tonemapVertex(uint vertexID [[vertex_id]])
{
    float2 positions[3] = {
        float2(-1.0, -1.0),
        float2(3.0, -1.0),
        float2(-1.0, 3.0),
    };
    TonemapOut out;
    out.position = float4(positions[vertexID], 1.0, 1.0);
    return out;
}

float3 acesToneMap(float3 color)
{
    return saturate((color * (2.51 * color + 0.03)) /
                    (color * (2.43 * color + 0.59) + 0.14));
}

fragment float4 bloomPrefilterFragment(
    TonemapOut in [[stage_in]],
    texture2d<float> hdrColor [[texture(0)]],
    constant BloomPrefilterUniforms& uniforms [[buffer(0)]])
{
    constexpr sampler colorSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear);
    float2 uv = in.position.xy / float2(hdrColor.get_width(), hdrColor.get_height());
    float3 color = hdrColor.sample(colorSampler, uv).rgb;
    float brightness = dot(color, float3(0.2126, 0.7152, 0.0722));
    float knee = max(uniforms.softKnee, 0.0001);
    float soft = clamp(
        brightness - uniforms.threshold + knee,
        0.0,
        2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(soft, brightness - uniforms.threshold) /
                         max(brightness, 0.0001);
    return float4(color * contribution, 1.0);
}

fragment float4 bloomBlurFragment(
    TonemapOut in [[stage_in]],
    texture2d<float> sourceColor [[texture(0)]],
    constant BloomBlurUniforms& uniforms [[buffer(0)]])
{
    constexpr sampler colorSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear);
    float2 uv = in.position.xy /
                float2(sourceColor.get_width(), sourceColor.get_height());
    float2 texel =
        float2(1.0 / sourceColor.get_width(), 1.0 / sourceColor.get_height());
    float2 direction = uniforms.parameters.zw;
    float3 color = sourceColor.sample(colorSampler, uv).rgb * 0.227027;
    color += sourceColor.sample(
        colorSampler, uv + texel * direction).rgb * 0.1945946;
    color += sourceColor.sample(
        colorSampler, uv - texel * direction).rgb * 0.1945946;
    color += sourceColor.sample(
        colorSampler, uv + texel * direction * 2.0).rgb * 0.1216216;
    color += sourceColor.sample(
        colorSampler, uv - texel * direction * 2.0).rgb * 0.1216216;
    color += sourceColor.sample(
        colorSampler, uv + texel * direction * 3.0).rgb * 0.054054;
    color += sourceColor.sample(
        colorSampler, uv - texel * direction * 3.0).rgb * 0.054054;
    color += sourceColor.sample(
        colorSampler, uv + texel * direction * 4.0).rgb * 0.016216;
    color += sourceColor.sample(
        colorSampler, uv - texel * direction * 4.0).rgb * 0.016216;
    return float4(color, 1.0);
}

float3 reconstructWorldPosition(
    float2 uv,
    float depth,
    constant SsaoUniforms& uniforms)
{
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float tangent = uniforms.parameters.z;
    float aspect = uniforms.parameters.w;
    float3 ray = normalize(
        uniforms.cameraForward.xyz +
        uniforms.cameraRight.xyz * ndc.x * tangent * aspect +
        uniforms.cameraUp.xyz * ndc.y * tangent);
    float nearPlane = uniforms.parameters.x;
    float farPlane = uniforms.parameters.y;
    float viewZ =
        -(nearPlane * farPlane) /
        (farPlane + depth * (nearPlane - farPlane));
    float forwardAmount = max(dot(ray, uniforms.cameraForward.xyz), 0.05);
    return uniforms.cameraPosition.xyz + ray * (-viewZ / forwardAmount);
}

fragment float4 ssaoFragment(
    TonemapOut in [[stage_in]],
    depth2d<float> sceneDepth [[texture(0)]],
    constant SsaoUniforms& uniforms [[buffer(0)]])
{
    constexpr sampler depthSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::nearest);
    float2 size = float2(sceneDepth.get_width(), sceneDepth.get_height());
    float2 uv = in.position.xy / size;
    float centerDepth = sceneDepth.sample(depthSampler, uv);
    if (centerDepth >= 0.9999) {
        return float4(1.0);
    }

    float2 texel = 1.0 / size;
    float leftDepth =
        sceneDepth.sample(depthSampler, uv - float2(texel.x, 0.0));
    float rightDepth =
        sceneDepth.sample(depthSampler, uv + float2(texel.x, 0.0));
    float upDepth =
        sceneDepth.sample(depthSampler, uv - float2(0.0, texel.y));
    float downDepth =
        sceneDepth.sample(depthSampler, uv + float2(0.0, texel.y));
    if (leftDepth >= 0.9999 || rightDepth >= 0.9999 ||
        upDepth >= 0.9999 || downDepth >= 0.9999) {
        return float4(1.0);
    }

    float3 center =
        reconstructWorldPosition(uv, centerDepth, uniforms);
    float3 left =
        reconstructWorldPosition(uv - float2(texel.x, 0.0), leftDepth, uniforms);
    float3 right =
        reconstructWorldPosition(uv + float2(texel.x, 0.0), rightDepth, uniforms);
    float3 up =
        reconstructWorldPosition(uv - float2(0.0, texel.y), upDepth, uniforms);
    float3 down =
        reconstructWorldPosition(uv + float2(0.0, texel.y), downDepth, uniforms);
    float3 normal = normalize(cross(right - left, down - up));
    if (dot(normal, uniforms.cameraPosition.xyz - center) < 0.0) {
        normal = -normal;
    }

    float2 directions[8] = {
        float2(1.0, 0.0),
        float2(-1.0, 0.0),
        float2(0.0, 1.0),
        float2(0.0, -1.0),
        float2(0.707, 0.707),
        float2(-0.707, 0.707),
        float2(0.707, -0.707),
        float2(-0.707, -0.707),
    };
    float2 radiusUv = uniforms.settings.x * texel;
    float radiusWorld = uniforms.settings.y;
    float occlusion = 0.0;
    for (int sampleIndex = 0; sampleIndex < 8; ++sampleIndex) {
        float2 sampleUv = uv + directions[sampleIndex] * radiusUv;
        float sampleDepth = sceneDepth.sample(depthSampler, sampleUv);
        if (sampleDepth >= 0.9999 ||
            abs(sampleDepth - centerDepth) > uniforms.settings.z) {
            continue;
        }
        float3 samplePosition =
            reconstructWorldPosition(sampleUv, sampleDepth, uniforms);
        float3 difference = samplePosition - center;
        float distanceToSample = length(difference);
        if (distanceToSample > 0.08 && distanceToSample < radiusWorld) {
            float hemisphere = saturate(
                dot(normal, difference / distanceToSample) - 0.05);
            occlusion += hemisphere *
                         (1.0 - distanceToSample / radiusWorld);
        }
    }
    float visibility = 1.0 - saturate(occlusion * uniforms.settings.w);
    return float4(float3(visibility), 1.0);
}

fragment float4 debugMirrorFragment(
    TonemapOut in [[stage_in]],
    texture2d<float> debugTexture [[texture(0)]],
    constant float2& viewportSize [[buffer(0)]])
{
    constexpr sampler debugSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear);
    const float2 uv = in.position.xy / viewportSize;
    const float4 sampled = debugTexture.sample(debugSampler, uv);
    return float4(sampled.rgb + float3(0.0, 0.0, sampled.a), 1.0);
}

fragment float4 tonemapFragment(
    TonemapOut in [[stage_in]],
    texture2d<float> hdrColor [[texture(0)]],
    texture2d<float> bloomColor [[texture(1)]],
    texture2d<float> ambientOcclusionTexture [[texture(2)]],
    constant TonemapUniforms& uniforms [[buffer(0)]])
{
    constexpr sampler colorSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::nearest);
    float2 uv = in.position.xy / float2(hdrColor.get_width(), hdrColor.get_height());
    float3 color =
        hdrColor.sample(colorSampler, uv).rgb +
        bloomColor.sample(colorSampler, uv).rgb * uniforms.bloomIntensity;
    color *= exp2(uniforms.exposure);
    color = acesToneMap(color);

    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    color = mix(float3(luma), color, uniforms.saturation);
    color = max((color - 0.18) * uniforms.contrast + 0.18, 0.0);
    float3 cool = float3(0.90, 0.97, 1.08);
    float3 warm = float3(1.08, 1.01, 0.90);
    float3 tint = mix(cool, warm, saturate(luma * 1.2));
    color *= mix(float3(1.0), tint, uniforms.shadowTint);
    float ambientOcclusion = ambientOcclusionTexture.sample(colorSampler, uv).r;
    color *= mix(1.0, ambientOcclusion, uniforms.ambientOcclusion);

    float2 centered = uv - 0.5;
    float vignette = 1.0 -
        uniforms.vignette * smoothstep(0.18, 0.72, length(centered) * 1.35);
    return float4(saturate(color * vignette), 1.0);
}

// Temporal resolve: reproject last frame's colour through the previous view
// projection, clamp it to the local neighbourhood and blend with the current
// jittered frame.
fragment float4 taaFragment(
    TonemapOut in [[stage_in]],
    texture2d<float> currentColor [[texture(0)]],
    depth2d<float> sceneDepth [[texture(1)]],
    texture2d<float> historyColor [[texture(2)]],
    constant TaaUniforms& taa [[buffer(0)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    constexpr sampler nearestSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::nearest);
    constexpr sampler linearSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear);

    const float2 texel = float2(taa.parameters.y, taa.parameters.z);
    const float2 uv = in.position.xy * texel;
    const float depth = sceneDepth.sample(nearestSampler, uv);
    const float3 worldPosition =
        reconstructWaterDepth(uv, depth, uniforms);
    const float4 previousClip =
        taa.previousViewProjection * float4(worldPosition, 1.0);
    const float2 previousUv =
        previousClip.xy / max(previousClip.w, 1.0e-6) * float2(0.5, -0.5) + 0.5;

    const float3 current = currentColor.sample(linearSampler, uv).rgb;

    float3 minimum = current;
    float3 maximum = current;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float3 neighbour = currentColor.sample(
                linearSampler, uv + float2(x, y) * texel).rgb;
            minimum = min(minimum, neighbour);
            maximum = max(maximum, neighbour);
        }
    }

    const bool valid =
        taa.parameters.w < 0.5 &&
        previousUv.x >= 0.0 && previousUv.x <= 1.0 &&
        previousUv.y >= 0.0 && previousUv.y <= 1.0 &&
        depth < 0.9999;
    float3 history = historyColor.sample(
        linearSampler, clamp(previousUv, 0.0, 1.0)).rgb;
    history = clamp(history, minimum, maximum);

    const float blend = valid ? taa.parameters.x : 1.0;
    return float4(mix(history, current, blend), 1.0);
}

struct GrassInstance {
    float4 positionHeight;
    float4 parameters;
    float4 colorParameters;
};

struct GrassOut {
    float4 position [[position]];
    float3 worldPosition;
    float3 normal;
    float3 color;
    float heightFactor;
};

vertex GrassOut grassVertex(
    uint vertexID [[vertex_id]],
    uint instanceID [[instance_id]],
    constant GrassInstance* instances [[buffer(0)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    const GrassInstance data = instances[instanceID];
    // One instance is a tuft of three blades fanned around the base.
    const uint bladeIndex = vertexID / 6U;
    const uint localVertex = vertexID % 6U;
    const uint triangle = localVertex / 3U;
    const uint corner = localVertex % 3U;

    // Quad corners: 0 = bottom-left, 1 = bottom-right, 2 = top-left, 3 = top-right.
    uint localCorner;
    if (triangle == 0U) {
        localCorner = corner == 0U ? 0U : (corner == 1U ? 1U : 2U);
    } else {
        localCorner = corner == 0U ? 1U : (corner == 1U ? 3U : 2U);
    }
    const float v = localCorner >= 2U ? 1.0 : 0.0;
    const float side = (localCorner == 1U || localCorner == 3U) ? 1.0 : -1.0;

    const float bladeRank = static_cast<float>(bladeIndex);
    const float height =
        data.positionHeight.w * (1.0 - bladeRank * 0.16);
    const float width =
        data.parameters.x * (1.0 - bladeRank * 0.12);
    const float yaw =
        data.parameters.y + bladeRank * 2.0943951 +
        data.colorParameters.y;
    const float lean = data.parameters.z;
    const float phase = data.parameters.w + bladeRank * 1.7;

    const float3 base = data.positionHeight.xyz;
    const float2 tuftOffset = float2(
        cos(data.parameters.y + bladeRank * 2.4),
        sin(data.parameters.y + bladeRank * 2.4)) *
        (0.025 + bladeRank * 0.012);
    const float3 right = float3(cos(yaw), 0.0, sin(yaw));
    const float3 up = float3(0.0, 1.0, 0.0);

    const float time = uniforms.settings.z;
    const float windSpeed = saturate(uniforms.windSettings.y);
    const float2 windDirection =
        float2(cos(uniforms.windSettings.x), sin(uniforms.windSettings.x));
    const float sway =
        0.5 + 0.5 * sin(time * 1.9 + phase + dot(base.xz, float2(0.21, 0.13)));
    const float bend = lean * height * (0.30 + windSpeed * 1.7) * (0.4 + sway);
    const float3 windOffset =
        float3(windDirection.x, 0.0, windDirection.y) * bend * v * v;

    const float taper = 1.0 - 0.92 * v;
    const float3 position =
        base + float3(tuftOffset.x, 0.0, tuftOffset.y) +
        up * (height * v) + right * (side * width * 0.5 * taper) +
        windOffset;
    // A drooping tip curls slightly against the wind.
    const float3 tipDroop = float3(0.0, -0.05 * height, 0.0) * v * v;

    GrassOut out;
    out.position = uniforms.viewProjection * float4(position + tipDroop, 1.0);
    out.worldPosition = position;
    out.normal = normalize(float3(-sin(yaw) * 0.55, 0.82, cos(yaw) * 0.55));
    const float3 rootColor = mix(
        float3(0.008, 0.016, 0.004),
        float3(0.026, 0.048, 0.010),
        data.colorParameters.x);
    const float3 tipColor = mix(
        float3(0.040, 0.070, 0.018),
        float3(0.095, 0.115, 0.038),
        data.colorParameters.x);
    out.color = mix(rootColor, tipColor, v);
    out.heightFactor = v;
    return out;
}

fragment float4 grassFragment(
    GrassOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    depth2d<float> shadowMap [[texture(1)]])
{
    const float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    const float daylight = uniforms.skySettings.w;
    const float cloudCover = uniforms.skySettings.z;
    const float3 normal = normalize(in.normal);
    const float3 viewDirection =
        normalize(uniforms.cameraPosition.xyz - in.worldPosition);

    float diffuse = saturate(dot(normal, sunDirection) * 0.6 + 0.4);
    diffuse *= cloudShadowVisibility(
        in.worldPosition.xz,
        uniforms.settings.z,
        cloudCover);

    float4 lightClip =
        uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
    float3 lightNdc = lightClip.xyz / lightClip.w;
    float2 shadowUv = float2(
        lightNdc.x * 0.5 + 0.5,
        0.5 - lightNdc.y * 0.5);
    float visibility = 1.0;
    if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
        lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
        constexpr sampler shadowSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear,
            compare_func::less_equal);
        const float texel = uniforms.shadowSettings.x;
        const float reference = lightNdc.z - uniforms.shadowSettings.y;
        float visible = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                visible += shadowMap.sample_compare(
                    shadowSampler,
                    shadowUv + float2(x, y) * texel,
                    reference);
            }
        }
        visibility = visible / 9.0;
    }

    const float backlight =
        pow(saturate(dot(-viewDirection, sunDirection)), 4.0);
    const float3 ambient =
        skyAmbient(normal, sunDirection, daylight, cloudCover) * 0.95;
    const float3 direct = sunRadiance(sunDirection, cloudCover) *
        (diffuse * mix(0.18, 1.0, visibility) + backlight * 0.50);
    float3 color = in.color * (ambient + direct);
    color += in.color * backlight * 0.55;
    color = aerialPerspective(
        color,
        in.worldPosition,
        uniforms.cameraPosition.xyz,
        sunDirection,
        daylight,
        cloudCover);
    return float4(max(color, 0.0), 1.0);
}

struct TreeBillboardOut {
    float4 position [[position]];
    float2 uv;
    float3 worldPosition;
    float atlasIndex;
};

vertex TreeBillboardOut treeBillboardVertex(
    uint vertexID [[vertex_id]],
    uint instanceID [[instance_id]],
    constant TreeInstance* instances [[buffer(2)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    const TreeInstance instance = instances[instanceID];
    float2 corner = float2(0.0, 0.0);
    if (vertexID == 1U) {
        corner = float2(1.0, 0.0);
    } else if (vertexID == 2U) {
        corner = float2(0.0, 1.0);
    } else if (vertexID == 3U) {
        corner = float2(1.0, 0.0);
    } else if (vertexID == 4U) {
        corner = float2(1.0, 1.0);
    } else if (vertexID == 5U) {
        corner = float2(0.0, 1.0);
    }

    const float3 base = instance.positionAndHeight.xyz;
    const float height = instance.positionAndHeight.w;
    const float width = instance.parameters.y * 2.05;
    const float phase = instance.parameters.z;

    const float3 toCamera = uniforms.cameraPosition.xyz - base;
    const float2 facing = normalize(toCamera.xz + float2(0.0001, 0.0001));
    const float3 side = float3(-facing.y, 0.0, facing.x);
    const float3 up = float3(0.0, 1.0, 0.0);

    float3 position = base +
        side * ((corner.x - 0.5) * width) +
        up * (corner.y * height);

    const float time = uniforms.settings.z;
    const float windSpeed = saturate(uniforms.windSettings.y);
    const float2 windDirection =
        float2(cos(uniforms.windSettings.x), sin(uniforms.windSettings.x));
    const float oscillation =
        sin(time * 1.1 + phase + dot(base.xz, float2(0.004, 0.003)));
    const float bend =
        (0.008 + windSpeed * 0.035) * height * corner.y * corner.y;
    position.xz += windDirection * bend * (0.6 + oscillation * 0.4);

    TreeBillboardOut out;
    out.position = uniforms.viewProjection * float4(position, 1.0);
    out.worldPosition = position;
    out.uv = float2(corner.x, 1.0 - corner.y);
    // Three scanned firs share one atlas; the instance variant picks a slot.
    out.atlasIndex = floor(saturate(instance.parameters.w) * 6.0);
    return out;
}

fragment float4 treeBillboardFragment(
    TreeBillboardOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    texture2d<float> treeTexture [[texture(10)]],
    depth2d<float> shadowMap [[texture(1)]])
{
    constexpr sampler treeSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear,
        mip_filter::linear,
        lod_clamp(0.0, 3.5),
        max_anisotropy(4));
    const float2 atlasUv =
        float2((in.uv.x + in.atlasIndex) / 6.0, in.uv.y);
    const float4 texel = treeTexture.sample(treeSampler, atlasUv);
    if (texel.a < 0.30) {
        discard_fragment();
    }

    if (uniforms.waterSettings.w > 0.0 &&
        in.worldPosition.y < uniforms.waterSettings.w) {
        discard_fragment();
    }
    const float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    const float daylight = uniforms.skySettings.w;
    const float cloudCover = uniforms.skySettings.z;
    const float3 viewDirection =
        normalize(uniforms.cameraPosition.xyz - in.worldPosition);
    const float3 normal =
        normalize(float3(-viewDirection.x * 0.45, 0.80, -viewDirection.z * 0.45));

    float diffuse = saturate(dot(normal, sunDirection));
    diffuse *= cloudShadowVisibility(
        in.worldPosition.xz,
        uniforms.settings.z,
        cloudCover);

    float4 lightClip =
        uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
    float3 lightNdc = lightClip.xyz / lightClip.w;
    float2 shadowUv = float2(
        lightNdc.x * 0.5 + 0.5,
        0.5 - lightNdc.y * 0.5);
    float visibility = 1.0;
    if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
        lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
        constexpr sampler shadowSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear,
            compare_func::less_equal);
        const float texelSize = uniforms.shadowSettings.x;
        const float reference = lightNdc.z - uniforms.shadowSettings.y;
        float visible = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                visible += shadowMap.sample_compare(
                    shadowSampler,
                    shadowUv + float2(x, y) * texelSize,
                    reference);
            }
        }
        visibility = visible / 9.0;
    }

    const float backlight =
        pow(saturate(dot(-viewDirection, sunDirection)), 3.0);
    const float3 ambient = skyAmbient(normal, sunDirection, daylight, cloudCover);
    const float3 direct = sunRadiance(sunDirection, cloudCover) *
        (diffuse * mix(0.16, 1.0, visibility) + backlight * 0.55);
    const float variation =
        0.5 + 0.5 * sin(in.worldPosition.x * 0.071 + in.worldPosition.z * 0.053);
    const float3 tint = mix(
        float3(0.72, 0.86, 0.74),
        float3(0.98, 1.02, 0.86),
        variation);
    const float3 albedo = texel.rgb * tint * 0.42;
    float3 color = albedo * (ambient + direct);
    color = aerialPerspective(
        color,
        in.worldPosition,
        uniforms.cameraPosition.xyz,
        sunDirection,
        daylight,
        cloudCover);
    return float4(max(color, 0.0), 1.0);
}

// Split into two literals: a single raw string would exceed the 64 KiB
// minimum length compilers must support.
)METAL" R"METAL(

struct PebbleInstance {
    float4 positionScale;
    float4 parameters;
};

struct PebbleOut {
    float4 position [[position]];
    float3 worldPosition;
    float3 normal;
    float2 uv;
    float colorVariant;
    float wetness;
};

vertex PebbleOut pebbleVertex(
    VertexIn in [[stage_in]],
    uint instanceID [[instance_id]],
    constant PebbleInstance* instances [[buffer(2)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    const PebbleInstance data = instances[instanceID];
    const float scale = data.positionScale.w;
    const float yaw = data.parameters.x;
    const float tilt = data.parameters.y;

    float3 local = in.position * scale;
    float3 normal = in.normal;
    const float ct = cos(tilt);
    const float st = sin(tilt);
    local = float3(local.x, local.y * ct - local.z * st, local.y * st + local.z * ct);
    normal = float3(normal.x, normal.y * ct - normal.z * st, normal.y * st + normal.z * ct);
    const float cy = cos(yaw);
    const float sy = sin(yaw);
    local = float3(local.x * cy - local.z * sy, local.y, local.x * sy + local.z * cy);
    normal = float3(normal.x * cy - normal.z * sy, normal.y, normal.x * sy + normal.z * cy);

    PebbleOut out;
    out.worldPosition = data.positionScale.xyz + local;
    out.position = uniforms.viewProjection * float4(out.worldPosition, 1.0);
    out.normal = normalize(normal);
    out.uv = in.uv;
    out.colorVariant = data.parameters.z;
    out.wetness = data.parameters.w;
    return out;
}

fragment float4 pebbleFragment(
    PebbleOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    texture2d<float> gravelTexture [[texture(10)]],
    depth2d<float> shadowMap [[texture(1)]])
{
    constexpr sampler materialSampler(
        coord::normalized,
        address::repeat,
        filter::linear,
        mip_filter::linear,
        max_anisotropy(4));

    const float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    const float daylight = uniforms.skySettings.w;
    const float cloudCover = uniforms.skySettings.z;
    const float3 normal = normalize(in.normal);
    const float3 viewDirection =
        normalize(uniforms.cameraPosition.xyz - in.worldPosition);

    // Sample the same gravel field the ground uses so stones sit in the bar
    // instead of reading as scattered confetti.
    float3 albedo = gravelTexture.sample(
        materialSampler,
        in.worldPosition.xz * 2.2).rgb;
    albedo *= mix(0.55, 1.00, in.colorVariant);
    // River gravel is grey-blue, not warm dirt: keep the texture's structure
    // but desaturate it hard.
    const float stoneLuma = dot(albedo, float3(0.30, 0.59, 0.11));
    albedo = mix(albedo, stoneLuma * float3(0.94, 0.95, 0.98), 0.25);
    // Each stone gets its own brightness so the bar reads as mixed rock.
    albedo *= mix(0.50F, 1.05F, in.colorVariant);
    // Stones below the waterline are darker and glossier.
    albedo *= (1.0 - in.wetness * 0.42) * 0.82;

    float diffuse = saturate(dot(normal, sunDirection));
    diffuse *= cloudShadowVisibility(
        in.worldPosition.xz,
        uniforms.settings.z,
        cloudCover);

    float4 lightClip =
        uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
    float3 lightNdc = lightClip.xyz / lightClip.w;
    float2 shadowUv = float2(
        lightNdc.x * 0.5 + 0.5,
        0.5 - lightNdc.y * 0.5);
    float visibility = 1.0;
    if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
        lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
        constexpr sampler shadowSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear,
            compare_func::less_equal);
        const float texelSize = uniforms.shadowSettings.x;
        const float reference = lightNdc.z - uniforms.shadowSettings.y;
        float visible = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                visible += shadowMap.sample_compare(
                    shadowSampler,
                    shadowUv + float2(x, y) * texelSize,
                    reference);
            }
        }
        visibility = visible / 9.0;
    }

    const float3 ambient = skyAmbient(normal, sunDirection, daylight, cloudCover);
    const float3 direct = sunRadiance(sunDirection, cloudCover) *
                          diffuse * mix(0.18, 1.0, visibility);
    const float3 halfVector = normalize(viewDirection + sunDirection);
    const float specular =
        pow(saturate(dot(normal, halfVector)), 90.0) * in.wetness * 0.06;
    float3 color = albedo * (ambient + direct) + specular * direct;
    color = aerialPerspective(
        color,
        in.worldPosition,
        uniforms.cameraPosition.xyz,
        sunDirection,
        daylight,
        cloudCover);
    return float4(max(color, 0.0), 1.0);
}

struct GrassCardOut {
    float4 position [[position]];
    float2 uv;
    float3 worldPosition;
    float3 normal;
    float3 tint;
    float atlasIndex;
    float flip;
};

// Alpha-cutout grass clumps: three crossed quads per instance, sharing the
// instanced grass field with the geometric blade pipeline.
vertex GrassCardOut grassCardVertex(
    uint vertexID [[vertex_id]],
    uint instanceID [[instance_id]],
    constant GrassInstance* instances [[buffer(0)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    const GrassInstance data = instances[instanceID];
    const uint quad = vertexID / 6U;
    const uint local = vertexID % 6U;
    // Quad corners: 0 = bottom-left, 1 = bottom-right, 2 = top-left,
    // 3 = bottom-right, 4 = top-right, 5 = top-left.
    float2 corner = float2(0.0, 0.0);
    if (local == 1U || local == 3U) {
        corner = float2(1.0, 0.0);
    } else if (local == 2U || local == 5U) {
        corner = float2(0.0, 1.0);
    } else if (local == 4U) {
        corner = float2(1.0, 1.0);
    }

    const float3 base = data.positionHeight.xyz;
    const float height = data.positionHeight.w;
    const float width = height * 1.33;
    const float phase = data.parameters.w;
    const float angle =
        data.parameters.y + static_cast<float>(quad) * 1.04719755;

    const float3 right = float3(cos(angle), 0.0, sin(angle));
    const float3 up = float3(0.0, 1.0, 0.0);

    const float time = uniforms.settings.z;
    const float windSpeed = saturate(uniforms.windSettings.y);
    const float2 windDirection =
        float2(cos(uniforms.windSettings.x), sin(uniforms.windSettings.x));
    const float sway =
        0.5 + 0.5 * sin(time * 1.9 + phase + dot(base.xz, float2(0.21, 0.13)));
    const float bend =
        (0.010 + windSpeed * 0.045) * height * (0.4 + sway);
    const float3 windOffset =
        float3(windDirection.x, 0.0, windDirection.y) * bend * corner.y * corner.y;

    float3 position = base +
        right * ((corner.x - 0.5) * width) +
        up * (corner.y * height) +
        windOffset;

    GrassCardOut out;
    out.position = uniforms.viewProjection * float4(position, 1.0);
    out.worldPosition = position;
    out.uv = float2(corner.x, 1.0 - corner.y);
    const float3 faceNormal = float3(-sin(angle), 0.0, cos(angle));
    out.normal = normalize(faceNormal * 0.55 + up * 0.85);
    const float variation = data.colorParameters.x;
    // Blades range from deep green to dry straw so the field breaks up.
    out.tint = mix(
        float3(0.46, 0.56, 0.34),
        float3(0.80, 0.80, 0.46),
        variation);
    return out;
}

fragment float4 grassCardFragment(
    GrassCardOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    texture2d<float> grassTexture [[texture(12)]],
    depth2d<float> shadowMap [[texture(1)]])
{
    constexpr sampler cardSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear,
        mip_filter::linear,
        lod_clamp(0.0, 3.0),
        max_anisotropy(4));
    const float u = in.flip > 0.5 ? 1.0 - in.uv.x : in.uv.x;
    const float2 atlasUv =
        float2((u + in.atlasIndex) / 3.0, in.uv.y);
    const float4 texel = grassTexture.sample(cardSampler, atlasUv);
    if (texel.a < 0.38) {
        discard_fragment();
    }

    const float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    const float daylight = uniforms.skySettings.w;
    const float cloudCover = uniforms.skySettings.z;
    const float3 normal = normalize(in.normal);
    const float3 viewDirection =
        normalize(uniforms.cameraPosition.xyz - in.worldPosition);

    float diffuse = saturate(dot(normal, sunDirection) * 0.6 + 0.4);
    diffuse *= cloudShadowVisibility(
        in.worldPosition.xz,
        uniforms.settings.z,
        cloudCover);

    float4 lightClip =
        uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
    float3 lightNdc = lightClip.xyz / lightClip.w;
    float2 shadowUv = float2(
        lightNdc.x * 0.5 + 0.5,
        0.5 - lightNdc.y * 0.5);
    float visibility = 1.0;
    if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
        lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
        constexpr sampler shadowSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear,
            compare_func::less_equal);
        const float texelSize = uniforms.shadowSettings.x;
        const float reference = lightNdc.z - uniforms.shadowSettings.y;
        float visible = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                visible += shadowMap.sample_compare(
                    shadowSampler,
                    shadowUv + float2(x, y) * texelSize,
                    reference);
            }
        }
        visibility = visible / 9.0;
    }

    const float backlight =
        pow(saturate(dot(-viewDirection, sunDirection)), 4.0);
    const float3 ambient =
        skyAmbient(normal, sunDirection, daylight, cloudCover) * 0.95;
    const float3 direct = sunRadiance(sunDirection, cloudCover) *
        (diffuse * mix(0.18, 1.0, visibility) + backlight * 0.45);
    float3 albedo = texel.rgb * in.tint * 0.42;
    // Meadow grass is far less saturated than raw blade photos suggest.
    const float bladeLuma = dot(albedo, float3(0.30, 0.59, 0.11));
    albedo = mix(albedo, bladeLuma * float3(0.94, 0.95, 0.86), 0.55);
    float3 color = albedo * (ambient + direct);
    color += albedo * backlight * 0.45;
    color = aerialPerspective(
        color,
        in.worldPosition,
        uniforms.cameraPosition.xyz,
        sunDirection,
        daylight,
        cloudCover);
    return float4(max(color, 0.0), 1.0);
}

struct TreeShadowBillboardOut {
    float4 position [[position]];
    float2 uv;
    float atlasIndex;
};

vertex TreeShadowBillboardOut treeBillboardShadowVertex(
    uint vertexID [[vertex_id]],
    uint instanceID [[instance_id]],
    constant TreeInstance* instances [[buffer(2)]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    const TreeInstance instance = instances[instanceID];
    float2 corner = float2(0.0, 0.0);
    if (vertexID == 1U) {
        corner = float2(1.0, 0.0);
    } else if (vertexID == 2U) {
        corner = float2(0.0, 1.0);
    } else if (vertexID == 3U) {
        corner = float2(1.0, 0.0);
    } else if (vertexID == 4U) {
        corner = float2(1.0, 1.0);
    } else if (vertexID == 5U) {
        corner = float2(0.0, 1.0);
    }

    const float3 base = instance.positionAndHeight.xyz;
    const float height = instance.positionAndHeight.w;
    const float width = instance.parameters.y * 2.05;
    const float3 toCamera = uniforms.cameraPosition.xyz - base;
    const float2 facing = normalize(toCamera.xz + float2(0.0001, 0.0001));
    const float3 side = float3(-facing.y, 0.0, facing.x);
    const float3 up = float3(0.0, 1.0, 0.0);
    const float3 position = base +
        side * ((corner.x - 0.5) * width) +
        up * (corner.y * height);

    TreeShadowBillboardOut out;
    out.position = uniforms.lightViewProjection * float4(position, 1.0);
    out.uv = float2(corner.x, 1.0 - corner.y);
    out.atlasIndex = floor(saturate(instance.parameters.w) * 6.0);
    return out;
}

fragment void treeBillboardShadowFragment(
    TreeShadowBillboardOut in [[stage_in]],
    texture2d<float> treeTexture [[texture(10)]])
{
    constexpr sampler treeSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear,
        mip_filter::linear,
        lod_clamp(0.0, 3.5));
    const float2 atlasUv =
        float2((in.uv.x + in.atlasIndex) / 6.0, in.uv.y);
    const float4 texel = treeTexture.sample(treeSampler, atlasUv);
    if (texel.a < 0.4) {
        discard_fragment();
    }
}

fragment float4 terrainFragment(
    VertexOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    depth2d<float> shadowMap [[texture(1)]],
    texture2d<float> reflectionColor [[texture(2)]],
    depth2d<float> reflectionDepth [[texture(3)]],
    texture2d<float> grassTexture [[texture(4)]],
    texture2d<float> rockTexture [[texture(5)]],
    texture2d<float> barkTexture [[texture(6)]],
    texture2d<float> grassNormalTexture [[texture(7)]],
    texture2d<float> rockNormalTexture [[texture(8)]],
    texture2d<float> barkNormalTexture [[texture(9)]],
    texture2d<float> gravelTexture [[texture(10)]],
    texture2d<float> gravelNormalTexture [[texture(11)]],
    texture2d<float> mirrorColorTexture [[texture(13)]])
{
    if (uniforms.waterSettings.w > 0.0 &&
        in.worldPosition.y < uniforms.waterSettings.w) {
        discard_fragment();
    }

    float3 sunDirection = normalize(uniforms.sunDirection.xyz);
    float distanceToCamera = length(in.worldPosition - uniforms.cameraPosition.xyz);
    float daylight = uniforms.skySettings.w;
    float cloudCover = uniforms.skySettings.z;
    float3 color;

    if (uniforms.settings.x > 1.5) {
        if (in.uv.x > 1.5 && leafCardMask(in.worldPosition) < 0.53) {
            discard_fragment();
        }
        float3 normal = normalize(in.normal);
        float3 bark = mix(
            float3(0.055, 0.034, 0.020),
            float3(0.130, 0.082, 0.048),
            in.uv.y);
        constexpr sampler materialSampler(
            coord::normalized,
            address::repeat,
            filter::linear,
            mip_filter::linear,
            max_anisotropy(8));
        float2 barkUv = float2(
            dot(in.worldPosition.xz, float2(0.75, 0.66)) * 0.12,
            in.worldPosition.y * 0.16);
        float barkDetail = barkTexture.sample(materialSampler, barkUv).r;
        bark *= 0.62 + barkDetail * 0.76;
        float3 barkAlbedo =
            barkTexture.sample(materialSampler, barkUv * 0.55).rgb;
        bark = mix(bark, barkAlbedo * float3(0.44, 0.38, 0.31), 0.82);
        float3 barkNormal =
            barkNormalTexture.sample(materialSampler, barkUv * 0.55).rgb *
                2.0 - 1.0;
        normal = normalize(normal + float3(
            barkNormal.x * 0.34,
            0.0,
            barkNormal.y * 0.34));
        float needleScale = 2.4;
        float needleFootprint =
            max(fwidth(in.worldPosition.x * needleScale),
                fwidth(in.worldPosition.z * needleScale));
        float needleDetail = valueNoise(float2(
            in.worldPosition.x * needleScale,
            in.worldPosition.z * needleScale + in.worldPosition.y * 0.8));
        needleDetail *= 1.0 - smoothstep(0.25, 0.95, needleFootprint);
        float heightVariation = saturate(
            in.auxiliary * 0.72 + needleDetail * 0.28);
        float3 canopy = mix(
            float3(0.010, 0.042, 0.016),
            mix(float3(0.035, 0.105, 0.032),
                float3(0.055, 0.135, 0.045),
                in.uv.y),
            heightVariation);
        canopy *= 0.78 + needleDetail * 0.34;
        float3 surface = in.uv.x < 0.5 ? bark : canopy;

        float4 lightClip =
            uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
        float3 lightNdc = lightClip.xyz / lightClip.w;
        float2 shadowUv = float2(
            lightNdc.x * 0.5 + 0.5,
            0.5 - lightNdc.y * 0.5);
        float shadowVisibility = 1.0;
        if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
            lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
            constexpr sampler shadowSampler(
                coord::normalized,
                address::clamp_to_edge,
                filter::linear,
                compare_func::less_equal);
            float texel = uniforms.shadowSettings.x;
            float depthBias =
                uniforms.shadowSettings.y * (1.0 + (1.0 - normal.y) * 2.0);
            float reference = lightNdc.z - depthBias;
            float visibleSamples = 0.0;
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    visibleSamples += shadowMap.sample_compare(
                        shadowSampler,
                        shadowUv + float2(x, y) * texel,
                        reference);
                }
            }
            shadowVisibility = visibleSamples / 9.0;
        }
        float diffuse = saturate(dot(normal, sunDirection));
        diffuse *= cloudShadowVisibility(
            in.worldPosition.xz,
            uniforms.settings.z,
            uniforms.skySettings.z);
        float3 ambient = skyAmbient(normal, sunDirection, daylight, cloudCover);
        float3 viewDirection =
            normalize(uniforms.cameraPosition.xyz - in.worldPosition);
        float3 halfDirection = normalize(viewDirection + sunDirection);
        float roughnessHighlight = pow(
            saturate(dot(normal, halfDirection)),
            in.uv.x < 0.5 ? 24.0 : 8.0) * 0.08;
        surface += float3(0.55, 0.60, 0.48) * roughnessHighlight;
        float canopyMask = smoothstep(0.5, 0.75, in.uv.x);
        float backlight = pow(
            saturate(dot(
                normalize(in.worldPosition - uniforms.cameraPosition.xyz),
                sunDirection)),
            4.0);
        surface += float3(0.10, 0.24, 0.055) *
                   backlight * canopyMask * 0.65;
        color = surface *
            (ambient + sunRadiance(sunDirection, cloudCover) * diffuse *
                mix(0.10, 1.0, shadowVisibility));
    } else if (uniforms.settings.x > 0.5) {
        const float time = uniforms.settings.z;
        // Ripples: two flow fields stretched along the river, plus a fine chop.
        const float2 flowA = float2(
            in.uv.x * 11.0,
            in.uv.y * 260.0 - time * 1.15);
        const float2 flowB = float2(
            in.uv.x * 5.0 + 4.0,
            in.uv.y * 120.0 - time * 0.55);
        const float slopeX =
            cos(flowA.x * 1.3 + flowA.y) * 0.170 +
            cos(flowB.y * 1.7 - flowB.x) * 0.240;
        const float slopeZ =
            sin(flowA.y * 1.6 - flowA.x) * 0.420 +
            sin(flowB.x * 1.2 + flowB.y) * 0.560;
        const float footprint = max(
            max(fwidth(flowA.x), fwidth(flowA.y)),
            max(fwidth(flowB.x), fwidth(flowB.y)));
        const float detailFade = 1.0 - smoothstep(0.35, 1.40, footprint);
        // Low-frequency swell so the surface still reads at distance.
        const float swellX =
            cos(in.uv.y * 34.0 - time * 0.55 + in.uv.x * 5.0) * 0.22;
        const float swellZ =
            sin(in.uv.y * 21.0 - time * 0.37 - in.uv.x * 7.0) * 0.26;
        const float3 normal = normalize(float3(
            -(slopeX * detailFade + swellX),
            1.0,
            -(slopeZ * detailFade + swellZ)));

        const float3 viewDirection =
            normalize(uniforms.cameraPosition.xyz - in.worldPosition);
        // viewDirection points from the surface to the camera, so the mirror
        // ray is reflect(-V, N); the opposite sign sends reflections below the
        // water and makes the surface read as a flat dark band.
        const float3 reflected = reflect(-viewDirection, normal);
        const float facing = saturate(dot(viewDirection, normal));
        const float fresnel = 0.02 + 0.98 * pow(1.0 - facing, 5.0);

        constexpr sampler depthSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::nearest);
        constexpr sampler colorSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear);

        const float4 waterClip =
            uniforms.viewProjection * float4(in.worldPosition, 1.0);
        const float2 screenUv = float2(
            waterClip.x / waterClip.w * 0.5 + 0.5,
            0.5 - waterClip.y / waterClip.w * 0.5);
        const float2 refractedUv = clamp(
            screenUv + float2(slopeX, slopeZ) * 0.012,
            float2(0.001),
            float2(0.999));
        const float bedDepth = reflectionDepth.sample(depthSampler, screenUv);
        float opticalDepth = 3.5;
        if (bedDepth < 0.9999) {
            const float3 bedPosition =
                reconstructWaterDepth(screenUv, bedDepth, uniforms);
            opticalDepth = max(length(bedPosition - in.worldPosition), 0.05);
        }
        const float3 bedColor = reflectionColor.sample(colorSampler, refractedUv).rgb;

        // Depth-dependent extinction: shallow water shows the bed, deep water
        // settles into a cold green-blue scattering colour.
        const float3 scattering = float3(0.020, 0.052, 0.062);
        const float3 extinction = float3(0.62, 0.34, 0.27);
        const float3 transmittance = exp(-extinction * opticalDepth);
        const float3 refracted = mix(
            bedColor,
            scattering,
            saturate(1.0 - transmittance.x));

        // Shallow water takes on the turquoise scattering that makes a
        // sunlit river bed read as "beyond the blue" instead of grey.
        const float shallowMix = 1.0 - smoothstep(0.6, 3.2, opticalDepth);
        const float3 shallowScatter = float3(0.055, 0.34, 0.33);
        const float3 shallowRefracted = mix(
            refracted,
            shallowScatter,
            shallowMix * 0.55);

        // Screen-space reflection of the current frame (banks, trees) with an
        // analytic sky fallback, so the water is never a flat colour band.
        // Analytic reflection: a grazing ray reflects the dark far bank,
        // a steep ray reflects the sky. This reads better than a coarse SSR
        // march and never produces patchy hits.
        float3 skyReflection = skyRadiance(
            reflected,
            sunDirection,
            uniforms.skySettings.z,
            uniforms.skySettings.w,
            uniforms.settings.w,
            time);
        // Ripple noise breaks the bank/sky seam so it never reads as a line.
        const float seamNoise =
            valueNoise(float2(in.uv.y * 42.0 - time * 0.7, in.uv.x * 9.0)) -
            0.5;
        const float skyWeight = smoothstep(
            0.015,
            0.16,
            reflected.y + seamNoise * 0.085);
        const float3 bankReflection =
            float3(0.028, 0.046, 0.030) * (1.0 - cloudCover * 0.3);
        skyReflection = mix(bankReflection, skyReflection, skyWeight);

        // Planar reflection captured by the mirror pass, distorted by ripples.
        constexpr sampler mirrorSampler(
            coord::normalized,
            address::clamp_to_edge,
            filter::linear,
            mip_filter::linear,
            lod_clamp(0.0, 2.0));
        const float2 mirrorUv = clamp(
            screenUv + float2(slopeX, slopeZ) * 0.022,
            float2(0.002),
            float2(0.998));
        const float4 mirrored = mirrorColorTexture.sample(mirrorSampler, mirrorUv);
        // Water reflections are never a perfect mirror: soften and tint.
        const float3 reflectedTint = mirrored.rgb * float3(0.72, 0.84, 0.92);
        const float mirrorAmount =
            smoothstep(0.05, 0.6, mirrored.a) * 0.88;
        skyReflection = mix(skyReflection, reflectedTint, mirrorAmount);
        float3 water = mix(
            shallowRefracted,
            skyReflection * float3(0.86, 0.93, 1.0),
            saturate(0.12 + fresnel * 1.05));

        const float glint = pow(saturate(dot(reflected, sunDirection)), 420.0);
        water += sunRadiance(sunDirection, uniforms.skySettings.z) *
                 glint * 0.55;

        // Foam only where the water is shallow enough to break on the bed.
        const float shallow = 1.0 - smoothstep(0.10, 0.85, opticalDepth);
        const float foamNoise = fbm(float2(
            in.uv.x * 18.0,
            in.uv.y * 150.0 - time * 1.4));
        const float foam = shallow * smoothstep(0.42, 0.86, foamNoise);
        water = mix(water, float3(0.55, 0.58, 0.56), foam * 0.55);

        color = water;
    } else {
        float3 normal = normalize(in.normal);
        float2 ground = in.worldPosition.xz;
        float macro = fbm(ground * 0.0045 + float2(4.2, 9.7));
        float meso = fbm(ground * 0.026 + float2(18.1, 21.7));
        float fine = valueNoise(ground * 0.19 + float2(5.3, 13.1));
        float micro = valueNoise(ground * 0.73 + float2(31.2, 7.4));
        float fineFootprint =
            max(fwidth(ground.x * 0.19), fwidth(ground.y * 0.19));
        float microFootprint =
            max(fwidth(ground.x * 0.73), fwidth(ground.y * 0.73));
        fine *= 1.0 - smoothstep(0.22, 1.10, fineFootprint);
        micro *= 1.0 - smoothstep(0.20, 0.85, microFootprint);

        const float offset = 0.28;
        float heightLeft = terrainMicroHeight(ground - float2(offset, 0.0));
        float heightRight = terrainMicroHeight(ground + float2(offset, 0.0));
        float heightSouth = terrainMicroHeight(ground - float2(0.0, offset));
        float heightNorth = terrainMicroHeight(ground + float2(0.0, offset));
        float normalDetailFade =
            (1.0 - smoothstep(120.0, 1100.0, distanceToCamera)) *
            (1.0 - smoothstep(0.30, 1.10, microFootprint));
        normal = normalize(normal + float3(
            (heightLeft - heightRight) * 1.8 * normalDetailFade,
            0.0,
            (heightSouth - heightNorth) * 1.8 * normalDetailFade));

        float wetness = saturate(in.auxiliary);
        float wetNoise = valueNoise(ground * 0.42 + float2(9.1, 2.7));
        wetness *= 0.72 + wetNoise * 0.28;
        float slope = 1.0 - normal.y;
        float scree = smoothstep(0.66, 0.91, fine) *
                      smoothstep(0.48, 0.72, meso);
        float altitude = in.worldPosition.y;
        float alpineBand = smoothstep(900.0, 1120.0, altitude);
        float forestBand =
            smoothstep(360.0, 540.0, altitude) *
            (1.0 - smoothstep(820.0, 940.0, altitude));
        // Only genuinely steep faces and the alpine zone shed their cover.
        float cliff = smoothstep(0.52, 0.78, slope);
        float rock = saturate(cliff * 0.92 + alpineBand * 0.92 +
                              smoothstep(0.62, 0.88, meso) * 0.18 +
                              scree * 0.22);
        float3 lush = float3(0.084, 0.118, 0.058);
        float3 dry = float3(0.168, 0.152, 0.104);
        // Large dry meadows and gravelly clearings break the lawn-like
        // uniformity the reference photo never has.
        float dryness = smoothstep(
            0.35, 0.85, fbm(ground * 0.0125 + float2(21.4, 3.7)));
        float3 vegetation = mix(
            lush,
            dry,
            saturate(smoothstep(0.24, 0.80, meso * 0.62 + macro * 0.30 +
                                         fine * 0.08) +
                     dryness * 0.55));
        float3 soil = mix(
            float3(0.070, 0.052, 0.032),
            float3(0.150, 0.115, 0.062),
            fine);
        vegetation = mix(
            vegetation,
            soil,
            smoothstep(0.52, 0.88, meso + fine * 0.12) * 0.42);
        vegetation *= 0.86 + fine * 0.22 + micro * 0.06;
        // Fine mottling at sub-metre scale keeps the meadow from reading as
        // one flat carpet in the near field.
        float nearMottle = valueNoise(ground * 0.85 + float2(13.7, 5.1));
        vegetation *= 0.90 + nearMottle * 0.20;

        vegetation *= 1.0 - wetness * 0.18;

        // Between the meadow and the alpine zone the slopes carry a dark,
        // lumpy conifer canopy. Shading it here keeps distant ridges reading
        // as forest instead of a green felt dotted with individual trees.
        float canopyNoise = fbm(ground * 0.055 + float2(17.3, 4.9));
        // Break the belt into stand-sized patches so the slopes stop reading
        // as a painted stripe.
        float standPatch = smoothstep(
            0.30,
            0.68,
            fbm(ground * 0.0034 + float2(11.2, 5.7)));
        float canopyAmount =
            forestBand * standPatch * smoothstep(0.50, 0.70, normal.y) *
            (1.0 - rock);
        float3 canopyColor = mix(
            float3(0.014, 0.030, 0.012),
            float3(0.040, 0.064, 0.022),
            0.5 + 0.5 * canopyNoise);
        vegetation = mix(vegetation, canopyColor, canopyAmount * 0.62);

        float3 stone = mix(
            float3(0.090, 0.078, 0.063),
            float3(0.29, 0.27, 0.21),
            fine * 0.72 + micro * 0.28);
        constexpr sampler materialSampler(
            coord::normalized,
            address::repeat,
            filter::linear,
            mip_filter::linear,
            max_anisotropy(8));
        float materialDetailFade =
            1.0 - smoothstep(45.0, 520.0, distanceToCamera);
        float grassTexel = grassTexture.sample(
            materialSampler,
            ground * 0.075).g;
        float rockTexel = rockTexture.sample(
            materialSampler,
            ground * 0.055).r;
        float3 grassColor = grassTexture.sample(
            materialSampler,
            ground * 0.075).rgb;
        float3 rockColor = rockTexture.sample(
            materialSampler,
            ground * 0.055).rgb;
        float grassLuminance =
            dot(grassColor, float3(0.2126, 0.7152, 0.0722));
        float rockLuminance =
            dot(rockColor, float3(0.2126, 0.7152, 0.0722));
        vegetation *= mix(
            1.0,
            0.45 + grassLuminance * 1.55,
            materialDetailFade * 0.85);

        stone *= mix(
            1.0,
            0.55 + rockLuminance * 1.30,
            materialDetailFade * 0.80);

        // Gravel bank: the strip that actually meets the water is stones and
        // wet sand, not lawn. Two texture frequencies plus the wet band give
        // it the packed, darker look of a real river bar.
        float bank = smoothstep(0.45, 0.90, wetness);
        float3 gravel = gravelTexture.sample(materialSampler, ground * 2.2).rgb;
        gravel = mix(gravel, gravel * float3(0.78, 0.80, 0.84), 0.40);
        gravel *= 1.0 - wetness * 0.45;
        vegetation = mix(vegetation, gravel, bank * 0.94);
        float3 gravelNormalDetail =
            gravelNormalTexture.sample(materialSampler, ground * 2.2).rgb * 2.0 - 1.0;
        normal = normalize(normal + float3(
            gravelNormalDetail.x,
            0.0,
            gravelNormalDetail.y) * 0.28 * bank);
        float3 grassNormal =
            grassNormalTexture.sample(materialSampler, ground * 0.075).rgb *
                2.0 - 1.0;
        float3 rockNormal =
            rockNormalTexture.sample(materialSampler, ground * 0.055).rgb *
                2.0 - 1.0;
        float3 detailNormal = mix(grassNormal, rockNormal, saturate(rock));
        normal = normalize(normal + float3(
            detailNormal.x * 0.55,
            0.0,
            detailNormal.y * 0.55) * materialDetailFade);

        // Relief is split by distance: fine gullies only matter nearby, while
        // distant ridges need their large forms so the slopes stop reading as
        // fine brushed stripes.
        float reliefFade = 1.0 - smoothstep(350.0, 1400.0, distanceToCamera);
        if (reliefFade > 0.01) {
            const float reliefStep = 1.6;
            float relief0 = fbm(ground * 0.042 + float2(7.2, 1.3));
            float reliefX = fbm((ground + float2(reliefStep, 0.0)) * 0.042 + float2(7.2, 1.3));
            float reliefZ = fbm((ground + float2(0.0, reliefStep)) * 0.042 + float2(7.2, 1.3));
            normal = normalize(normal + float3(
                (relief0 - reliefX) * 2.2,
                0.0,
                (relief0 - reliefZ) * 2.2) * reliefFade);
        }
        float broadFade = 1.0 - smoothstep(1600.0, 4200.0, distanceToCamera);
        if (broadFade > 0.01) {
            const float broadStep = 12.0;
            float broad0 = fbm(ground * 0.0065 + float2(31.7, 9.1));
            float broadX = fbm((ground + float2(broadStep, 0.0)) * 0.0065 + float2(31.7, 9.1));
            float broadZ = fbm((ground + float2(0.0, broadStep)) * 0.0065 + float2(31.7, 9.1));
            normal = normalize(normal + float3(
                (broad0 - broadX) * 3.4,
                0.0,
                (broad0 - broadZ) * 3.4) * broadFade);
        }
        color = mix(vegetation, stone, saturate(rock));

        float snow = smoothstep(1060.0, 1220.0, in.worldPosition.y) *
                     smoothstep(0.35, 0.72, normal.y);
        color = mix(color, float3(0.76, 0.80, 0.82), snow);

        float diffuse = saturate(dot(normal, sunDirection));
        diffuse *= cloudShadowVisibility(
            in.worldPosition.xz,
            uniforms.settings.z,
            uniforms.skySettings.z);
        float3 ambient = skyAmbient(normal, sunDirection, daylight, cloudCover);
        float4 lightClip =
            uniforms.lightViewProjection * float4(in.worldPosition, 1.0);
        float3 lightNdc = lightClip.xyz / lightClip.w;
        float2 shadowUv = float2(
            lightNdc.x * 0.5 + 0.5,
            0.5 - lightNdc.y * 0.5);
        float shadowVisibility = 1.0;
        if (all(shadowUv >= 0.0) && all(shadowUv <= 1.0) &&
            lightNdc.z >= 0.0 && lightNdc.z <= 1.0) {
            constexpr sampler shadowSampler(
                coord::normalized,
                address::clamp_to_edge,
                filter::linear,
                compare_func::less_equal);
            float texel = uniforms.shadowSettings.x;
            float depthBias =
                uniforms.shadowSettings.y * (1.0 + (1.0 - normal.y) * 2.0);
            float reference = lightNdc.z - depthBias;
            float visibleSamples = 0.0;
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    float2 offset = float2(x, y) * texel;
                    visibleSamples += shadowMap.sample_compare(
                        shadowSampler,
                        shadowUv + offset,
                        reference);
                }
            }
            shadowVisibility = visibleSamples / 9.0;
        }
        float directVisibility = mix(0.12, 1.0, shadowVisibility);
        color *= ambient +
                 sunRadiance(sunDirection, cloudCover) * diffuse *
                     directVisibility;
        float sheen = pow(saturate(dot(normal, sunDirection)), 48.0) * rock * 0.10;
        color += float3(0.85, 0.78, 0.62) * sheen;
        float3 terrainView =
            normalize(uniforms.cameraPosition.xyz - in.worldPosition);
        float3 wetHalf = normalize(terrainView + sunDirection);
        float wetHighlight = pow(
            saturate(dot(normal, wetHalf)),
            72.0) * wetness * 0.28;
        color += float3(0.62, 0.70, 0.68) * wetHighlight;
    }

    color = aerialPerspective(
        color,
        in.worldPosition,
        uniforms.cameraPosition.xyz,
        sunDirection,
        daylight,
        cloudCover);
    return float4(max(color, 0.0), 1.0);
}
)METAL";

}  // namespace natureview::platform
