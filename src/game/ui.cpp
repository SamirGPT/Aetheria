#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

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
    v.world = &world_;
    v.cam.eye = pos_ + Vec3{0, 1.62f, 0};
    v.cam.yaw = yaw_; v.cam.pitch = pitch_;
    v.cam.fovDeg = 68.0f;
    v.timeOfDay = timeOfDay_;
    v.dayFactor = dayFactor_;
    float day = dayFactor_;
    Vec3 dayFog{0.62f, 0.78f, 0.90f}, nightFog{0.040f, 0.062f, 0.125f};
    Vec3 fog = lerp(nightFog, dayFog, day);
    float sunH = std::sin((timeOfDay_ - 0.25f) * 2.0f * PI);
    float sunset = (1.0f - smoothstepf(0.0f, 0.30f, std::fabs(sunH))) * smoothstepf(-0.28f, 0.06f, sunH);
    fog = lerp(fog, Vec3{0.52f, 0.31f, 0.25f}, sunset * 0.38f);
    v.fogColor = fog;
    float farDist = float(renderDist_) * 16.0f;
    v.fogEnd = std::max(42.0f, farDist - 5.0f);
    v.fogStart = v.fogEnd * 0.50f;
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
        d.variant = e.item;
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
    if (state_ == GameState::Title) { v.timeOfDay = 0.285f; v.dayFactor = 0.84f; v.cam.yaw = 0.42f; v.cam.pitch = 0.10f; v.fogColor = {0.64f, 0.72f, 0.86f}; }
    else { v.timeOfDay = 0.265f; v.dayFactor = 0.66f; v.cam.yaw = -0.7f; v.cam.pitch = 0.08f; v.fogColor = {0.66f, 0.62f, 0.70f}; }
    renderer_.renderBackdrop(v);
}

void Game::renderTitle() {
    renderBackdropScene();
    renderer_.uiBegin(fbW_, fbH_);
    const float W = uiW_, H = uiH_, cx = W * 0.5f;
    // Voiles de lisibilité
    rectGrad(0, 0, W, 150, R(5, 10, 18, 165), R(5, 10, 18, 0));
    rectGrad(0, H - 170, W, 170, R(5, 10, 18, 0), R(5, 10, 18, 225));
    rect(0, H - 46, W, 46, R(4, 8, 14, 170));
    // Halo derrière le logo
    renderer_.uiRing(cx * uiScale_, 88 * uiScale_, 76 * uiScale_, 71 * uiScale_, R(124, 234, 246, 34));
    renderer_.uiRing(cx * uiScale_, 88 * uiScale_, 88 * uiScale_, 86 * uiScale_, R(244, 216, 146, 28));
    // Écusson du logo
    rect(cx - 52 + 3, 38 + 5, 104, 98, R(0, 0, 0, 80));
    rect(cx - 52, 38, 104, 98, R(244, 216, 146, 220));
    rectGrad(cx - 49.5f, 40.5f, 99, 93, R(24, 52, 68, 250), R(10, 20, 32, 250));
    icon(ICON_LOGO, cx - 38, 47, 76, 0xFFFFFFFFu);
    // Titre
    text("AETHERIA", cx + 2.6f, 150 + 2.8f, 5.8f, R(4, 8, 14, 200), 1);
    text("AETHERIA", cx, 150, 5.8f, C_GOLD, 1);
    // Sous-titre et devise
    text("Sève & Échos", cx, 213, 2.35f, C_CYAN, 1);
    rect(cx - 120, 240, 240, 1, R(244, 216, 146, 120));
    icon(ICON_FILAMENT, cx - 128, 236.5f, 8, C_GOLD); icon(ICON_FILAMENT, cx + 120, 236.5f, 8, C_GOLD);
    text("Survivez à la Nuit Lunaire. Tissez le réseau d'Écho.", cx, 250, 1.5f, R(226, 234, 240, 235), 1);
    // Boutons
    for (const auto& b : uiButtons_) if (b.style == 0) drawButton(b);
    // Pied de page
    text(std::string("AETHERIA v") + GAME_VERSION + " — C++23 • OpenGL ES 3 • OpenSL ES • 100 % procédural", cx, H - 34, 1.05f, R(184, 200, 214, 220), 1);
    text("Tactile : joystick à gauche, glisser à droite pour viser • Clavier/souris et manette pris en charge", cx, H - 18, 1.0f, R(142, 162, 180, 210), 1);
    // Petits badges latéraux
    icon(ICON_EYE, 26, 24, 20, R(124, 234, 246, 200));
    text("Tissage d'Écho", 50, 29, 1.05f, R(168, 206, 218, 215), 0);
    icon(ICON_MOON, W - 44, 24, 20, R(244, 216, 146, 210));
    text("Nuit lunaire", W - 52, 29, 1.05f, R(226, 214, 182, 215), 2);
    (void)cx;
    renderer_.uiFlush();
}

void Game::renderLoading() {
    renderBackdropScene();
    renderer_.uiBegin(fbW_, fbH_);
    const float W = uiW_, H = uiH_, cx = W * 0.5f;
    rect(0, 0, W, H, R(5, 10, 18, 130));
    const float pw = 520, ph = 360, px = std::round(cx - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f - 4);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_LOGO, cx - 34, py + 22, 68, 0xFFFFFFFFu);
    text("AETHERIA", cx, py + 98, 3.2f, C_GOLD, 1);
    text("Sève & Échos", cx, py + 134, 1.55f, C_CYAN, 1);
    int dots = int(uiClock_ * 2.5f) % 4;
    std::string forging = "Forge du monde";
    for (int i = 0; i < dots; ++i) forging += ".";
    text(forging, cx, py + 176, 1.65f, C_TEXT, 1);
    // Barre de progression
    float bx = px + 62, by = py + 208, bw = pw - 124, bh = 16;
    rect(bx, by, bw, bh, R(70, 104, 126, 220));
    rect(bx + 1.5f, by + 1.5f, bw - 3, bh - 3, R(6, 12, 20, 235));
    float pct = clampf(loadingPct_, 0.0f, 1.0f);
    if (pct > 0.005f) rectGrad(bx + 2.5f, by + 2.5f, (bw - 5) * pct, bh - 5, R(156, 240, 248), R(56, 150, 178));
    // petits témoins lumineux
    for (int i = 0; i < 8; ++i) {
        float t = float(i) / 8.0f;
        bool on = pct > t;
        renderer_.uiDisc((bx + 8 + t * (bw - 16)) * uiScale_, (by + bh + 10) * uiScale_, 1.8f * uiScale_, on ? C_GOLD : R(88, 106, 122, 180));
    }
    char buf[192];
    std::snprintf(buf, sizeof(buf), "%d %%", int(std::round(pct * 100.0f)));
    text(buf, cx, py + 242, 1.35f, C_GOLD, 1);
    std::snprintf(buf, sizeof(buf), "Graine %u  •  Distance de rendu : %d chunks", pendingSeed_, renderDist_);
    text(buf, cx, py + 264, 1.05f, C_DIM, 1);
    // Astuce tournante
    static const char* tips[] = {
        "Posez deux Balises d'Écho puis Tissez-les (E) pour créer un dôme protecteur.",
        "Un toit au-dessus de votre tête suffit à stopper le froid lunaire.",
        "L'Établi d'Écho débloque les recettes avancées : torches, lampes, balises, équipement.",
        "La Sève se régénère dans un dôme d'Écho et alimente l'Élan entre balises.",
        "L'artisanat est gratuit en mode créatif, tout comme le vol et la casse instantanée.",
        "Les Lumibiches brillent dans les forêts d'Ambre : chassez-les pour leur Poussière Lumineuse.",
    };
    int ti = int(uiClock_ / 4.5f) % 6;
    float tw = std::min(pw - 56, 440.0f);
    rect(px + 34, py + 288, pw - 68, 52, R(6, 12, 20, 180));
    text("Astuce", px + 46, py + 295, 1.0f, C_GOLD, 0);
    text(tips[ti], px + 46, py + 311, 1.02f, R(206, 220, 232, 230), 0, tw);
    renderer_.uiFlush();
}

void Game::render() {
    if (state_ == GameState::Title) { renderTitle(); return; }
    if (state_ == GameState::Loading) { renderLoading(); return; }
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
            for (auto& s : lines) bw = std::max(bw, textW(s, 0.98f));
            rect(bx - 8, by - 5, bw + 16, 6 * 14 + 10, R(6, 12, 20, 175));
            for (int i = 0; i < 6; ++i) text(lines[i], bx, by + i * 14, 0.98f, R(190, 236, 206, 235), 0);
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
        uint32_t fill = b.accent ? R(24, 82, 92, 246) : R(15, 27, 41, 238);
        uint32_t border = b.accent ? C_GOLD : R(94, 144, 166, 235);
        uint32_t mainCol = C_TEXT, subCol = R(178, 198, 212, 235);
        if (!b.enabled) { fill = R(16, 23, 31, 214); border = R(64, 78, 92, 200); mainCol = R(122, 136, 150, 220); subCol = R(96, 108, 122, 200); }
        rect(x + 2.5f, y + 3.5f, w, h, R(0, 0, 0, 75));
        rect(x, y, w, h, border);
        rect(x + 1.8f, y + 1.8f, w - 3.6f, h - 3.6f, fill);
        if (b.accent && b.enabled) {
            rectGrad(x + 2.2f, y + 2.2f, w - 4.4f, h * 0.55f, R(150, 230, 240, 34), R(255, 255, 255, 0));
            rect(x + 1.8f, y + 1.8f, 4.0f, h - 3.6f, C_GOLD);
        } else {
            rectGrad(x + 2, y + 2, w - 4, h * 0.5f, R(255, 255, 255, 12), R(255, 255, 255, 0));
        }
        float iconSz = 0, tx = x + 16;
        bool centered = (b.icon < 0);
        if (b.icon >= 0) {
            iconSz = std::min(h - 14.0f, 26.0f);
            icon(b.icon, x + 14, y + (h - iconSz) * 0.5f, iconSz, b.enabled ? (b.tint) : R(140, 150, 160, 180));
            tx = x + 14 + iconSz + 11;
        }
        if (b.sub.empty()) {
            if (centered) text(b.label, x + w * 0.5f, y + (h - 17.5f) * 0.5f, 1.75f, mainCol, 1, w - 18);
            else text(b.label, tx, y + (h - 18.0f) * 0.5f, 1.8f, mainCol, 0, x + w - tx - 10);
        } else {
            if (centered) {
                text(b.label, x + w * 0.5f, y + 5.5f, 1.68f, mainCol, 1, w - 22);
                text(b.sub, x + w * 0.5f, y + 24.5f, 1.02f, subCol, 1, w - 22);
            } else {
                text(b.label, tx, y + 5.5f, 1.68f, mainCol, 0, x + w - tx - 10);
                text(b.sub, tx, y + 24.5f, 1.02f, subCol, 0, x + w - tx - 10);
            }
        }
    } else if (b.style == 2) {
        uint32_t fill = b.selected ? R(26, 82, 94, 248) : R(14, 25, 37, 236);
        uint32_t border = b.selected ? C_GOLD : R(72, 112, 134, 230);
        rect(x + 2, y + 3, w, h, R(0, 0, 0, 70));
        rect(x, y, w, h, border);
        rect(x + 1.6f, y + 1.6f, w - 3.2f, h - 3.2f, fill);
        if (b.selected) rect(x + 1.6f, y + h - 5.2f, w - 3.2f, 3.6f, C_GOLD);
        float isz = 21;
        int ic = b.icon;
        icon(ic, x + 10, y + (h - isz) * 0.5f, isz, b.selected ? C_TEXT : R(200, 216, 228, 225));
        text(b.label, x + 38, y + (h - 15.5f) * 0.5f, 1.55f, b.selected ? C_GOLD : R(206, 220, 232, 235), 0, w - 44);
    } else if (b.style == 3) {
        uint32_t fill = R(11, 21, 33, 218);
        uint32_t border = b.enabled ? R(108, 158, 180, 230) : R(64, 78, 92, 200);
        rect(x + 2, y + 2.5f, w, h, R(0, 0, 0, 70));
        rect(x, y, w, h, border);
        rect(x + 1.6f, y + 1.6f, w - 3.2f, h - 3.2f, fill);
        if (b.icon >= 0) {
            float isz = std::min(w, h) * 0.62f;
            icon(b.icon, x + (w - isz) * 0.5f, y + (h - isz) * 0.5f, isz, b.enabled ? C_TEXT : R(130, 142, 154, 200));
        } else {
            float fs = h > 30 ? 1.8f : 1.55f;
            text(b.label, x + w * 0.5f, y + (h - 10.0f * fs) * 0.5f - 0.5f, fs, b.enabled ? C_GOLD : C_MUTED, 1);
        }
    } else if (b.style == 1) {
        float bw = b.selected ? 2.0f : 1.2f;
        uint32_t border = b.selected ? (b.accent ? C_GOLD : C_CYAN) : R(64, 96, 118, 230);
        if (!b.enabled) border = R(50, 64, 78, 200);
        rect(x, y, w, h, border);
        rect(x + bw, y + bw, w - bw * 2, h - bw * 2, b.selected ? R(18, 32, 46, 242) : R(9, 17, 27, 235));
        if (b.selected) {
            rect(x + bw, y + bw, w - bw * 2, 2.0f, withAlpha(b.accent ? C_GOLD : C_CYAN, 0.55f));
        }
        if (b.icon >= 0) {
            float isz = std::min(w, h) - 8.0f;
            icon(b.icon, x + (w - isz) * 0.5f, y + (h - isz) * 0.5f - 0.5f, isz, b.enabled ? 0xFFFFFFFFu : R(150, 160, 170, 200));
        }
        if (b.count > 1) {
            std::string cs = std::to_string(b.count);
            text(cs, x + w - 4.0f + 1.0f, y + h - 14.0f + 1.0f, 1.15f, R(0, 0, 0, 200), 2);
            text(cs, x + w - 4.0f, y + h - 14.0f, 1.15f, R(244, 246, 250, 245), 2);
        }
    } else if (b.style == 4) {
        bool canCraft = (b.tint == 0xFF9AE8C8u);
        uint32_t fill = b.selected ? R(24, 70, 84, 244) : (canCraft ? R(16, 32, 42, 228) : R(15, 23, 33, 220));
        uint32_t border = b.selected ? C_GOLD : R(56, 86, 106, 210);
        rect(x, y, w, h, border);
        rect(x + 1.2f, y + 1.2f, w - 2.4f, h -2.4f, fill);
        if (b.selected) rect(x + 1.2f, y + 1.2f, 4.0f, h - 2.4f, C_GOLD);
        float isz = 24;
        if (b.icon >= 0) icon(b.icon, x + 8, y + (h - isz) * 0.5f, isz, 0xFFFFFFFFu);
        uint32_t lc = b.selected ? R(255, 242, 206) : (canCraft ? R(228, 238, 244) : R(174, 188, 200, 235));
        uint32_t sc = canCraft ? R(150, 228, 178, 235) : R(150, 164, 178, 225);
        text(b.label, x + 38, y + 3.8f, 1.42f, lc, 0, w - 44);
        text(b.sub, x + 38, y + 20.2f, 0.96f, sc, 0, w - 44);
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
    text(heldName, W * 0.5f + 1.2f, H - 75 + 1.2f, 1.22f, R(0, 0, 0, 190), 1);
    text(heldName, W * 0.5f, H - 75, 1.22f, R(236, 240, 244, 235), 1);
}

void Game::renderHud() {
    const float W = uiW_, H = uiH_;
    // Effets d'ambiance plein écran discrets
    if (cold_ > 45.0f && state_ == GameState::Playing && !creative_) {
        float a = clampf((cold_ - 45.0f) / 55.0f, 0.0f, 1.0f) * 62.0f;
        uint32_t ice = R(156, 208, 255, uint8_t(a));
        uint32_t clear = R(156, 208, 255, 0);
        rectGrad(0, 0, 90, H, ice, clear);
        // dégradés latéraux via bandes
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
    const float px = 26, py = 22, pw = 258, rowH = 24;
    const float ph = 15 + 4 * rowH + 5;
    rect(px + 2.5f, py + 3.5f, pw, ph, R(0, 0, 0, 65));
    rect(px, py, pw, ph, R(86, 122, 144, 200));
    rectGrad(px + 1.6f, py + 1.6f, pw - 3.2f, ph - 3.2f, R(18, 34, 50, 222), R(8, 16, 26, 212));
    auto statRow = [&](int row, int ic, const char* label, float value, float maxV, uint32_t color, uint32_t icol) {
        float y = py + 12 + row * rowH;
        float ix = px + 12;
        icon(ic, ix, y - 2.0f, 18, icol);
        text(label, ix + 23, y + 0.5f, 0.98f, R(190, 206, 220, 232), 0);
        float bx = px + 78, bw = 108, bh = 11;
        rect(bx, y + 1.5f, bw, bh, R(58, 86, 106, 220));
        rect(bx + 1.2f, y + 2.7f, bw - 2.4f, bh - 2.4f, R(5, 10, 17, 235));
        float f = clampf(value / std::max(1.0f, maxV), 0.0f, 1.0f);
        if (f > 0.003f) {
            rect(bx + 2, y + 3.5f, (bw - 4) * f, bh - 4, color);
            rectGrad(bx + 2, y + 3.5f, (bw - 4) * f, (bh - 4) * 0.5f, withAlpha(R(255, 255, 255), 0.28f), withAlpha(R(255, 255, 255), 0.0f));
        }
        char vb[16]; std::snprintf(vb, sizeof(vb), "%d", int(std::round(value)));
        text(vb, px + pw - 10, y + 0.2f, 1.15f, R(238, 242, 246, 240), 2);
    };
    statRow(0, ICON_HEART, "Santé", health_, 100.0f, R(226, 86, 82), R(244, 122, 116));
    statRow(1, ICON_FOOD, "Faim", food_, 100.0f, R(220, 162, 72), R(244, 196, 110));
    statRow(2, ICON_SEVE, "Sève", seve_, 100.0f, R(72, 190, 214), R(124, 234, 246));
    statRow(3, ICON_MOON, "Froid", cold_, 100.0f, cold_ > 70 ? R(110, 150, 240) : R(98, 160, 228), cold_ > 60 ? C_ICE : R(178, 204, 236));

    // --- panneau jour / phase (haut centre)
    const float tw = 246, tx = std::round(W * 0.5f - tw * 0.5f), ty = 22;
    rect(tx + 2.5f, ty + 3.5f, tw, 36, R(0, 0, 0, 65));
    rect(tx, ty, tw, 36, R(86, 122, 144, 200));
    rectGrad(tx + 1.6f, ty + 1.6f, tw - 3.2f, 32.8f, R(18, 34, 50, 228), R(8, 16, 26, 218));
    bool isNight = dayFactor_ < 0.35f;
    icon(isNight ? ICON_MOON : ICON_SUN, tx + 10, ty + 7, 22, isNight ? R(190, 214, 250) : R(248, 208, 112));
    text("Jour " + std::to_string(dayCount_), tx + 39, ty + 10, 1.35f, C_TEXT, 0);
    text(phaseName(), tx + tw - 11, ty + 10, 1.25f, isNight ? C_ICE : C_GOLD, 2);
    float dotx = tx + 39 + textW("Jour " + std::to_string(dayCount_), 1.35f) + 10;
    rect(dotx, ty + 18, 1.2f, 1.2f, R(150, 170, 188, 180));
    float dayProgress = timeOfDay_;
    rect(tx + 4, ty + 33, (tw - 8) * dayProgress, 1.8f, withAlpha(C_GOLD, 0.55f));

    float badgeY = 62;
    if (inDome_) {
        rect(tx, badgeY, tw, 24, R(50, 150, 168, 220));
        rect(tx + 1.4f, badgeY + 1.4f, tw - 2.8f, 21.2f, R(12, 44, 56, 232));
        icon(ICON_EYE, tx + 8, badgeY + 3.5f, 17, C_CYAN);
        text("Dôme d'Écho — protégé", tx + 30, badgeY + 6.2f, 1.05f, R(176, 240, 248, 240), 0);
        rect(tx + tw - 30, badgeY + 9, 18, 5, R(60, 110, 128, 220));
        float pulse = 0.5f + 0.5f * std::sin(worldTime_ * 3.0f);
        rect(tx + tw - 29, badgeY + 10, 16 * (0.35f + 0.65f * clampf(seve_ / 100.0f + 0.2f * pulse, 0, 1)), 3, C_CYAN);
        badgeY += 27;
    } else if (creative_) {
        rect(tx, badgeY, tw, 22, R(150, 118, 60, 220));
        rect(tx + 1.4f, badgeY + 1.4f, tw - 2.8f, 19.2f, R(40, 32, 16, 230));
        icon(ICON_STAR, tx + 9, badgeY + 3.5f, 15, C_GOLD);
        text("Mode créatif — vol libre", tx + 30, badgeY + 5.2f, 1.02f, C_GOLD, 0);
        badgeY += 25;
    }

    // --- messages (toasts)
    {
        float y = badgeY + 8;
        int shown = 0;
        for (auto it = toasts_.rbegin(); it != toasts_.rend() && shown < 4; ++it) {
            if (it->age > 6.0f) continue;
            float fade = clampf(it->age / 0.15f, 0.0f, 1.0f) * clampf(1.0f - (it->age - 4.4f) / 1.6f, 0.0f, 1.0f);
            if (fade <= 0.01f) continue;
            float size = 1.16f;
            float twd = std::min(W - 60.0f, textW(it->text, size));
            float bx = std::round(W * 0.5f - twd * 0.5f - 14), bh = 22;
            rect(bx, y, twd + 28, bh, withAlpha(R(8, 16, 26), 0.80f * fade));
            rect(bx, y, 2.2f, bh, withAlpha(it->color, 0.85f * fade));
            text(it->text, W * 0.5f, y + 5.3f, size, withAlpha(it->color, fade), 1, W - 70);
            y += bh + 4;
            ++shown;
        }
    }

    // --- crosshair, cible et invite contextuelle (uniquement en jeu)
    if (state_ == GameState::Playing) {
        float cx = W * 0.5f, cy = H * 0.5f;
        bool targetEntity = hitEntityValid_ && hitEntityIndex_ >= 0;
        uint32_t cc = targetEntity ? R(255, 176, 120, 235) : R(245, 248, 250, 220);
        // petit réticule en croix avec ombre
        auto cross = [&](uint32_t c) {
            rect(cx - 10.5f, cy - 0.8f, 6.5f, 1.6f, c); rect(cx + 4.0f, cy - 0.8f, 6.5f, 1.6f, c);
            rect(cx - 0.8f, cy - 10.5f, 1.6f, 6.5f, c); rect(cx - 0.8f, cy + 4.0f, 1.6f, 6.5f, c);
            rect(cx - 1.5f, cy - 1.5f, 3.0f, 3.0f, c);
        };
        cross(R(0, 0, 0, 150));
        cross(cc);
        // nom de la cible
        std::string target;
        if (targetEntity) target = creatureName(entities_.entities()[hitEntityIndex_].type);
        else if (hit_.hit) target = blockDef(hit_.blockId).name;
        if (!target.empty()) {
            float twd = textW(target, 1.25f);
            rect(cx - twd * 0.5f - 9, cy + 20, twd + 18, 20, R(6, 12, 20, 120));
            text(target, cx, cy + 25, 1.25f, targetEntity ? R(255, 210, 170, 245) : R(240, 244, 248, 240), 1);
        }
        if (breakHeld_ && breakProgress_ > 0 && hit_.hit) {
            float total = std::max(0.01f, blockBreakTime(world_.getBlock(hit_.block.x, hit_.block.y, hit_.block.z), tiers_.pick));
            float f = clampf(breakProgress_ / total, 0, 1);
            rect(cx - 32, cy + 43, 64, 5, R(8, 14, 22, 190));
            rect(cx - 31, cy + 44, 62 * f, 3, C_GOLD);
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
            float size = 1.15f; float twd = std::min(W - 80.0f, textW(hint, size));
            float bx = W * 0.5f - twd * 0.5f - 16, by = cy + 68;
            rect(bx, by, twd + 32, 25, R(7, 14, 24, 185));
            rect(bx, by, 2.4f, 25, hc);
            text(hint, W * 0.5f, by + 6.5f, size, hc, 1, W - 90);
        }
    }

    drawHotbar();

    if (state_ == GameState::Playing) {
        // boutons HUD (sac, pause)
        drawButtons(3);
        // flash de sauvegarde
        if (saveFlash_ > 0.0f) {
            float a = clampf(saveFlash_ / 0.6f, 0.0f, 1.0f);
            float wd = textW(saveFlashMsg_, 1.05f);
            rect(W - 28 - wd - 22, H - 86, wd + 22, 20, withAlpha(R(8, 16, 26), 0.72f * a));
            renderer_.uiDisc((W - 28 - wd - 8) * uiScale_, (H - 76) * uiScale_, 3.0f * uiScale_, withAlpha(C_GREEN, a));
            text(saveFlashMsg_, W - 32, H - 82, 1.05f, withAlpha(C_GREEN, a), 2);
        }
        if (!touchControlsVisible_) {
            text("ZQSD/WASD : bouger • Espace : sauter • E : interagir • F/clic droit : poser • Tab : sac • Échap : pause • F3 : diagnostic",
                 26, H - 20, 0.98f, R(206, 220, 232, 190), 0);
        }
    }
}

void Game::renderTouchControls() {
    const float H = uiH_;
    auto held = [&](int buttonId) {
        for (const auto& [id, r] : touchRoles_) if (r.type == 2 && r.button == buttonId) return true;
        return false;
    };
    // --- joystick virtuel
    Vec2 base = touchJoystickActive_ ? touchJoyAnchor_ : Vec2{86.0f, H - 96.0f};
    float s = uiScale_;
    uint32_t ringCol = touchJoystickActive_ ? R(124, 234, 246, 190) : R(206, 226, 238, 110);
    renderer_.uiDisc(base.x * s, (base.y + 1.5f) * s, 58 * s, R(0, 0, 0, 55));
    renderer_.uiDisc(base.x * s, base.y * s, 56 * s, R(10, 20, 32, 118));
    renderer_.uiRing(base.x * s, base.y * s, 57 * s, 54.5f * s, ringCol);
    renderer_.uiRing(base.x * s, base.y * s, 40 * s, 39.2f * s, R(206, 226, 238, 60));
    // directions cardinales
    renderer_.uiDisc((base.x) * s, (base.y - 42) * s, 1.9f * s, withAlpha(ringCol, 0.6f));
    renderer_.uiDisc((base.x) * s, (base.y + 42) * s, 1.9f * s, withAlpha(ringCol, 0.6f));
    renderer_.uiDisc((base.x - 42) * s, (base.y) * s, 1.9f * s, withAlpha(ringCol, 0.6f));
    renderer_.uiDisc((base.x + 42) * s, (base.y) * s, 1.9f * s, withAlpha(ringCol, 0.6f));
    float kx = base.x + touchJoyVec_.x * 50.0f, ky = base.y + touchJoyVec_.y * 50.0f;
    renderer_.uiDisc(kx * s, (ky + 2.0f) * s, 24 * s, R(0, 0, 0, 70));
    uint32_t knobCol = touchJoystickActive_ ? R(54, 160, 182, 230) : R(40, 78, 96, 190);
    renderer_.uiDisc(kx * s, ky * s, 22 * s, knobCol);
    renderer_.uiRing(kx * s, ky * s, 23.5f * s, 21.2f * s, touchJoystickActive_ ? C_CYAN : R(170, 210, 226, 170));
    renderer_.uiDisc(kx * s, (ky - 3.0f) * s, 12 * s, R(150, 226, 240, 46));
    text("Déplacer", base.x, base.y + 62, 0.95f, R(206, 224, 236, 165), 1);

    // --- boutons d'action
    for (const auto& b : touchButtons_) {
        bool act = held(b.id);
        if (b.id == TB_JUMP && touchJumpHeld_) act = true;
        if (b.id == TB_DESCEND && touchDescendHeld_) act = true;
        if (b.id == TB_USE && touchUseHeld_) act = true;
        if (b.id == TB_ATTACK && touchAttackHeld_) act = true;
        float r = b.r;
        uint32_t edge = !b.enabled ? R(92, 104, 118, 150) : (b.color ? withAlpha(b.color, 0.95f) : (b.id == TB_ATTACK ? R(244, 216, 146, 225) : R(124, 234, 246, 215)));
        renderer_.uiDisc(b.cx * s, (b.cy + 2.6f) * s, (r + 1.0f) * s, R(0, 0, 0, 75));
        uint32_t fill = act ? R(38, 98, 112, 240) : R(12, 26, 40, 192);
        if (!b.enabled) fill = R(18, 24, 32, 140);
        renderer_.uiDisc(b.cx * s, b.cy * s, r * s, fill);
        renderer_.uiRing(b.cx * s, b.cy * s, (r + 2.2f) * s, (r - 0.4f) * s, edge);
        float isz = r * (b.enabled ? 1.16f : 1.0f);
        icon(b.icon, b.cx - isz * 0.5f, b.cy - isz * 0.5f, isz, b.enabled ? (act ? C_TEXT : R(234, 242, 246, 235)) : R(140, 150, 160, 160));
        if (!b.label.empty()) {
            uint32_t lc = !b.enabled ? R(130, 140, 152, 170) : (act ? C_GOLD : R(226, 236, 242, 220));
            float ly = (b.id == TB_JUMP) ? b.cy + r + 1.5f : b.cy + r + 2.0f;
            if (b.id == TB_DESCEND) ly = b.cy + r + 0.5f;
            text(b.label, b.cx + 0.8f, ly + 0.9f, 0.95f, R(0, 0, 0, 160), 1);
            text(b.label, b.cx, ly, 0.95f, lc, 1);
        }
    }
}

// ---------------------------------------------------------------------------
// Pause
// ---------------------------------------------------------------------------
void Game::renderPause() {
    const float W = uiW_, H = uiH_;
    const float pw = 380, ph = 388, px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_GOLD);
    icon(ICON_PAUSE, px + 24, py + 22, 34, C_GOLD);
    text("PAUSE", px + 68, py + 22, 2.6f, C_GOLD, 0);
    text("Aetheria — Sève & Échos", px + 70, py + 50, 1.05f, C_DIM, 0);
    rect(px + 24, py + 72, pw - 48, 1, R(82, 114, 136, 170));
    char b[160];
    std::snprintf(b, sizeof(b), "Jour %u • %s • Graine %u", dayCount_, phaseName(), world_.seed());
    text(b, px + 26, py + 78, 0.98f, R(194, 210, 224, 230), 0);
    if (saveFlash_ > 0.0f) {
        float a = clampf(saveFlash_ / 0.6f, 0, 1);
        text("Sauvegardé", px + pw - 28, py + 78, 0.98f, withAlpha(C_GREEN, a), 2);
    }
    drawButtons(0);
    text("La partie est sauvegardée automatiquement en quittant vers le menu.", px + pw * 0.5f, py + ph - 46, 0.94f, R(144, 164, 182, 220), 1, pw - 44);
    text("Astuce : l'Établi d'Écho débloque torches, lampes, balises et équipement.", px + pw * 0.5f, py + ph - 28, 0.94f, R(144, 164, 182, 220), 1, pw - 44);
    text("Tactile : glissez pour viser • E interagir • F poser • Tab sac", W * 0.5f, py + ph + 22, 1.0f, R(200, 214, 228, 215), 1);
    (void)H;
}

// ---------------------------------------------------------------------------
// Inventaire (Sac, Artisanat, Écho, Créatif)
// ---------------------------------------------------------------------------
void Game::renderInventory() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 48.0f, 900.0f), ph = 426;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 8);
    drawPanel(px, py, pw, ph, invTab_ == InvTab::Craft ? C_GOLD : C_CYAN);
    // onglets et bouton fermer (styles 2 et 3)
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
    const float W = uiW_;
    const float pw = std::min(W - 48.0f, 900.0f), ph = 426;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((uiH_ - ph) * 0.5f + 8);
    text("Sac", px + 26, py + 14, 2.0f, C_TEXT, 0);
    text("Touchez un objet puis une autre case pour échanger", px + 82, py + 22, 0.95f, C_DIM, 0);
    drawButtons(1);
    // libellé de la barre rapide
    float gx = px + 30, gy = py + 72;
    rect(gx, gy + 3 * 45 + 4, 9 * 45 - 3, 1, R(72, 102, 122, 170));
    text("Barre rapide", gx + 2, gy + 3 * 45 + 6, 0.86f, C_MUTED, 0);
    text("Sac (27 cases)", gx + 2, gy - 14, 0.9f, C_MUTED, 0);

    // colonne de droite : détail + équipement
    float dx = px + 462, dw = pw - 462 - 24, dy = py + 60;
    const float corridor = gx + 9 * 45 - 3;
    dx = corridor + 24; dw = px + pw - 24 - dx;
    rect(dx, dy, dw, 156, R(62, 94, 116, 220));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, 153.2f, R(8, 16, 26, 230));
    int di = invSelectedSlot_ >= 0 ? invSelectedSlot_ : inv_.selected;
    const ItemStack& st = inv_.slots[di];
    if (!st.empty()) {
        const ItemDef& def = itemDef(st.id);
        icon(def.icon, dx + 16, dy + 16, 62, 0xFFFFFFFFu);
        text(def.name, dx + 88, dy + 16, 1.7f, C_GOLD, 0, dw - 100);
        text(di == inv_.selected ? "Objet tenu (barre rapide)" : "Case du sac", dx + 88, dy + 39, 0.95f, C_DIM, 0, dw - 100);
        const char* kind = def.placeBlock ? "Bloc plaçable" : ((def.food || def.seve) ? "Consommable" : "Ressource / composant");
        text(kind, dx + 88, dy + 55, 1.05f, R(204, 222, 234, 235), 0, dw - 100);
        char line[160];
        std::snprintf(line, sizeof(line), "Quantité : %d / %d", int(st.count), int(def.maxStack));
        text(line, dx + 18, dy + 92, 1.05f, C_TEXT, 0);
        if (def.food || def.seve) {
            std::snprintf(line, sizeof(line), "Effets : +%d faim%s", int(def.food), def.seve ? (std::string(", +") + std::to_string(int(def.seve)) + " Sève").c_str() : "");
            text(line, dx + 18, dy + 110, 1.0f, C_GREEN, 0, dw - 30);
            text("Utilisez F / bouton Manger pour consommer.", dx + 18, dy + 128, 0.95f, C_DIM, 0, dw - 30);
        } else if (def.placeBlock == BLOCK_BEACON) {
            text("À poser puis à tisser avec une autre balise (28 blocs max).", dx + 18, dy + 112, 0.95f, C_CYAN, 0, dw - 30);
        } else if (def.placeBlock == BLOCK_CRAFT_TABLE) {
            text("Débloque les recettes avancées dans un rayon de 5 blocs.", dx + 18, dy + 112, 0.95f, C_ORANGE, 0, dw - 30);
        } else if (def.placeBlock) {
            text("Utilisez F / bouton Poser pour placer ce bloc.", dx + 18, dy + 112, 0.95f, C_DIM, 0, dw - 30);
        }
    } else {
        icon(ICON_SACK, dx + 18, dy + 20, 54, R(150, 174, 192, 210));
        text("Case vide", dx + 88, dy + 22, 1.6f, C_DIM, 0);
        text("Sélectionnez un objet pour voir ses détails.", dx + 88, dy + 48, 1.0f, C_MUTED, 0, dw - 100);
    }
    // Équipement
    float ey = dy + 172;
    text("Équipement", dx, ey, 1.3f, C_GOLD, 0);
    rect(dx, ey + 18, dw, 1, R(72, 102, 122, 170));
    const int eIcons[3] = {ICON_PICK, ICON_SWORD, ICON_ARMOR};
    const char* eLabels[3] = {"Pioche", "Épée", "Armure"};
    const char* eValues[3] = {pickTierName(tiers_.pick), pickTierName(tiers_.sword), armorTierName(tiers_.armor)};
    for (int i = 0; i < 3; ++i) {
        float ry = ey + 26 + i * 27;
        rect(dx, ry, dw, 23, R(12, 24, 36, 190));
        icon(eIcons[i], dx + 6, ry + 2.5f, 18, i == 2 ? R(150, 220, 240): C_GOLD);
        text(eLabels[i], dx + 30, ry + 5.4f, 1.02f, R(190, 206, 220, 232), 0);
        text(eValues[i], dx + dw - 8, ry + 5.4f, 1.02f, (eValues[i][0] == 'M' || eValues[i][0] == 'S') ? C_DIM : C_CYAN, 2, dw - 90);
    }
    text("Améliorez pioche, épée et armure dans l'onglet Artisanat.", dx, ey + 114, 0.92f, C_MUTED, 0, dw);
    // note de bas de panneau
    (void)py;
}

void Game::renderInvCraft() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 48.0f, 900.0f), ph = 426;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 8);
    const float rowW = pw * 0.50f;
    text("Artisanat", px + 26, py + 14, 2.0f, C_TEXT, 0);
    // recettes visibles / pages
    const Recipe* rs = recipes();
    int visCount = 0; for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) ++visCount;
    int pages = std::max(1, (visCount + 7) / 8);
    char pb[64]; std::snprintf(pb, sizeof(pb), "Page %d/%d • %d recettes", recipePage_ + 1, pages, visCount);
    text(pb, px + 24 + rowW - 84, py + 22, 0.92f, C_DIM, 2);
    if (selectedRecipe_ < 0 || selectedRecipe_ >= recipeCount() || !recipeVisible(rs[selectedRecipe_], tiers_)) {
        for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) { selectedRecipe_ = i; break; }
    }
    drawButtons(4);
    // détail à droite
    const float dx = px + rowW + 34, dw = px + pw - 24 - dx, dy = py + 50, dh = ph - 50 - 22;
    rect(dx, dy, dw, dh, R(62, 94, 116, 220));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, dh - 2.8f, R(8, 16, 26, 232));
    if (selectedRecipe_ >= 0 && selectedRecipe_ < recipeCount()) {
        const Recipe& r = rs[selectedRecipe_];
        bool nearTable = nearCraftTable();
        int oIcon = (r.kind == 1) ? int(r.icon) : int(itemDef(r.out).icon);
        icon(oIcon, dx + 16, dy + 14, 54, 0xFFFFFFFFu);
        text(r.name, dx + 80, dy + 14, 1.7f, C_GOLD, 0, dw - 92);
        text(r.kind == 1 ? "Amélioration d'équipement permanente" : "Recette d'objet", dx + 80, dy + 38, 0.96f, C_DIM, 0, dw - 92);
        std::string kindLine;
        if (r.kind == 0) kindLine = "Produit : " + std::to_string(int(r.outCount)) + " x " + itemDef(r.out).name;
        else kindLine = recipeIngredientsText(r, tiers_);
        text(kindLine, dx + 80, dy + 54, 0.96f, R(206, 222, 234, 235), 0, dw - 92);
        rect(dx + 14, dy + 78, dw - 28, 1, R(72, 102, 122, 170));
        text(r.kind == 1 ? "Palier à atteindre" : "Ingrédients requis", dx + 18, dy + 86, 1.02f, C_TEXT, 0);
        if (r.kind == 1) {
            float y = dy + 106;
            icon(oIcon, dx + 18, y, 26, 0xFFFFFFFFu);
            text(recipeIngredientsText(r, tiers_), dx + 52, y + 6, 1.1f, C_TEXT, 0, dw - 66);
            text("Remplace le palier précédent. Les recettes de palier suivant apparaissent ensuite.", dx + 18, y + 34, 0.95f, C_DIM, 0, dw - 34);
            text("Coût : voir la liste de gauche (ingrédients affichés).", dx + 18, y + 56, 0.95f, C_DIM, 0, dw - 34);
        } else {
            float y = dy + 104;
            for (int i = 0; i < r.ingCount; ++i) {
                uint16_t iid = r.ings[i].id; int need = r.ings[i].count; int have = inv_.count(iid);
                bool ok = have >= need || creative_;
                icon(itemDef(iid).icon, dx + 18, y, 24, ok ? 0xFFFFFFFFu : R(200, 130, 130, 220));
                char ib[192];
                std::snprintf(ib, sizeof(ib), "%s", itemDef(iid).name);
                text(ib, dx + 50, y + 1.5f, 1.05f, ok ? C_TEXT : R(232, 146, 140), 0, dw - 130);
                std::snprintf(ib, sizeof(ib), "%d / %d", have, need);
                text(ib, dx + dw - 16, y + 1.5f, 1.05f, ok ? C_GREEN : C_RED, 2);
                y += 28;
            }
            if (recipeCraftable(r, inv_, tiers_, nearTable || creative_, creative_) && !creative_) {
                // rien : tout est réuni
            }
        }
        // statut de l'établi
        float sy = dy + 192;
        if (creative_) {
            rect(dx + 16, sy, dw - 32, 24, R(18, 48, 38, 220));
            icon(ICON_STAR, dx + 22, sy + 4, 16, C_GOLD);
            text("Mode créatif : ingrédients ignorés et établi inutile.", dx + 44, sy + 6, 0.98f, C_GREEN, 0, dw - 66);
        } else if (r.needsTable && !nearTable) {
            rect(dx + 16, sy, dw - 32, 24, R(54, 38, 20, 220));
            icon(ICON_LOCK, dx + 22, sy + 4, 16, C_ORANGE);
            text("Établi d'Écho requis à proximité (rayon 5 blocs).", dx + 44, sy + 6, 0.98f, C_ORANGE, 0, dw - 66);
        } else {
            rect(dx + 16, sy, dw - 32, 24, R(16, 42, 42, 220));
            icon(ICON_HAND, dx + 22, sy + 4, 16, C_CYAN);
            text(r.needsTable ? "Établi d'Écho à proximité — recette débloquée." : "Recette de base — aucun établi requis.", dx + 44, sy + 6, 0.98f, C_CYAN, 0, dw - 66);
        }
        if (!craftMessage_.empty() && craftMessageTimer_ > 0) {
            bool ok = craftMessage_.rfind("Fabriqué", 0) == 0;
            text(craftMessage_, dx + 18, sy + 34, 1.0f, ok ? C_GREEN : C_ORANGE, 0, dw - 36);
        }
    }
    drawButtons(0);
}

void Game::renderInvEcho() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 48.0f, 900.0f), ph = 426;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 8);
    float lx = px + 26, ly = py + 16, lw = pw * 0.54f - 38;
    icon(ICON_EYE, lx, ly - 1, 22, C_CYAN);
    text("Tissage d'Écho", lx + 28, ly, 1.95f, C_TEXT, 0);
    ly += 34;
    auto paragraph = [&](const std::string& s, uint32_t c, float pxSize) {
        // découpage mot à mot avec measure
        float lineH = pxSize * 13.6f;
        std::string line;
        auto flush = [&]() { if (!line.empty()) { text(line, lx, ly, pxSize, c, 0); ly += lineH; line.clear(); } };
        size_t i = 0;
        while (i < s.size()) {
            size_t j = s.find(' ', i);
            if (j == std::string::npos) j = s.size();
            std::string word = s.substr(i, j - i);
            std::string test = line.empty() ? word : line + " " + word;
            if (textW(test, pxSize) > lw && !line.empty()) { flush(); line = word; }
            else line = test;
            i = j + 1;
        }
        flush();
        ly += 6;
    };
    paragraph("Les Balises d'Écho sont le cœur d'Aetheria. Posez-en au moins deux, approchez-vous de l'une d'elles puis utilisez Tisser (bouton Tisser ou touche E).", R(226, 234, 240, 238), 1.08f);
    paragraph("Deux balises distantes de 28 blocs au plus se relient (2 liens maximum par balise). Dès qu'elles sont liées, elles déploient un dôme protecteur de 8 blocs de rayon.", R(206, 220, 232, 238), 1.08f);
    // avantages du dôme
    float gy = ly + 2;
    struct Adv { int icon; const char* t; uint32_t c; };
    const Adv advs[4] = {
        {ICON_HEART, "Régénération de la santé et de la Sève", C_GREEN},
        {ICON_MOON, "Protection contre le froid lunaire", C_ICE},
        {ICON_SWORD, "Les hostiles ralentissent, brûlent et n'apparaissent plus", C_ORANGE},
        {ICON_ELAN, "Élan : 15 Sève pour voyager entre balises liées (recharge 8 s)", C_CYAN},
    };
    rect(lx - 6, gy, lw + 12, 100, R(6, 14, 24, 170));
    for (int i = 0; i < 4; ++i) {
        float ry = gy + 8 + i * 22;
        icon(advs[i].icon, lx, ry, 16, advs[i].c);
        text(advs[i].t, lx + 24, ry + 3, 1.0f, R(222, 232, 240, 236), 0, lw - 26);
    }
    ly = gy + 112;
    text("Rappel : la Sève se régénère dans un dôme ; l'Élan relie toutes les balises de la même chaîne.", lx, ly, 0.95f, C_DIM, 0, lw);
    // colonne de droite : état du réseau
    float dx = px + pw * 0.56f, dw = px + pw - 24 - dx, dy = py + 50;
    rect(dx, dy, dw, ph - 72, R(62, 94, 116, 220));
    rect(dx + 1.4f, dy + 1.4f, dw - 2.8f, ph - 74.8f, R(8, 16, 26, 232));
    text("Réseau d'Écho", dx + 14, dy + 12, 1.35f, C_GOLD, 0);
    size_t totalB = world_.beacons().size(), activeB = world_.activeBeaconCount();
    size_t links = world_.beaconLinks().size();
    char sb[128];
    std::snprintf(sb, sizeof(sb), "Balises : %zu   •   Actives : %zu   •   Liens : %zu", totalB, activeB, links);
    text(sb, dx + 14, dy + 32, 0.95f, R(202, 218, 230, 235), 0, dw - 28);
    rect(dx + 12, dy + 48, dw - 24, 1, R(72, 102, 122, 170));
    text("Balises connues", dx + 14, dy + 56, 1.0f, C_CYAN, 0);
    // trier : les plus proches d'abord
    struct BR { const Beacon* b; float d2; };
    std::vector<BR> list;
    for (const auto& [k, b] : world_.beacons()) {
        float dxp = b.pos.x + 0.5f - pos_.x, dzp = b.pos.z + 0.5f - pos_.z;
        list.push_back({&b, dxp * dxp + dzp * dzp});
    }
    std::sort(list.begin(), list.end(), [](const BR& a, const BR& b) { return a.d2 < b.d2; });
    float ry = dy + 76;
    int maxRows = std::max(1, int((ph - 72 - 94) / 22));
    if (list.empty()) {
        icon(ICON_FILAMENT, dx + 14, ry + 4, 26, R(140, 168, 186, 200));
        text("Aucune balise posée.", dx + 48, ry + 5, 1.05f, C_DIM, 0);
        text("Fabriquez une Balise d'Écho (Établi requis), posez-la, puis posez-en une seconde à moins de 28 blocs.", dx + 14, ry + 38, 0.95f, C_MUTED, 0, dw - 28);
    } else {
        for (int i = 0; i < int(list.size()) && i < maxRows; ++i) {
            const Beacon& b = *list[i].b;
            int nLinks = int(b.links.size());
            uint32_t dot = nLinks == 0 ? R(150, 166, 180) : (nLinks == 1 ? C_CYAN : C_GOLD);
            renderer_.uiDisc((dx + 20) * uiScale_, (ry + 8) * uiScale_, 3.2f * uiScale_, dot);
            char lb[96];
            std::snprintf(lb, sizeof(lb), "(%d, %d, %d)", b.pos.x, b.pos.y, b.pos.z);
            text(lb, dx + 32, ry + 2, 0.98f, R(222, 232, 240, 238), 0);
            const char* status = nLinks == 0 ? "isolée" : (nLinks == 1 ? "1 lien" : "2 liens");
            text(status, dx + dw - 14, ry + 2, 0.95f, dot, 2);
            // distance
            float dist = std::sqrt(list[i].d2);
            char db[32]; std::snprintf(db, sizeof(db), "%.0f b", dist);
            text(db, dx + 32, ry + 14, 0.82f, C_MUTED, 0);
            ry += 27;
        }
        if (int(list.size()) > maxRows) {
            text("..." + std::to_string(int(list.size()) - maxRows) + " autres balises", dx + 14, ry + 2, 0.9f, C_MUTED, 0);
        }
    }
    // aide contextuelle en bas
    float hy = dy + ph - 74 - 54;
    uint32_t hcol = C_CYAN;
    const char* htxt = "Approchez-vous d'une balise (6 blocs) pour la tisser ou utiliser l'Élan.";
    if (echoAction_ == EchoAction::WeaveReady) htxt = "Prêt : utilisez Tisser (E) pour relier la balise proche à une balise libre.";
    else if (echoAction_ == EchoAction::SurgeReady) htxt = "Prêt : utilisez Élan (E) pour voyager vers une autre balise du réseau.";
    else if (echoAction_ == EchoAction::WeaveTooFar) { htxt = "Balise isolée : aucune balise libre à moins de 28 blocs."; hcol = C_ORANGE; }
    rect(dx + 12, hy, dw - 24, 48, withAlpha(R(18, 46, 58), 0.85f));
    rect(dx + 12, hy, 2.4f, 48, hcol);
    text(htxt, dx + 22, hy + 8, 0.95f, hcol, 0, dw - 46);
    text("Utilisez l'onglet Artisanat pour fabriquer les balises.", dx + 22, hy + 28, 0.9f, C_DIM, 0, dw - 46);
    // (ly/dy unused warnings)
    (void)H;
}

void Game::renderInvCreative() {
    const float W = uiW_, H = uiH_;
    const float pw = std::min(W - 48.0f, 900.0f), ph = 426;
    const float px = std::round(W * 0.5f - pw * 0.5f), py = std::round((H - ph) * 0.5f + 8);
    text("Palette créative", px + 26, py + 14, 2.0f, C_TEXT, 0);
    text("Touchez un objet pour l'ajouter à votre sac (pile complète).", px + 196, py + 22, 0.95f, C_DIM, 0);
    drawButtons(1);
    // bas de panneau : détail du dernier objet + rappels
    float ix = px + 30, iy = py + 182;
    rect(ix, iy, pw - 60, 112, R(62, 94, 116, 220));
    rect(ix + 1.4f, iy + 1.4f, pw - 62.8f, 109.2f, R(8, 16, 26, 232));
    if (paletteLast_ >= 0 && paletteLast_ + 1 < ITEM_COUNT) {
        const ItemDef& def = itemDef(uint16_t(paletteLast_ + 1));
        icon(def.icon, ix + 16, iy + 16, 58, 0xFFFFFFFFu);
        text(def.name, ix + 86, iy + 16, 1.8f, C_GOLD, 0, pw - 180);
        const char* kind = def.placeBlock ? "Bloc plaçable" : ((def.food || def.seve) ? "Consommable" : "Ressource / composant");
        text(kind, ix + 86, iy + 40, 1.05f, C_CYAN, 0);
        char lb[192];
        if (def.placeBlock == BLOCK_BEACON) std::snprintf(lb, sizeof(lb), "Poser deux balises puis Tisser pour créer un dôme et activer l'Élan.");
        else if (def.placeBlock) std::snprintf(lb, sizeof(lb), "Bloc de construction — posez-le avec F ou le bouton Poser. Casse instantanée en créatif.");
        else std::snprintf(lb, sizeof(lb), "Objet utilisable depuis la barre rapide (mangez avec F ou le bouton Manger).");
        text(lb, ix + 86, iy + 58, 0.98f, R(208, 222, 234, 235), 0, pw - 180);
        if (craftMessageTimer_ > 0 && !craftMessage_.empty()) text(craftMessage_, ix + 86, iy + 82, 0.98f, C_GREEN, 0, pw - 180);
    } else {
        icon(ICON_STAR, ix + 18, iy + 20, 48, C_GOLD);
        text("Mode créatif", ix + 82, iy + 16, 1.6f, C_GOLD, 0);
        text("Vol libre (Sauter = monter, Maj/maintenir Bas = descendre), casse instantanée,", ix + 82, iy + 42, 1.0f, R(210, 224, 236, 235), 0, pw - 180);
        text("artisanat gratuit et palettes d'objets illimitées. Touchez une icône ci-dessus pour vous équiper.", ix + 82, iy + 60, 1.0f, R(210, 224, 236, 235), 0, pw - 180);
    }
    text("Le mode créatif se désactive depuis le menu Pause (Échap / bouton Pause).", px + 32, py + ph - 42, 0.96f, C_DIM, 0);
    drawButtons(3);
}

// ---------------------------------------------------------------------------
// Écran de mort
// ---------------------------------------------------------------------------
void Game::renderDead() {
    const float W = uiW_, H = uiH_;
    const float pw = 400, ph = 280, px = std::round(W * 0.5f - pw * 0.5f), py = std::round(H * 0.5f - ph * 0.5f);
    drawPanel(px, py, pw, ph, C_RED);
    icon(ICON_HEART, px + pw * 0.5f - 19, py + 20, 38, R(236, 112, 104));
    text("Vous avez succombé", px + pw * 0.5f, py + 68, 2.35f, R(244, 196, 188), 1);
    text("Cause : " + deathCause_, px + pw * 0.5f, py + 100, 1.25f, R(232, 214, 214, 235), 1);
    char line[160];
    std::snprintf(line, sizeof(line), "Jour %u • %s", dayCount_, phaseName());
    text(line, px + pw * 0.5f, py + 122, 1.0f, R(190, 174, 178, 230), 1);
    text("Votre inventaire est conservé. Vous réapparaîtrez au point d'apparition.", px + pw * 0.5f, py + 144, 0.95f, R(184, 172, 178, 225), 1, pw - 44);
    drawButtons(0);
}

} // namespace aetheria
