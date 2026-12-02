#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform float uTime;
uniform vec2 uResolution;
uniform float uShieldActive;
uniform int uExplosionCount;
uniform vec4 uExplosions[4]; // xy = screen pixel pos, z = intensity (0..1), w = radius
uniform int dynLightCount;
uniform vec4 dynLights[16];      // xy = screen pixel position, z = radius (px), w = intensity
uniform vec3 dynLightColors[16]; // RGB color (0..1+)
uniform float uLightningFlash;   // 0.0..1.0 distant lightning boost

out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));

    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbmMist(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += amp * valueNoise(p);
        p = rot * p * 2.03 + vec2(11.4, 7.9);
        amp *= 0.5;
    }
    return v;
}

float radialLight(vec2 pixelPos, vec2 lightPos, float radius) {
    if (radius <= 0.001) return 0.0;
    float d = length(pixelPos - lightPos);
    float falloff = clamp(1.0 - d / radius, 0.0, 1.0);
    return falloff * falloff;
}

void main() {
    vec4 texel = texture(texture0, fragTexCoord);
    vec2 screenUV = vec2(fragTexCoord.x, 1.0 - fragTexCoord.y);
    vec2 pixelPos = screenUV * uResolution;

    // 1. Cinematic RE4 color grading: cool teal-slate shadows + gritty contrast + warm highlights
    float luma = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
    vec3 coolShadowTint = vec3(0.72, 0.80, 0.88);
    vec3 warmHighTint = vec3(1.06, 0.98, 0.90);
    vec3 graded = mix(texel.rgb * coolShadowTint, texel.rgb * warmHighTint, smoothstep(0.18, 0.78, luma));
    graded = mix(graded, vec3(luma), 0.14);
    graded = pow(max(graded, vec3(0.0)), vec3(1.05));

    // 2. Dynamic warm lantern light pools at House windows & Wall lanterns
    float flickerA = 0.92 + 0.08 * sin(uTime * 7.3 + 0.4);
    float flickerB = 0.94 + 0.06 * sin(uTime * 5.9 + 2.1);

    float warmLight = 0.0;
    warmLight += 0.50 * flickerA * radialLight(pixelPos, vec2(52.0, 220.0), 220.0);
    warmLight += 0.45 * flickerB * radialLight(pixelPos, vec2(52.0, 390.0), 210.0);
    warmLight += 0.48 * flickerA * radialLight(pixelPos, vec2(52.0, 560.0), 220.0);
    warmLight += 0.62 * flickerB * radialLight(pixelPos, vec2(240.0, 145.0), 235.0);
    warmLight += 0.62 * flickerA * radialLight(pixelPos, vec2(240.0, 635.0), 235.0);

    vec3 litColor = graded + texel.rgb * vec3(1.08, 0.72, 0.34) * warmLight * 0.68;

    // 3. Active Defender cyan barrier energy light
    if (uShieldActive > 0.5) {
        vec2 wallClosest = vec2(240.0, clamp(pixelPos.y, 115.0, 665.0));
        float shieldGlow = radialLight(pixelPos, wallClosest, 210.0);
        float shieldPulse = 0.85 + 0.15 * sin(uTime * 6.0);
        litColor += vec3(0.16, 0.68, 0.96) * shieldGlow * 0.52 * shieldPulse;
    }

    // 4. Dynamic bright orange/yellow explosion flashes
    for (int i = 0; i < 4; ++i) {
        if (i >= uExplosionCount) break;
        vec4 expData = uExplosions[i];
        float flash = expData.z * radialLight(pixelPos, expData.xy, expData.w);
        litColor += vec3(1.20, 0.68, 0.22) * flash * 0.88;
    }

    // 4b. Dynamic projectile & combat lighting (Eggplant, Cucumber, Archer, Grenades, Explosions)
    vec3 dynLightAccum = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        if (i >= dynLightCount) break;
        vec4 light = dynLights[i];
        float intensity = max(light.w, 0.0);
        if (light.z > 0.001 && intensity > 0.0) {
            float atten = radialLight(pixelPos, light.xy, light.z) * intensity;
            dynLightAccum += max(dynLightColors[i], vec3(0.0)) * atten;
        }
    }
    litColor += dynLightAccum * (texel.rgb * 0.65 + vec3(0.35));

    // 4c. Distant lightning flash cool moonlight exposure boost
    float lightning = clamp(uLightningFlash, 0.0, 1.0);
    if (lightning > 0.001) {
        litColor += (texel.rgb * vec3(0.45, 0.58, 0.78) + vec3(0.08, 0.12, 0.19)) * lightning * 0.55;
    }

    // 5. Smooth domain-warped animated drifting ground mist across the yard
    float lawnMask = smoothstep(82.0, 145.0, pixelPos.y) * smoothstep(180.0, 340.0, pixelPos.x);
    vec2 mistUV = pixelPos * vec2(0.0042, 0.0068);
    vec2 warp = vec2(fbmMist(mistUV + vec2(uTime * 0.03, 0.0)), fbmMist(mistUV + vec2(4.2, -uTime * 0.025)));
    float mist = fbmMist(mistUV + warp * 0.75 + vec2(uTime * 0.048, -uTime * 0.01));
    float mistAlpha = smoothstep(0.42, 0.84, mist) * 0.25 * lawnMask;
    vec3 mistColor = vec3(0.20, 0.27, 0.29) + vec3(0.14, 0.20, 0.28) * lightning * 0.60;
    litColor = mix(litColor, mistColor, mistAlpha);

    // 6. Soft cinematic film vignette + subtle grain
    vec2 centered = screenUV - vec2(0.5);
    float distFromCenter = length(centered * vec2(1.04, 1.16));
    float vignette = 1.0 - smoothstep(0.35, 0.88, distFromCenter) * 0.58;
    litColor *= vignette;

    float grain = (hash21(pixelPos + fract(uTime * 17.3) * 100.0) - 0.5) * 0.025;
    litColor += vec3(grain);

    finalColor = vec4(clamp(litColor, 0.0, 1.0), texel.a) * fragColor;
}
