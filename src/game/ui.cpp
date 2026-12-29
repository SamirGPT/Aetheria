#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>

namespace aetheria {

static constexpr uint32_t R(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24);
}

static inline uint32_t withAlpha(uint32_t c, float a) {
    return (c & 0x00FFFFFFu) | (uint32_t(clampf(a, 0.0f, 1.0f) * 255.0f) << 24);
}

// Palette de l'interface (identique à l'identité visuelle : nuit ardoise, or d'Écho, cyan de Sève)
static const uint32_t C_TEXT = R(236, 242, 246);
static const uint32_t C_DIM = R(158, 178, 194);
static const uint32_t C_MUTED = R(112, 132, 148);
static const uint32_t C_GOLD = R(244, 216, 146);

static const uint32_t C_CYAN = R(124, 234, 246);
static const uint32_t C_GREEN = R(150, 232, 168);
static const uint32_t C_ORANGE = R(240, 178, 104);
static const uint32_t C_RED = R(240, 108, 100);
static const uint32_t C_ICE = R(142, 190, 246);

// ---------------------------------------------------------------------------
// Construction de la vue 3D
// ---------------------------------------------------------------------------
void Game::buildView(ViewState& v) const {
    v = ViewState{};
    v.world = const_cast<World*>(&world_);
    v.cam.eye = pos_ + Vec3{0, 1.62f, 0};
    v.cam.yaw = yaw_; v.cam.pitch = pitch_;
    v.cam.fovDeg = fov_;
    v.timeOfDay = timeOfDay_;
    v.dayFactor = dayFactor_;
    float day = dayFactor_;
    Vec3 dayFog{0.64f, 0.80f, 0.92f}, nightFog{0.085f, 0.125f, 0.225f};
    Vec3 fog = lerp(nightFog, dayFog, day);
    float sunH = std::sin((timeOfDay_ - 0.25f) * 2.0f * PI);
    float sunset = (1.0f - smoothstepf(0.0f, 0.30f, std::fabs(sunH))) * smoothstepf(-0.28f, 0.06f, sunH);
    fog = lerp(fog, Vec3{0.62f, 0.36f, 0.27f}, sunset * 0.42f);
    v.fogColor = fog;
    // Distance de rendu : chunks détaillés jusqu'à MAX_DETAIL_DIST, puis LOD lointain
    // jusqu'à renderDist_ chunks (max 16). La brume est repoussée à l'horizon.
    int nearR = std::min(renderDist_, MAX_DETAIL_DIST);
    int farR = horizonLod_ ? std::min(MAX_RENDER_DIST, nearR + 8) : nearR;
    v.nearRadiusChunks = nearR;
    v.farRadiusChunks = farR;
    float farDist = float(farR) * 16.0f;
    v.fogEnd = std::max(84.0f, farDist + 8.0f);
    v.fogStart = v.fogEnd * 0.76f;
    // Légère brume colorée par le biome local (très discrète).
    {
        Biome lb = world_.loadedBiomeAt(int(std::floor(pos_.x)), int(std::floor(pos_.z)));
        BiomeColors lbc = biomeColorsFor(lb);
        Vec3 biomeFog = lbc.fog;
        if (length(biomeFog) < 0.2f) biomeFog = Vec3{1, 1, 1};
        Vec3 m = lerp(Vec3{1, 1, 1}, biomeFog, 0.16f * day);
        v.fogColor = Vec3{fog.x * m.x, fog.y * m.y, fog.z * m.z};
    }
    uint8_t eyeBlock = world_.getBlock(int(std::floor(v.cam.eye.x)), int(std::floor(v.cam.eye.y)), int(std::floor(v.cam.eye.z)));
    v.underwater = blockDef(eyeBlock).liquid;
    v.hasSelection = hit_.hit && state_ == GameState::Playing;
    v.selection = hit_.block;
    if (v.hasSelection && breakHeld_ && breakPos_ == hit_.block) {
        float total = std::max(0.01f, blockBreakTime(world_.getBlock(hit_.block.x, hit_.block.y, hit_.block.z), tiers_.pick));
        v.breakProgress = clampf(breakProgress_ / total, 0.0f, 1.0f);
    }
    v.entities.reserve(entities_.entities().size());
    for (const auto& e : entities_.entities()) {
        EntityDraw d;
        d.feet = e.pos; d.yaw = e.yaw; d.type = e.type; d.phase = e.phase;
        d.scale = (e.type == CR_DROP) ? 1.15f : 1.0f;
        d.hurt = clampf(e.hurtTimer / 0.3f, 0.0f, 1.0f);
        d.variant = (e.type == CR_PAPILLON) ? uint16_t(e.id % 4u) : e.item;
        d.color = (e.type == CR_DROP) ? itemDropColor(e.item) : 0;
        d.alpha = 1.0f;
        v.entities.push_back(d);
    }
    v.showHand = state_ == GameState::Playing;
    v.handSwing = handSwingT_;
    v.heldItem = inv_.held().id;
    v.hurtFlash = hurtFlash_;
    v.healFlash = healFlash_;
    v.domeTime = worldTime_;
    v.drawBeacons = true;
    v.ambienceFx = ambienceFx_;
    v.echoPulsePos = echoPulsePos_;
    v.echoPulse = echoPulse_;
    v.entityCountHint = int(entities_.entities().size());
}

// ---------------------------------------------------------------------------
// Rendu principal
// ---------------------------------------------------------------------------
void Game::renderBackdropScene() {
    ViewState v;
    v.world = nullptr;
    v.cam.eye = {0, 0, 0};
    if (state_ == GameState::Worlds || state_ == GameState::WorldSeed) {
        v.timeOfDay = 0.845f; v.dayFactor = 0.06f; v.cam.yaw = 0.25f; v.cam.pitch = 0.24f; v.fogColor = {0.10f, 0.15f, 0.27f};
    } else if (state_ == GameState::Title || settingsReturn_ == GameState::Title) {
        // Heure dorée : plein soleil levant, dégradé chaud à l'horizon et bleu profond au zénith.
        v.timeOfDay = 0.262f; v.dayFactor = 0.72f; v.cam.yaw = -1.95f; v.cam.pitch = 0.10f; v.fogColor = {0.80f, 0.60f, 0.52f};
    } else {
        v.timeOfDay = 0.842f; v.dayFactor = 0.07f; v.cam.yaw = -0.62f; v.cam.pitch = 0.22f; v.fogColor = {0.10f, 0.14f, 0.25f};
    }
    renderer_.renderBackdrop(v);
}

void Game::renderTitle() {
    renderBackdropScene();
    renderer_.uiBegin(fbW_, fbH_);
    const float W = uiW_, H = uiH_, cx = W * 0.5f;
    // Voiles de lisibilité
    rectGrad(0, 0, W, 170, R(5, 10, 18, 170), R(5, 10, 18, 0));
    rectGrad(0, H - 190, W, 150, R(5, 10, 18, 0), R(5, 10, 18, 205));
    rect(0, H - 45, W, 45, R(4, 8, 14, 175));
    // Halo derrière le logo
    renderer_.uiRing(cx * uiScale_, 58 * uiScale_, 72 * uiScale_, 68 * uiScale_, R(124, 234, 246, 38));
    renderer_.uiRing(cx * uiScale_, 58 * uiScale_, 83 * uiScale_, 81 * uiScale_, R(244, 216, 146, 30));
    // Écusson du logo
    rect(cx - 44 + 3, 16 + 5, 88, 82, R(0, 0, 0, 85));
    rect(cx - 44, 16, 88, 82, R(244, 216, 146, 230));
    rectGrad(cx - 41.5f, 18.5f, 83, 77, R(24, 54, 72, 250), R(10, 20, 32, 250));
    icon(ICON_LOGO, cx - 32, 24, 64, 0xFFFFFFFFu);
    // Titre
    text("AETHERIA", cx + 2.6f, 104 + 2.8f, 5.1f, R(4, 8, 14, 210), 1);
    text("AETHERIA", cx, 104, 5.1f, C_GOLD, 1);
    // Sous-titre et devise
    text("Sève & Échos", cx, 158, 2.05f, C_CYAN, 1);
    rect(cx - 150, 178, 300, 1.2f, R(244, 216, 146, 130));
    icon(ICON_FILAMENT, cx - 160, 174, 9, C_GOLD); icon(ICON_FILAMENT, cx + 151, 174, 9, C_GOLD);
    text("Survivez à la Nuit Lunaire. Tissez le réseau d'Écho.", cx, 186, 1.32f, R(230, 238, 244, 240), 1);
    // Boutons
    for (const auto& b : uiButtons_) if (b.style == 0) drawButton(b);
    // Pied de page
    text(std::string("AETHERIA v") + GAME_VERSION + " — C++23 • OpenGL ES 3 • OpenSL ES • 100 % procédural", cx, H - 38, 0.98f, R(198, 212, 224, 232), 1, W - 40);
    text("Tactile : joystick à gauche, glisser à droite pour viser • Clavier/souris et manette pris en charge", cx, H - 21, 0.95f, R(162, 182, 200, 225), 1, W - 40);
    // Petits badges latéraux
    icon(ICON_EYE, 24, 22, 20, R(124, 234, 246, 220));
    text("Tissage d'Écho", 48, 27, 1.05f, R(188, 224, 234, 228), 0);
    icon(ICON_MOON, W - 44, 22, 20, R(244, 216, 146, 225));
    text("Nuit lunaire", W - 52, 27, 1.05f, R(238, 226, 196, 228), 2);
    (void)cx;
    renderer_.uiFlush();
}

void Game::renderLoading() {
    renderBackdropScene();
    renderer_.uiBegin(fbW_, fbH_);
    const float W = uiW_, H = uiH_, cx = W * 0.5f;
    rect(0, 0, W, H, R(5, 10, 18, 120));
    const float pw = 560, ph = 372, px = std::round(cx - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f - 2);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_LOGO, cx - 32, py + 16, 64, 0xFFFFFFFFu);
    text("AETHERIA", cx, py + 86, 3.0f, C_GOLD, 1);
    text("Sève & Échos", cx, py + 122, 1.6f, C_CYAN, 1);
    int dots = int(uiClock_ * 2.5f) % 4;
    std::string forging = "Forge du monde";
    for (int i = 0; i < dots; ++i) forging += ".";
    text(forging, cx, py + 156, 1.55f, C_TEXT, 1);
    // Barre de progression
    float bx = px + 58, by = py + 188, bw = pw - 116, bh = 16;
    rect(bx, by, bw, bh, R(70, 104, 126, 225));
    rect(bx + 1.5f, by + 1.5f, bw - 3, bh - 3, R(6, 12, 20, 240));
    float pct = clampf(loadingPct_, 0.0f, 1.0f);
    if (pct > 0.005f) rectGrad(bx + 2.5f, by + 2.5f, (bw - 5) * pct, bh - 5, R(156, 240, 248), R(56, 150, 178));
    for (int i = 0; i < 8; ++i) {
        float t = float(i) / 8.0f;
        bool on = pct > t;
        renderer_.uiDisc((bx + 8 + t * (bw - 16)) * uiScale_, (by + bh + 10) * uiScale_, 1.8f * uiScale_, on ? C_GOLD : R(88, 106, 122, 180));
    }
    char buf[224];
    std::snprintf(buf, sizeof(buf), "%d %%", int(std::round(pct * 100.0f)));
    text(buf, cx, py + 222, 1.35f, C_GOLD, 1);
    {
        int nearR = std::min(renderDist_, MAX_DETAIL_DIST);
        int farR = horizonLod_ ? std::min(MAX_RENDER_DIST, nearR + 8) : nearR;
        std::snprintf(buf, sizeof(buf), "Graine %u  •  Rendu : %d chunks (détail %d + LOD jusqu'à %d)", pendingSeed_, renderDist_, nearR, farR);
        text(buf, cx, py + 245, 0.98f, C_DIM, 1);
    }
    // Astuce tournante (découpée sur deux lignes lisibles)
    static const char* tips[] = {
        "Posez deux Balises d'Écho puis Tissez-les (E) pour créer un dôme protecteur.",
        "Un toit ou une flamme proche suffit à repousser le froid lunaire.",
        "L'Établi d'Écho débloque les recettes avancées : torches, lampes, balises, équipement.",
        "La Sève se régénère dans un dôme d'Écho et alimente l'Élan entre balises.",
        "Le mode créatif offre le vol libre, la casse instantanée et l'artisanat gratuit.",
        "Les Lumibiches brillent dans les forêts d'Ambre : chassez-les pour leur Poussière.",
        "Cerfs des Brumes et Lièvres d'Éther peuplent forêts et plaines : approchez-vous sans courir.",
    };
    int ti = int(uiClock_ / 4.5f) % 7;
    rect(px + 28, py + 272, pw - 56, 80, R(6, 12, 20, 185));
    rect(px + 28, py + 272, 2.4f, 80, C_GOLD);
    text("Astuce", px + 42, py + 280, 1.02f, C_GOLD, 0);
    {
        const float ts = 0.99f, maxW = pw - 88;
        std::vector<std::string> lines;
        std::string line;
        const char* s = tips[ti];
        size_t i = 0, n = std::strlen(s);
        while (i < n) {
            size_t j = i;
            while (j < n && s[j] != ' ') ++j;
            std::string word = std::string(s + i, j - i);
            std::string test = line.empty() ? word : line + " " + word;
            if (textW(test, ts) > maxW && !line.empty()) { lines.push_back(line); line = word; }
            else line = test;
            i = j + 1;
        }
        if (!line.empty()) lines.push_back(line);
        float ty = py + 298;
        for (size_t k = 0; k < lines.size() && k < 3; ++k) { text(lines[k], px + 42, ty, ts, R(216, 228, 238, 240), 0, maxW); ty += 15.5f; }
    }
    renderer_.uiFlush();
}

void Game::render() {
    if (state_ == GameState::Title) { renderTitle(); return; }
    if (state_ == GameState::Loading) { renderLoading(); return; }
    if (state_ == GameState::Worlds || state_ == GameState::WorldSeed) {
        renderBackdropScene();
        renderer_.uiBegin(fbW_, fbH_);
        rectGrad(0, 0, uiW_, uiH_, R(4, 8, 14, 90), R(4, 8, 14, 150));
        if (state_ == GameState::Worlds) renderWorlds(); else renderWorldSeed();
        renderer_.uiFlush();
        return;
    }
    if (state_ == GameState::Settings) {
        if (settingsReturn_ == GameState::Paused) {
            ViewState v; buildView(v);
            renderer_.renderWorld(v);
            renderer_.uiBegin(fbW_, fbH_);
            renderHud();
            rect(0, 0, uiW_, uiH_, R(4, 8, 14, 158));
        } else {
            renderBackdropScene();
            renderer_.uiBegin(fbW_, fbH_);
            rect(0, 0, uiW_, uiH_, R(4, 8, 14, 145));
        }
        renderSettings();
        renderer_.uiFlush();
        return;
    }
    if (state_ == GameState::Atlas || state_ == GameState::Commands || state_ == GameState::Stats) {
        if (settingsReturn_ == GameState::Paused) {
            ViewState v; buildView(v);
            renderer_.renderWorld(v);
            renderer_.uiBegin(fbW_, fbH_);
            renderHud();
            rect(0, 0, uiW_, uiH_, R(4, 8, 14, 168));
        } else {
            renderBackdropScene();
            renderer_.uiBegin(fbW_, fbH_);
            rect(0, 0, uiW_, uiH_, R(4, 8, 14, 150));
        }
        if (state_ == GameState::Atlas) renderAtlas();
        else if (state_ == GameState::Commands) renderCommands();
        else renderStats();
        renderer_.uiFlush();
        return;
    }
    ViewState v; buildView(v);
    renderer_.renderWorld(v);
    renderer_.uiBegin(fbW_, fbH_);
    if (state_ == GameState::Playing) {
        renderHud();
        if (touchControlsVisible_) renderTouchControls();
        if (debugOverlay_) {
            // panneau de diagnostic
            int cx = floorDiv(int(std::floor(pos_.x)), CHUNK_W), cz = floorDiv(int(std::floor(pos_.z)), CHUNK_W);
            std::string lines[6];
            char b[160];
            std::snprintf(b, sizeof(b), "FPS %d • %dx%d (UI x%.2f)", int(fpsSmooth_ + 0.5f), fbW_, fbH_, uiScale_);
            lines[0] = b;
            std::snprintf(b, sizeof(b), "XYZ %.1f %.1f %.1f • chunk %d,%d", pos_.x, pos_.y, pos_.z, cx, cz);
            lines[1] = b;
            std::snprintf(b, sizeof(b), "Chunks %d/%d • lum %d • entités %d", world_.loadedChunkCount(), world_.desiredChunkCount(), world_.pendingLightNodes(), int(entities_.entities().size()));
            lines[2] = b;
            std::snprintf(b, sizeof(b), "Graine %u • graine monde %llu", world_.seed(), (unsigned long long)world_.totalGenerated());
            lines[3] = b;
            std::snprintf(b, sizeof(b), "Balises %d • actives %zu • liens %zu", int(world_.beacons().size()), world_.activeBeaconCount(), world_.beaconLinks().size());
            lines[4] = b;
            std::snprintf(b, sizeof(b), "Visée : %s", hit_.hit ? blockDef(hit_.blockId).name : "aucune");
            lines[5] = b;
            float bx = 28, by = 142, bw = 0;
            for (auto& s : lines) bw = std::max(bw, textW(s, 1.0f));
            rect(bx - 8, by - 5, bw + 16, 6 * 15 + 10, R(6, 12, 20, 185));
            for (int i = 0; i < 6; ++i) text(lines[i], bx, by + i * 15, 1.0f, R(198, 240, 212, 242), 0);
        }
    } else if (state_ == GameState::Paused) {
        renderHud();
        rect(0, 0, uiW_, uiH_, R(4, 8, 14, 150));
        renderPause();
    } else if (state_ == GameState::Inventory) {
        renderHud();
        rect(0, 0, uiW_, uiH_, R(4, 8, 14, 168));
        renderInventory();
    } else if (state_ == GameState::Dead) {
        renderHud();
        rect(0, 0, uiW_, uiH_, R(18, 4, 8, 165));
        renderDead();
    }
    renderer_.uiFlush();
}

// ---------------------------------------------------------------------------
// Boutons & panneaux
// ---------------------------------------------------------------------------
void Game::drawButton(const UIButton& b) {
    const float x = b.r.x, y = b.r.y, w = b.r.w, h = b.r.h;
    if (b.style == 0) {
        uint32_t fill = b.accent ? R(22, 78, 90, 248) : R(14, 27, 42, 242);
        uint32_t border = b.accent ? C_GOLD : R(104, 152, 174, 240);
        uint32_t mainCol = C_TEXT, subCol = R(190, 208, 222, 238);
        if (!b.enabled) { fill = R(18, 26, 36, 228); border = R(78, 94, 110, 215); mainCol = R(154, 170, 186, 235); subCol = R(124, 140, 156, 220); }
        rect(x + 2.5f, y + 3.5f, w, h, R(0, 0, 0, 85));
        rect(x, y, w, h, border);
        rect(x + 1.8f, y + 1.8f, w - 3.6f, h - 3.6f, fill);
        if (b.accent && b.enabled) {
            rectGrad(x + 2.2f, y + 2.2f, w - 4.4f, h * 0.55f, R(150, 230, 240, 36), R(255, 255, 255, 0));
            rect(x + 1.8f, y + 1.8f, 5.0f, h - 3.6f, C_GOLD);
        } else {
            rectGrad(x + 2, y + 2, w - 4, h * 0.5f, R(255, 255, 255, 14), R(255, 255, 255, 0));
        }
        float iconSz = 0, tx = x + 16;
        bool centered = (b.icon < 0);
        if (b.icon >= 0) {
            iconSz = std::min(h - 12.0f, 27.0f);
            icon(b.icon, x + 14, y + (h - iconSz) * 0.5f, iconSz, b.enabled ? (b.tint) : R(148, 160, 172, 190));
            tx = x + 14 + iconSz + 11;
        }
        if (b.sub.empty()) {
            const float fs = 1.82f;
            float ty = y + h * 0.5f - 5.0f * fs + 1.2f;
            if (centered) text(b.label, x + w * 0.5f, ty, fs, mainCol, 1, w - 20);
            else text(b.label, tx, ty, fs, mainCol, 0, x + w - tx - 10);
        } else {
            const float ls = 1.68f, ss = 1.0f;
            float base = y + (h - 44.0f) * 0.5f;
            if (centered) {
                text(b.label, x + w * 0.5f, base + 7.0f, ls, mainCol, 1, w - 24);
                text(b.sub, x + w * 0.5f, base + 25.5f, ss, subCol, 1, w - 24);
            } else {
                text(b.label, tx, base + 7.0f, ls, mainCol, 0, x + w - tx - 10);
                text(b.sub, tx, base + 25.5f, ss, subCol, 0, x + w - tx - 10);
            }
        }
    } else if (b.style == 2) {
        uint32_t fill = b.selected ? R(26, 84, 96, 250) : R(14, 26, 40, 242);
        uint32_t border = b.selected ? C_GOLD : R(84, 124, 146, 235);
        rect(x + 2, y + 3, w, h, R(0, 0, 0, 75));
        rect(x, y, w, h, border);
        rect(x + 1.6f, y + 1.6f, w - 3.2f, h - 3.2f, fill);
        if (b.selected) rect(x + 1.6f, y + h - 5.2f, w - 3.2f, 3.6f, C_GOLD);
        float isz = 22;
        int ic = b.icon;
        icon(ic, x + 10, y + (h - isz) * 0.5f, isz, b.selected ? C_TEXT : R(212, 226, 236, 235));
        const float fs = 1.58f;
        float ty = y + h * 0.5f - 5.0f * fs + 0.8f;
        text(b.label, x + 39, ty, fs, b.selected ? C_GOLD : R(220, 232, 242, 242), 0, w - 46);
    } else if (b.style == 3) {
        uint32_t fill = b.enabled ? R(14, 26, 40, 236) : R(20, 28, 38, 200);
        uint32_t border = b.enabled ? R(118, 166, 188, 238) : R(76, 92, 108, 210);
        rect(x + 2, y + 2.5f, w, h, R(0, 0, 0, 78));
        rect(x, y, w, h, border);
        rect(x + 1.6f, y + 1.6f, w - 3.2f, h - 3.2f, fill);
        if (b.accent && b.enabled) rectGrad(x + 2, y + 2, w - 4, h * 0.5f, R(150, 230, 240, 28), R(255, 255, 255, 0));
        if (b.icon >= 0) {
            float isz = std::min(w, h) * 0.60f;
            icon(b.icon, x + (w - isz) * 0.5f, y + (h - isz) * 0.5f, isz, b.enabled ? C_TEXT : R(140, 156, 172, 205));
        } else {
            bool single = b.label.size() == 1;
            float fs = single ? 1.85f : 1.34f;
            float ty = y + h * 0.5f - 5.0f * fs + 0.8f;
            uint32_t tc = b.enabled ? (b.accent ? C_GOLD : R(236, 242, 247, 242)) : R(136, 152, 168, 215);
            text(b.label, x + w * 0.5f, ty, fs, tc, 1, w - 8);
        }
    } else if (b.style == 1) {
        float bw = b.selected ? 2.2f : 1.2f;
        uint32_t border = b.selected ? (b.accent ? C_GOLD : C_CYAN) : R(74, 108, 130, 235);
        if (!b.enabled) border = R(56, 72, 88, 205);
        rect(x, y, w, h, border);
        rect(x + bw, y + bw, w - bw * 2, h - bw * 2, b.selected ? R(20, 36, 52, 244) : R(10, 19, 30, 238));
        if (b.selected) {
            rect(x + bw, y + bw, w - bw * 2, 2.2f, withAlpha(b.accent ? C_GOLD : C_CYAN, 0.6f));
        }
        if (b.icon >= 0) {
            float isz = std::min(w, h) - 8.0f;
            icon(b.icon, x + (w - isz) * 0.5f, y + (h - isz) * 0.5f - 0.5f, isz, b.enabled ? 0xFFFFFFFFu : R(156, 166, 178, 205));
        }
        if (b.count > 1) {
            std::string cs = std::to_string(b.count);
            const float fs = 1.18f;
            float ty = y + h - 4.0f - 7.8f * fs;
            text(cs, x + w - 4.0f + 1.0f, ty + 1.0f, fs, R(0, 0, 0, 215), 2);
            text(cs, x + w - 4.0f, ty, fs, R(248, 250, 252, 248), 2);
        }
    } else if (b.style == 4) {
        bool canCraft = (b.tint == 0xFF9AE8C8u);
        uint32_t fill = b.selected ? R(24, 72, 86, 246) : (canCraft ? R(16, 34, 44, 234) : R(15, 24, 35, 226));
        uint32_t border = b.selected ? C_GOLD : R(62, 94, 116, 220);
        rect(x, y, w, h, border);
        rect(x + 1.2f, y + 1.2f, w - 2.4f, h - 2.4f, fill);
        if (b.selected) rect(x + 1.2f, y + 1.2f, 4.2f, h - 2.4f, C_GOLD);
        float isz = 25;
        if (b.icon >= 0) icon(b.icon, x + 8, y + (h - isz) * 0.5f, isz, 0xFFFFFFFFu);
        uint32_t lc = b.selected ? R(255, 244, 212) : (canCraft ? R(232, 242, 247) : R(188, 202, 214, 240));
        uint32_t sc = canCraft ? R(160, 234, 186, 242) : R(160, 176, 190, 232);
        text(b.label, x + 39, y + 4.0f, 1.32f, lc, 0, w - 45);
        text(b.sub, x + 39, y + 20.6f, 0.95f, sc, 0, w - 45);
    } else if (b.style == 99) {
        return; // carte de monde dessinée sur mesure
    }
}

void Game::drawButtons(int styleFilter) {
    for (const auto& b : uiButtons_) {
        if (b.style != styleFilter) continue;
        drawButton(b);
    }
}

void Game::drawPanel(float x, float y, float w, float h, uint32_t accent) {
    rect(x + 5, y + 7, w, h, R(0, 0, 0, 90));
    rect(x, y, w, h, R(92, 124, 144, 235));
    rect(x + 2, y + 2, w - 4, h - 4, R(9, 17, 27, 246));
    rectGrad(x + 2, y + 2, w - 4, 46, R(32, 58, 78, 120), R(32, 58, 78, 0));
    rect(x + 2, y + 2, w - 4, 2.6f, accent);
    // coins décoratifs
    rect(x, y, 14, 1.8f, accent); rect(x, y, 1.8f, 14, accent);
    rect(x + w - 14, y, 14, 1.8f, accent); rect(x + w - 1.8f, y, 1.8f, 14, accent);
    rect(x, y + h - 1.8f, 14, 1.8f, withAlpha(accent, 0.6f)); rect(x + w - 14, y + h - 1.8f, 14, 1.8f, withAlpha(accent, 0.6f));
}

// ---------------------------------------------------------------------------
// HUD de jeu
// ---------------------------------------------------------------------------
void Game::drawHotbar() {
    const float W = uiW_, H = uiH_;
    // Voile inférieur : la barre rapide reste lisible sur tous les terrains.
    rectGrad(0, H - 96, W, 96, R(4, 8, 14, 0), R(4, 8, 14, 175));
    const float total = 9 * 44 + 8 * 3;
    const float hx = std::round(W * 0.5f - total * 0.5f), hy = H - 56;
    if (state_ == GameState::Playing) {
        for (const auto& b : uiButtons_) if (b.style == 1) drawButton(b);
    } else {
        for (int i = 0; i < 9; ++i) {
            int icon = -1, cnt = 0;
            if (!inv_.slots[i].empty()) { icon = inv_.slots[i].id < ITEM_COUNT ? int(itemDef(inv_.slots[i].id).icon) : -1; cnt = inv_.slots[i].count; }
            UIButton b; b.style = 1; b.r = {hx + i * 47, hy, 42, 42}; b.icon = icon; b.count = cnt; b.selected = (inv_.selected == i); b.enabled = true;
            drawButton(b);
        }
    }
    // Nom de l'objet tenu
    std::string heldName = inv_.held().empty() ? "Main nue" : itemDef(inv_.held().id).name;
    rect((W - textW(heldName, 1.24f)) * 0.5f - 9, H - 80, textW(heldName, 1.24f) + 18, 17, R(6, 12, 20, 130));
    text(heldName, W * 0.5f + 1.2f, H - 78 + 1.2f, 1.24f, R(0, 0, 0, 200), 1);
    text(heldName, W * 0.5f, H - 78, 1.24f, R(242, 246, 249, 245), 1);
}

void Game::renderHud() {
    const float W = uiW_, H = uiH_;
    // Effets d'ambiance plein écran discrets
    if (cold_ > 45.0f && state_ == GameState::Playing && !creative_) {
        float a = clampf((cold_ - 45.0f) / 55.0f, 0.0f, 1.0f) * 62.0f;
        uint32_t ice = R(156, 208, 255, uint8_t(a));
        uint32_t clear = R(156, 208, 255, 0);
        rectGrad(0, 0, 90, H, ice, clear);
        for (int i = 0; i < 6; ++i) {
            float t = float(i) / 6.0f;
            rect(0, 0, 90 * (1.0f - t * 0.85f), H, R(156, 208, 255, uint8_t(a * 0.16f)));
            rect(W - 90 * (1.0f - t * 0.85f), 0, 90 * (1.0f - t * 0.85f), H, R(156, 208, 255, uint8_t(a * 0.16f)));
        }
        rectGrad(0, 0, W, 46, ice, clear);
    }
    if (health_ < 28.0f && state_ == GameState::Playing && !creative_) {
        float a = (1.0f - health_ / 28.0f) * 46.0f;
        for (int i = 0; i < 5; ++i) {
            float k = 1.0f - float(i) / 5.0f;
            rect(0, 0, W, 26 * k, R(206, 44, 44, uint8_t(a * 0.18f)));
            rect(0, H - 26 * k, W, 26 * k, R(206, 44, 44, uint8_t(a * 0.18f)));
        }
    }

    // --- panneau de statistiques (haut gauche)
    const float px = 22, py = 18, pw = 292, rowH = 27;
    const float ph = 15 + 4 * rowH + 5;
    rect(px + 2.5f, py + 3.5f, pw, ph, R(0, 0, 0, 72));
    rect(px, py, pw, ph, R(96, 134, 156, 220));
    rectGrad(px + 1.6f, py + 1.6f, pw - 3.2f, ph - 3.2f, R(18, 36, 52, 232), R(8, 16, 26, 222));
    rect(px + 1.6f, py + 1.6f, pw - 3.2f, 2.0f, R(124, 234, 246, 90));
    auto statRow = [&](int row, int ic, const char* label, float value, float maxV, uint32_t color, uint32_t icol) {
        float y = py + 10 + row * rowH;
        float ix = px + 11;
        icon(ic, ix, y - 1.0f, 20, icol);
        text(label, ix + 25, y + 3.2f, 1.05f, R(214, 226, 236, 244), 0);
        float bx = px + 90, bw = 154, bh = 12;
        rect(bx, y + 2.0f, bw, bh, R(66, 98, 120, 230));
        rect(bx + 1.3f, y + 3.3f, bw - 2.6f, bh - 2.6f, R(5, 10, 17, 240));
        float f = clampf(value / std::max(1.0f, maxV), 0.0f, 1.0f);
        if (f > 0.003f) {
            rect(bx + 2.2f, y + 4.2f, (bw - 4.4f) * f, bh - 4.4f, color);
            rectGrad(bx + 2.2f, y + 4.2f, (bw - 4.4f) * f, (bh - 4.4f) * 0.5f, withAlpha(R(255, 255, 255), 0.30f), withAlpha(R(255, 255, 255), 0.0f));
        }
        char vb[16]; std::snprintf(vb, sizeof(vb), "%d", int(std::round(value)));
        text(vb, px + pw - 12, y + 3.0f, 1.18f, R(244, 248, 251, 248), 2);
    };
    statRow(0, ICON_HEART, "Santé", health_, 100.0f, R(228, 88, 84), R(248, 128, 120));
    statRow(1, ICON_FOOD, "Faim", food_, 100.0f, R(224, 166, 74), R(248, 200, 114));
    statRow(2, ICON_SEVE, "Sève", seve_, 100.0f, R(72, 192, 216), R(128, 238, 250));
    statRow(3, ICON_MOON, "Froid", cold_, 100.0f, cold_ > 70 ? R(110, 150, 244) : R(98, 162, 232), cold_ > 60 ? C_ICE : R(184, 210, 242));

    // --- panneau jour / phase (haut centre)
    const float tw = 292, tx = std::round(W * 0.5f - tw * 0.5f), ty = 18, th = 38;
    rect(tx + 2.5f, ty + 3.5f, tw, th, R(0, 0, 0, 72));
    rect(tx, ty, tw, th, R(96, 134, 156, 220));
    rectGrad(tx + 1.6f, ty + 1.6f, tw - 3.2f, th - 3.2f, R(18, 36, 52, 236), R(8, 16, 26, 226));
    bool isNight = dayFactor_ < 0.35f;
    icon(isNight ? ICON_MOON : ICON_SUN, tx + 11, ty + 7, 24, isNight ? R(196, 220, 252) : R(250, 212, 118));
    text("Jour " + std::to_string(dayCount_), tx + 43, ty + 10.2f, 1.36f, C_TEXT, 0);
    text(phaseName(), tx + tw - 12, ty + 10.6f, 1.24f, isNight ? C_ICE : C_GOLD, 2);
    float dayProgress = timeOfDay_;
    rect(tx + 3, ty + th - 4.6f, tw - 6, 3.0f, R(24, 42, 58, 220));
    if (dayProgress > 0.004f) rect(tx + 3, ty + th - 4.6f, (tw - 6) * dayProgress, 3.0f, withAlpha(C_GOLD, 0.80f));
    // petits repères aube / midi / crépuscule sur la barre du jour
    for (float mark : {0.25f, 0.5f, 0.75f}) rect(tx + 3 + (tw - 6) * mark, ty + th - 5.4f, 1.2f, 4.6f, R(230, 238, 244, 130));

    float badgeY = ty + th + 5;
    if (inDome_) {
        rect(tx, badgeY, tw, 26, R(64, 164, 182, 235));
        rect(tx + 1.4f, badgeY + 1.4f, tw - 2.8f, 23.2f, R(12, 46, 58, 240));
        icon(ICON_EYE, tx + 9, badgeY + 4, 18, C_CYAN);
        text("Dôme d'Écho — protégé", tx + 32, badgeY + 6.8f, 1.02f, R(190, 244, 250, 246), 0);
        rect(tx + tw - 34, badgeY + 10, 22, 5, R(60, 110, 128, 225));
        float pulse = 0.5f + 0.5f * std::sin(worldTime_ * 3.0f);
        rect(tx + tw - 33, badgeY + 11, 20 * (0.35f + 0.65f * clampf(seve_ / 100.0f + 0.2f * pulse, 0, 1)), 3, C_CYAN);
        badgeY += 29;
    } else if (creative_) {
        rect(tx, badgeY, tw, 24, R(164, 132, 70, 235));
        rect(tx + 1.4f, badgeY + 1.4f, tw - 2.8f, 21.2f, R(44, 36, 18, 238));
        icon(ICON_STAR, tx + 10, badgeY + 4, 16, C_GOLD);
        text("Mode créatif — vol libre", tx + 32, badgeY + 6.0f, 1.0f, C_GOLD, 0);
        badgeY += 27;
    }

    // --- messages (toasts) : sous le panneau de statistiques pour ne jamais le recouvrir
    {
        float y = py + ph + 8;
        int shown = 0;
        for (auto it = toasts_.rbegin(); it != toasts_.rend() && shown < 4; ++it) {
            if (it->age > 6.0f) continue;
            float fade = clampf(it->age / 0.15f, 0.0f, 1.0f) * clampf(1.0f - (it->age - 4.4f) / 1.6f, 0.0f, 1.0f);
            if (fade <= 0.01f) continue;
            float size = 1.12f;
            float twd = std::min(W - 100.0f, textW(it->text, size));
            float bx = std::round(W * 0.5f - twd * 0.5f - 15), bh = 24;
            rect(bx + 2, y + 2, twd + 30, bh, withAlpha(R(0, 0, 0), 0.35f * fade));
            rect(bx, y, twd + 30, bh, withAlpha(R(8, 16, 26), 0.86f * fade));
            rect(bx, y, 2.8f, bh, withAlpha(it->color, 0.90f * fade));
            text(it->text, W * 0.5f, y + 6.0f, size, withAlpha(it->color, fade), 1, W - 110);
            y += bh + 4;
            ++shown;
        }
    }

    // --- crosshair, cible et invite contextuelle (uniquement en jeu)
    if (state_ == GameState::Playing) {
        float cx = W * 0.5f, cy = H * 0.5f;
        bool targetEntity = hitEntityValid_ && hitEntityIndex_ >= 0;
        uint32_t cc = targetEntity ? R(255, 182, 126, 240) : R(248, 250, 252, 232);
        auto cross = [&](uint32_t c) {
            rect(cx - 11.0f, cy - 0.9f, 7.0f, 1.8f, c); rect(cx + 4.0f, cy - 0.9f, 7.0f, 1.8f, c);
            rect(cx - 0.9f, cy - 11.0f, 1.8f, 7.0f, c); rect(cx - 0.9f, cy + 4.0f, 1.8f, 7.0f, c);
            rect(cx - 1.6f, cy - 1.6f, 3.2f, 3.2f, c);
        };
        cross(R(0, 0, 0, 165));
        cross(cc);
        std::string target;
        if (targetEntity) target = creatureName(entities_.entities()[hitEntityIndex_].type);
        else if (hit_.hit) target = blockDef(hit_.blockId).name;
        if (!target.empty()) {
            float twd = textW(target, 1.24f);
            rect(cx - twd * 0.5f - 10, cy + 20, twd + 20, 22, R(6, 12, 20, 155));
            text(target, cx, cy + 25.8f, 1.24f, targetEntity ? R(255, 214, 174, 248) : R(244, 248, 251, 246), 1);
        }
        if (breakHeld_ && breakProgress_ > 0 && hit_.hit) {
            float total = std::max(0.01f, blockBreakTime(world_.getBlock(hit_.block.x, hit_.block.y, hit_.block.z), tiers_.pick));
            float f = clampf(breakProgress_ / total, 0, 1);
            rect(cx - 32, cy + 45, 64, 5, R(8, 14, 22, 200));
            rect(cx - 31, cy + 46, 62 * f, 3, C_GOLD);
        }
        // invite d'Écho
        std::string hint; uint32_t hc = C_CYAN;
        if (echoAction_ == EchoAction::WeaveReady) { hint = "Tisser : E / bouton Tisser — relier cette balise"; hc = C_CYAN; }
        else if (echoAction_ == EchoAction::SurgeReady) {
            char hb[192];
            if (elanCd_ > 0.0f) std::snprintf(hb, sizeof(hb), "Élan : recharge %.0f s", std::ceil(elanCd_));
            else if (!creative_ && seve_ < 15.0f) std::snprintf(hb, sizeof(hb), "Élan : Sève insuffisante (15 requis)");
            else std::snprintf(hb, sizeof(hb), "Élan : E / bouton Élan — 15 Sève");
            hint = hb; hc = C_GOLD;
        } else if (echoAction_ == EchoAction::WeaveTooFar) { hint = "Balise isolée : posez une 2e Balise d'Écho à moins de 28 blocs"; hc = C_ORANGE; }
        if (!hint.empty()) {
            float size = 1.12f; float twd = std::min(W - 100.0f, textW(hint, size));
            float bx = W * 0.5f - twd * 0.5f - 16, by = cy + 70;
            rect(bx, by, twd + 32, 27, R(7, 14, 24, 198));
            rect(bx, by, 2.8f, 27, hc);
            text(hint, W * 0.5f, by + 7.0f, size, hc, 1, W - 110);
        }
    }

    drawHotbar();

    if (state_ == GameState::Playing) {
        drawButtons(3);
        if (saveFlash_ > 0.0f) {
            // Affiché sous les boutons du HUD (haut droite), loin des contrôles tactiles.
            float a = clampf(saveFlash_ / 0.6f, 0.0f, 1.0f);
            float wd = textW(saveFlashMsg_, 1.0f);
            float fx = W - 32 - wd - 26, fy = 72;
            rect(fx, fy, wd + 26, 24, withAlpha(R(8, 16, 26), 0.82f * a));
            rect(fx, fy, 2.4f, 24, withAlpha(C_GREEN, 0.85f * a));
            renderer_.uiDisc((fx + 13) * uiScale_, (fy + 12) * uiScale_, 3.2f * uiScale_, withAlpha(C_GREEN, a));
            text(saveFlashMsg_, W - 32, fy + 6.5f, 1.0f, withAlpha(C_GREEN, a), 2);
        }
        if (!touchControlsVisible_) {
            text("ZQSD/WASD : bouger • Espace : sauter • E : interagir • F/clic droit : poser • Tab : sac • Échap : pause • F3 : diagnostic",
                 26, H - 18, 0.98f, R(214, 228, 240, 225), 0, W - 52);
        }
    }
}

void Game::renderTouchControls() {
    const float H = uiH_;
    auto held = [&](int buttonId) {
        for (const auto& [id, r] : touchRoles_) if (r.type == 2 && r.button == buttonId) return true;
        return false;
    };
    // --- joystick virtuel (toujours ancré en bas à gauche, déplacement fluide)
    Vec2 base = touchJoystickActive_ ? touchJoyAnchor_ : Vec2{86.0f, H - 96.0f};
    float s = uiScale_;
    uint32_t ringCol = touchJoystickActive_ ? R(140, 244, 255, 245) : R(200, 232, 246, 195);
    renderer_.uiDisc(base.x * s, (base.y + 2.0f) * s, 63 * s, R(0, 0, 0, 85));
    renderer_.uiDisc(base.x * s, base.y * s, 60 * s, R(8, 18, 30, 155));
    renderer_.uiDisc(base.x * s, base.y * s, 45 * s, R(124, 234, 246, 22));
    renderer_.uiRing(base.x * s, base.y * s, 62 * s, 58 * s, ringCol);
    renderer_.uiRing(base.x * s, base.y * s, 44 * s, 42.4f * s, R(206, 230, 242, 100));
    // direction cardinales
    renderer_.uiDisc((base.x) * s, (base.y - 45) * s, 2.7f * s, withAlpha(ringCol, 0.82f));
    renderer_.uiDisc((base.x) * s, (base.y + 45) * s, 2.7f * s, withAlpha(ringCol, 0.82f));
    renderer_.uiDisc((base.x - 45) * s, (base.y) * s, 2.7f * s, withAlpha(ringCol, 0.82f));
    renderer_.uiDisc((base.x + 45) * s, (base.y) * s, 2.7f * s, withAlpha(ringCol, 0.82f));
    float kx = base.x + touchJoyVec_.x * 53.0f, ky = base.y + touchJoyVec_.y * 53.0f;
    renderer_.uiDisc(kx * s, (ky + 2.2f) * s, 26 * s, R(0, 0, 0, 95));
    uint32_t knobCol = touchJoystickActive_ ? R(52, 164, 188, 250) : R(36, 88, 110, 228);
    renderer_.uiDisc(kx * s, ky * s, 25 * s, knobCol);
    renderer_.uiRing(kx * s, ky * s, 26.5f * s, 23.6f * s, touchJoystickActive_ ? R(196, 250, 255, 250) : R(184, 222, 236, 215));
    renderer_.uiDisc(kx * s, (ky - 3.2f) * s, 13 * s, R(170, 236, 248, 56));
    text("Déplacer", base.x + 1.0f, base.y + 66.0f + 1.0f, 1.02f, R(0, 0, 0, 200), 1);
    text("Déplacer", base.x, base.y + 66.0f, 1.02f, R(236, 244, 249, 240), 1);

    // --- boutons d'action
    for (const auto& b : touchButtons_) {
        bool act = held(b.id);
        if (b.id == TB_JUMP && touchJumpHeld_) act = true;
        if (b.id == TB_DESCEND && touchDescendHeld_) act = true;
        if (b.id == TB_USE && touchUseHeld_) act = true;
        if (b.id == TB_ATTACK && touchAttackHeld_) act = true;
        float r = b.r;
        uint32_t edge = !b.enabled ? R(104, 118, 132, 170) : (b.color ? withAlpha(b.color, 0.98f) : (b.id == TB_ATTACK ? R(250, 222, 152, 245) : R(132, 240, 252, 238)));
        renderer_.uiDisc(b.cx * s, (b.cy + 2.8f) * s, (r + 1.5f) * s, R(0, 0, 0, 95));
        uint32_t fill = act ? R(42, 126, 142, 252) : R(12, 28, 42, 224);
        if (!b.enabled) fill = R(20, 28, 36, 170);
        renderer_.uiDisc(b.cx * s, b.cy * s, r * s, fill);
        renderer_.uiDisc(b.cx * s, (b.cy - r * 0.30f) * s, r * 0.62f * s, act ? R(190, 244, 250, 28) : R(180, 220, 236, 18));
        renderer_.uiRing(b.cx * s, b.cy * s, (r + 2.6f) * s, (r - 0.4f) * s, edge);
        float isz = r * (b.enabled ? 1.14f : 1.0f);
        icon(b.icon, b.cx - isz * 0.5f, b.cy - isz * 0.5f, isz, b.enabled ? (act ? C_TEXT : R(240, 247, 250, 245)) : R(146, 158, 170, 180));
        if (!b.label.empty()) {
            uint32_t lc = !b.enabled ? R(146, 158, 170, 195) : (act ? C_GOLD : R(240, 246, 250, 242));
            float ly = (b.id == TB_DESCEND) ? b.cy + r + 1.0f : b.cy + r + 2.4f;
            text(b.label, b.cx + 1.0f, ly + 1.0f, 1.0f, R(0, 0, 0, 190), 1);
            text(b.label, b.cx, ly, 1.0f, lc, 1);
        }
    }
}

// ---------------------------------------------------------------------------
// Pause
// ---------------------------------------------------------------------------
void Game::renderPause() {
    const float W = uiW_, H = uiH_;
    const float pw = 476, ph = 388, px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_PAUSE, px + 22, py + 12, 34, C_GOLD);
    text("PAUSE", px + 64, py + 14, 2.3f, C_GOLD, 0);
    char sub[160];
    std::snprintf(sub, sizeof(sub), "Aetheria — Sève & Échos • %d/%d biomes", discoveredBiomeCount(), int(Biome::Count));
    text(sub, px + 66, py + 44, 0.96f, C_DIM, 0, pw - 96);
    rect(px + 22, py + 64, pw - 44, 1, R(88, 122, 144, 180));
    char b[200];
    std::snprintf(b, sizeof(b), "Jour %u • %s • Graine %u", dayCount_, phaseName(), world_.seed());
    text(b, px + 24, py + 72, 0.96f, R(214, 226, 236, 242), 0, pw - 130);
    if (saveFlash_ > 0.0f) {
        float a = clampf(saveFlash_ / 0.6f, 0, 1);
        text("Sauvegardé", px + pw - 24, py + 72, 0.96f, withAlpha(C_GREEN, a), 2);
    }
    drawButtons(0);
    text("Sauvegarde automatique en quittant vers le menu.", px + pw * 0.5f, py + ph - 40, 0.92f, R(170, 190, 208, 232), 1, pw - 40);
}

// ---------------------------------------------------------------------------
// Inventaire (Sac, Artisanat, Écho, Créatif)
// ---------------------------------------------------------------------------
void Game::renderInventory() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 6);
    drawPanel(px, py, pw, ph, invTab_ == InvTab::Craft ? C_GOLD : C_CYAN);
    drawButtons(2);
    drawButtons(3);
    switch (invTab_) {
        case InvTab::Bag: renderInvBag(); break;
        case InvTab::Craft: renderInvCraft(); break;
        case InvTab::Echo: renderInvEcho(); break;
        case InvTab::Creative: renderInvCreative(); break;
    }
}

static const char* pickTierName(int t) {
    static const char* n[4] = {"Mains nues", "Pierre", "Fer", "Aether"};
    return n[std::clamp(t, 0, 3)];
}
static const char* armorTierName(int t) {
    static const char* n[4] = {"Sans armure", "Fibre d'Éther", "Fer", "Aether"};
    return n[std::clamp(t, 0, 3)];
}

void Game::renderInvBag() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 6);
    text("Sac", px + 26, py + 14, 2.05f, C_TEXT, 0);
    text("Touchez un objet puis une autre case pour échanger", px + 96, py + 22, 0.98f, C_DIM, 0, pw * 0.5f);
    drawButtons(1);
    float gx = px + 30, gy = py + 76;
    float lowY = gy + 3 * 45 + 24;
    text("Sac (27 cases)", gx + 2, gy - 16, 0.92f, C_MUTED, 0);
    rect(gx, lowY - 10, 9 * 45 - 3, 1, R(82, 116, 138, 185));
    text("Barre rapide", gx + 2, lowY - 24, 0.9f, C_MUTED, 0);

    // colonne de droite : détail + équipement
    const float corridor = gx + 9 * 45 - 3;
    float dx = corridor + 22, dw = px + pw - 24 - dx, dy = py + 62;
    rect(dx, dy, dw, 160, R(70, 104, 126, 225));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, 157.2f, R(8, 16, 26, 236));
    rectGrad(dx + 1.4f, dy + 1.4f, dw - 2.8f, 42, R(30, 56, 78, 90), R(30, 56, 78, 0));
    int di = invSelectedSlot_ >= 0 ? invSelectedSlot_ : inv_.selected;
    const ItemStack& st = inv_.slots[di];
    if (!st.empty()) {
        const ItemDef& def = itemDef(st.id);
        icon(def.icon, dx + 16, dy + 15, 62, 0xFFFFFFFFu);
        text(def.name, dx + 88, dy + 13, 1.68f, C_GOLD, 0, dw - 100);
        text(di == inv_.selected ? "Objet tenu (barre rapide)" : "Case du sac", dx + 88, dy + 38, 0.96f, C_DIM, 0, dw - 100);
        const char* kind = def.placeBlock ? "Bloc plaçable" : ((def.food || def.seve) ? "Consommable" : "Ressource / composant");
        text(kind, dx + 88, dy + 56, 1.0f, R(214, 228, 240, 242), 0, dw - 100);
        char line[200];
        std::snprintf(line, sizeof(line), "Quantité : %d / %d", int(st.count), int(def.maxStack));
        text(line, dx + 18, dy + 92, 1.02f, C_TEXT, 0);
        if (def.food || def.seve) {
            std::snprintf(line, sizeof(line), "Effets : +%d faim%s", int(def.food), def.seve ? (std::string(", +") + std::to_string(int(def.seve)) + " Sève").c_str() : "");
            text(line, dx + 18, dy + 111, 0.98f, C_GREEN, 0, dw - 30);
            text("Utilisez F / bouton Manger pour consommer.", dx + 18, dy + 131, 0.94f, C_DIM, 0, dw - 30);
        } else if (def.placeBlock == BLOCK_BEACON) {
            text("À poser puis à tisser avec une autre balise (28 blocs max).", dx + 18, dy + 113, 0.94f, C_CYAN, 0, dw - 30);
        } else if (def.placeBlock == BLOCK_CRAFT_TABLE) {
            text("Débloque les recettes avancées dans un rayon de 5 blocs.", dx + 18, dy + 113, 0.94f, C_ORANGE, 0, dw - 30);
        } else if (def.placeBlock) {
            text("Utilisez F / bouton Poser pour placer ce bloc.", dx + 18, dy + 113, 0.94f, C_DIM, 0, dw - 30);
        }
    } else {
        icon(ICON_SACK, dx + 18, dy + 20, 54, R(158, 184, 202, 220));
        text("Case vide", dx + 88, dy + 20, 1.62f, C_DIM, 0);
        text("Sélectionnez un objet pour voir ses détails.", dx + 88, dy + 48, 0.98f, C_MUTED, 0, dw - 100);
    }
    // Équipement
    float ey = dy + 176;
    text("Équipement", dx, ey, 1.34f, C_GOLD, 0);
    rect(dx, ey + 20, dw, 1, R(82, 116, 138, 180));
    const int eIcons[3] = {ICON_PICK, ICON_SWORD, ICON_ARMOR};
    const char* eLabels[3] = {"Pioche", "Épée", "Armure"};
    const char* eValues[3] = {pickTierName(tiers_.pick), pickTierName(tiers_.sword), armorTierName(tiers_.armor)};
    for (int i = 0; i < 3; ++i) {
        float ry = ey + 28 + i * 29;
        rect(dx, ry, dw, 24, R(13, 26, 40, 200));
        icon(eIcons[i], dx + 7, ry + 3, 19, i == 2 ? R(158, 226, 244) : C_GOLD);
        text(eLabels[i], dx + 32, ry + 6.0f, 1.02f, R(208, 222, 236, 242), 0);
        text(eValues[i], dx + dw - 9, ry + 6.0f, 1.02f, (eValues[i][0] == 'M' || eValues[i][0] == 'S') ? C_DIM : C_CYAN, 2, dw - 100);
    }
    text("Améliorez pioche, épée et armure dans l'onglet Artisanat.", dx, ey + 122, 0.94f, C_MUTED, 0, dw);
}

void Game::renderInvCraft() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 6);
    const float rowW = pw * 0.50f;
    text("Artisanat", px + 26, py + 14, 2.05f, C_TEXT, 0);
    const Recipe* rs = recipes();
    int visCount = 0; for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) ++visCount;
    int pages = std::max(1, (visCount + 7) / 8);
    char pb[64]; std::snprintf(pb, sizeof(pb), "Page %d/%d • %d recettes", recipePage_ + 1, pages, visCount);
    text(pb, px + 24 + rowW - 88, py + 23, 0.94f, C_DIM, 2);
    if (selectedRecipe_ < 0 || selectedRecipe_ >= recipeCount() || !recipeVisible(rs[selectedRecipe_], tiers_)) {
        for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) { selectedRecipe_ = i; break; }
    }
    drawButtons(4);
    // détail à droite
    const float dx = px + rowW + 34, dw = px + pw - 24 - dx, dy = py + 52, dh = ph - 52 - 72;
    rect(dx, dy, dw, dh, R(70, 104, 126, 225));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, dh - 2.8f, R(8, 16, 26, 238));
    auto wrap = [&](const std::string& s, float x, float& y, float pxSize, float maxW, uint32_t col, int maxLines) {
        float lineH = pxSize * 12.8f;
        std::string line; int lines = 0;
        size_t i = 0;
        auto flush = [&]() { if (!line.empty() && lines < maxLines) { text(line, x, y, pxSize, col, 0, maxW); y += lineH; line.clear(); ++lines; } };
        while (i < s.size() && lines < maxLines) {
            size_t j = s.find(' ', i); if (j == std::string::npos) j = s.size();
            std::string word = s.substr(i, j - i);
            std::string test = line.empty() ? word : line + " " + word;
            if (textW(test, pxSize) > maxW && !line.empty()) { flush(); line = word; }
            else line = test;
            i = j + 1;
        }
        flush();
    };
    if (selectedRecipe_ >= 0 && selectedRecipe_ < recipeCount()) {
        const Recipe& r = rs[selectedRecipe_];
        bool nearTable = nearCraftTable();
        int oIcon = (r.kind == 1) ? int(r.icon) : int(itemDef(r.out).icon);
        icon(oIcon, dx + 16, dy + 12, 50, 0xFFFFFFFFu);
        text(r.name, dx + 80, dy + 12, 1.65f, C_GOLD, 0, dw - 92);
        text(r.kind == 1 ? "Amélioration d'équipement permanente" : "Recette d'objet", dx + 80, dy + 36, 0.95f, C_DIM, 0, dw - 92);
        std::string kindLine;
        if (r.kind == 0) kindLine = "Produit : " + std::to_string(int(r.outCount)) + " x " + itemDef(r.out).name;
        else kindLine = recipeIngredientsText(r, tiers_);
        text(kindLine, dx + 80, dy + 53, 0.94f, R(214, 228, 240, 242), 0, dw - 92);
        rect(dx + 14, dy + 76, dw - 28, 1, R(82, 116, 138, 180));
        text(r.kind == 1 ? "Palier à atteindre" : "Ingrédients requis", dx + 18, dy + 84, 1.02f, C_TEXT, 0);
        if (r.kind == 1) {
            float y = dy + 104;
            icon(oIcon, dx + 18, y, 26, 0xFFFFFFFFu);
            text(recipeIngredientsText(r, tiers_), dx + 52, y + 4, 1.05f, C_TEXT, 0, dw - 66);
            y += 36;
            wrap("Remplace le palier précédent. Les recettes du palier suivant apparaissent ensuite.", dx + 18, y, 0.93f, dw - 36, C_DIM, 2);
            y += 6;
            wrap("Coût : voir la liste de gauche (ingrédients affichés).", dx + 18, y, 0.93f, dw - 36, C_DIM, 2);
        } else {
            float y = dy + 104;
            for (int i = 0; i < r.ingCount; ++i) {
                uint16_t iid = r.ings[i].id; int need = r.ings[i].count; int have = inv_.count(iid);
                bool ok = have >= need || creative_;
                icon(itemDef(iid).icon, dx + 18, y, 24, ok ? 0xFFFFFFFFu : R(208, 136, 136, 230));
                text(itemDef(iid).name, dx + 50, y + 2.0f, 1.02f, ok ? C_TEXT : R(240, 154, 148), 0, dw - 136);
                std::string cnt = std::to_string(have) + " / " + std::to_string(need);
                text(cnt, dx + dw - 16, y + 2.0f, 1.02f, ok ? C_GREEN : C_RED, 2);
                y += 28;
            }
        }
        // statut de l'établi
        float sy = dy + 196;
        if (creative_) {
            rect(dx + 16, sy, dw - 32, 26, R(18, 48, 38, 230));
            icon(ICON_STAR, dx + 22, sy + 5, 17, C_GOLD);
            text("Mode créatif : ingrédients ignorés et établi inutile.", dx + 44, sy + 7.0f, 0.96f, C_GREEN, 0, dw - 66);
        } else if (r.needsTable && !nearTable) {
            rect(dx + 16, sy, dw - 32, 26, R(56, 40, 22, 230));
            icon(ICON_LOCK, dx + 22, sy + 5, 17, C_ORANGE);
            text("Établi d'Écho requis à proximité (rayon 5 blocs).", dx + 44, sy + 7.0f, 0.96f, C_ORANGE, 0, dw - 66);
        } else {
            rect(dx + 16, sy, dw - 32, 26, R(16, 44, 44, 230));
            icon(ICON_HAND, dx + 22, sy + 5, 17, C_CYAN);
            text(r.needsTable ? "Établi d'Écho à proximité — recette débloquée." : "Recette de base — aucun établi requis.", dx + 44, sy + 7.0f, 0.96f, C_CYAN, 0, dw - 66);
        }
        if (!craftMessage_.empty() && craftMessageTimer_ > 0) {
            bool ok = craftMessage_.rfind("Fabriqué", 0) == 0;
            text(craftMessage_, dx + 18, sy + 36, 1.0f, ok ? C_GREEN : C_ORANGE, 0, dw - 36);
        }
    }
    drawButtons(0);
}

void Game::renderInvEcho() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 6);
    float lx = px + 26, ly = py + 16, lw = pw * 0.54f - 40;
    icon(ICON_EYE, lx, ly - 1, 24, C_CYAN);
    text("Tissage d'Écho", lx + 30, ly, 1.9f, C_TEXT, 0);
    ly += 40;
    auto wrap = [&](const std::string& s, float x, float& y, float pxSize, float maxW, uint32_t col, int maxLines) {
        float lineH = pxSize * 12.8f;
        std::string line; int lines = 0; size_t i = 0;
        auto flush = [&]() { if (!line.empty() && lines < maxLines) { text(line, x, y, pxSize, col, 0, maxW); y += lineH; line.clear(); ++lines; } };
        while (i < s.size() && lines < maxLines) {
            size_t j = s.find(' ', i); if (j == std::string::npos) j = s.size();
            std::string word = s.substr(i, j - i);
            std::string test = line.empty() ? word : line + " " + word;
            if (textW(test, pxSize) > maxW && !line.empty()) { flush(); line = word; }
            else line = test;
            i = j + 1;
        }
        flush();
    };
    wrap("Les Balises d'Écho sont le cœur d'Aetheria. Posez-en au moins deux, approchez-vous de l'une d'elles puis utilisez Tisser (bouton Tisser ou touche E).", lx, ly, 1.02f, lw, R(232, 240, 246, 244), 4);
    wrap("Deux balises distantes de 28 blocs au plus se relient (2 liens maximum par balise). Dès qu'elles sont liées, elles déploient un dôme protecteur de 8 blocs de rayon.", lx, ly, 1.02f, lw, R(210, 224, 236, 244), 4);
    ly += 4;
    // avantages du dôme
    float gy = ly;
    struct Adv { int icon; const char* t; uint32_t c; };
    const Adv advs[4] = {
        {ICON_HEART, "Régénération de la santé et de la Sève", C_GREEN},
        {ICON_MOON, "Protection contre le froid lunaire", C_ICE},
        {ICON_SWORD, "Les hostiles ralentissent, brûlent et n'apparaissent plus", C_ORANGE},
        {ICON_ELAN, "Élan : 15 Sève pour voyager entre balises liées (recharge 8 s)", C_CYAN},
    };
    rect(lx - 6, gy, lw + 12, 106, R(8, 18, 30, 190));
    rect(lx - 6, gy, 3.0f, 106, C_CYAN);
    for (int i = 0; i < 4; ++i) {
        float ry = gy + 9 + i * 23;
        icon(advs[i].icon, lx + 4, ry, 18, advs[i].c);
        text(advs[i].t, lx + 29, ry + 3.2f, 0.97f, R(228, 238, 246, 242), 0, lw - 30);
    }
    ly = gy + 116;
    wrap("Rappel : la Sève se régénère dans un dôme ; l'Élan relie toutes les balises de la même chaîne.", lx, ly, 0.93f, lw, C_DIM, 2);
    // colonne de droite : état du réseau
    float dx = px + pw * 0.56f, dw = px + pw - 24 - dx, dy = py + 48, dh = ph - 68;
    rect(dx, dy, dw, dh, R(70, 104, 126, 225));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, dh - 2.8f, R(8, 16, 26, 238));
    text("Réseau d'Écho", dx + 16, dy + 12, 1.4f, C_GOLD, 0);
    size_t totalB = world_.beacons().size(), activeB = world_.activeBeaconCount();
    size_t links = world_.beaconLinks().size();
    char sb[160];
    std::snprintf(sb, sizeof(sb), "Balises : %zu  •  Actives : %zu  •  Liens : %zu", totalB, activeB, links);
    text(sb, dx + 16, dy + 34, 0.95f, R(210, 226, 238, 242), 0, dw - 30);
    rect(dx + 14, dy + 50, dw - 28, 1, R(82, 116, 138, 180));
    text("Balises connues", dx + 16, dy + 58, 1.0f, C_CYAN, 0);
    struct BR { const Beacon* b; float d2; };
    std::vector<BR> list;
    for (const auto& [k, b] : world_.beacons()) {
        float dxp = b.pos.x + 0.5f - pos_.x, dzp = b.pos.z + 0.5f - pos_.z;
        list.push_back({&b, dxp * dxp + dzp * dzp});
    }
    std::sort(list.begin(), list.end(), [](const BR& a, const BR& b) { return a.d2 < b.d2; });
    float ry = dy + 78;
    const int maxRows = 7;
    float hy = dy + dh - 60;
    if (list.empty()) {
        icon(ICON_FILAMENT, dx + 16, ry + 2, 26, R(150, 178, 196, 215));
        text("Aucune balise posée.", dx + 50, ry + 3, 1.02f, C_DIM, 0);
        float wy = ry + 36;
        wrap("Fabriquez une Balise d'Écho (Établi requis), posez-la, puis posez-en une seconde à moins de 28 blocs pour former un dôme.", dx + 16, wy, 0.93f, dw - 32, C_MUTED, 5);
    } else {
        for (int i = 0; i < int(list.size()) && i < maxRows && ry + 26 < hy - 6; ++i) {
            const Beacon& b = *list[i].b;
            int nLinks = int(b.links.size());
            uint32_t dot = nLinks == 0 ? R(160, 176, 190) : (nLinks == 1 ? C_CYAN : C_GOLD);
            renderer_.uiDisc((dx + 21) * uiScale_, (ry + 8) * uiScale_, 3.4f * uiScale_, dot);
            char lb[96];
            std::snprintf(lb, sizeof(lb), "(%d, %d, %d)", b.pos.x, b.pos.y, b.pos.z);
            text(lb, dx + 34, ry + 1.5f, 0.98f, R(228, 238, 246, 244), 0, dw - 130);
            const char* status = nLinks == 0 ? "isolée" : (nLinks == 1 ? "1 lien" : "2 liens");
            text(status, dx + dw - 14, ry + 1.5f, 0.95f, dot, 2);
            float dist = std::sqrt(list[i].d2);
            char db[32]; std::snprintf(db, sizeof(db), "%.0f blocs", dist);
            text(db, dx + 34, ry + 14, 0.82f, C_MUTED, 0);
            ry += 27;
        }
        if (int(list.size()) > maxRows) {
            text("..." + std::to_string(int(list.size()) - maxRows) + " autres balises", dx + 16, ry + 1, 0.9f, C_MUTED, 0);
        }
    }
    // aide contextuelle en bas
    uint32_t hcol = C_CYAN;
    const char* htxt = "Approchez-vous d'une balise (6 blocs) pour la tisser ou utiliser l'Élan.";
    if (echoAction_ == EchoAction::WeaveReady) htxt = "Prêt : utilisez Tisser (E) pour relier cette balise à une balise libre.";
    else if (echoAction_ == EchoAction::SurgeReady) htxt = "Prêt : utilisez Élan (E) pour voyager vers une autre balise du réseau.";
    else if (echoAction_ == EchoAction::WeaveTooFar) { htxt = "Balise isolée : aucune balise libre à moins de 28 blocs."; hcol = C_ORANGE; }
    rect(dx + 12, hy, dw - 24, 50, withAlpha(R(20, 50, 64), 0.88f));
    rect(dx + 12, hy, 2.8f, 50, hcol);
    float ty = hy + 7;
    wrap(htxt, dx + 22, ty, 0.93f, dw - 46, hcol, 2);
    text("Utilisez l'onglet Artisanat pour fabriquer les balises.", dx + 22, hy + 34, 0.86f, C_DIM, 0, dw - 46);
    (void)H;
}

void Game::renderInvCreative() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 6);
    text("Palette créative", px + 26, py + 14, 2.05f, C_TEXT, 0);
    text("Touchez un objet pour l'ajouter à votre sac (pile complète).", px + 228, py + 22, 0.96f, C_DIM, 0, pw - 260);
    drawButtons(1);
    float ix = px + 30, iy = py + 184, iw = pw - 60, ih = 124;
    rect(ix, iy, iw, ih, R(70, 104, 126, 225));
    rect(ix + 1.4f, iy + 1.4f, iw - 2.8f, ih - 2.8f, R(8, 16, 26, 238));
    auto wrap = [&](const std::string& s, float x, float& y, float pxSize, float maxW, uint32_t col, int maxLines) {
        float lineH = pxSize * 12.8f;
        std::string line; int lines = 0; size_t i = 0;
        auto flush = [&]() { if (!line.empty() && lines < maxLines) { text(line, x, y, pxSize, col, 0, maxW); y += lineH; line.clear(); ++lines; } };
        while (i < s.size() && lines < maxLines) {
            size_t j = s.find(' ', i); if (j == std::string::npos) j = s.size();
            std::string word = s.substr(i, j - i);
            std::string test = line.empty() ? word : line + " " + word;
            if (textW(test, pxSize) > maxW && !line.empty()) { flush(); line = word; }
            else line = test;
            i = j + 1;
        }
        flush();
    };
    if (paletteLast_ >= 0 && paletteLast_ + 1 < ITEM_COUNT) {
        const ItemDef& def = itemDef(uint16_t(paletteLast_ + 1));
        icon(def.icon, ix + 16, iy + 14, 60, 0xFFFFFFFFu);
        text(def.name, ix + 88, iy + 12, 1.72f, C_GOLD, 0, iw - 104);
        const char* kind = def.placeBlock ? "Bloc plaçable" : ((def.food || def.seve) ? "Consommable" : "Ressource / composant");
        text(kind, ix + 88, iy + 36, 1.0f, C_CYAN, 0);
        const char* lb;
        if (def.placeBlock == BLOCK_BEACON) lb = "Poser deux balises puis Tisser pour créer un dôme et activer l'Élan.";
        else if (def.placeBlock) lb = "Bloc de construction — posez-le avec F ou le bouton Poser. Casse instantanée en créatif.";
        else lb = "Objet utilisable depuis la barre rapide (mangez avec F ou le bouton Manger).";
        float ty = iy + 55;
        wrap(lb, ix + 88, ty, 0.95f, iw - 104, R(214, 228, 240, 240), 2);
        if (craftMessageTimer_ > 0 && !craftMessage_.empty()) text(craftMessage_, ix + 88, iy + 98, 0.95f, C_GREEN, 0, iw - 104);
    } else {
        icon(ICON_STAR, ix + 18, iy + 18, 48, C_GOLD);
        text("Mode créatif", ix + 82, iy + 14, 1.6f, C_GOLD, 0);
        float ty = iy + 41;
        wrap("Vol libre (Sauter = monter, Maj/maintenir Bas = descendre), casse instantanée, artisanat gratuit et palettes d'objets illimitées. Touchez une icône ci-dessus pour vous équiper.", ix + 82, ty, 0.95f, iw - 100, R(218, 230, 242, 242), 4);
    }
    text("Le mode créatif se désactive depuis le menu Pause (Échap / bouton Pause).", px + pw - 32, py + ph - 28, 0.92f, C_DIM, 2, pw - 190);
    drawButtons(3);
}

// ---------------------------------------------------------------------------
// Écran de mort
// ---------------------------------------------------------------------------
void Game::renderDead() {
    const float W = uiW_, H = uiH_;
    const float pw = 430, ph = 300, px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_RED);
    icon(ICON_HEART, px + pw * 0.5f - 20, py + 16, 40, R(240, 118, 110));
    text("Vous avez succombé", px + pw * 0.5f, py + 60, 2.05f, R(248, 202, 194), 1);
    text("Cause : " + deathCause_, px + pw * 0.5f, py + 94, 1.2f, R(238, 220, 220, 240), 1);
    char line[160];
    std::snprintf(line, sizeof(line), "Jour %u • %s", dayCount_, phaseName());
    text(line, px + pw * 0.5f, py + 116, 0.98f, R(202, 186, 190, 235), 1);
    text("Inventaire conservé — vous réapparaîtrez au point d'apparition.", px + pw * 0.5f, py + 140, 0.96f, R(198, 184, 190, 232), 1, pw - 44);
    drawButtons(0);
}

// ---------------------------------------------------------------------------
// Paramètres
// ---------------------------------------------------------------------------
void Game::renderSettings() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 24.0f, 720.0f), ph = 488;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_GEAR, px + 22, py + 10, 32, C_GOLD);
    text("PARAMÈTRES", px + 64, py + 12, 2.15f, C_GOLD, 0);
    text("Réglages essentiels et avancés — chaque modification est appliquée et conservée immédiatement.", px + 26, py + 43, 0.95f, C_DIM, 0, pw - 52);
    rect(px + 26, py + 61, pw - 52, 1, R(88, 122, 144, 180));
    const char* labels[8] = {
        "Champ de vision", "Distance de rendu", "Sensibilité tactile", "Sensibilité souris",
        "Contrôles tactiles", "Axe Y inversé", "Horizon lointain (LOD)", "Effets ambiants"
    };
    const char* helps[8] = {
        "55° étroit • 95° très large",
        "2 à 16 chunks • LOD au-delà du détail",
        "Glisser à droite pour viser",
        "Souris et pavé tactile",
        "Joystick et boutons à l'écran",
        "Inverse le regard vertical (souris, tactile, manette)",
        "Prolonge le paysage jusqu'à l'horizon (montagnes, océans)",
        "Lucioles nocturnes, pollen doré, aurores et étoiles filantes"
    };
    char vals[8][48];
    std::snprintf(vals[0], sizeof(vals[0]), "%.0f°", fov_);
    std::snprintf(vals[1], sizeof(vals[1]), "%d chunk%s", renderDist_, renderDist_ > 1 ? "s" : "");
    std::snprintf(vals[2], sizeof(vals[2]), "x %.2f", touchSens_);
    std::snprintf(vals[3], sizeof(vals[3]), "x %.2f", mouseSens_);
    std::snprintf(vals[4], sizeof(vals[4]), "%s", touchMode_ == 0 ? "Auto" : (touchMode_ == 1 ? "Toujours" : "Masqué"));
    std::snprintf(vals[5], sizeof(vals[5]), "%s", invertY_ ? "Inversé" : "Normal");
    std::snprintf(vals[6], sizeof(vals[6]), "%s", horizonLod_ ? "Activé" : "Désactivé");
    std::snprintf(vals[7], sizeof(vals[7]), "%s", ambienceFx_ ? "Activés" : "Désactivés");
    const float rowH = 43, y0 = py + 68;
    for (int r = 0; r < 8; ++r) {
        float ry = y0 + r * rowH;
        rect(px + 20, ry, pw - 40, 39, R(13, 26, 40, 175));
        bool on = (r == 4 && touchMode_ != 2) || (r == 5 && invertY_) || (r == 6 && horizonLod_) || (r == 7 && ambienceFx_);
        rect(px + 20, ry, 3.2f, 39, r >= 4 ? (on ? C_GOLD : R(124, 234, 246, 140)) : R(124, 234, 246, 140));
        text(labels[r], px + 32, ry + 4.5f, 1.2f, C_TEXT, 0, 300);
        text(helps[r], px + 32, ry + 21.0f, 0.86f, R(184, 202, 218, 238), 0, 304);
        float vx = px + 340, vw = 128, vy = ry + 4.0f, vh = 31;
        rect(vx, vy, vw, vh, R(104, 150, 174, 235));
        rect(vx + 1.5f, vy + 1.5f, vw - 3, vh - 3, R(7, 14, 24, 242));
        text(vals[r], vx + vw * 0.5f, vy + vh * 0.5f - 5.0f * 1.16f + 1.0f, 1.16f, (r >= 4 && on) || r == 1 ? C_GOLD : C_TEXT, 1, vw - 12);
    }
    text("Le LOD lointain n'ajoute que quelques milliers de sommets : la fluidité reste prioritaire.", px + pw * 0.5f, py + ph - 73, 0.86f, R(174, 194, 212, 235), 1, pw - 40);
    drawButtons(3);
    drawButtons(0);
}

// ---------------------------------------------------------------------------
// Mondes & graines
// ---------------------------------------------------------------------------
static const char* phaseForTime(float t) {
    float sunH = std::sin((t - 0.25f) * 2.0f * PI);
    float df = smoothstepf(-0.12f, 0.16f, sunH);
    if (df < 0.16f) return "Nuit lunaire";
    if (t >= 0.20f && t < 0.31f) return "Aube";
    if (t >= 0.69f && t < 0.82f) return "Crépuscule";
    return "Jour";
}

// ---------------------------------------------------------------------------
// Atlas des biomes, Commandes & Statistiques (écrans annexes)
// ---------------------------------------------------------------------------
static const char* kBiomeDescriptions[12] = {
    "Étendues turquoise, varechs et nénuphars.",
    "Collines douces, hautes herbes, fleurs.",
    "Grands arbres d'or et lumibiches.",
    "Dunes, piliers de grès et cactus-lunes.",
    "Sommets enneigés et cristaux d'Aether.",
    "Basaltes brûlants et arbres calcinés.",
    "Sapins sombres, podzol givré, brumes.",
    "Herbes ocre, acacias et baobabs.",
    "Eaux stagnantes, palétuviers, roseaux.",
    "Cerisiers roses et clairières fleuries.",
    "Géants tropicaux, lianes et champignons.",
    "Neige, glace bleutée et silence blanc.",
};

void Game::renderAtlas() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 24.0f, 900.0f), ph = 470;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GREEN);
    icon(ICON_EYE, px + 20, py + 10, 34, C_GREEN);
    text("ATLAS DES BIOMES", px + 62, py + 11, 2.05f, C_GREEN, 0);
    int disc = 0;
    for (int i = 0; i < int(Biome::Count); ++i) if (discoveredBiomes_ & (1u << i)) ++disc;
    char sub[224];
    std::snprintf(sub, sizeof(sub), "%d / %d biomes découverts • %s", disc, int(Biome::Count),
                  settingsReturn_ == GameState::Paused ? "Explorez Aetheria pour tous les révéler." : "Chaque monde mêle 12 biomes uniques.");
    text(sub, px + 24, py + 44, 0.95f, C_DIM, 0, pw - 56);
    rect(px + 22, py + 62, pw - 44, 1, R(88, 122, 144, 180));
    const int cols = 3;
    const float gap = 8, mx = 22, top = py + 72;
    const float cardW = (pw - 2 * mx - gap * (cols - 1)) / cols;
    const float cardH = 80, rowGap = 6;
    auto tone = [](const Vec3& c, float m) {
        return R(uint8_t(clampf(c.x * m, 0.0f, 1.0f) * 235.0f), uint8_t(clampf(c.y * m, 0.0f, 1.0f) * 235.0f), uint8_t(clampf(c.z * m, 0.0f, 1.0f) * 235.0f));
    };
    for (int i = 0; i < int(Biome::Count) && i < 12; ++i) {
        int c = i % cols, r = i / cols;
        float x = px + mx + c * (cardW + gap), y = top + r * (cardH + rowGap);
        bool known = (discoveredBiomes_ & (1u << i)) != 0;
        BiomeColors bc = biomeColorsFor(Biome(i));
        uint32_t accent = tone(bc.grass, 0.95f);
        rect(x + 2, y + 3, cardW, cardH, R(0, 0, 0, 80));
        rect(x, y, cardW, cardH, known ? R(104, 146, 164, 228) : R(62, 88, 106, 195));
        rectGrad(x + 1.5f, y + 1.5f, cardW - 3, cardH - 3, known ? R(18, 38, 54, 246) : R(12, 23, 35, 236), known ? R(9, 20, 32, 246) : R(7, 13, 22, 236));
        rect(x + 1.5f, y + 1.5f, 4.0f, cardH - 3, accent);
        // Nuancier vertical : herbe, feuillage, eau
        float sx = x + 12, sy = y + 9, sw = 24, sh = cardH - 18;
        rect(sx - 1.5f, sy - 1.5f, sw + 3, sh + 3, R(70, 98, 118, 220));
        rect(sx, sy, sw, sh / 3.0f, tone(bc.grass, 0.82f));
        rect(sx, sy + sh / 3.0f, sw, sh / 3.0f, tone(bc.foliage, 0.80f));
        rect(sx, sy + sh * 2.0f / 3.0f, sw, sh / 3.0f, tone(bc.water, 0.72f));
        float tx = x + 45;
        text(biomeName(Biome(i)), tx, y + 7, 1.1f, known ? C_GOLD : R(224, 234, 242, 240), 0, cardW - 58);
        char num[16];
        std::snprintf(num, sizeof(num), "%02d", i + 1);
        text(num, x + cardW - 9, y + 9, 0.82f, R(128, 152, 170, 220), 2);
        text(kBiomeDescriptions[i], tx, y + 26.5f, 0.84f, R(196, 214, 228, 238), 0, cardW - 54);
        renderer_.uiDisc((x + tx + 4) * uiScale_, (y + 56.5f) * uiScale_, 3.0f * uiScale_, known ? C_GREEN : R(110, 130, 148, 220));
        text(known ? "Découvert" : "Inexploré", tx + 12, y + 51.5f, 0.82f, known ? C_GREEN : C_MUTED, 0, cardW - 70);
    }
    text("Chaque biome possède son climat, sa flore, ses créatures et ses ressources.", px + pw * 0.5f, py + ph - 22, 0.9f, R(170, 190, 208, 232), 1, pw - 44);
    drawButtons(2);
    drawButtons(3);
}

void Game::renderCommands() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 24.0f, 860.0f), ph = 420;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_CYAN);
    icon(ICON_BOOK, px + 20, py + 10, 34, C_CYAN);
    text("COMMANDES", px + 62, py + 11, 2.05f, C_CYAN, 0);
    text("Clavier, souris, tactile et manette — tout est pris en charge.", px + 24, py + 44, 0.95f, C_DIM, 0, pw - 56);
    rect(px + 22, py + 62, pw - 44, 1, R(88, 122, 144, 180));
    struct Block { const char* title; const char* lines[12]; int n; uint32_t accent; };
    static const Block blocks[3] = {
        {"Clavier & souris", {
            "ZQSD / WASD — se déplacer",
            "Souris — regarder autour de soi",
            "Clic gauche — casser, attaquer",
            "Clic droit ou F — poser, manger",
            "E — tisser, Élan, interagir",
            "1 à 9 — choisir l'objet tenu",
            "Tab ou I — inventaire, artisanat",
            "Maj — courir • Espace — sauter",
            "Ctrl — descendre (vol créatif)",
            "F3 — diagnostic • Échap — pause",
        }, 10, C_GOLD},
        {"Tactile", {
            "Joystick gauche — se déplacer",
            "Glisser à droite — viser",
            "Casser / Attaquer — contexte",
            "Poser — poser, manger, utiliser",
            "Sauter — sauter, monter (créatif)",
            "Tisser — dôme & Élan (contextuel)",
            "Sac et Pause — en haut à droite",
            "Réglages — distance de 2 à 16 chunks",
        }, 8, C_CYAN},
        {"Manette", {
            "Stick gauche — se déplacer",
            "Stick droit — regarder",
            "A — sauter • B — poser, manger",
            "X / Gâchette droite — attaquer, casser",
            "Y — interagir, tisser",
            "L1 / R1 — changer d'objet",
            "Start — pause • Select — sac",
            "Pause — Atlas, commandes, stats",
        }, 8, C_GREEN},
    };
    const float mx = 22, cgap = 10;
    const float colW = (pw - 2 * mx - 2 * cgap) / 3.0f;
    const float top = py + 72;
    for (int c = 0; c < 3; ++c) {
        const Block& b = blocks[c];
        float x = px + mx + c * (colW + cgap);
        rect(x, top, colW, 27, R(18, 38, 54, 226));
        rect(x, top, 3.4f, 27, b.accent);
        text(b.title, x + 12, top + 6.5f, 1.1f, b.accent, 0, colW - 20);
        for (int i = 0; i < b.n; ++i) {
            float ly = top + 36 + i * 19.5f;
            if ((i & 1) == 0) rect(x, ly - 2.5f, colW, 18.0f, R(8, 16, 27, 110));
            text(b.lines[i], x + 9, ly, 0.9f, R(214, 228, 238, 242), 0, colW - 16);
        }
    }
    const float ty = top + 36 + 10 * 19.5f + 12;
    rect(px + mx, ty, pw - 2 * mx, 1, R(88, 122, 144, 160));
    text("Conseils de survie", px + mx + 4, ty + 8, 1.06f, C_GOLD, 0);
    static const char* tips[3] = {
        "Posez deux Balises d'Écho puis Tissez (E / bouton Tisser) : le dôme repousse le froid et les rôdeurs.",
        "Un toit ou une flamme proche protège du gel lunaire ; la Sève se régénère à l'intérieur d'un dôme.",
        "Le mode créatif (menu Pause) offre le vol libre, la casse instantanée et l'artisanat gratuit.",
    };
    for (int i = 0; i < 3; ++i) {
        float ly = ty + 26 + i * 17.5f;
        renderer_.uiDisc((px + mx + 8) * uiScale_, (ly + 4.5f) * uiScale_, 2.6f * uiScale_, C_GOLD);
        text(tips[i], px + mx + 18, ly, 0.86f, R(200, 218, 232, 240), 0, pw - 2 * mx - 26);
    }
    drawButtons(2);
    drawButtons(3);
}

void Game::renderStats() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 24.0f, 640.0f), ph = 468;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_STAR, px + 20, py + 10, 34, C_GOLD);
    text("STATISTIQUES", px + 62, py + 11, 2.05f, C_GOLD, 0);
    const bool hasWorld = world_.seed() != 0 && world_.loadedChunkCount() > 0;
    char sub[192];
    if (hasWorld) std::snprintf(sub, sizeof(sub), "Monde %d • Graine %u • %s", currentSlot_, world_.seed(), phaseName());
    else std::snprintf(sub, sizeof(sub), "%s", "Aucune partie chargée — lancez une partie pour suivre votre aventure.");
    text(sub, px + 24, py + 44, 0.95f, C_DIM, 0, pw - 56);
    rect(px + 22, py + 62, pw - 44, 1, R(88, 122, 144, 180));
    char vals[12][64];
    int secs = int(playTime_);
    std::snprintf(vals[0], sizeof(vals[0]), "%02d:%02d:%02d", secs / 3600, (secs / 60) % 60, secs % 60);
    std::snprintf(vals[1], sizeof(vals[1]), "Jour %u • %s", dayCount_, phaseName());
    std::snprintf(vals[2], sizeof(vals[2]), "%u", world_.seed());
    std::snprintf(vals[3], sizeof(vals[3]), "%d / %d", discoveredBiomeCount(), int(Biome::Count));
    if (distanceWalked_ >= 1000.0f) std::snprintf(vals[4], sizeof(vals[4]), "%.2f km", distanceWalked_ / 1000.0f);
    else std::snprintf(vals[4], sizeof(vals[4]), "%d m", int(distanceWalked_));
    std::snprintf(vals[5], sizeof(vals[5]), "%u", blocksMined_);
    std::snprintf(vals[6], sizeof(vals[6]), "%u", blocksPlaced_);
    std::snprintf(vals[7], sizeof(vals[7]), "%u", mobsDefeated_);
    std::snprintf(vals[8], sizeof(vals[8]), "%u", deaths_);
    std::snprintf(vals[9], sizeof(vals[9]), "%d / %d", world_.loadedChunkCount(), world_.desiredChunkCount());
    std::snprintf(vals[10], sizeof(vals[10]), "%d", int(entities_.entities().size()));
    std::snprintf(vals[11], sizeof(vals[11]), "%u", entities_.totalSpawned());
    static const char* labels[12] = {
        "Temps de jeu", "Jour & phase", "Graine du monde", "Biomes découverts",
        "Distance parcourue", "Blocs minés", "Blocs posés", "Créatures vaincues",
        "Morts", "Chunks chargés", "Créatures actives", "Créatures apparues"
    };
    const float rowH = 28, y0 = py + 72;
    for (int i = 0; i < 12; ++i) {
        float ry = y0 + i * rowH;
        rect(px + 22, ry, pw - 44, 25.5f, (i & 1) ? R(10, 20, 32, 150) : R(16, 31, 46, 170));
        rect(px + 22, ry, 2.6f, 25.5f, (i == 3 || i == 7) ? C_GOLD : R(96, 140, 164, 170));
        text(labels[i], px + 36, ry + 5.5f, 1.02f, R(202, 220, 234, 240), 0, pw - 240);
        text(vals[i], px + pw - 36, ry + 5.0f, 1.06f, (i == 3 || i == 7) ? C_GOLD : C_TEXT, 2, 220);
    }
    text("Les compteurs de session repartent à chaque nouvelle partie ; la graine et le jour sont sauvegardés.", px + pw * 0.5f, py + ph - 20, 0.86f, R(170, 190, 208, 232), 1, pw - 40);
    drawButtons(2);
    drawButtons(3);
}

void Game::renderWorlds() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 32.0f, 900.0f), ph = 478;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_CYAN);
    icon(ICON_EYE, px + 24, py + 11, 32, C_CYAN);
    text("MES MONDES", px + 64, py + 13, 2.05f, C_CYAN, 0);
    text("Choisissez un emplacement, forgez une graine, puis explorez Aetheria.", px + 28, py + 46, 0.98f, C_DIM, 0, pw - 100);
    const float rowX = px + 22, rowW = pw - 44, rowH = 76, y0 = py + 72, gap = 6;
    const float actW = 68, actGap = 5;
    const float cardW = rowW - (actW * 3 + actGap * 2) - 10;
    for (int i = 0; i < SAVE_SLOTS; ++i) {
        int slot = i + 1;
        float ry = y0 + i * (rowH + gap);
        bool selected = (selectedWorldSlot_ == slot), active = (currentSlot_ == slot);
        rect(rowX + 3, ry + 4, cardW, rowH, R(0, 0, 0, 85));
        rect(rowX, ry, cardW, rowH, selected ? C_GOLD : R(84, 124, 146, 230));
        uint32_t fillTop = selected ? R(22, 62, 78, 246) : R(14, 28, 44, 242);
        uint32_t fillBot = selected ? R(12, 34, 48, 246) : R(8, 17, 28, 242);
        rectGrad(rowX + 1.8f, ry + 1.8f, cardW - 3.6f, rowH - 3.6f, fillTop, fillBot);
        rect(rowX + 1.8f, ry + 1.8f, 4.2f, rowH - 3.6f, selected ? C_GOLD : R(72, 112, 134, 200));
        // badge de l'emplacement
        float bx = rowX + 16, by = ry + 15;
        rect(bx, by, 46, 46, selected ? C_GOLD : R(96, 140, 164, 225));
        rect(bx + 1.6f, by + 1.6f, 42.8f, 42.8f, selected ? R(20, 72, 86, 250) : R(10, 22, 36, 246));
        std::string ns = std::to_string(slot);
        text(ns, bx + 23, by + 23 - 5.0f * 2.05f + 1.2f, 2.05f, selected ? C_GOLD : R(186, 208, 224, 235), 1);
        const float cx = rowX + 76;
        const WorldSlotInfo& info = worldInfos_[i];
        bool has = info.exists;
        bool readable = has && info.readable;
        if (readable) {
            char lab[96], sub[192];
            std::snprintf(lab, sizeof(lab), "Monde %d — Graine %u", slot, info.seed);
            std::snprintf(sub, sizeof(sub), "Jour %u • %s • Santé %d %% • %zu éditions", info.dayCount, phaseForTime(info.timeOfDay), int(std::round(info.health)), info.edits);
            text(lab, cx, ry + 12, 1.42f, selected ? C_GOLD : R(240, 246, 250, 246), 0, cardW - 112);
            text(sub, cx, ry + 35, 0.96f, R(204, 222, 236, 242), 0, cardW - 100);
            text(active ? "Dernier monde joué — repris par Continuer" : "Touchez « Jouer » pour reprendre ce monde", cx, ry + 54, 0.88f, active ? R(246, 220, 150, 235) : C_DIM, 0, cardW - 100);
            if (active) icon(ICON_STAR, rowX + cardW - 28, ry + 11, 17, C_GOLD);
        } else if (has) {
            char lab[96];
            std::snprintf(lab, sizeof(lab), "Monde %d — Sauvegarde illisible", slot);
            text(lab, cx, ry + 16, 1.36f, R(244, 150, 144, 242), 0, cardW - 100);
            text("Le fichier est corrompu : supprimez-le puis forgez un nouveau monde.", cx, ry + 42, 0.92f, C_DIM, 0, cardW - 100);
        } else {
            char lab[96];
            std::snprintf(lab, sizeof(lab), "Monde %d — Emplacement vide", slot);
            text(lab, cx, ry + 16, 1.36f, R(176, 196, 212, 235), 0, cardW - 100);
            text("Touchez « Nouveau » pour forger un monde avec une graine.", cx, ry + 42, 0.94f, C_MUTED, 0, cardW - 100);
        }
    }
    text("4 emplacements • « Continuer » reprend le dernier monde joué.", px + pw * 0.5f, py + ph - 28, 0.93f, R(160, 180, 198, 232), 1, pw - 40);
    drawButtons(3);
}

void Game::renderWorldSeed() {
    const float W = uiW_, H = uiH_;
    const float pw = 560, ph = 452, px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_STAR, px + 24, py + 12, 32, C_GOLD);
    char title[96];
    std::snprintf(title, sizeof(title), "Forger un monde — Monde %d", seedEditSlot_);
    text(title, px + 66, py + 14, 1.92f, C_GOLD, 0, pw - 96);
    text("Touchez les chiffres pour composer une graine, ou « Hasard » pour en tirer une.", px + 28, py + 46, 0.96f, R(184, 202, 218, 238), 0, pw - 56);
    const float sx = px + 40, sy = py + 68, sw = pw - 80, sh = 54;
    rect(sx, sy, sw, sh, R(110, 154, 178, 240));
    rect(sx + 1.8f, sy + 1.8f, sw - 3.6f, sh - 3.6f, R(7, 14, 24, 244));
    rectGrad(sx + 1.8f, sy + 1.8f, sw - 3.6f, 24, R(34, 68, 92, 110), R(34, 68, 92, 0));
    if (seedEditText_.empty()) {
        text("Aléatoire", sx + sw * 0.5f, sy + sh * 0.5f - 5.0f * 1.9f + 1.0f, 1.9f, R(150, 214, 228, 230), 1);
    } else {
        text(seedEditText_, sx + sw * 0.5f + 1.4f, sy + sh * 0.5f - 5.0f * 2.25f + 2.4f, 2.25f, R(0, 0, 0, 190), 1, sw - 24);
        text(seedEditText_, sx + sw * 0.5f, sy + sh * 0.5f - 5.0f * 2.25f + 1.0f, 2.25f, C_GOLD, 1, sw - 24);
    }
    text("De 1 à 4 294 967 295 — « Effacer » puis « Forger » tire une graine au hasard.", px + pw * 0.5f, py + 131, 0.9f, R(170, 190, 208, 235), 1, pw - 56);
    drawButtons(3);
    drawButtons(0);
    text("Chaque graine façonne un monde unique : reliefs, biomes, grottes et minerais.", px + pw * 0.5f, py + ph - 27, 0.9f, R(176, 196, 214, 235), 1, pw - 40);
}


} // namespace aetheria
