#include "renderer.hpp"
#include "textures.hpp"
#include "font.hpp"
#include "../core/items.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace aetheria {

// ---------------------------------------------------------------------------
// Camera
// ---------------------------------------------------------------------------
Vec3 CameraView::forward() const {
    float cp = std::cos(pitch), sp = std::sin(pitch);
    return normalize(Vec3{-std::sin(yaw) * cp, sp, -std::cos(yaw) * cp});
}
Vec3 CameraView::right() const {
    return normalize(Vec3{std::cos(yaw), 0.0f, -std::sin(yaw)});
}
Vec3 CameraView::up() const {
    return normalize(cross(right(), forward()));
}

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------
static const char* kWorldVS = R"GLSL(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec3 aLight;
layout(location=3) in vec3 aTint;
uniform mat4 uViewProj;
out vec2 vUV; out vec3 vLight; out vec3 vWorld; out vec3 vTint;
void main() {
    vUV = aUV; vLight = aLight; vWorld = aPos; vTint = aTint;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)GLSL";

static const char* kWorldFS = R"GLSL(#version 300 es
precision mediump float;
in vec2 vUV; in vec3 vLight; in vec3 vWorld; in vec3 vTint;
uniform sampler2D uAtlas;
uniform vec3 uCamPos; uniform vec3 uFogColor;
uniform float uFogStart, uFogEnd, uDay, uTime;
uniform vec3 uDayAmbient, uNightTint;
uniform int uMode;
out vec4 o;
void main() {
    if (uMode >= 2) {
        // LOD lointain : couleur procédurale unie, éclairage simplifié et brume.
        float skyL = clamp(vLight.y, 0.0, 1.0);
        vec3 skyColL = mix(uNightTint, uDayAmbient, uDay) * (skyL * skyL * 0.72 + skyL * 0.28);
        vec3 lightL = skyColL + vec3(0.045, 0.05, 0.075);
        vec3 colL = vTint * lightL * vLight.x;
        float distL = distance(vWorld, uCamPos);
        float fogL = clamp((distL - uFogStart) / max(1.0, uFogEnd - uFogStart), 0.0, 1.0);
        fogL = fogL * fogL * (3.0 - 2.0 * fogL);
        colL = mix(colL, uFogColor, fogL);
        o = vec4(colL, (uMode == 3) ? 0.93 : 1.0);
        return;
    }
    vec4 tex = texture(uAtlas, vUV);
    if (uMode == 0 && tex.a < 0.35) discard;
    float sky = clamp(vLight.y, 0.0, 1.0);
    float blk = clamp(vLight.z, 0.0, 1.0);
    float shade = vLight.x;
    vec3 skyCol = mix(uNightTint, uDayAmbient, uDay) * (sky * sky * 0.72 + sky * 0.28);
    vec3 blkCol = vec3(1.0, 0.76, 0.44) * (blk * 1.5) * (blk * 0.45 + 0.55);
    vec3 light = max(skyCol, blkCol) + vec3(0.045, 0.05, 0.075);
    // Teinte procédurale par biome (herbe, feuillage, eau) + éclairage.
    vec3 col = tex.rgb * vTint * light * shade;
    if (uMode == 1) {
        float w = sin(vWorld.x * 1.2 + uTime * 1.6) * sin(vWorld.z * 1.05 - uTime * 1.25);
        float w2 = sin(vWorld.x * 0.37 - uTime * 0.55 + vWorld.z * 0.43);
        col += vec3(0.045, 0.085, 0.095) * w + vec3(0.015, 0.03, 0.04) * w2;
        // Reflets lunaires et brillance bioluminescente de la Sève la nuit.
        float sparkle = pow(max(0.0, w * 0.65 + w2 * 0.35), 7.0);
        vec3 glint = mix(vec3(0.85, 0.95, 1.0), vec3(0.22, 0.82, 0.92), clamp(1.0 - uDay * 1.35, 0.0, 1.0));
        col += glint * sparkle * mix(0.22, 0.42, 1.0 - uDay);
        // Reflet du ciel (Fresnel simplifié) pour un rendu plus réaliste.
        vec3 V = normalize(uCamPos - vWorld);
        float fres = pow(1.0 - clamp(V.y, 0.0, 1.0), 3.0);
        vec3 skyRefl = mix(vec3(0.20, 0.26, 0.44), vec3(0.62, 0.78, 0.95), uDay);
        col = mix(col, skyRefl, fres * 0.42);
    }
    float dist = distance(vWorld, uCamPos);
    float fog = clamp((dist - uFogStart) / max(1.0, uFogEnd - uFogStart), 0.0, 1.0);
    fog = fog * fog * (3.0 - 2.0 * fog);
    col = mix(col, uFogColor, fog);
    float alpha = (uMode == 1) ? clamp(0.80 * tex.a + 0.12, 0.0, 0.92) : 1.0;
    o = vec4(col, alpha);
}
)GLSL";

static const char* kSkyVS = R"GLSL(#version 300 es
layout(location=0) in vec2 aPos;
out vec2 vPos;
void main() { vPos = aPos; gl_Position = vec4(aPos, 0.999, 1.0); }
)GLSL";

static const char* kSkyFS = R"GLSL(#version 300 es
precision mediump float;
in vec2 vPos;
uniform vec3 uFwd, uRight, uUp, uSunDir;
uniform float uTanHalf, uAspect, uDay, uTime, uUnderwater;
uniform vec3 uZenithDay, uHorizonDay, uZenithNight, uHorizonNight, uFogColor;
out vec4 o;
float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}
void main() {
    vec3 dir = normalize(uFwd + uRight * vPos.x * uTanHalf * uAspect + uUp * vPos.y * uTanHalf);
    float h = dir.y;
    vec3 zen = mix(uZenithNight, uZenithDay, uDay);
    vec3 hor = mix(uHorizonNight, uHorizonDay, uDay);
    float sunHeight = uSunDir.y;
    float night = 1.0 - smoothstep(0.0, 0.35, uDay);
    float sunset = (1.0 - smoothstep(0.0, 0.40, abs(sunHeight))) * smoothstep(-0.32, 0.06, sunHeight);
    vec2 dh = normalize(dir.xz + vec2(1e-5));
    vec2 sh = normalize(uSunDir.xz + vec2(1e-5));
    float towardSun = pow(max(dot(dh, sh), 0.0), 3.0);
    float awaySun = 1.0 - max(dot(dh, sh), 0.0);
    // Crépuscule : oranger côté soleil, mauve côté opposé.
    hor = mix(hor, vec3(1.02, 0.52, 0.24), sunset * (0.20 + 0.70 * towardSun));
    hor = mix(hor, vec3(0.42, 0.28, 0.52), sunset * 0.28 * awaySun);
    zen = mix(zen, vec3(0.20, 0.17, 0.42), sunset * 0.30);
    float t = pow(clamp(h, 0.0, 1.0), 0.52);
    vec3 col = mix(hor, zen, t);
    // Voile laiteux près de l'horizon et brume nocturne bleutée.
    col += vec3(0.16, 0.22, 0.36) * night * exp(-max(h, 0.0) * 7.0) * 0.55;
    col += vec3(0.95, 0.42, 0.20) * sunset * exp(-max(h, 0.0) * 5.0) * (0.12 + 0.25 * towardSun);
    if (h < 0.0) col = mix(hor, uFogColor * 0.55, clamp(-h * 4.0, 0.0, 1.0));

    // Voie lactée : bande diagonale poussiéreuse, très discrète.
    if (night > 0.01 && h > 0.0) {
        float mwAxis = dot(dir, normalize(vec3(0.52, 0.34, 0.78)));
        float mwBand = exp(-mwAxis * mwAxis * 16.0);
        float mwNoise = 0.55 + 0.45 * sin(dir.x * 10.0 + sin(dir.z * 8.0) * 1.8 + dir.y * 7.0);
        float mwDust = smoothstep(0.35, 0.9, mwNoise);
        col += mix(vec3(0.24, 0.32, 0.58), vec3(0.55, 0.45, 0.66), 0.35) * mwBand * mwDust * night * smoothstep(0.02, 0.28, h) * 0.30;
    }

    // Étoiles : deux couches, scintillement et légères nuances de couleur.
    if (night > 0.01 && h > -0.04) {
        float horizonFade = smoothstep(-0.04, 0.18, h);
        vec3 sp = dir * 150.0;
        vec3 cell = floor(sp);
        vec3 f = fract(sp) - 0.5;
        float hs = hash13(cell);
        float bright = smoothstep(0.972, 1.0, hs);
        float star = smoothstep(0.44, 0.04, length(f)) * bright;
        float tw = 0.68 + 0.32 * sin(uTime * 2.1 + hs * 90.0);
        vec3 starCol = mix(vec3(0.78, 0.88, 1.0), vec3(1.0, 0.88, 0.70), fract(hs * 41.7));
        col += starCol * star * tw * night * horizonFade * 1.55;
        vec3 sp2 = dir * 310.0;
        vec3 cell2 = floor(sp2);
        vec3 f2 = fract(sp2) - 0.5;
        float hs2 = hash13(cell2 + 17.0);
        float star2 = smoothstep(0.43, 0.05, length(f2)) * smoothstep(0.994, 1.0, hs2);
        float tw2 = 0.6 + 0.4 * sin(uTime * 3.3 + hs2 * 140.0);
        col += vec3(0.86, 0.93, 1.0) * star2 * tw2 * night * horizonFade * 1.1;
    }

    // Aurores boréales : rideaux verts, turquoise et violets animés.
    if (night > 0.02 && h > 0.02) {
        vec2 az = normalize(dir.xz + vec2(1e-5));
        float curtain = 0.0;
        for (int i = 0; i < 3; ++i) {
            float fi = float(i);
            float band = sin(az.x * 2.5 + az.y * 1.5 + fi * 2.1 + uTime * (0.028 + fi * 0.009));
            band += 0.55 * sin(az.y * 4.1 - fi * 2.3 - uTime * (0.045 + fi * 0.006));
            band = smoothstep(0.42, 1.15, band);
            float hf = smoothstep(0.03, 0.20, h) * (1.0 - smoothstep(0.42, 0.80, h));
            float rays = 0.55 + 0.45 * sin(az.x * 62.0 + az.y * 47.0 + uTime * 0.7 + fi * 3.1);
            curtain += band * hf * rays * (0.62 - fi * 0.14);
        }
        vec3 auroraCol = mix(vec3(0.16, 0.95, 0.62), vec3(0.32, 0.58, 1.0), smoothstep(0.12, 0.50, h));
        auroraCol = mix(auroraCol, vec3(0.72, 0.37, 0.96), smoothstep(0.42, 0.80, h) * 0.65);
        col += auroraCol * curtain * night * 0.95;
    }

    // Étoile filante furtive (une toutes les ~7 s, jamais deux au même endroit).
    if (night > 0.08) {
        float period = 7.0;
        float bucket = floor(uTime / period);
        float ph = fract(uTime / period);
        if (ph < 0.09) {
            float k = hash13(vec3(bucket, 3.17, 7.71));
            float az = k * 6.2831853;
            float el = 0.52 + 0.34 * fract(k * 17.3);
            vec3 p0 = vec3(cos(az) * cos(el), sin(el), sin(az) * cos(el));
            vec3 tanv = normalize(cross(p0, vec3(0.0, 1.0, 0.0)));
            vec3 bitv = cross(p0, tanv);
            vec2 q = vec2(dot(dir - p0, tanv), dot(dir - p0, bitv));
            float u = clamp(ph / 0.09, 0.0, 1.0);
            vec2 head = vec2(mix(-0.24, 0.24, u), mix(0.14, -0.12, u));
            vec2 tail = head - vec2(0.17, -0.09);
            vec2 ab = head - tail;
            float tt = clamp(dot(q - tail, ab) / max(dot(ab, ab), 1e-5), 0.0, 1.0);
            float dd = length(q - (tail + ab * tt));
            float streak = smoothstep(0.012, 0.001, dd) * (0.30 + 0.70 * tt) * sin(u * 3.14159);
            col += vec3(0.86, 0.95, 1.0) * streak * night * 2.4;
        }
    }

    // Soleil : disque, couronne et halo chaleureux.
    float sd = max(dot(dir, uSunDir), 0.0);
    float sunVis = smoothstep(-0.12, 0.02, sunHeight);
    col += vec3(1.0, 0.80, 0.50) * (smoothstep(0.99955, 0.99985, sd) * 2.3 + pow(sd, 240.0) * 0.55 + pow(sd, 16.0) * 0.18) * sunVis;
    col += vec3(1.0, 0.48, 0.22) * pow(sd, 5.0) * sunset * 0.32;

    // Lune : disque lumineux, cratères stylisés et large halo argenté.
    float md = max(dot(dir, -uSunDir), 0.0);
    float moonVis = 1.0 - smoothstep(-0.06, 0.22, sunHeight);
    float moonDisc = smoothstep(0.99958, 0.99986, md);
    float crater = sin(dir.x * 900.0 + 1.3) * sin(dir.y * 820.0 - 0.7) + 0.5 * sin(dir.z * 760.0 + 2.1);
    float moonTex = 0.88 + 0.12 * smoothstep(-0.4, 0.6, crater);
    col += vec3(0.78, 0.88, 1.0) * (moonDisc * 2.05 * moonTex + pow(md, 260.0) * 0.72 + pow(md, 34.0) * 0.26 + pow(md, 7.0) * 0.075) * moonVis;

    // Montagnes lointaines : deux chaînes en silhouette, brume bleutée et neiges éternelles.
    {
        vec2 az = normalize(dir.xz + vec2(1e-5));
        float n1 = 0.5 + 0.5 * sin(az.x * 4.1 + az.y * 2.3 + 1.2);
        float n2 = 0.5 + 0.5 * sin(az.x * 9.7 - az.y * 6.3 + 4.1 + n1 * 1.8);
        float n3 = 0.5 + 0.5 * sin(az.y * 15.0 + az.x * 11.0 + 0.5);
        float crestFar = 0.52 * n1 + 0.32 * n2 + 0.16 * n3;
        float ridgeFar = 0.010 + 0.118 * pow(crestFar, 1.45);
        float n4 = 0.5 + 0.5 * sin(az.x * 6.3 + az.y * 4.7 + 2.7);
        float n5 = 0.5 + 0.5 * sin(az.x * 14.0 + az.y * 10.0 + 1.8 + n4 * 1.5);
        float n6 = 0.5 + 0.5 * sin(az.y * 19.0 - az.x * 15.0 + 3.3);
        float crestNear = 0.55 * n4 + 0.30 * n5 + 0.15 * n6;
        float ridgeNear = 0.003 + 0.078 * pow(crestNear, 1.35);
        if (h < ridgeFar && h > -0.08) {
            vec3 farCol = mix(vec3(0.13, 0.19, 0.34), vec3(0.50, 0.62, 0.78), uDay);
            farCol = mix(farCol, vec3(0.78, 0.46, 0.36), sunset * 0.55);
            float snowLine = ridgeFar - 0.020;
            float snow = smoothstep(0.060, 0.100, ridgeFar) * smoothstep(snowLine - 0.012, snowLine + 0.008, h);
            farCol = mix(farCol, mix(vec3(0.36, 0.46, 0.66), vec3(0.93, 0.96, 1.0), uDay), snow * 0.78);
            farCol = mix(farCol, hor, 0.18 * (1.0 - smoothstep(0.02, 0.12, ridgeFar - h)));
            col = mix(col, farCol, smoothstep(0.0, 0.016, ridgeFar - h) * 0.94);
        }
        if (h < ridgeNear && h > -0.08) {
            vec3 nearCol = mix(vec3(0.07, 0.11, 0.22), vec3(0.28, 0.42, 0.56), uDay);
            nearCol = mix(nearCol, vec3(0.52, 0.31, 0.32), sunset * 0.50);
            col = mix(col, nearCol, smoothstep(0.0, 0.010, ridgeNear - h) * 0.96);
        }
    }

    // Nuages stylisés : plus contrastés au crépuscule et éclairés par la lune la nuit.
    if (h > 0.03) {
        vec2 cuv = dir.xz / (h + 0.20) * 1.25 + vec2(uTime * 0.005, 0.0);
        float c = sin(cuv.x * 3.1) * sin(cuv.y * 2.3 + 1.3) + sin((cuv.x + cuv.y) * 1.7) * 0.6;
        c += 0.35 * sin(cuv.x * 5.7 + 0.6) * sin(cuv.y * 4.3 - 1.1);
        float cloud = smoothstep(0.68, 1.12, c) * smoothstep(0.055, 0.26, h) * 0.40;
        float cloudShade = smoothstep(0.65, 1.35, c);
        vec3 cloudCol = mix(vec3(0.17, 0.23, 0.40), vec3(1.0, 0.97, 0.93), uDay);
        cloudCol = mix(cloudCol, vec3(0.42, 0.52, 0.82), night * 0.55 * cloudShade);
        cloudCol = mix(cloudCol, vec3(1.0, 0.58, 0.38), sunset * 0.55 * (0.3 + 0.7 * towardSun));
        col = mix(col, cloudCol, cloud);
    }
    col = mix(col, uFogColor, uUnderwater * 0.85);
    col = col / (1.0 + col * 0.20);
    o = vec4(col, 1.0);
}
)GLSL";

static const char* kCubeVS = R"GLSL(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
uniform mat4 uMVP, uModel;
uniform mat3 uNormalMat;
out vec3 vN; out vec3 vWorld;
void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz; vN = uNormalMat * aNormal;
    gl_Position = uMVP * w;
}
)GLSL";

static const char* kCubeFS = R"GLSL(#version 300 es
precision mediump float;
in vec3 vN; in vec3 vWorld;
uniform vec4 uColor;
uniform vec3 uCamPos, uFogColor;
uniform float uFogStart, uFogEnd, uDaylight;
out vec4 o;
void main() {
    vec3 n = normalize(vN);
    float diff = max(dot(n, normalize(vec3(0.45, 0.82, 0.35))), 0.0);
    float shade = 0.55 + 0.33 * diff + 0.12 * n.y + 0.10 * (1.0 - abs(n.y));
    vec3 light = mix(vec3(0.34, 0.38, 0.52), vec3(1.0, 0.97, 0.9), uDaylight);
    vec3 col = uColor.rgb * light * shade;
    float dist = distance(vWorld, uCamPos);
    float fog = clamp((dist - uFogStart) / max(1.0, uFogEnd - uFogStart), 0.0, 1.0);
    col = mix(col, uFogColor, fog * fog);
    o = vec4(col, uColor.a);
}
)GLSL";

static const char* kLineVS = R"GLSL(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aColor;
uniform mat4 uMVP;
out vec4 vColor;
void main() { vColor = aColor; gl_Position = uMVP * vec4(aPos, 1.0); }
)GLSL";

static const char* kLineFS = R"GLSL(#version 300 es
precision mediump float;
in vec4 vColor; out vec4 o;
void main() { o = vColor; }
)GLSL";

static const char* kParticleVS = R"GLSL(#version 300 es
precision highp float;
uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform float uTime, uDay, uPixelScale;
out vec3 vColor;
out float vAlpha;
float h11(float n) { return fract(sin(n * 127.1 + 311.7) * 43758.5453); }
void main() {
    float id = float(gl_VertexID) + 1.0;
    float a = h11(id), b = h11(id * 2.13 + 5.0), c = h11(id * 3.71 + 11.0), d = h11(id * 5.31 + 23.0);
    vec3 p;
    p.x = uCamPos.x + (a - 0.5) * 34.0 + sin(uTime * (0.25 + 0.35 * d) + b * 31.0) * 2.4;
    p.z = uCamPos.z + (b - 0.5) * 34.0 + cos(uTime * (0.22 + 0.30 * c) + a * 27.0) * 2.4;
    p.y = uCamPos.y + (c - 0.55) * 14.0 + sin(uTime * (0.7 + 0.6 * d) + c * 19.0) * 1.1;
    vec4 clip = uViewProj * vec4(p, 1.0);
    gl_Position = clip;
    float dist = distance(p, uCamPos);
    float fade = smoothstep(2.0, 6.0, dist) * (1.0 - smoothstep(14.0, 19.0, dist));
    float night = 1.0 - smoothstep(0.08, 0.55, uDay);
    float pulse = 0.5 + 0.5 * sin(uTime * (1.4 + 2.2 * a) + b * 43.0);
    vec3 firefly = mix(vec3(0.45, 1.0, 0.62), vec3(0.55, 0.88, 1.0), step(0.58, d));
    vec3 pollen = mix(vec3(1.0, 0.86, 0.52), vec3(1.0, 0.72, 0.38), d);
    vColor = mix(pollen, firefly, night) * mix(0.85, 1.25, pulse);
    vAlpha = fade * mix(0.16, 0.95, night) * mix(0.75, 1.0, pulse);
    gl_PointSize = clamp((mix(26.0, 58.0, night) * (0.8 + 0.5 * pulse)) / max(dist, 1.0), 1.5, 10.0) * uPixelScale;
    if (clip.w <= 0.05) gl_PointSize = 0.0;
}
)GLSL";

static const char* kParticleFS = R"GLSL(#version 300 es
precision mediump float;
in vec3 vColor;
in float vAlpha;
out vec4 o;
void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 > 1.0) discard;
    float glow = exp(-r2 * 3.6);
    float core = smoothstep(0.32, 0.0, r2);
    o = vec4(vColor * (0.70 + 0.9 * core), vAlpha * glow);
}
)GLSL";

static const char* kUiVS = R"GLSL(#version 300 es
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aColor;
uniform vec2 uScreen;
out vec2 vUV; out vec4 vColor;
void main() {
    vec2 ndc = aPos / uScreen * 2.0 - 1.0;
    ndc.y = -ndc.y;
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV; vColor = aColor;
}
)GLSL";

static const char* kUiFS = R"GLSL(#version 300 es
precision mediump float;
uniform sampler2D uTex;
in vec2 vUV; in vec4 vColor; out vec4 o;
void main() { o = texture(uTex, vUV) * vColor; }
)GLSL";

// ---------------------------------------------------------------------------
// Utilitaires
// ---------------------------------------------------------------------------
static inline uint32_t colR(uint32_t c) { return c & 0xFF; }
static inline uint32_t colG(uint32_t c) { return (c >> 8) & 0xFF; }
static inline uint32_t colB(uint32_t c) { return (c >> 16) & 0xFF; }
static inline uint32_t colA(uint32_t c) { return (c >> 24) & 0xFF; }
static inline uint32_t packF(float r, float g, float b, float a = 1.0f) {
    return uint32_t(clampf(r, 0, 1) * 255) | (uint32_t(clampf(g, 0, 1) * 255) << 8) | (uint32_t(clampf(b, 0, 1) * 255) << 16) | (uint32_t(clampf(a, 0, 1) * 255) << 24);
}
static inline uint32_t mixColor(uint32_t a, uint32_t b, float t) {
    t = clampf(t, 0, 1);
    auto m = [&](uint32_t x, uint32_t y) { return uint32_t(float(x) * (1 - t) + float(y) * t); };
    return m(colR(a), colR(b)) | (m(colG(a), colG(b)) << 8) | (m(colB(a), colB(b)) << 16) | (m(colA(a), colA(b)) << 24);
}

static std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = uint8_t(s[i]);
        uint32_t cp = '?'; size_t n = 1;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (uint8_t(s[i + 1]) & 0x3F); n = 2; }
        else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((uint8_t(s[i + 1]) & 0x3F) << 6) | (uint8_t(s[i + 2]) & 0x3F); n = 3; }
        else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((uint8_t(s[i + 1]) & 0x3F) << 12) | ((uint8_t(s[i + 2]) & 0x3F) << 6) | (uint8_t(s[i + 3]) & 0x3F); n = 4; }
        out.push_back(cp);
        i += n;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Renderer
// ---------------------------------------------------------------------------
Renderer::Renderer() {}
Renderer::~Renderer() {}

GLuint Renderer::compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024]; glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[GL] shader compile error: %s\n", log);
        glDeleteShader(s); return 0;
    }
    return s;
}

GLuint Renderer::link(const char* vs, const char* fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024]; glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[GL] program link error: %s\n", log);
        glDeleteProgram(p); return 0;
    }
    return p;
}

static GLuint makeTexture(const TextureData& data) {
    GLuint t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, data.w, data.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

bool Renderer::init() {
    worldProg_ = link(kWorldVS, kWorldFS);
    skyProg_ = link(kSkyVS, kSkyFS);
    cubeProg_ = link(kCubeVS, kCubeFS);
    lineProg_ = link(kLineVS, kLineFS);
    uiProg_ = link(kUiVS, kUiFS);
    particleProg_ = link(kParticleVS, kParticleFS);
    if (!worldProg_ || !skyProg_ || !cubeProg_ || !lineProg_ || !uiProg_ || !particleProg_) return false;

    wu_.viewProj = glGetUniformLocation(worldProg_, "uViewProj");
    wu_.camPos = glGetUniformLocation(worldProg_, "uCamPos");
    wu_.atlas = glGetUniformLocation(worldProg_, "uAtlas");
    wu_.day = glGetUniformLocation(worldProg_, "uDay");
    wu_.fogColor = glGetUniformLocation(worldProg_, "uFogColor");
    wu_.fogStart = glGetUniformLocation(worldProg_, "uFogStart");
    wu_.fogEnd = glGetUniformLocation(worldProg_, "uFogEnd");
    wu_.time = glGetUniformLocation(worldProg_, "uTime");
    wu_.mode = glGetUniformLocation(worldProg_, "uMode");
    wu_.dayAmbient = glGetUniformLocation(worldProg_, "uDayAmbient");
    wu_.nightTint = glGetUniformLocation(worldProg_, "uNightTint");

    su_.fwd = glGetUniformLocation(skyProg_, "uFwd"); su_.right = glGetUniformLocation(skyProg_, "uRight"); su_.up = glGetUniformLocation(skyProg_, "uUp");
    su_.tanHalf = glGetUniformLocation(skyProg_, "uTanHalf"); su_.aspect = glGetUniformLocation(skyProg_, "uAspect");
    su_.sunDir = glGetUniformLocation(skyProg_, "uSunDir"); su_.day = glGetUniformLocation(skyProg_, "uDay"); su_.time = glGetUniformLocation(skyProg_, "uTime");
    su_.zenithDay = glGetUniformLocation(skyProg_, "uZenithDay"); su_.horizonDay = glGetUniformLocation(skyProg_, "uHorizonDay");
    su_.zenithNight = glGetUniformLocation(skyProg_, "uZenithNight"); su_.horizonNight = glGetUniformLocation(skyProg_, "uHorizonNight");
    su_.fog = glGetUniformLocation(skyProg_, "uFogColor"); su_.underwater = glGetUniformLocation(skyProg_, "uUnderwater");

    cu_.mvp = glGetUniformLocation(cubeProg_, "uMVP"); cu_.model = glGetUniformLocation(cubeProg_, "uModel");
    cu_.color = glGetUniformLocation(cubeProg_, "uColor"); cu_.normalMat = glGetUniformLocation(cubeProg_, "uNormalMat");
    cu_.camPos = glGetUniformLocation(cubeProg_, "uCamPos"); cu_.fogColor = glGetUniformLocation(cubeProg_, "uFogColor");
    cu_.fogStart = glGetUniformLocation(cubeProg_, "uFogStart"); cu_.fogEnd = glGetUniformLocation(cubeProg_, "uFogEnd");
    cu_.daylight = glGetUniformLocation(cubeProg_, "uDaylight");
    lu_.mvp = glGetUniformLocation(lineProg_, "uMVP");
    uu_.screen = glGetUniformLocation(uiProg_, "uScreen"); uu_.tex = glGetUniformLocation(uiProg_, "uTex");
    pu_.viewProj = glGetUniformLocation(particleProg_, "uViewProj");
    pu_.camPos = glGetUniformLocation(particleProg_, "uCamPos");
    pu_.time = glGetUniformLocation(particleProg_, "uTime");
    pu_.day = glGetUniformLocation(particleProg_, "uDay");
    pu_.pixelScale = glGetUniformLocation(particleProg_, "uPixelScale");

    TextureData terrain, items, font;
    buildTerrainAtlas(terrain);
    buildItemAtlas(items);
    buildFontAtlas(font);
    // Couleur moyenne de chaque tuile (LOD lointain) : moyenne des pixels opaques.
    for (int t = 0; t < 64; ++t) {
        double sr = 0, sg = 0, sb = 0; int n = 0;
        int tx = (t & 7) * TILE_PX, ty = ((t >> 3) & 7) * TILE_PX;
        for (int y = 0; y < TILE_PX; ++y) for (int x = 0; x < TILE_PX; ++x) {
            const uint8_t* px = &terrain.rgba[((ty + y) * terrain.w + tx + x) * 4];
            if (px[3] < 96) continue;
            sr += px[0]; sg += px[1]; sb += px[2]; ++n;
        }
        if (n > 0) tileAvg_[t] = Vec3{float(sr / n / 255.0), float(sg / n / 255.0), float(sb / n / 255.0)};
        else tileAvg_[t] = Vec3{0.5f, 0.5f, 0.5f};
    }
    atlasTex_ = makeTexture(terrain);
    itemTex_ = makeTexture(items);
    fontTex_ = makeTexture(font);
    {
        TextureData white; white.resize(1, 1);
        white.rgba = {255, 255, 255, 255};
        whiteTex_ = makeTexture(white);
    }
    buildCubeAndLineBuffers();
    return true;
}

void Renderer::shutdown() {
    if (worldProg_) glDeleteProgram(worldProg_);
    if (skyProg_) glDeleteProgram(skyProg_);
    if (cubeProg_) glDeleteProgram(cubeProg_);
    if (lineProg_) glDeleteProgram(lineProg_);
    if (uiProg_) glDeleteProgram(uiProg_);
    if (particleProg_) glDeleteProgram(particleProg_);
    worldProg_ = skyProg_ = cubeProg_ = lineProg_ = uiProg_ = particleProg_ = 0;
}

void Renderer::buildCubeAndLineBuffers() {
    // Triangle plein écran pour le ciel
    const float tri[] = {-1, -1, 3, -1, -1, 3};
    glGenVertexArrays(1, &skyVao_); glGenBuffers(1, &skyVbo_);
    glBindVertexArray(skyVao_); glBindBuffer(GL_ARRAY_BUFFER, skyVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);

    // Cube unité [0,1]^3 avec normales par face
    struct CV { float x, y, z, nx, ny, nz; };
    std::vector<CV> cv;
    auto face = [&](float nx, float ny, float nz, float a[3], float b[3], float c[3], float d[3]) {
        const float* q[4] = {a, b, c, d};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i : idx) cv.push_back({q[i][0], q[i][1], q[i][2], nx, ny, nz});
    };
    float p000[3] = {0, 0, 0}, p100[3] = {1, 0, 0}, p010[3] = {0, 1, 0}, p110[3] = {1, 1, 0};
    float p001[3] = {0, 0, 1}, p101[3] = {1, 0, 1}, p011[3] = {0, 1, 1}, p111[3] = {1, 1, 1};
    face(1, 0, 0, p100, p101, p111, p110);
    face(-1, 0, 0, p000, p010, p011, p001);
    face(0, 1, 0, p010, p110, p111, p011);
    face(0, -1, 0, p000, p001, p101, p100);
    face(0, 0, 1, p001, p011, p111, p101);
    face(0, 0, -1, p000, p100, p110, p010);
    glGenVertexArrays(1, &cubeVao_); glGenBuffers(1, &cubeVbo_);
    glBindVertexArray(cubeVao_); glBindBuffer(GL_ARRAY_BUFFER, cubeVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(cv.size() * sizeof(CV)), cv.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CV), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CV), (void*)(3 * sizeof(float)));

    glGenVertexArrays(1, &lineVao_); glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_); glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void*)(3 * sizeof(float)));

    glGenVertexArrays(1, &uiVao_); glGenBuffers(1, &uiVbo_);
    glBindVertexArray(uiVao_); glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UiVert), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UiVert), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UiVert), (void*)(4 * sizeof(float)));
    glGenVertexArrays(1, &particleVao_);
    glBindVertexArray(0);
}

// Sommet GPU compact (24 octets au lieu de 44) : position float, UV 16 bits normalisés,
// éclairage et teinte en octets normalisés. La copie CPU du maillage est libérée après envoi.
struct GpuVertex {
    float x, y, z;
    uint16_t u, v;
    uint8_t shade, sky, blk;
    uint8_t r, g, b;
    uint8_t pad;
};
static_assert(sizeof(GpuVertex) == 24, "GpuVertex doit rester compact (24 octets)");

static inline uint8_t toU8(float f) {
    return uint8_t(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f);
}
static inline uint16_t toU16(float f) {
    return uint16_t(std::clamp(f, 0.0f, 1.0f) * 65535.0f + 0.5f);
}

void Renderer::uploadMesh(GpuMesh& mesh, const std::vector<Vertex>& verts) {
    if (!mesh.vao) {
        glGenVertexArrays(1, &mesh.vao); glGenBuffers(1, &mesh.vbo);
        glBindVertexArray(mesh.vao); glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(GpuVertex), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GpuVertex), (void*)16);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GpuVertex), (void*)19);
    } else {
        glBindVertexArray(mesh.vao); glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    }
    static std::vector<GpuVertex> packed;
    packed.resize(verts.size());
    for (size_t i = 0; i < verts.size(); ++i) {
        const Vertex& src = verts[i];
        GpuVertex& d = packed[i];
        d.x = src.x; d.y = src.y; d.z = src.z;
        d.u = toU16(src.u); d.v = toU16(src.v);
        d.shade = toU8(src.shade); d.sky = toU8(src.sky); d.blk = toU8(src.blk);
        d.r = toU8(src.r); d.g = toU8(src.g); d.b = toU8(src.b);
        d.pad = 0;
    }
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(packed.size() * sizeof(GpuVertex)), packed.empty() ? nullptr : packed.data(), GL_STATIC_DRAW);
    packed.clear(); packed.shrink_to_fit();
    mesh.count = int(verts.size());
    mesh.built = true;
}

void Renderer::skyColors(const ViewState& v, Vec3& zenith, Vec3& horizon, Vec3& sunDir, float& day) const {
    float ang = (v.timeOfDay - 0.25f) * 2.0f * PI;
    sunDir = normalize(Vec3{std::cos(ang) * 0.92f, std::sin(ang), 0.36f});
    day = v.dayFactor;
    zenith = {0.13f, 0.38f, 0.80f}; horizon = {0.72f, 0.86f, 0.95f};
}

void Renderer::drawSky(const ViewState& v) {
    Vec3 zen, hor, sunDir; float day;
    skyColors(v, zen, hor, sunDir, day);
    glUseProgram(skyProg_);
    Vec3 f = v.cam.forward(), r = v.cam.right(), u = v.cam.up();
    float tanHalf = std::tan(v.cam.fovDeg * DEG * 0.5f);
    glUniform3f(su_.fwd, f.x, f.y, f.z); glUniform3f(su_.right, r.x, r.y, r.z); glUniform3f(su_.up, u.x, u.y, u.z);
    glUniform1f(su_.tanHalf, tanHalf); glUniform1f(su_.aspect, v.cam.aspect);
    glUniform3f(su_.sunDir, sunDir.x, sunDir.y, sunDir.z);
    glUniform1f(su_.day, day); glUniform1f(su_.time, v.domeTime);
    glUniform3f(su_.zenithDay, zen.x, zen.y, zen.z); glUniform3f(su_.horizonDay, hor.x, hor.y, hor.z);
    glUniform3f(su_.zenithNight, 0.012f, 0.024f, 0.075f); glUniform3f(su_.horizonNight, 0.050f, 0.085f, 0.175f);
    glUniform3f(su_.fog, v.fogColor.x, v.fogColor.y, v.fogColor.z);
    glUniform1f(su_.underwater, v.underwater ? 1.0f : 0.0f);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Renderer::renderBackdrop(const ViewState& v) {
    if (!fbW_ || !fbH_) return;
    glViewport(0, 0, fbW_, fbH_);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    glClearColor(v.fogColor.x, v.fogColor.y, v.fogColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawSky(v);
    glDepthMask(GL_TRUE);
}

void Renderer::drawChunks(const ViewState& v, const Mat4& viewProj, bool water) {
    World& world = *v.world;
    glUseProgram(worldProg_);
    glUniformMatrix4fv(wu_.viewProj, 1, GL_FALSE, viewProj.m);
    Vec3 eye = v.cam.eye;
    glUniform3f(wu_.camPos, eye.x, eye.y, eye.z);
    glUniform1i(wu_.atlas, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, atlasTex_);
    Vec3 fog = v.underwater ? Vec3{0.05f, 0.24f, 0.36f} : v.fogColor;
    float fogStart = v.underwater ? 0.0f : v.fogStart;
    float fogEnd = v.underwater ? 22.0f : v.fogEnd;
    glUniform3f(wu_.fogColor, fog.x, fog.y, fog.z);
    glUniform1f(wu_.fogStart, fogStart); glUniform1f(wu_.fogEnd, fogEnd);
    glUniform1f(wu_.day, v.dayFactor);
    glUniform1f(wu_.time, v.domeTime);
    glUniform1i(wu_.mode, water ? 1 : 0);
    glUniform3f(wu_.dayAmbient, 1.0f, 0.96f, 0.88f);
    // Nuit lunaire bleutée mais lisible : on doit pouvoir explorer et admirer les reliefs.
    glUniform3f(wu_.nightTint, 0.27f, 0.34f, 0.58f);

    auto& map = water ? waterMeshes_ : solidMeshes_;
    Vec3 fwd = v.cam.forward();
    float cullR = std::max(v.fogEnd + 12.0f, float(v.nearRadiusChunks * CHUNK_W + 28));
    struct DrawItem { GpuMesh* mesh; float dist; };
    std::vector<DrawItem> items;
    for (auto& [key, ptr] : world.chunks()) {
        Chunk& c = *ptr;
        if (!c.meshBuilt) continue;
        auto& mesh = map[key];
        auto& verts = water ? c.waterMesh : c.solidMesh;
        if (!mesh.built || mesh.revision != c.meshRevision) {
            uploadMesh(mesh, verts);
            mesh.revision = c.meshRevision;
            // La copie CPU n'est plus nécessaire : le monde la reconstruit depuis les blocs si on édite.
            std::vector<Vertex>().swap(verts);
        }
        if (mesh.count == 0) continue;
        Vec3 center{c.cx * float(CHUNK_W) + 8.0f, 48.0f, c.cz * float(CHUNK_W) + 8.0f};
        Vec3 to = center - eye;
        float dist = length(to);
        if (dist - 28.0f > cullR) continue;
        if (dot(to, fwd) < -30.0f) continue;
        items.push_back({&mesh, dist});
    }
    // Tri : opaque de proche en loin (moins d'overdraw), eau de loin en proche (mélange correct).
    if (water) std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.dist > b.dist; });
    else std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.dist < b.dist; });
    for (auto& it : items) {
        glBindVertexArray(it.mesh->vao);
        glDrawArrays(GL_TRIANGLES, 0, it.mesh->count);
    }
}

// ---------------------------------------------------------------------------
// LOD lointain : une cellule par chunk (16×16 blocs), construite à partir des
// hauteurs/climats de terrainAt. Rendu par-dessus la zone détaillée jusqu'à
// farRadiusChunks, avec falaises et eau simplifiée. Reconstruit quand le joueur
// change de chunk (les colonnes sont déjà en cache).
// ---------------------------------------------------------------------------
static inline Vec3 vmul(const Vec3& a, const Vec3& b) { return Vec3{a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline float lodHash01(int x, int z, uint32_t salt) {
    return float(hash32(uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u ^ salt) & 1023u) / 1023.0f;
}

void Renderer::rebuildFarTerrain(const ViewState& v) {
    if (!v.world) return;
    World& world = *v.world;
    int ccx = floorDiv(int(std::floor(v.cam.eye.x)), CHUNK_W);
    int ccz = floorDiv(int(std::floor(v.cam.eye.z)), CHUNK_W);
    int nearR = std::clamp(v.nearRadiusChunks, 0, MAX_RENDER_DIST);
    int farR = std::clamp(v.farRadiusChunks, nearR, 20);
    uint64_t key = (uint64_t(uint32_t(ccx)) << 44) ^ (uint64_t(uint32_t(ccz)) << 12) ^ (uint64_t(nearR) << 4) ^ uint64_t(farR);
    if (farBuilt_ && key == farKey_) return;
    farBuilt_ = true; farKey_ = key;
    farSolidCpu_.clear(); farWaterCpu_.clear();
    if (farR > nearR) {
        // Cellules fines de 8×8 blocs, alignées sur les chunks : 2 cellules par chunk.
        const int HALF = 2; // blocs par demi-chunk
        const int fR = farR * HALF;
        const int S = 2 * fR + 1;
        auto fi = [&](int fx, int fz) { return (fz + fR) * S + (fx + fR); };
        std::vector<TerrainColumn> cols(S * S);
        const int bx0 = ccx * CHUNK_W, bz0 = ccz * CHUNK_W;
        for (int fz = -fR; fz <= fR; ++fz) for (int fx = -fR; fx <= fR; ++fx) {
            int wx = bx0 + fx * 8 + 4, wz = bz0 + fz * 8 + 4;
            cols[fi(fx, fz)] = world.terrainAt(wx, wz);
        }
        // Zone couverte par les chunks détaillés (en cellules fines).
        const int nb = nearR * HALF;
        auto inNear = [&](int fx, int fz) { return fx >= -nb && fx <= nb + 1 && fz >= -nb && fz <= nb + 1; };
        auto tintFor = [](const TerrainColumn& tc, uint8_t tile) -> Vec3 {
            BiomeColors bc = biomeColorsFor(tc.biome);
            if (tile == TILE_GRASS_TOP || tile == TILE_MOSS_TOP || tile == TILE_MOSS_CARPET) return bc.grass;
            if (tile == TILE_LEAVES) return bc.foliage;
            if (tile == TILE_WATER || tile == TILE_ICE) return bc.water;
            return Vec3{1.0f, 1.0f, 1.0f};
        };
        auto pushV = [](std::vector<Vertex>& out, float x, float y, float z, float shade, float sky, const Vec3& c) {
            Vertex vert;
            vert.x = x; vert.y = y; vert.z = z; vert.u = 0.5f; vert.v = 0.5f;
            vert.shade = shade; vert.sky = sky; vert.blk = 0.0f;
            vert.r = c.x; vert.g = c.y; vert.b = c.z;
            out.push_back(vert);
        };
        const int dx4[4] = {1, -1, 0, 0};
        const int dz4[4] = {0, 0, 1, -1};
        const float sideShade[4] = {0.84f, 0.76f, 0.90f, 0.72f};
        const Vec3 waterAvg = tileAvg_[TILE_WATER];
        auto hAt = [&](int fx, int fz) -> int {
            if (fx < -fR || fx > fR || fz < -fR || fz > fR) return -1000;
            return std::clamp(cols[fi(fx, fz)].height, 4, WORLD_H - 6);
        };
        for (int fz = -fR; fz <= fR; ++fz) for (int fx = -fR; fx <= fR; ++fx) {
            if (inNear(fx, fz)) continue;
            const TerrainColumn& tc = cols[fi(fx, fz)];
            int h = std::clamp(tc.height, 4, WORLD_H - 6);
            float x0 = float(bx0 + fx * 8), z0 = float(bz0 + fz * 8);
            float x1 = x0 + 8.0f, z1 = z0 + 8.0f;
            float y = float(h);
            float var = 0.98f + 0.04f * lodHash01(ccx * 2 + fx, ccz * 2 + fz, 0x10D5u);
            // Dessus coloré selon la tuile de surface et la teinte du biome.
            // Les cellules immergées ne dessinent pas de fond : la nappe d'eau LOD reste propre.
            const bool dry = h >= SEA_LEVEL;
            Vec3 top = vmul(tileAvg_[tc.topTile & 63], tintFor(tc, tc.topTile)) * var;
            if (dry) {
                std::vector<Vertex>& out = farSolidCpu_;
                pushV(out, x0, y, z0, 1.0f, 1.0f, top);
                pushV(out, x0, y, z1, 1.0f, 1.0f, top);
                pushV(out, x1, y, z1, 1.0f, 1.0f, top);
                pushV(out, x0, y, z0, 1.0f, 1.0f, top);
                pushV(out, x1, y, z1, 1.0f, 1.0f, top);
                pushV(out, x1, y, z0, 1.0f, 1.0f, top);
            }
            // Falaises verticales vers les voisins plus bas (silhouette fermée).
            Vec3 sideCol = vmul(tileAvg_[tc.sideTile & 63], tintFor(tc, tc.sideTile)) * (0.92f + 0.08f * var);
            for (int d = 0; dry && d < 4; ++d) {
                int nx = fx + dx4[d], nz = fz + dz4[d];
                int nh = hAt(nx, nz);
                if (nh < 0 || nh >= h) continue;
                float yb = float(nh);
                std::vector<Vertex>& out = farSolidCpu_;
                auto quad = [&](float ax, float az, float bx, float bz, float cx2, float cz2, float dx, float dz) {
                    pushV(out, ax, yb, az, sideShade[d], 1.0f, sideCol);
                    pushV(out, bx, yb, bz, sideShade[d], 1.0f, sideCol);
                    pushV(out, cx2, y, cz2, sideShade[d], 1.0f, sideCol);
                    pushV(out, ax, yb, az, sideShade[d], 1.0f, sideCol);
                    pushV(out, cx2, y, cz2, sideShade[d], 1.0f, sideCol);
                    pushV(out, dx, y, dz, sideShade[d], 1.0f, sideCol);
                };
                if (d == 0) quad(x1, z1, x1, z0, x1, z0, x1, z1);
                else if (d == 1) quad(x0, z0, x0, z1, x0, z1, x0, z0);
                else if (d == 2) quad(x0, z1, x1, z1, x1, z1, x0, z1);
                else quad(x1, z0, x0, z0, x0, z0, x1, z0);
            }
            // Eau : nappe simplifiée au niveau de la mer pour les cellules immergées.
            if (h < SEA_LEVEL) {
                float wy = float(SEA_LEVEL) + 0.82f;
                Vec3 wcol = vmul(waterAvg, tintFor(tc, TILE_WATER)) * (0.97f + 0.06f * var);
                std::vector<Vertex>& out = farWaterCpu_;
                pushV(out, x0, wy, z0, 1.0f, 1.0f, wcol);
                pushV(out, x0, wy, z1, 1.0f, 1.0f, wcol);
                pushV(out, x1, wy, z1, 1.0f, 1.0f, wcol);
                pushV(out, x0, wy, z0, 1.0f, 1.0f, wcol);
                pushV(out, x1, wy, z1, 1.0f, 1.0f, wcol);
                pushV(out, x1, wy, z0, 1.0f, 1.0f, wcol);
            }
        }
    }
    uploadMesh(farSolid_, farSolidCpu_);
    uploadMesh(farWater_, farWaterCpu_);
    std::vector<Vertex>().swap(farSolidCpu_);
    std::vector<Vertex>().swap(farWaterCpu_);
}

void Renderer::drawFarTerrain(const ViewState& v, const Mat4& viewProj, bool water) {
    GpuMesh& mesh = water ? farWater_ : farSolid_;
    if (!mesh.built || mesh.count == 0) return;
    glUseProgram(worldProg_);
    glUniformMatrix4fv(wu_.viewProj, 1, GL_FALSE, viewProj.m);
    Vec3 eye = v.cam.eye;
    glUniform3f(wu_.camPos, eye.x, eye.y, eye.z);
    Vec3 fog = v.underwater ? Vec3{0.05f, 0.24f, 0.36f} : v.fogColor;
    float fogStart = v.underwater ? 0.0f : v.fogStart;
    float fogEnd = v.underwater ? 22.0f : v.fogEnd;
    glUniform3f(wu_.fogColor, fog.x, fog.y, fog.z);
    glUniform1f(wu_.fogStart, fogStart); glUniform1f(wu_.fogEnd, fogEnd);
    glUniform1f(wu_.day, v.dayFactor);
    glUniform1f(wu_.time, v.domeTime);
    glUniform1i(wu_.mode, water ? 3 : 2);
    glUniform3f(wu_.dayAmbient, 1.0f, 0.96f, 0.88f);
    glUniform3f(wu_.nightTint, 0.27f, 0.34f, 0.58f);
    glBindVertexArray(mesh.vao);
    glDrawArrays(GL_TRIANGLES, 0, mesh.count);
}

void Renderer::emitCube(const Mat4& mvp, const Mat4& model, Vec3 localMin, Vec3 size, uint32_t color, float light, const Vec3& camPos, float fogStart, float fogEnd, const Vec3& fogColor, float alpha) {
    Mat4 m = model * translate(localMin) * scaleM(size);
    glUseProgram(cubeProg_);
    glUniformMatrix4fv(cu_.mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(cu_.model, 1, GL_FALSE, m.m);
    float nm[9] = {m.m[0], m.m[1], m.m[2], m.m[4], m.m[5], m.m[6], m.m[8], m.m[9], m.m[10]};
    glUniformMatrix3fv(cu_.normalMat, 1, GL_FALSE, nm);
    glUniform4f(cu_.color, colR(color) / 255.0f, colG(color) / 255.0f, colB(color) / 255.0f, alpha);
    glUniform3f(cu_.camPos, camPos.x, camPos.y, camPos.z);
    glUniform3f(cu_.fogColor, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(cu_.fogStart, fogStart); glUniform1f(cu_.fogEnd, fogEnd);
    glUniform1f(cu_.daylight, light);
    glBindVertexArray(cubeVao_);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

void Renderer::emitRotatedCube(const Mat4& mvp, const Mat4& parent, float ox, float oy, float oz, float sx, float sy, float sz, float rx, float ry, float rz, uint32_t color, const Vec3& camPos, float fogStart, float fogEnd, const Vec3& fogColor, float alpha) {
    Mat4 m = parent * translate({ox, oy, oz});
    if (ry != 0) m = m * rotateY(ry);
    if (rx != 0) m = m * rotateX(rx);
    if (rz != 0) m = m * rotateZ(rz);
    m = m * translate({-sx * 0.5f, -sy * 0.5f, -sz * 0.5f}) * scaleM({sx, sy, sz});
    glUseProgram(cubeProg_);
    glUniformMatrix4fv(cu_.mvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(cu_.model, 1, GL_FALSE, m.m);
    float nm[9] = {m.m[0], m.m[1], m.m[2], m.m[4], m.m[5], m.m[6], m.m[8], m.m[9], m.m[10]};
    glUniformMatrix3fv(cu_.normalMat, 1, GL_FALSE, nm);
    glUniform4f(cu_.color, colR(color) / 255.0f, colG(color) / 255.0f, colB(color) / 255.0f, alpha);
    glUniform3f(cu_.camPos, camPos.x, camPos.y, camPos.z);
    glUniform3f(cu_.fogColor, fogColor.x, fogColor.y, fogColor.z);
    glUniform1f(cu_.fogStart, fogStart); glUniform1f(cu_.fogEnd, fogEnd);
    glUniform1f(cu_.daylight, dLastCam_.x); // remplacé ci-dessous
    // daylight stocké dans dLastCam_.x (0..1) et fog dans dLastFog*
    glBindVertexArray(cubeVao_);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

void Renderer::line(const Vec3& a, const Vec3& b, uint32_t color) {
    LineVert va{a.x, a.y, a.z, colR(color) / 255.0f, colG(color) / 255.0f, colB(color) / 255.0f, colA(color) / 255.0f};
    LineVert vb{b.x, b.y, b.z, va.r, va.g, va.b, va.a};
    lines_.push_back(va); lines_.push_back(vb);
}

void Renderer::flushLines(const Mat4& mvp) {
    if (lines_.empty()) return;
    glUseProgram(lineProg_);
    glUniformMatrix4fv(lu_.mvp, 1, GL_FALSE, mvp.m);
    glBindVertexArray(lineVao_); glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(lines_.size() * sizeof(LineVert)), lines_.data(), GL_STREAM_DRAW);
    glLineWidth(1.5f);
    glDrawArrays(GL_LINES, 0, GLsizei(lines_.size()));
    lines_.clear();
}

void Renderer::drawEntities(const ViewState& v, const Mat4& viewProj) {
    Vec3 eye = v.cam.eye, fwd = v.cam.forward();
    float fogStart = v.fogStart, fogEnd = v.fogEnd;
    Vec3 fog = v.fogColor;
    bool fade = v.underwater;
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LEQUAL);
    // Les cubes opaques d'abord, puis les translucides (ailes) triés grossièrement
    auto beginEntity = [&](const EntityDraw& e, Mat4& parentOut) {
        float hover = (e.type == 1 || e.type == 3) ? 0.0f : 0.0f;
        (void)hover;
        parentOut = translate({e.feet.x, e.feet.y, e.feet.z}) * rotateY(e.yaw) * scaleM({e.scale, e.scale, e.scale});
    };
    auto flash = [&](uint32_t c, float hurt) { return hurt > 0.01f ? mixColor(c, packF(1.0f, 0.25f, 0.2f, 0.8f), hurt * 0.75f) : c; };
    for (const EntityDraw& e : v.entities) {
        Vec3 to = e.feet - eye;
        if (lengthSq(to) > (fogEnd + 8.0f) * (fogEnd + 8.0f)) continue;
        if (dot(to, fwd) < -6.0f) continue;
        Mat4 parent; beginEntity(e, parent);
        float light = fade ? 0.75f : v.dayFactor;
        dLastCam_.x = light;
        auto cube = [&](float ox, float oy, float oz, float sx, float sy, float sz, uint32_t color, float rx = 0, float ry = 0, float rz = 0, float alphaMul = 1.0f) {
            emitRotatedCube(viewProj, parent, ox, oy, oz, sx, sy, sz, rx, ry, rz, flash(color, e.hurt), eye, fogStart, fogEnd, fog, e.alpha * alphaMul);
        };
        switch (e.type) {
        case 0: { // Trotteur
            float sw = std::sin(e.phase) * 0.55f, sw2 = std::sin(e.phase + PI) * 0.55f;
            uint32_t fur = packF(0.72f, 0.55f, 0.36f), furD = packF(0.50f, 0.36f, 0.25f), furL = packF(0.85f, 0.70f, 0.48f), horn = packF(0.96f, 0.74f, 0.30f);
            float bob = std::sin(e.phase * 2.0f) * 0.025f;
            cube(0, 0.80f + bob, 0.02f, 0.62f, 0.56f, 1.05f, fur);
            cube(0, 0.86f + bob, -0.40f, 0.58f, 0.5f, 0.42f, packF(0.80f, 0.62f, 0.42f));
            cube(0, 1.10f + bob, 0.42f, 0.22f, 0.24f, 0.26f, furD);
            cube(0, 1.16f + bob * 2.0f, -0.70f, 0.42f, 0.40f, 0.46f, furL);
            cube(0, 1.04f + bob * 2.0f, -0.98f, 0.26f, 0.22f, 0.22f, furD);
            cube(-0.12f, 1.24f + bob * 2.0f, -0.93f, 0.07f, 0.07f, 0.05f, packF(0.06f, 0.05f, 0.05f));
            cube(0.12f, 1.24f + bob * 2.0f, -0.93f, 0.07f, 0.07f, 0.05f, packF(0.06f, 0.05f, 0.05f));
            cube(-0.25f, 1.38f + bob * 2.0f, -0.62f, 0.11f, 0.22f, 0.08f, fur, 0, 0, -0.5f);
            cube(0.25f, 1.38f + bob * 2.0f, -0.62f, 0.11f, 0.22f, 0.08f, fur, 0, 0, 0.5f);
            cube(-0.15f, 1.5f + bob * 2.0f, -0.62f, 0.07f, 0.34f, 0.07f, horn, 0, 0, -0.35f);
            cube(0.15f, 1.5f + bob * 2.0f, -0.62f, 0.07f, 0.34f, 0.07f, horn, 0, 0, 0.35f);
            cube(0, 1.6f + bob * 2.0f, -0.62f, 0.42f, 0.06f, 0.06f, horn);
            cube(-0.2f, 0.27f, -0.38f, 0.15f, 0.54f, 0.15f, furD, sw, 0, 0);
            cube(0.2f, 0.27f, -0.38f, 0.15f, 0.54f, 0.15f, furD, sw2, 0, 0);
            cube(-0.2f, 0.27f, 0.4f, 0.15f, 0.54f, 0.15f, furD, sw2, 0, 0);
            cube(0.2f, 0.27f, 0.4f, 0.15f, 0.54f, 0.15f, furD, sw, 0, 0);
        } break;
        case 1: { // Lumibiche
            float flap = 0.25f + std::sin(e.phase * 4.0f) * 0.85f;
            float bob = std::sin(e.phase * 1.7f) * 0.06f;
            uint32_t body = packF(0.88f, 0.97f, 0.62f), glow = packF(0.68f, 1.0f, 0.62f), wing = packF(0.55f, 0.88f, 0.96f);
            cube(0, 0.62f + bob, 0.02f, 0.2f, 0.2f, 0.46f, body);
            cube(0, 0.6f + bob, 0.16f, 0.25f, 0.25f, 0.25f, glow);
            cube(0, 0.7f + bob, -0.24f, 0.24f, 0.23f, 0.2f, packF(0.72f, 0.82f, 0.5f));
            cube(-0.075f, 0.73f + bob, -0.35f, 0.07f, 0.07f, 0.05f, packF(0.05f, 0.08f, 0.12f));
            cube(0.075f, 0.73f + bob, -0.35f, 0.07f, 0.07f, 0.05f, packF(0.05f, 0.08f, 0.12f));
            cube(-0.06f, 0.86f + bob, -0.25f, 0.03f, 0.18f, 0.03f, packF(0.4f, 0.32f, 0.2f), 0, 0, 0.35f);
            cube(0.06f, 0.86f + bob, -0.25f, 0.03f, 0.18f, 0.03f, packF(0.4f, 0.32f, 0.2f), 0, 0, -0.35f);
            cube(-0.36f, 0.68f + bob, 0.02f, 0.58f, 0.035f, 0.4f, wing, 0, 0, flap, 0.86f);
            cube(0.36f, 0.68f + bob, 0.02f, 0.58f, 0.035f, 0.4f, wing, 0, 0, -flap, 0.86f);
            cube(-0.52f, 0.68f + bob, 0.02f, 0.3f, 0.03f, 0.26f, packF(0.95f, 0.82f, 0.45f), 0, 0, flap + 0.25f, 0.8f);
            cube(0.52f, 0.68f + bob, 0.02f, 0.3f, 0.03f, 0.26f, packF(0.95f, 0.82f, 0.45f), 0, 0, -flap - 0.25f, 0.8f);
        } break;
        case 2: { // Rôdeur d'Ombre
            float sw = std::sin(e.phase) * 0.65f, sw2 = std::sin(e.phase + PI) * 0.65f;
            uint32_t dark = packF(0.17f, 0.13f, 0.26f), mid = packF(0.24f, 0.19f, 0.36f), ridge = packF(0.32f, 0.25f, 0.48f), eyeC = packF(0.4f, 0.97f, 1.0f);
            float bob = std::sin(e.phase * 2.0f) * 0.04f;
            cube(0, 1.08f + bob, 0.02f, 0.72f, 0.7f, 1.18f, dark);
            cube(0, 1.34f + bob, -0.3f, 0.5f, 0.34f, 0.46f, mid);
            cube(0, 1.96f + bob, 0.24f, 0.14f, 0.46f, 0.36f, ridge, 0.35f, 0, 0);
            cube(0, 2.02f + bob, -0.16f, 0.16f, 0.52f, 0.38f, ridge, 0.3f, 0, 0);
            cube(0, 1.36f + bob, -0.76f, 0.56f, 0.48f, 0.5f, mid);
            cube(0, 1.26f + bob, -1.04f, 0.34f, 0.26f, 0.2f, dark);
            cube(-0.15f, 1.48f + bob, -1.0f, 0.12f, 0.08f, 0.05f, eyeC);
            cube(0.15f, 1.48f + bob, -1.0f, 0.12f, 0.08f, 0.05f, eyeC);
            cube(-0.22f, 1.74f + bob, -0.68f, 0.09f, 0.36f, 0.09f, ridge, -0.25f, 0, -0.45f);
            cube(0.22f, 1.74f + bob, -0.68f, 0.09f, 0.36f, 0.09f, ridge, -0.25f, 0, 0.45f);
            cube(-0.48f, 0.98f, -0.44f, 0.17f, 0.66f, 0.17f, mid, sw, 0, -0.08f);
            cube(0.48f, 0.98f, -0.44f, 0.17f, 0.66f, 0.17f, mid, sw2, 0, 0.08f);
            cube(-0.24f, 0.32f, -0.38f, 0.19f, 0.66f, 0.19f, dark, sw2, 0, 0);
            cube(0.24f, 0.32f, -0.38f, 0.19f, 0.66f, 0.19f, dark, sw, 0, 0);
            cube(-0.24f, 0.32f, 0.42f, 0.19f, 0.66f, 0.19f, dark, sw, 0, 0);
            cube(0.24f, 0.32f, 0.42f, 0.19f, 0.66f, 0.19f, dark, sw2, 0, 0);
        } break;
        case 3: { // Volanciel
            float flap = std::sin(e.phase * 2.6f) * 0.6f;
            uint32_t dark = packF(0.21f, 0.13f, 0.3f), mid = packF(0.32f, 0.2f, 0.45f), wingC = packF(0.28f, 0.17f, 0.4f), eyeC = packF(0.45f, 0.98f, 1.0f), sting = packF(0.76f, 0.42f, 0.95f);
            float bob = std::sin(e.phase * 1.3f) * 0.07f;
            cube(0, 0.66f + bob, 0.02f, 0.52f, 0.32f, 0.98f, dark);
            cube(0, 0.64f + bob, -0.6f, 0.32f, 0.26f, 0.34f, mid);
            cube(0, 0.58f + bob, -0.84f, 0.11f, 0.11f, 0.22f, packF(0.9f, 0.7f, 0.32f));
            cube(-0.11f, 0.7f + bob, -0.74f, 0.09f, 0.07f, 0.05f, eyeC);
            cube(0.11f, 0.7f + bob, -0.74f, 0.09f, 0.07f, 0.05f, eyeC);
            cube(-0.74f, 0.72f + bob, 0.08f, 1.02f, 0.06f, 0.66f, wingC, 0, 0, flap);
            cube(0.74f, 0.72f + bob, 0.08f, 1.02f, 0.06f, 0.66f, wingC, 0, 0, -flap);
            cube(-1.1f, 0.72f + bob, 0.14f, 0.42f, 0.04f, 0.4f, mid, 0, 0, flap * 1.2f, 0.9f);
            cube(1.1f, 0.72f + bob, 0.14f, 0.42f, 0.04f, 0.4f, mid, 0, 0, -flap * 1.2f, 0.9f);
            cube(0, 0.6f + bob, 0.62f, 0.14f, 0.14f, 0.46f, mid, 0.2f, 0, 0);
            cube(0, 0.56f + bob, 0.94f, 0.14f, 0.14f, 0.24f, sting);
            cube(-0.22f, 0.42f + bob, -0.1f, 0.08f, 0.32f, 0.08f, mid, 0.3f, 0, 0);
            cube(0.22f, 0.42f + bob, -0.1f, 0.08f, 0.32f, 0.08f, mid, 0.3f, 0, 0);
            cube(-0.2f, 0.44f + bob, 0.3f, 0.08f, 0.3f, 0.08f, mid, -0.3f, 0, 0);
            cube(0.2f, 0.44f + bob, 0.3f, 0.08f, 0.3f, 0.08f, mid, -0.3f, 0, 0);
        } break;
        case 5: { // Lièvre d'Éther : petit quadrupède bondissant, oreilles longues et yeux lumineux
            float sw = std::sin(e.phase) * 0.6f, sw2 = std::sin(e.phase + PI) * 0.6f;
            uint32_t fur = packF(0.82f, 0.78f, 0.68f), furD = packF(0.62f, 0.55f, 0.46f), furL = packF(0.93f, 0.91f, 0.86f);
            uint32_t glow = packF(0.62f, 0.95f, 1.0f), ear = packF(0.98f, 0.72f, 0.82f);
            float bob = std::sin(e.phase * 1.7f) * 0.03f;
            cube(0, 0.34f + bob, 0.02f, 0.30f, 0.28f, 0.52f, fur);
            cube(0, 0.38f + bob, 0.24f, 0.17f, 0.17f, 0.13f, furL);
            cube(0, 0.56f + bob, -0.24f, 0.24f, 0.23f, 0.26f, fur);
            cube(0, 0.50f + bob, -0.38f, 0.14f, 0.11f, 0.10f, furL);
            cube(-0.11f, 0.62f + bob, -0.34f, 0.045f, 0.05f, 0.04f, glow);
            cube(0.11f, 0.62f + bob, -0.34f, 0.045f, 0.05f, 0.04f, glow);
            cube(-0.08f, 0.80f + bob, -0.22f, 0.065f, 0.30f, 0.05f, fur, 0.0f, 0.0f, -0.16f);
            cube(0.08f, 0.80f + bob, -0.22f, 0.065f, 0.30f, 0.05f, fur, 0.0f, 0.0f, 0.16f);
            cube(-0.085f, 0.81f + bob, -0.25f, 0.032f, 0.22f, 0.03f, ear, 0.0f, 0.0f, -0.16f);
            cube(0.085f, 0.81f + bob, -0.25f, 0.032f, 0.22f, 0.03f, ear, 0.0f, 0.0f, 0.16f);
            cube(-0.11f, 0.15f, -0.16f, 0.09f, 0.30f, 0.09f, furD, sw, 0, 0);
            cube(0.11f, 0.15f, -0.16f, 0.09f, 0.30f, 0.09f, furD, sw2, 0, 0);
            cube(-0.13f, 0.20f, 0.20f, 0.11f, 0.40f, 0.14f, furD, sw2 * 0.7f, 0, 0);
            cube(0.13f, 0.20f, 0.20f, 0.11f, 0.40f, 0.14f, furD, sw * 0.7f, 0, 0);
        } break;
        case 6: { // Cerf des Brumes : grand cervidé au bois lumineux
            float sw = std::sin(e.phase) * 0.55f, sw2 = std::sin(e.phase + PI) * 0.55f;
            uint32_t coat = packF(0.60f, 0.42f, 0.30f), coatD = packF(0.42f, 0.29f, 0.21f), belly = packF(0.84f, 0.76f, 0.64f);
            uint32_t antler = packF(0.86f, 0.93f, 0.98f), mist = packF(0.62f, 0.95f, 1.0f);
            float bob = std::sin(e.phase * 2.0f) * 0.02f;
            cube(0, 1.16f + bob, 0.04f, 0.56f, 0.52f, 1.12f, coat);
            cube(0, 1.02f + bob, 0.10f, 0.44f, 0.20f, 0.86f, belly);
            cube(0, 1.24f + bob, 0.62f, 0.16f, 0.20f, 0.16f, belly);
            cube(0, 1.44f + bob, -0.52f, 0.30f, 0.46f, 0.26f, coat);
            cube(0, 1.72f + bob, -0.66f, 0.28f, 0.26f, 0.38f, coat);
            cube(0, 1.64f + bob, -0.86f, 0.17f, 0.15f, 0.16f, belly);
            cube(-0.13f, 1.78f + bob, -0.78f, 0.05f, 0.06f, 0.05f, packF(0.05f, 0.05f, 0.07f));
            cube(0.13f, 1.78f + bob, -0.78f, 0.05f, 0.06f, 0.05f, packF(0.05f, 0.05f, 0.07f));
            cube(-0.22f, 1.80f + bob, -0.52f, 0.16f, 0.10f, 0.07f, coatD, 0, 0, -0.5f);
            cube(0.22f, 1.80f + bob, -0.52f, 0.16f, 0.10f, 0.07f, coatD, 0, 0, 0.5f);
            cube(-0.11f, 2.02f + bob, -0.58f, 0.055f, 0.42f, 0.055f, antler, 0.15f, 0, -0.32f);
            cube(0.11f, 2.02f + bob, -0.58f, 0.055f, 0.42f, 0.055f, antler, 0.15f, 0, 0.32f);
            cube(-0.23f, 2.18f + bob, -0.50f, 0.045f, 0.30f, 0.045f, antler, 0.1f, 0, -0.85f);
            cube(0.23f, 2.18f + bob, -0.50f, 0.045f, 0.30f, 0.045f, antler, 0.1f, 0, 0.85f);
            cube(-0.33f, 2.07f + bob, -0.58f, 0.045f, 0.22f, 0.045f, antler, -0.2f, 0, -1.25f);
            cube(0.33f, 2.07f + bob, -0.58f, 0.045f, 0.22f, 0.045f, antler, -0.2f, 0, 1.25f);
            cube(-0.035f, 2.26f + bob, -0.62f, 0.05f, 0.05f, 0.12f, mist, 0.4f, 0, 0);
            cube(0.035f, 2.26f + bob, -0.62f, 0.05f, 0.05f, 0.12f, mist, 0.4f, 0, 0);
            cube(-0.18f, 0.42f, -0.40f, 0.11f, 0.84f, 0.11f, coatD, sw, 0, 0);
            cube(0.18f, 0.42f, -0.40f, 0.11f, 0.84f, 0.11f, coatD, sw2, 0, 0);
            cube(-0.18f, 0.42f, 0.46f, 0.11f, 0.84f, 0.11f, coatD, sw2, 0, 0);
            cube(0.18f, 0.42f, 0.46f, 0.11f, 0.84f, 0.11f, coatD, sw, 0, 0);
        } break;
        case 7: { // Papillon de Sève : ailes colorées battant vivement
            uint32_t c1, c2;
            switch (e.variant & 3u) {
                case 0: c1 = packF(1.0f, 0.84f, 0.36f); c2 = packF(1.0f, 0.55f, 0.25f); break;
                case 1: c1 = packF(1.0f, 0.62f, 0.84f); c2 = packF(0.72f, 0.50f, 1.0f); break;
                case 2: c1 = packF(0.45f, 0.92f, 1.0f); c2 = packF(0.34f, 0.62f, 1.0f); break;
                default: c1 = packF(0.72f, 1.0f, 0.58f); c2 = packF(0.38f, 0.82f, 0.52f); break;
            }
            float flap = 0.15f + std::sin(e.phase) * 0.95f;
            float bob = std::sin(e.phase * 0.35f) * 0.03f;
            cube(0, 0.20f + bob, 0.0f, 0.045f, 0.045f, 0.20f, packF(0.16f, 0.12f, 0.10f));
            cube(0, 0.26f + bob, -0.12f, 0.05f, 0.05f, 0.05f, packF(0.20f, 0.16f, 0.12f));
            cube(-0.16f, 0.22f + bob, 0.0f, 0.28f, 0.025f, 0.22f, c1, 0, 0, flap, 0.95f);
            cube(0.16f, 0.22f + bob, 0.0f, 0.28f, 0.025f, 0.22f, c1, 0, 0, -flap, 0.95f);
            cube(-0.37f, 0.22f + bob, 0.0f, 0.16f, 0.02f, 0.15f, c2, 0, 0, flap * 1.15f, 0.9f);
            cube(0.37f, 0.22f + bob, 0.0f, 0.16f, 0.02f, 0.15f, c2, 0, 0, -flap * 1.15f, 0.9f);
        } break;
        case 4: { // Objet au sol : petit cube lumineux tournant
            float spin = e.phase;
            uint32_t col = e.color ? e.color : packF(0.95f, 0.8f, 0.3f);
            Mat4 p2 = translate({e.feet.x, e.feet.y + 0.22f + std::sin(spin * 2.0f) * 0.05f, e.feet.z}) * rotateY(spin * 1.8f) * rotateX(0.35f) * rotateZ(0.2f) * scaleM({e.scale, e.scale, e.scale});
            emitRotatedCube(viewProj, p2, 0, 0, 0, 0.24f, 0.24f, 0.24f, 0, 0, 0, col, eye, v.fogStart, v.fogEnd, v.fogColor, 1.0f);
        } break;
        default: break;
        }
    }
}

void Renderer::drawParticles(const ViewState& v, const Mat4& viewProj) {
    if (v.underwater) return;
    glUseProgram(particleProg_);
    glUniformMatrix4fv(pu_.viewProj, 1, GL_FALSE, viewProj.m);
    glUniform3f(pu_.camPos, v.cam.eye.x, v.cam.eye.y, v.cam.eye.z);
    glUniform1f(pu_.time, v.domeTime);
    glUniform1f(pu_.day, v.dayFactor);
    glUniform1f(pu_.pixelScale, std::max(1.0f, float(fbH_) / 540.0f));
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBindVertexArray(particleVao_);
    glDrawArrays(GL_POINTS, 0, 56);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(0);
}

void Renderer::drawEchoStructures(const ViewState& v, const Mat4& viewProj) {
    if (!v.world || !v.drawBeacons) return;
    lines_.clear();
    const World& w = *v.world;
    auto bcenter = [](BlockPos p) { return Vec3{p.x + 0.5f, p.y + 1.12f, p.z + 0.5f}; };
    // Câbles entre balises
    for (auto& [a, b] : w.beaconLinks()) {
        Vec3 pa = bcenter(a), pb = bcenter(b);
        float dist = length(pb - pa);
        float sag = std::min(1.4f, dist * 0.045f);
        const int N = 14;
        Vec3 prev;
        for (int i = 0; i <= N; ++i) {
            float t = float(i) / N;
            Vec3 p = lerp(pa, pb, t);
            p.y -= sag * 4.0f * t * (1.0f - t);
            float pulse = 0.65f + 0.35f * std::sin(t * dist * 0.7f - v.domeTime * 3.0f);
            uint32_t c = packF(0.42f * pulse + 0.2f, 0.92f * pulse, 1.0f, 0.95f);
            if (i > 0) {
                line(prev, p, c);
                line(prev + Vec3{0, 0.035f, 0}, p + Vec3{0, 0.035f, 0}, packF(0.9f, 0.72f, 0.3f, 0.5f * pulse));
            }
            prev = p;
        }
        // petits anneaux aux extrémités
        for (int k = 0; k < 3; ++k) {
            float yy = 0.3f + k * 0.45f + 0.12f * std::sin(v.domeTime * 2.2f + k);
            uint32_t c = packF(0.5f, 0.95f, 1.0f, 0.55f);
            line(pa + Vec3{-0.25f, yy, 0}, pa + Vec3{0.25f, yy, 0}, c);
            line(pa + Vec3{0, yy, -0.25f}, pa + Vec3{0, yy, 0.25f}, c);
        }
    }
    // Dômes et faisceaux des balises actives
    for (auto& [key, b] : w.beacons()) {
        if (b.links.empty()) continue;
        Vec3 c{b.pos.x + 0.5f, b.pos.y + 0.5f, b.pos.z + 0.5f};
        const float R = 8.0f;
        // faisceau vertical
        line(Vec3{c.x, c.y + 0.6f, c.z}, Vec3{c.x, c.y + 14.0f, c.z}, packF(0.5f, 0.95f, 1.0f, 0.35f));
        line(Vec3{c.x + 0.08f, c.y + 0.6f, c.z}, Vec3{c.x + 0.08f, c.y + 14.0f, c.z}, packF(1.0f, 0.85f, 0.45f, 0.22f));
        // anneau horizontal à hauteur de la balise
        const int SEG = 72;
        for (int ring = 0; ring < 2; ++ring) {
            float ry = (ring == 0) ? 0.35f : -0.15f;
            uint32_t col = ring == 0 ? packF(0.45f, 0.93f, 1.0f, 0.42f) : packF(1.0f, 0.82f, 0.42f, 0.24f);
            Vec3 prev;
            for (int i = 0; i <= SEG; ++i) {
                float a = float(i) / SEG * 2.0f * PI + v.domeTime * (ring == 0 ? 0.25f : -0.18f);
                float rr = (ring == 0) ? R : R * 0.985f;
                Vec3 p{c.x + std::cos(a) * rr, c.y + ry, c.z + std::sin(a) * rr};
                if (i > 0) line(prev, p, col);
                prev = p;
            }
        }
        // méridiens clignotants du dôme
        for (int m = 0; m < 4; ++m) {
            float baseA = m * PI / 4.0f + v.domeTime * 0.12f;
            Vec3 prev;
            for (int i = 0; i <= 20; ++i) {
                float ph = float(i) / 20.0f * PI * 0.5f;
                float r = std::cos(ph) * R, y = std::sin(ph) * R * 0.85f;
                Vec3 p{c.x + std::cos(baseA) * r, c.y + y, c.z + std::sin(baseA) * r};
                if (i > 0 && (i % 2 == 0)) line(prev, p, packF(0.4f, 0.9f, 1.0f, 0.16f));
                prev = p;
            }
        }
    }
    // Onde d'écho au tissage
    if (v.echoPulse > 0.001f) {
        float t = 1.0f - v.echoPulse;
        float rad = 0.5f + t * 7.5f;
        float a = v.echoPulse * 0.9f;
        uint32_t col = packF(0.55f, 0.98f, 1.0f, a);
        for (int ring = 0; ring < 2; ++ring) {
            float rr = rad * (1.0f - ring * 0.18f);
            Vec3 prev;
            float yy = v.echoPulsePos.y + 0.4f + ring * 0.2f;
            for (int i = 0; i <= 48; ++i) {
                float ang = float(i) / 48.0f * 2.0f * PI;
                Vec3 p{v.echoPulsePos.x + std::cos(ang) * rr, yy, v.echoPulsePos.z + std::sin(ang) * rr};
                if (i > 0) line(prev, p, col);
                prev = p;
            }
        }
    }
    if (lines_.empty()) return;
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    flushLines(viewProj);
    glDepthMask(GL_TRUE);
}

void Renderer::drawSelection(const ViewState& v, const Mat4& viewProj) {
    if (!v.hasSelection) return;
    lines_.clear();
    float e = 0.004f;
    float x0 = v.selection.x - e, y0 = v.selection.y - e, z0 = v.selection.z - e;
    float x1 = v.selection.x + 1 + e, y1 = v.selection.y + 1 + e, z1 = v.selection.z + 1 + e;
    uint32_t c = v.breakProgress > 0 ? mixColor(packF(1.0f, 1.0f, 1.0f, 0.95f), packF(1.0f, 0.72f, 0.25f, 0.98f), clampf(v.breakProgress, 0, 1))
                                     : packF(1.0f, 1.0f, 1.0f, 0.9f);
    Vec3 p[8] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}};
    const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (auto& ed : edges) line(p[ed[0]], p[ed[1]], c);
    // progression de casse : encadrement rétrécissant
    if (v.breakProgress > 0) {
        float k = 1.0f - clampf(v.breakProgress, 0, 1) * 0.35f;
        float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f, cz = (z0 + z1) * 0.5f;
        uint32_t c2 = packF(1.0f, 0.85f, 0.4f, 0.7f);
        Vec3 q[8];
        for (int i = 0; i < 8; ++i) q[i] = {cx + (p[i].x - cx) * k, cy + (p[i].y - cy) * k, cz + (p[i].z - cz) * k};
        for (auto& ed : edges) line(q[ed[0]], q[ed[1]], c2);
    }
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    // léger décalage pour éviter le z-fighting
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -1.0f);
    flushLines(viewProj);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
}

void Renderer::drawHand(const ViewState& v, const Mat4& viewProj) {
    if (!v.showHand) return;
    Vec3 eye = v.cam.eye, f = v.cam.forward(), r = v.cam.right(), u = v.cam.up();
    float swing = std::sin(v.handSwing * PI) * 0.28f;
    Vec3 base = eye + f * 0.86f + r * 0.53f - u * 0.47f - u * (swing * 0.2f) + r * (swing * 0.1f);
    Mat4 parent = translate(base) * rotateY(v.cam.yaw + 0.25f) * rotateX(v.cam.pitch - 0.25f + swing * 1.4f) * rotateZ(0.15f) * scaleM({1, 1, 1});
    float light = v.dayFactor;
    dLastCam_.x = light;
    uint16_t it = v.heldItem;
    uint32_t col = packF(0.86f, 0.66f, 0.5f); // main / manche
    Vec3 fog = v.fogColor;
    if (it != 0 && itemIsPlaceable(it) && blockDef(itemDef(it).placeBlock).opaque) {
        // Couleur du cube tenu : couleur moyenne réelle de la tuile supérieure, teintée par biome.
        const BlockDef& bd = blockDef(itemDef(it).placeBlock);
        Vec3 c = tileAvg_[bd.top & 63] * 1.34f + Vec3{0.05f, 0.05f, 0.05f};
        Biome fallbackBiome = Biome::Foret;
        if (v.world) fallbackBiome = v.world->loadedBiomeAt(int(std::floor(eye.x)), int(std::floor(eye.z)));
        BiomeColors bc = biomeColorsFor(fallbackBiome);
        if (bd.top == TILE_GRASS_TOP || bd.top == TILE_MOSS_TOP) c = vmul(c, bc.grass);
        else if (bd.top == TILE_LEAVES) c = vmul(c, bc.foliage);
        col = packF(clampf(c.x, 0.05f, 1.0f), clampf(c.y, 0.05f, 1.0f), clampf(c.z, 0.05f, 1.0f));
        emitRotatedCube(viewProj, parent, 0, 0.05f, 0, 0.122f, 0.122f, 0.122f, 0.2f, 0.35f, 0.12f, col, eye, 10.0f, 70.0f, fog, 1.0f);
    } else {
        // Avant-bras et main stylisés
        emitRotatedCube(viewProj, parent, 0, 0.0f, 0.12f, 0.16f, 0.16f, 0.46f, 0.35f, 0.1f, 0.1f, packF(0.32f, 0.5f, 0.52f), eye, 10.0f, 70.0f, fog, 1.0f);
        emitRotatedCube(viewProj, parent, 0, 0.1f, -0.16f, 0.17f, 0.17f, 0.2f, 0.2f, 0.1f, 0.1f, col, eye, 10.0f, 70.0f, fog, 1.0f);
    }
}

void Renderer::renderWorld(const ViewState& view) {
    if (!fbW_ || !fbH_ || !view.world) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ViewState v = view;
    v.cam.aspect = float(fbW_) / float(std::max(1, fbH_));
    Mat4 proj = perspective(v.cam.fovDeg * DEG, v.cam.aspect, 0.08f, std::max(220.0f, v.fogEnd * 1.45f + 24.0f));
    Mat4 viewM = lookAt(v.cam.eye, v.cam.eye + v.cam.forward(), Vec3{0, 1, 0});
    Mat4 viewProj = proj * viewM;

    // Nettoyage des maillages GPU des chunks déchargés
    auto prune = [&](std::unordered_map<uint64_t, GpuMesh>& map) {
        for (auto it = map.begin(); it != map.end();) {
            if (!v.world->chunks().count(it->first)) it = map.erase(it); else ++it;
        }
    };
    prune(solidMeshes_); prune(waterMeshes_);
    rebuildFarTerrain(v);

    glViewport(0, 0, fbW_, fbH_);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(v.fogColor.x, v.fogColor.y, v.fogColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // Ciel
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    drawSky(v);
    // Opaque
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
    glDisable(GL_BLEND);
    drawFarTerrain(v, viewProj, false);
    drawChunks(v, viewProj, false);
    // Entités
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawEntities(v, viewProj);
    // Lucioles (nuit) et pollen doré (jour) : points additifs sans écriture profondeur
    drawParticles(v, viewProj);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    // Eau (triée loin → proche, sans écriture profondeur)
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    drawFarTerrain(v, viewProj, true);
    drawChunks(v, viewProj, true);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    // Structures d'Écho (filaire translucide)
    drawEchoStructures(v, viewProj);
    // Sélection
    drawSelection(v, viewProj);
    // Main / objet tenu
    glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    drawHand(v, viewProj);
    // Éclairs de dégâts / soin plein écran
    if (v.hurtFlash > 0.01f || v.healFlash > 0.01f) {
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        // Réutilise le batch UI en coordonnées pixels
        uiBegin(fbW_, fbH_);
        if (v.hurtFlash > 0.01f) uiRect(0, 0, float(fbW_), float(fbH_), rgba(220, 40, 40, uint8_t(clampf(v.hurtFlash, 0, 1) * 95)));
        if (v.healFlash > 0.01f) uiRect(0, 0, float(fbW_), float(fbH_), rgba(80, 220, 200, uint8_t(clampf(v.healFlash, 0, 1) * 70)));
        uiFlush();
    }
    glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
}

// ---------------------------------------------------------------------------
// UI 2D
// ---------------------------------------------------------------------------
void Renderer::uiBegin(int fbW, int fbH) {
    fbW_ = fbW; fbH_ = fbH;
    uiVerts_.clear(); uiDrawCalls_ = 0;
    currentTex_ = UiTex::White;
    uiBatchOpen_ = true;
    uiFlushBatch(); // libère un éventuel batch précédent
    glViewport(0, 0, fbW_, fbH_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_SCISSOR_TEST);
}

void Renderer::uiFlushBatch() {
    if (uiVerts_.empty()) return;
    glUseProgram(uiProg_);
    glUniform2f(uu_.screen, float(fbW_), float(fbH_));
    glUniform1i(uu_.tex, 0);
    glActiveTexture(GL_TEXTURE0);
    GLuint tex = whiteTex_;
    if (currentTex_ == UiTex::Terrain) tex = atlasTex_;
    else if (currentTex_ == UiTex::Items) tex = itemTex_;
    else if (currentTex_ == UiTex::Font) tex = fontTex_;
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindVertexArray(uiVao_); glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(uiVerts_.size() * sizeof(UiVert)), uiVerts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(uiVerts_.size()));
    uiVerts_.clear();
    ++uiDrawCalls_;
}

void Renderer::uiFlush() {
    if (!uiBatchOpen_) return;
    uiFlushBatch();
    uiBatchOpen_ = false;
}

void Renderer::uiVertex(UiTex tex, float x, float y, float u, float v, uint32_t color) {
    if (!uiBatchOpen_) return;
    if (tex != currentTex_) { uiFlushBatch(); currentTex_ = tex; }
    UiVert vert;
    vert.x = x; vert.y = y; vert.u = u; vert.v = v;
    vert.r = colR(color) / 255.0f; vert.g = colG(color) / 255.0f; vert.b = colB(color) / 255.0f; vert.a = colA(color) / 255.0f;
    uiVerts_.push_back(vert);
}

void Renderer::uiRect(float x, float y, float w, float h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    uiVertex(UiTex::White, x, y, 0.5f, 0.5f, color);
    uiVertex(UiTex::White, x + w, y, 0.5f, 0.5f, color);
    uiVertex(UiTex::White, x + w, y + h, 0.5f, 0.5f, color);
    uiVertex(UiTex::White, x, y, 0.5f, 0.5f, color);
    uiVertex(UiTex::White, x + w, y + h, 0.5f, 0.5f, color);
    uiVertex(UiTex::White, x, y + h, 0.5f, 0.5f, color);
}

void Renderer::uiRectGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
    if (w <= 0 || h <= 0) return;
    uiVertex(UiTex::White, x, y, 0.5f, 0.5f, top); uiVertex(UiTex::White, x + w, y, 0.5f, 0.5f, top); uiVertex(UiTex::White, x + w, y + h, 0.5f, 0.5f, bottom);
    uiVertex(UiTex::White, x, y, 0.5f, 0.5f, top); uiVertex(UiTex::White, x + w, y + h, 0.5f, 0.5f, bottom); uiVertex(UiTex::White, x, y + h, 0.5f, 0.5f, bottom);
}

void Renderer::uiDisc(float cx, float cy, float r, uint32_t color) {
    if (r <= 0.0f) return;
    const int N = 32;
    for (int i = 0; i < N; ++i) {
        float a0 = float(i) / N * 2.0f * PI, a1 = float(i + 1) / N * 2.0f * PI;
        uiVertex(UiTex::White, cx, cy, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + std::cos(a0) * r, cy + std::sin(a0) * r, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + std::cos(a1) * r, cy + std::sin(a1) * r, 0.5f, 0.5f, color);
    }
}

void Renderer::uiRing(float cx, float cy, float rOuter, float rInner, uint32_t color) {
    if (rOuter <= rInner) return;
    const int N = 36;
    for (int i = 0; i < N; ++i) {
        float a0 = float(i) / N * 2.0f * PI, a1 = float(i + 1) / N * 2.0f * PI;
        float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        uiVertex(UiTex::White, cx + c0 * rInner, cy + s0 * rInner, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + c0 * rOuter, cy + s0 * rOuter, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + c1 * rOuter, cy + s1 * rOuter, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + c0 * rInner, cy + s0 * rInner, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + c1 * rOuter, cy + s1 * rOuter, 0.5f, 0.5f, color);
        uiVertex(UiTex::White, cx + c1 * rInner, cy + s1 * rInner, 0.5f, 0.5f, color);
    }
}

void Renderer::uiFrame(float x, float y, float w, float h, uint32_t fill, uint32_t border, float borderPx) {
    if (borderPx <= 0) borderPx = std::max(2.0f, std::round(fbH_ / 300.0f));
    // ombre douce
    uiRect(x + borderPx, y + borderPx * 1.6f, w, h, rgba(0, 0, 0, 70));
    uiRect(x, y, w, h, border);
    uiRect(x + borderPx, y + borderPx, w - borderPx * 2, h - borderPx * 2, fill);
}

void Renderer::uiIconUV(int icon, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint) {
    uiVertex(UiTex::Items, x, y, u0, v0, tint); uiVertex(UiTex::Items, x + w, y, u1, v0, tint); uiVertex(UiTex::Items, x + w, y + h, u1, v1, tint);
    uiVertex(UiTex::Items, x, y, u0, v0, tint); uiVertex(UiTex::Items, x + w, y + h, u1, v1, tint); uiVertex(UiTex::Items, x, y + h, u0, v1, tint);
}

void Renderer::uiIcon(int icon, float x, float y, float size, uint32_t tint) {
    int col = icon & 7, row = (icon >> 3) & 7;
    float e = 0.02f / 256.0f;
    float u0 = (col * 32) / 256.0f + e, u1 = ((col + 1) * 32) / 256.0f - e;
    float v0 = (row * 32) / 256.0f + e, v1 = ((row + 1) * 32) / 256.0f - e;
    // taille légèrement supérieure à la zone utile pour compenser les marges du sprite
    uiIconUV(icon, x, y, size, size, u0, v0, u1, v1, tint);
}

float Renderer::uiTextWidth(const std::string& utf8, float px) const {
    auto cps = decodeUtf8(utf8);
    float w = 0;
    for (uint32_t cp : cps) w += (cp == ' ' ? FONT_SPACE : FONT_ADVANCE) * px;
    return w;
}

void Renderer::uiText(const std::string& utf8, float x, float y, float px, uint32_t color, int align, float maxWidth) {
    auto cps = decodeUtf8(utf8);
    float width = uiTextWidth(utf8, px);
    if (maxWidth > 0 && width > maxWidth && width > 0) px *= maxWidth / width;
    if (align == 1) x -= uiTextWidth(utf8, px) * 0.5f;
    else if (align == 2) x -= uiTextWidth(utf8, px);
    x = std::round(x); y = std::round(y);
    const float aw = float(FONT_COLS * FONT_CELL_W), ah = float(FONT_ROWS * FONT_CELL_H);
    for (uint32_t cp : cps) {
        if (cp == ' ') { x += FONT_SPACE * px; continue; }
        int cell = fontGlyphIndex(cp);
        int col = cell % FONT_COLS, row = cell / FONT_COLS;
        float u0 = (col * FONT_CELL_W) / aw, u1 = ((col + 1) * FONT_CELL_W) / aw;
        float v0 = (row * FONT_CELL_H) / ah, v1 = ((row + 1) * FONT_CELL_H) / ah;
        float x1 = x + FONT_CELL_W * px, y1 = y + FONT_CELL_H * px;
        uiVertex(UiTex::Font, x, y, u0, v0, color); uiVertex(UiTex::Font, x1, y, u1, v0, color); uiVertex(UiTex::Font, x1, y1, u1, v1, color);
        uiVertex(UiTex::Font, x, y, u0, v0, color); uiVertex(UiTex::Font, x1, y1, u1, v1, color); uiVertex(UiTex::Font, x, y1, u0, v1, color);
        x += FONT_ADVANCE * px;
    }
}

void Renderer::setScissor(float x, float y, float w, float h) {
    uiFlushBatch();
    // basé sur le framebuffer : (x, y) depuis le haut
    glEnable(GL_SCISSOR_TEST);
    glScissor(GLint(x), GLint(fbH_ - (y + h)), GLsizei(std::max(0.0f, w)), GLsizei(std::max(0.0f, h)));
}

void Renderer::clearScissor() {
    uiFlushBatch();
    glDisable(GL_SCISSOR_TEST);
}

} // namespace aetheria
