#ifndef SUMMER_CLOUDS_HLSLI
#define SUMMER_CLOUDS_HLSLI

Texture3D<float4> SummerCloudDensity : register(t8);
SamplerState SummerCloudSampler : register(s4);

struct CloudVolume
{
    float3 center;
    float3 radius;
    int shape;
};

// These distant clouds share one wind direction. The red density channel
// contains the tall anvil cloud, green the rising towers, and blue smaller puffs.
// Alpha stores periodic cellular noise shared by the daylight clouds.
static const CloudVolume cloudVolumes[] =
{
    { float3(-2.6, 4.4, -3.5), float3(1.52, 0.79, 1.39), 2 },
    { float3( 3.6, 4.5,  2.4), float3(1.76, 0.95, 1.44), 2 },
    { float3(-3.1, 2.9, -6.0), float3(1.30, 0.67, 1.14), 2 },
    { float3( 0.7, 3.4, -8.1), float3(3.35, 3.13, 2.12), 0 },
    { float3(-8.2, 3.2,  1.6), float3(2.30, 2.58, 3.17), 1 },
    { float3(-8.8, 2.4, -3.6), float3(0.96, 0.68, 1.48), 2 },
    { float3( 8.5, 2.8, -1.1), float3(2.06, 2.10, 2.78), 1 },
    { float3(-3.5, 2.5,  9.1), float3(3.12, 1.63, 1.91), 2 },
    { float3( 3.6, 2.7, 10.4), float3(3.03, 1.75, 2.13), 1 }
};

// Close cumulus, taller mid-distance towers, and lower clouds along the horizon.
static const int daylightVolumeCount = 20;
static const CloudVolume daylightVolumes[daylightVolumeCount] =
{
    { float3(-2.8, 3.5, -4.6), float3(1.95, 1.10, 1.66), 2 },
    { float3( 3.5, 3.4,  3.4), float3(1.88, 1.21, 1.66), 2 },
    { float3(-4.3, 3.0, -6.6), float3(1.59, 0.91, 1.58), 2 },
    { float3( 0.6, 3.6,-10.0), float3(3.32, 2.93, 2.45), 0 },
    { float3(-8.8, 3.1,  2.7), float3(2.19, 2.23, 3.05), 1 },
    { float3(-9.9, 2.2, -5.5), float3(1.95, 0.83, 1.83), 2 },
    { float3( 8.9, 2.9, -1.6), float3(2.23, 2.10, 2.88), 1 },
    { float3(-4.3, 2.3, 10.2), float3(3.47, 1.38, 2.14), 2 },
    { float3( 4.6, 3.0, 11.8), float3(3.08, 2.32, 2.50), 1 },
    { float3( -4.4, 1.8, -15.2), float3(3.17, 1.24, 2.60), 2 },
    { float3(  7.2, 2.3, -19.0), float3(4.82, 1.93, 2.70), 1 },
    { float3(-17.2, 1.7,  -4.6), float3(3.37, 1.41, 3.82), 2 },
    { float3(-15.0, 1.9,   8.8), float3(3.52, 1.27, 4.50), 2 },
    { float3( 17.8, 1.7,   6.1), float3(3.12, 1.22, 4.11), 2 },
    { float3( 14.0, 1.6, -11.8), float3(3.46, 1.18, 3.44), 2 },
    { float3( -9.6, 2.1,  19.4), float3(5.37, 1.56, 3.72), 1 },
    { float3(  8.0, 1.8,  24.5), float3(5.11, 1.24, 3.55), 2 },
    { float3( -2.7, 3.7,   5.6), float3(2.38, 1.42, 2.66), 2 },
    { float3(  1.2, 3.6,  -6.3), float3(1.83, 0.96, 2.08), 2 },
    { float3( -4.1, 3.3,  -4.1), float3(1.69, 1.03, 1.59), 1 }
};

float3 inCloudSpace(float3 direction)
{
    return float3(
        direction.x * SkyCloudWind.x - direction.z * SkyCloudWind.y,
        direction.y,
        direction.x * SkyCloudWind.y + direction.z * SkyCloudWind.x);
}

float cloudDensity(float3 uv, int shape)
{
    return SummerCloudDensity.SampleLevel(SummerCloudSampler, uv, 0)[shape];
}

float cloudDetail(float3 uv, float3 offset, float density)
{
    // The noise volume repeats at its outer texel centers.
    const float3 detailUV = (0.5 + 79.0 * frac(uv * 2.25 + offset)) / 80.0;
    const float detail = SummerCloudDensity.SampleLevel(SummerCloudSampler, detailUV, 0).a;
    const float edge = smoothstep(0.005, 0.16, density) * (1.0 - smoothstep(0.42, 0.91, density));
    return saturate(density + (detail - 0.60) * 0.89 * edge);
}

float4 summerClouds(float3 direction, float3 observer, bool reflection)
{
    float4 cloud = 0.0;
    // On a fair-weather day, the convective clouds thin out around sunset.
    const float convection = smoothstep(-0.15, 0.11, SkySun.y);
    const float day = photographicDaylight();
    const int volumeCount = direction.y > 0.03 && SkyCloudWind.z > 0.0 && convection > 0.0
        ? (day > 0.0 && direction.y < 0.36 ? 17 : 9) : 0;

    float3 ray = inCloudSpace(direction);
    const float parallax = lerp(0.0075 * (1.0 - smoothstep(0.0, 0.45, SkyCycle.x)), 0.0012, day);
    float3 origin = inCloudSpace(observer * parallax);
    float3 inverseRay = (step(0.0, ray) * 2.0 - 1.0) / max(0.0001, abs(ray));
    float3 light = inCloudSpace(SkySun.y >= -0.025 ? SkySun.xyz : SkyMoon.xyz);
    const float solarVisibility = visibleSolarFeatures();
    float silver = pow(saturate(dot(direction, SkySun.xyz)), 8.0) * SkySun.w * solarVisibility;
    const float backlit = pow(saturate(dot(direction, SkySun.xyz)), 24.0) * SkySummerLighting.z * solarVisibility;
    float3 shade = lerp(float3(0.030, 0.043, 0.075), float3(0.43, 0.52, 0.65), SkyCycle.x);
    float3 lit = lerp(float3(0.09, 0.12, 0.18), float3(1.02, 1.01, 0.98), SkyCycle.x);
    shade = lerp(shade, float3(0.55, 0.65, 0.78), SkySummerLighting.w);
    lit = lerp(lit, float3(1.00, 0.58, 0.34), SkyCycle.y * 0.72);
    const float cloudOpacityScale = lerp(0.48, 1.0, SkyCycle.x) * convection * convection;

    [loop]
    for (int i = 0; i < volumeCount; ++i)
    {
        const CloudVolume photo = daylightVolumes[i];
        const CloudVolume original = cloudVolumes[min(i, 8)];
        const bool distant = i >= 9;
        const float3 center = distant ? photo.center : lerp(original.center, photo.center, day);
        const float3 radius = distant ? photo.radius
            : lerp(original.radius * lerp(1.0, 0.72, SkySummerLighting.w), photo.radius, day);
        const int shape = distant ? photo.shape : original.shape;
        float3 centerFromObserver = center - origin;
        float distanceFade = 1.0;
        if (SkyWeatherMotion.y > 0.5)
        {
            const float3 drift = float3(SkyWeatherWind.z, 0.0, SkyWeatherWind.w);
            centerFromObserver.xz += inCloudSpace(drift).xz * 0.0015;
            // Recycle the distant field outside the visible range as the wind travels.
            centerFromObserver.xz -= 76.0 * floor(centerFromObserver.xz / 76.0 + 0.5);
            distanceFade = 1.0 - smoothstep(27.0, 37.0, length(centerFromObserver.xz));
        }
        float3 a = (centerFromObserver - radius) * inverseRay;
        float3 b = (centerFromObserver + radius) * inverseRay;
        float3 near = min(a, b), far = max(a, b);
        float entry = max(0.0, max(near.x, max(near.y, near.z)));
        float exit = min(far.x, min(far.y, far.z));
        [branch]
        if (exit <= entry || distanceFade <= 0.0) continue;

        const int steps = reflection ? 7 : (day > 0.0 && !distant ? 28 : 18);
        float stepLength = (exit - entry) / steps;
        float3 worldToVolume = 0.5 / radius;
        float3 uv = (ray * (entry + 0.5 * stepLength) - centerFromObserver) * worldToVolume + 0.5;
        float3 delta = ray * worldToVolume * stepLength;
        float3 lightStep = light * worldToVolume * 0.52;
        const float3 detailOffset = float3(0.37, 0.59, 0.27) * i + float3(SkyCycle.z * 0.0003, 0, 0);
        const float aerialPerspective = smoothstep(6.5, 24.0, entry) * day;
        const float detailStrength = day * lerp(1.0, 0.32, aerialPerspective) * (reflection ? 0.34 : 1.0);
        const float horizonCloudFade = 1.0 - smoothstep(0.27, 0.36, direction.y);
        const float opacityScale = cloudOpacityScale * distanceFade * (distant ? day * horizonCloudFade : 1.0);
        [loop]
        for (int j = 0; j < steps; ++j)
        {
            float density = cloudDensity(uv, shape);
            [branch]
            if (density > 0.004)
            {
                if (detailStrength > 0.0) density = lerp(density, cloudDetail(uv, detailOffset, density), detailStrength);
                // Nearby density along the light ray estimates self-shadowing inside the cloud.
                const float3 towardSun = uv + lightStep;
                float towardLight = cloudDensity(towardSun, shape);
                [branch]
                if (detailStrength > 0.45 && towardLight > 0.02)
                    towardLight = lerp(towardLight, cloudDetail(towardSun, detailOffset, towardLight), detailStrength * 0.85);
                if (!reflection)
                    towardLight += cloudDensity(uv + 2.7 * lightStep, shape) * 0.60;
                float visibility = exp2(-towardLight * (reflection ? 2.5 : 2.0));
                float top = smoothstep(0.27, 0.87, uv.y);
                float brightness = saturate(visibility * 0.87 + top * 0.26 + silver * (0.25 - 0.18 * density));
                float3 color = lerp(shade, lit, brightness);
                // 薄く、光源側が開いている雲の縁にだけ逆光を足す。
                const float edge = smoothstep(0.20, 0.85, visibility) * (1.0 - smoothstep(0.18, 0.75, density));
                color += float3(0.19, 0.18, 0.16) * backlit * edge;
                [branch]
                if (day > 0.0)
                {
                    const float fromBase = smoothstep(0.12, 0.69, uv.y);
                    const float opticalDepth = towardLight + 0.16 * density;
                    const float direct = exp2(-3.5 * opticalDepth);
                    const float bounced = exp2(-1.42 * opticalDepth);
                    const float exposed = saturate(direct * lerp(0.66, 0.91, fromBase) + 0.20 * bounced);
                    const float3 shadow = lerp(float3(0.44, 0.49, 0.55), float3(0.62, 0.67, 0.73), fromBase);
                    float3 daylightColor = lerp(shadow, float3(1.05, 1.045, 1.035), exposed);
                    daylightColor += float3(0.14, 0.13, 0.115) * backlit * edge;
                    daylightColor = lerp(daylightColor, float3(0.70, 0.80, 0.92), aerialPerspective * 0.36);
                    color = lerp(color, daylightColor, day);
                }
                float opacity = 1.0 - exp2(-lerp(2.85, 3.35, day) * density * stepLength * opacityScale);
                float contribution = (1.0 - cloud.a) * opacity;
                cloud.rgb += color * contribution;
                cloud.a += contribution;
                if (cloud.a > 0.992) break;
            }
            uv += delta;
        }
        if (cloud.a > 0.992) break;
    }
    return cloud;
}


float cumulusNoise(float3 coordinate)
{
    const float3 uv = (0.5 + 79.0 * frac(coordinate)) / 80.0;
    return SummerCloudDensity.SampleLevel(SummerCloudSampler, uv, 0).a;
}

// Map persistent cloud development to the existing 3-D density channels.
 // Young clouds are puffs, then towers, and only the strongest mature cell can
 // gradually form an anvil. Samples for lighting use the exact same density.
float cumulusBody(float3 uv, int shape, float4 life, bool persistent)
{
    const float4 density = SummerCloudDensity.SampleLevel(SummerCloudSampler, uv, 0);
    if (!persistent) return density[shape];
    const float tower = shape == 2 ? 0.0 : smoothstep(0.20, 0.68, life.w);
    const float anvil = shape == 0 ? smoothstep(0.73, 0.98, life.w) : 0.0;
    const float body = lerp(lerp(density.b, density.g, tower), density.r, anvil);
    return max(0.0, body - (1.0 - life.z) * 0.16) * life.z;
}

float3 persistentCloudRadius(CloudVolume setup, float4 life)
{
    return setup.radius * float3(life.x, life.y, life.x);
}

// Integrate the same persistent bodies from twilight through day to night.
// The nearest intersected volumes are composited first.
float cumulusDensity(float3 uv, int shape, float4 life, bool persistent, float3 seed, bool detail, out float billows)
{
    const float body = cumulusBody(uv, shape, life, persistent);
    billows = 0.5;
    if (detail && body > 0.007)
    {
        const float coarse = cumulusNoise(uv * 1.24 + seed);
        billows = smoothstep(0.34, 0.93, coarse);
        const float erosion = cumulusNoise(uv * 3.08 + seed * 1.42);
        const float edge = 1.0 - smoothstep(0.36, 0.88, body);
        const float sculpted = body + ((coarse - 0.63) * 0.46 + (erosion - 0.65) * 0.24) * edge
            * (persistent ? life.z : 1.0);
        return max(0.0, sculpted) * lerp(0.76, 1.16, billows);
    }
    return body;
}

float fairCumulusWeight()
{
    // Rural weather always uses one geometry path. Photographic daylight may
    // change the sky palette, but never replaces or spawns the cloud bodies.
    if (SkyWeatherMotion.y > 0.5) return 1.0;
    return smoothstep(0.50, 0.96, photographicDaylight())
        * (1.0 - smoothstep(0.31, 0.80, SkyWeather.x));
}

float4 fairWeatherCumulus(float3 direction, float3 observer, bool reflection)
{
    if (direction.y < 0.031 || SkyCloudWind.z < 0.5) return 0.0;
    const float3 ray = inCloudSpace(direction);
    const float3 inverseRay = (2.0 * step(0.0, ray) - 1.0) / max(abs(ray), 0.0001);
    const bool persistent = SkyWeatherMotion.y > 0.5;
    const float2 travel = persistent ? SkyCloudTracks.xy * 0.00145
        : SkyCycle.z * float2(0.00155, 0.00049);
    const float3 origin = inCloudSpace(observer * 0.00153 - float3(travel.x, 0.0, travel.y));
    const float sunMix = smoothstep(-0.12, 0.06, SkySun.y);
    const float3 solarOrLunar = normalize(lerp(SkyMoon.xyz, SkySun.xyz, sunMix) + float3(0.00001, 0.0, 0.0));
    const float3 light = inCloudSpace(persistent ? solarOrLunar : SkySun.xyz);
    const float silver = pow(saturate(dot(ray, light)), 18.0) * visibleSolarFeatures();

    const int maxOverlaps = 5;
    float2 crossings[maxOverlaps];
    float3 centers[maxOverlaps];
    int volumes[maxOverlaps];
    int count = 0;
    [loop]
    for (int i = 0; i < daylightVolumeCount; ++i)
    {
        const CloudVolume setup = daylightVolumes[i];
        const float4 life = persistent ? SkyCloudCells[i] : float4(1.0, 1.0, 1.0, 1.0);
        if (persistent && life.z <= 0.008) continue;
        const float3 radius = persistentCloudRadius(setup, life);
        float3 center = setup.center - origin;
        // Keep the condensation base of every cloud fixed while its top grows.
        center.y += radius.y - setup.radius.y;
        center.xz -= 76.0 * floor(center.xz / 76.0 + 0.5);
        const float3 a = (center - radius) * inverseRay;
        const float3 b = (center + radius) * inverseRay;
        const float3 near = min(a, b), far = max(a, b);
        const float entry = max(0.0, max(near.x, max(near.y, near.z)));
        const float exit = min(far.x, min(far.y, far.z));
        if (exit <= entry || entry > 35.0) continue;
        if (count == maxOverlaps && entry >= crossings[maxOverlaps - 1].x) continue;
        int slot = min(count, maxOverlaps - 1);
        [loop]
        while (slot > 0)
        {
            if (entry >= crossings[slot - 1].x) break;
            crossings[slot] = crossings[slot - 1];
            centers[slot] = centers[slot - 1];
            volumes[slot] = volumes[slot - 1];
            --slot;
        }
        crossings[slot] = float2(entry, exit);
        centers[slot] = center;
        volumes[slot] = i;
        count = min(maxOverlaps, count + 1);
    }

    float4 layer = 0.0;
    int first = 0;
    [loop]
    while (first < count)
    {
        // Integrate overlapping shapes on the same ray intervals. The crossing
        // of two bounding boxes must not reorder the shading of a whole cloud.
        const float entry = crossings[first].x;
        float exit = crossings[first].y;
        int end = first + 1;
        [loop]
        while (end < count)
        {
            if (crossings[end].x >= exit) break;
            exit = max(exit, crossings[end].y);
            ++end;
        }
        const float span = exit - entry;
        const int steps = reflection ? clamp(int(2.8 * span), 9, 23) : clamp(int(8.1 * span), 27, 69);
        const float stepLength = span / steps;
        [loop]
        for (int stepIndex = 0; stepIndex < steps; ++stepIndex)
        {
            const float distance = entry + (stepIndex + 0.5) * stepLength;
            const float3 samplePosition = ray * distance;
            const float aerial = smoothstep(6.0, 32.0, distance);
            float totalDensity = 0.0;
            float3 weightedLight = 0.0;
            [loop]
            for (int k = first; k < end; ++k)
            {
                const float2 crossing = crossings[k];
                if (distance < crossing.x || distance >= crossing.y) continue;
                const int id = volumes[k];
                const CloudVolume setup = daylightVolumes[id];
                const float4 life = persistent ? SkyCloudCells[id] : float4(1.0, 1.0, 1.0, 1.0);
                const float3 volumeScale = 0.5 / persistentCloudRadius(setup, life);
                const float3 lightStep = light * volumeScale;
                const float3 seed = float3(0.31, 0.53, 0.79) * (id + 1);
                const float3 uv = (samplePosition - centers[k]) * volumeScale + 0.5;
                float billows;
                const float density = cumulusDensity(uv, setup.shape, life, persistent, seed, !reflection && aerial < 0.88, billows);
                if (density < 0.008) continue;
                float opticalDepth = density * 0.23 + 0.49 * cumulusBody(uv + lightStep * 0.28, setup.shape, life, persistent)
                    + 0.72 * cumulusBody(uv + lightStep * 0.78, setup.shape, life, persistent);
                if (!reflection)
                    opticalDepth += 0.76 * cumulusBody(uv + lightStep * 1.63, setup.shape, life, persistent);

                const float direct = exp2(-opticalDepth * lerp(3.08, 2.32, billows));
                const float multiple = exp2(-opticalDepth * 0.74);
                const float skyFill = lerp(0.75, 1.10, smoothstep(0.17, 0.75, uv.y));
                const float3 ambient = float3(0.225, 0.262, 0.319) * skyFill * (0.72 + 0.49 * multiple);
                const float edge = (1.0 - density) * silver * direct * 0.18;
                float3 color = ambient + float3(0.93, 0.906, 0.889) * (0.84 * direct + edge);
                if (persistent)
                {
                    const float daylight = SkyCycle.x;
                    const float throughClouds = 1.0 - 0.67 * SkyWeather.x;
                    const float3 ambientNight = float3(0.0030, 0.0047, 0.0085) * skyFill;
                    const float3 daylightAmbient = ambient * lerp(1.0, 0.72, SkyWeather.x);
                    const float3 solarTint = lerp(lerp(float3(1.0, 0.39, 0.19), float3(1.0, 0.64, 0.39), SkySolarAtmosphere.x), float3(0.93, 0.906, 0.889),
                        smoothstep(0.01, 0.38, SkySun.y));
                    const float solar = SkySun.w * throughClouds;
                    const float lunar = SkyMoon.w * (1.0 - sunMix) * 0.075;
                    color = lerp(ambientNight, daylightAmbient, daylight)
                        + solarTint * solar * (0.84 * direct + edge)
                        + float3(0.25, 0.42, 0.68) * lunar * direct;
                    color += float3(0.15, 0.18, 0.25) * SkyWeather.w;
                    const float3 aerialTint = lerp(float3(0.006, 0.011, 0.023), float3(0.52, 0.62, 0.73), daylight);
                    color = lerp(color, aerialTint, aerial * 0.37);
                }
                else color = lerp(color, float3(0.52, 0.62, 0.73), aerial * 0.37);
                const float densityAtDistance = density * (1.0 - smoothstep(29.0, 35.0, crossing.x))
                    * (persistent ? smoothstep(0.031, 0.075, direction.y) : 1.0);
                totalDensity += densityAtDistance;
                weightedLight += color * densityAtDistance;
            }
            const float opacity = 1.0 - exp(-totalDensity * stepLength * 2.9);
            const float contribution = (1.0 - layer.a) * opacity;
            layer.rgb += weightedLight * (contribution / max(totalDensity, 0.0001));
            layer.a += contribution;
            if (layer.a > 0.994) break;
        }
        if (layer.a > 0.994) break;
        first = end;
    }
    return layer;
}

#endif
