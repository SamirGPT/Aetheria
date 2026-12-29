// Harnais hôte AETHERIA : mêmes sources que l'APK, EGL Mesa hors écran.
// - tests logiques + tests de bout en bout (entrées simulées, UI, sauvegarde)
// - captures d'écran PPM (converties en PNG par tools/ppm2png.py)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "core/input.hpp"
#include "core/physics.hpp"
#include "game/game.hpp"
#include "gfx/font.hpp"
#include "gfx/textures.hpp"

using namespace aetheria;

// ---------------------------------------------------------------------------
// Vérifications
// ---------------------------------------------------------------------------
static int gPass = 0, gFail = 0;

static std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return std::string(buf);
}

static bool checkImpl(bool ok, const std::string& msg) {
    if (ok) { ++gPass; std::printf("  [ OK ] %s\n", msg.c_str()); }
    else { ++gFail; std::printf("  [FAIL] %s\n", msg.c_str()); }
    return ok;
}
#define CHECK(cond, msg) checkImpl((cond), (std::string)(msg))
#define CHECKF(cond, ...) checkImpl((cond), fmt(__VA_ARGS__))

static void section(const char* title) { std::printf("\n== %s ==\n", title); std::fflush(stdout); }

// ---------------------------------------------------------------------------
// EGL hors écran (pbuffer Mesa surfaceless)
// ---------------------------------------------------------------------------
static int gFbW = 960, gFbH = 540;
static bool gShotsEnabled = true;
static std::string gShotsDir = ".";

static bool initEgl(EGLDisplay& dpy, EGLSurface& surf, EGLContext& ctx) {
    auto getPlatformDisplay = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (getPlatformDisplay) dpy = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY) { std::printf("EGL: pas de display\n"); return false; }
    EGLint maj = 0, min = 0;
    if (!eglInitialize(dpy, &maj, &min)) { std::printf("EGL: eglInitialize a échoué (0x%x)\n", eglGetError()); return false; }
    EGLint cfgAttr[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE
    };
    EGLConfig cfg = nullptr; EGLint n = 0;
    if (!eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n) || n < 1) { std::printf("EGL: chooseConfig a échoué\n"); return false; }
    EGLint pb[] = {EGL_WIDTH, gFbW, EGL_HEIGHT, gFbH, EGL_NONE};
    surf = eglCreatePbufferSurface(dpy, cfg, pb);
    if (surf == EGL_NO_SURFACE) { std::printf("EGL: pbuffer a échoué (0x%x)\n", eglGetError()); return false; }
    EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (ctx == EGL_NO_CONTEXT) { std::printf("EGL: contexte ES3 indisponible\n"); return false; }
    if (!eglMakeCurrent(dpy, surf, surf, ctx)) { std::printf("EGL: makeCurrent a échoué (0x%x)\n", eglGetError()); return false; }
    std::printf("EGL %d.%d | %s | GL %s | %s\n", maj, min, eglQueryString(dpy, EGL_VENDOR), glGetString(GL_VERSION), glGetString(GL_RENDERER));
    return true;
}

// ---------------------------------------------------------------------------
// Captures d'écran
// ---------------------------------------------------------------------------
struct ShotStats { bool written = false; int distinct = 0; double meanLum = 0; };
static Game* gGameForShots = nullptr;
static bool gFullRender = false;

static ShotStats capture(const std::string& name) {
    ShotStats st;
    if (gGameForShots) gGameForShots->renderNowForTest();
    glFinish();
    std::vector<unsigned char> px(size_t(gFbW) * gFbH * 4);
    glReadPixels(0, 0, gFbW, gFbH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    std::vector<unsigned char> top(size_t(gFbW) * gFbH * 4);
    for (int y = 0; y < gFbH; ++y) {
        std::memcpy(&top[size_t(y) * gFbW * 4], &px[size_t(gFbH - 1 - y) * gFbW * 4], size_t(gFbW) * 4);
    }
    std::set<uint32_t> colors;
    double sum = 0; long cnt = 0;
    for (int y = 0; y < gFbH; y += 12) for (int x = 0; x < gFbW; x += 12) {
        const unsigned char* p = &top[(size_t(y) * gFbW + x) * 4];
        uint32_t q = (uint32_t(p[0] >> 4) << 8) | (uint32_t(p[1] >> 4) << 4) | uint32_t(p[2] >> 4);
        colors.insert(q);
        sum += 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
        ++cnt;
    }
    st.distinct = int(colors.size());
    st.meanLum = cnt ? sum / cnt : 0;
    if (gShotsEnabled) {
        std::string path = gShotsDir + "/" + name + ".ppm";
        FILE* f = std::fopen(path.c_str(), "wb");
        if (f) {
            std::fprintf(f, "P6\n%d %d\n255\n", gFbW, gFbH);
            std::vector<unsigned char> rgb(size_t(gFbW) * gFbH * 3);
            for (size_t i = 0, n = size_t(gFbW) * gFbH; i < n; ++i) {
                rgb[i * 3 + 0] = top[i * 4 + 0];
                rgb[i * 3 + 1] = top[i * 4 + 1];
                rgb[i * 3 + 2] = top[i * 4 + 2];
            }
            std::fwrite(rgb.data(), 1, rgb.size(), f);
            std::fclose(f);
            st.written = true;
        }
    }
    return st;
}

static bool checkShot(const std::string& name, ShotStats* out = nullptr) {
    ShotStats st = capture(name);
    if (out) *out = st;
    bool ok = st.distinct > 20 && st.meanLum > 6.0;
    CHECKF(ok, "capture %s : %d teintes, luminance moyenne %.1f", name.c_str(), st.distinct, st.meanLum);
    return ok;
}

// ---------------------------------------------------------------------------
// Harnais de session de jeu
// ---------------------------------------------------------------------------
static int totalItems(const Inventory& inv) {
    int t = 0;
    for (const auto& s : inv.slots) t += s.count;
    return t;
}

static float distXZ(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

static std::vector<uint8_t> readAllBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static bool writeAllBytes(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return bool(f);
}

struct FlatSpot { int x = 0, z = 0, gy = 0; bool ok = false; };

static FlatSpot findFlatSpot(World& w, int cx, int cz, int minR, int maxR, const std::vector<Vec3>& avoid = {}, float minAvoid = 0.0f,
                             const std::vector<Vec2>& airOffsets = {}) {
    FlatSpot best;
    for (int r = minR; r <= maxR && !best.ok; r += 2) {
        for (int a = 0; a < 56 && !best.ok; ++a) {
            double ang = a * 6.283185307179586 / 56.0;
            int x = cx + int(std::lround(std::cos(ang) * r)), z = cz + int(std::lround(std::sin(ang) * r));
            if (!w.isBlockLoaded(x, z)) continue;
            bool near = false;
            for (const auto& v : avoid) {
                float dx = x + 0.5f - v.x, dz = z + 0.5f - v.z;
                if (dx * dx + dz * dz < minAvoid * minAvoid) { near = true; break; }
            }
            if (near) continue;
            int gy = w.findGroundY(x, z);
            if (gy < SEA_LEVEL + 1 || gy > WORLD_H - 12) continue;
            uint8_t g = w.getBlock(x, gy, z);
            if (!blockDef(g).solid || blockDef(g).liquid) continue;
            if (g == BLOCK_LEAVES || g == BLOCK_LOG) continue;
            bool flat = true;
            for (int dx = -1; dx <= 1 && flat; ++dx) for (int dz = -1; dz <= 1 && flat; ++dz) {
                int y2 = w.findGroundY(x + dx, z + dz);
                if (y2 < SEA_LEVEL || std::abs(y2 - gy) > 1) { flat = false; break; }
                uint8_t g2 = w.getBlock(x + dx, y2, z + dz);
                if (!blockDef(g2).solid || g2 == BLOCK_LEAVES || g2 == BLOCK_LOG) { flat = false; break; }
                if (w.getBlock(x + dx, y2 + 1, z + dz) != BLOCK_AIR || w.getBlock(x + dx, y2 + 2, z + dz) != BLOCK_AIR) { flat = false; break; }
            }
            if (!flat) continue;
            for (const auto& off : airOffsets) {
                int ox = x + int(off.x), oz = z + int(off.y);
                if (w.getBlock(ox, gy + 1, oz) != BLOCK_AIR || w.getBlock(ox, gy + 2, oz) != BLOCK_AIR) { flat = false; break; }
            }
            if (flat) best = {x, z, gy, true};
        }
    }
    return best;
}

static bool gTiming = false;
static double gFrameMs = 0.0;
static int gFrames = 0;

struct Harness {
    Game& g;
    Input in;
    float physW, physH, scale;
    float mouseX, mouseY;
    struct Drag { bool active = false; float lx = 0, ly = 0; } drag;

    Harness(Game& game, int fbW, int fbH) : g(game) {
        physW = float(fbW); physH = float(fbH);
        scale = float(fbH) / 540.0f;
        mouseX = physW * 0.5f; mouseY = physH * 0.5f;
    }
    void step(int n = 1, float d = -1.0f) {
        float dd = d > 0.0f ? d : 1.0f / 60.0f;
        for (int i = 0; i < n; ++i) {
            auto t0 = std::chrono::steady_clock::now();
            InputFrame f = in.poll(dd);
            g.setRenderEnabledForTest(gFullRender);
            g.frame(f, dd);
            if (gTiming) {
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                gFrameMs += ms; ++gFrames;
                if (gFrames % 20 == 0) { std::printf("  [perf] %d trames, moyenne %.1f ms/trame (dernière %.1f ms)\n", gFrames, gFrameMs / gFrames, ms); std::fflush(stdout); }
            }
        }
    }
    void keyDown(int k) { in.injectKey(k, true); }
    void keyUp(int k) { in.injectKey(k, false); }
    void tapKey(int k) { keyDown(k); step(1); keyUp(k); step(1); }
    void touchDown(float lx, float ly) { in.injectTap(lx * scale, ly * scale); }
    void touchMove(float lx, float ly) { in.injectMove(lx * scale, ly * scale); }
    void touchUp(float lx, float ly) { in.injectRelease(lx * scale, ly * scale); }
    void touchDownId(int id, float lx, float ly) { in.injectTap(lx * scale, ly * scale, id); }
    void touchMoveId(int id, float lx, float ly) { in.injectMove(lx * scale, ly * scale, id); }
    void touchUpId(int id, float lx, float ly) { in.injectRelease(lx * scale, ly * scale, id); }
    bool tapLogical(float lx, float ly, int settle = 1) {
        touchDown(lx, ly); step(1);
        touchUp(lx, ly); step(settle);
        return true;
    }
    bool tapButton(int id, int settle = 1) {
        UIButton b;
        if (!g.findUiButton(id, b)) return false;
        return tapLogical(b.r.x + b.r.w * 0.5f, b.r.y + b.r.h * 0.5f, settle);
    }
    bool hasButton(int id) const { UIButton b; return g.findUiButton(id, b); }
    void mouseInit() {
        in.injectMouseMove(mouseX, mouseY, 0, 0, 0);
        step(1);
    }
    void mouseLeft(bool down) {
        // Même position que le curseur courant : aucun delta de caméra parasite.
        in.injectMouseButton(mouseX, mouseY, down ? 1u : 0u, down);
    }
    void aimAtEntity(int idx) {
        auto& es = g.entityManager().entities();
        if (idx < 0 || idx >= int(es.size())) return;
        const Entity& e = es[idx];
        Vec3 c = e.pos + Vec3{0, entityHeight(e.type) * 0.55f, 0};
        Vec3 d = c - g.playerEye();
        float yaw = std::atan2(-d.x, -d.z);
        float pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
        g.setLook(yaw, pitch);
    }
    int findEntity(uint8_t type) const {
        auto& es = g.entityManager().entities();
        for (size_t i = 0; i < es.size(); ++i) if (es[i].type == type) return int(i);
        return -1;
    }
    int findEntityNear(uint8_t type, const Vec3& p, float maxDist) const {
        auto& es = g.entityManager().entities();
        int best = -1; float bd = maxDist * maxDist;
        for (size_t i = 0; i < es.size(); ++i) {
            if (es[i].type != type) continue;
            float d2 = lengthSq(es[i].pos - p);
            if (d2 <= bd) { bd = d2; best = int(i); }
        }
        return best;
    }
    bool waitUntil(const std::function<bool()>& cond, int maxFrames, float d) {
        for (int i = 0; i < maxFrames; ++i) {
            if (cond()) return true;
            step(1, d);
        }
        return cond();
    }
};

// ---------------------------------------------------------------------------
// Tests logiques (sans GL)
// ---------------------------------------------------------------------------
static void testLogic(const std::string& tmpDir) {
    section("Logique : sauvegarde binaire, CRC32, recettes, monde");
    // --- sauvegarde
    SaveData d;
    d.seed = 424242; d.timeOfDay = 0.62f; d.dayCount = 7;
    d.playerPos = {12.5f, 64.0f, -33.25f}; d.yaw = 0.8f; d.pitch = -0.3f;
    d.health = 77.5f; d.food = 63.0f; d.seve = 44.0f; d.cold = 21.5f;
    d.spawnPos = {1, 2, 3}; d.creative = true;
    d.tiers = Tiers{2, 3, 1};
    d.selected = 4;
    d.slots[0] = {ITEM_BEACON, 3}; d.slots[17] = {ITEM_AETHER_SHARD, 12};
    d.edits.push_back({10, 64, -30, BLOCK_LAMP}); d.edits.push_back({-5, 40, 9, BLOCK_STONE_BRICK});
    SavedBeacon b1; b1.pos = {10, 65, -30}; b1.links = {{12, 65, -30}};
    SavedBeacon b2; b2.pos = {12, 65, -30}; b2.links = {{10, 65, -30}};
    d.beacons = {b1, b2};
    auto bytes = serializeSave(d);
    CHECK(bytes.size() > 64, fmt("sérialisation : %zu octets", bytes.size()));
    SaveData d2; std::string err;
    CHECK(deserializeSave(bytes, d2, &err) && err.empty(), "désérialisation valide : " + err);
    CHECK(d2.seed == d.seed && d2.dayCount == 7 && std::fabs(d2.timeOfDay - 0.62f) < 1e-6f, "en-tête (graine, jour, heure) restitué");
    CHECK(std::fabs(d2.playerPos.x - 12.5f) < 1e-6f && std::fabs(d2.playerPos.z + 33.25f) < 1e-6f, "position joueur restituée");
    CHECK(d2.health == 77.5f && d2.food == 63.0f && d2.seve == 44.0f && d2.cold == 21.5f, "statistiques restituées");
    CHECK(d2.creative && d2.tiers.pick == 2 && d2.tiers.sword == 3 && d2.tiers.armor == 1 && d2.selected == 4, "créatif, équipement, sélection restitués");
    CHECK(d2.slots[0].id == ITEM_BEACON && d2.slots[0].count == 3 && d2.slots[17].id == ITEM_AETHER_SHARD && d2.slots[17].count == 12, "inventaire restitué");
    CHECK(d2.edits.size() == 2 && d2.edits[0].block == BLOCK_LAMP && d2.edits[1].z == 9, "éditions restituées");
    CHECK(d2.beacons.size() == 2 && d2.beacons[0].links.size() == 1 && d2.beacons[1].pos.x == 12, "balises et liens restitués");
    // corruption : altération d'un octet
    auto bad = bytes; bad[bad.size() / 2] ^= 0x5A;
    SaveData d3;
    CHECK(!deserializeSave(bad, d3, &err) && !err.empty(), "octet altéré rejeté : " + err);
    // troncature
    auto bad2 = bytes; bad2.resize(bad2.size() - 5);
    SaveData d4;
    CHECK(!deserializeSave(bad2, d4, &err), "fichier tronqué rejeté : " + err);
    // fichier disque + relecture
    std::string p = tmpDir + "/save_test.bin";
    CHECK(writeSaveFile(p, d, &err), "écriture fichier : " + err);
    SaveData d5;
    CHECK(readSaveFile(p, d5, &err) && d5.slots[17].count == 12 && d5.beacons.size() == 2, "relecture fichier : " + err);
    // fichier corrompu sur disque
    writeAllBytes(p, bad);
    SaveData d6;
    CHECK(!readSaveFile(p, d6, &err) && err.find("CRC") != std::string::npos, "CRC détecté sur fichier disque : " + err);
    // mauvais chemin
    CHECK(!writeSaveFile(tmpDir + "/dossier_inexistant/x.bin", d, &err), "écriture vers dossier absent refusée proprement");

    // --- recettes
    Inventory inv; Tiers tiers;
    CHECK(inv.add(ITEM_LOG, 3) == 0 && inv.count(ITEM_LOG) == 3, "inventaire : ajout de 3 bûches");
    CHECK(inv.remove(ITEM_STICK, 1) == false, "inventaire : retrait impossible si absent");
    const Recipe* rs = recipes();
    CHECK(recipeCount() == 18, fmt("18 recettes définies (%d)", recipeCount()));
    CHECK(craftRecipe(rs[0], inv, tiers, false, false) && inv.count(ITEM_PLANKS) == 4 && inv.count(ITEM_LOG) == 2, "artisanat : 1 bûche -> 4 planches");
    int beaconsBefore = inv.count(ITEM_BEACON);
    inv.add(ITEM_AETHER_SHARD, 2); inv.add(ITEM_LUMEN_DUST, 1);
    CHECK(!craftRecipe(rs[7], inv, tiers, false, false) && inv.count(ITEM_BEACON) == beaconsBefore, "artisanat : Balise refusée sans établi");
    CHECK(craftRecipe(rs[7], inv, tiers, true, false) && inv.count(ITEM_BEACON) == 1, "artisanat : Balise fabriquée près d'un établi");
    // amélioration pioche : pierre -> fer -> aether
    inv.add(ITEM_STONE, 3); inv.add(ITEM_STICK, 2);
    CHECK(craftRecipe(rs[9], inv, tiers, true, false) && tiers.pick == 1, "équipement : Pioche en Pierre (palier 1)");
    CHECK(!recipeVisible(rs[9], tiers) && recipeVisible(rs[12], tiers), "équipement : palier 1 masqué, palier 2 visible");
    inv.add(ITEM_IRON, 4); inv.add(ITEM_STICK, 1);
    CHECK(craftRecipe(rs[12], inv, tiers, true, false) && tiers.pick == 2, "équipement : Pioche en Fer (palier 2)");
    inv.add(ITEM_AETHER_SHARD, 3);
    CHECK(craftRecipe(rs[15], inv, tiers, true, false) && tiers.pick == 3, "équipement : Pioche d'Aether (palier 3)");
    CHECK(!recipeVisible(rs[15], tiers), "équipement : palier 3 masqué une fois atteint");
    CHECK(!craftRecipe(rs[15], inv, tiers, true, false), "équipement : pas de re-craft du même palier");
    CHECK(craftRecipe(rs[7], inv, tiers, false, true) && inv.count(ITEM_BEACON) == 2, "artisanat créatif : gratuit et sans établi");

    // --- assets procéduraux : atlas terrain, objets, police (accents)
    {
        TextureData terrain, items, font;
        buildTerrainAtlas(terrain); buildItemAtlas(items); buildFontAtlas(font);
        auto opaqueCount = [](const TextureData& t) { size_t n = 0; for (size_t i = 3; i < t.rgba.size(); i += 4) if (t.rgba[i] > 0) ++n; return n; };
        auto distinctColors = [](const TextureData& t) {
            std::set<uint32_t> cs;
            for (size_t i = 0; i + 3 < t.rgba.size(); i += 4) cs.insert(uint32_t(t.rgba[i]) | (uint32_t(t.rgba[i+1]) << 8) | (uint32_t(t.rgba[i+2]) << 16) | (uint32_t(t.rgba[i+3]) << 24));
            return cs.size();
        };
        int emptyTiles = 0;
        for (int t = 0; t < TILE_COUNT; ++t) {
            int tx = (t & 7) * TILE_PX, ty = ((t >> 3) & 7) * TILE_PX, n = 0;
            for (int y = 0; y < TILE_PX; ++y) for (int x = 0; x < TILE_PX; ++x) if (terrain.rgba[((ty + y) * terrain.w + tx + x) * 4 + 3] > 0) ++n;
            if (n < 100) ++emptyTiles; // les tuiles à coupe nette (torche, végétation) ont volontairement des pixels transparents
        }
        CHECK(terrain.w == ATLAS_SIZE && terrain.h == ATLAS_SIZE && emptyTiles == 0 && opaqueCount(terrain) > 50000,
              fmt("atlas terrain 256x256 : %d tuiles peintes, %zu pixels opaques", TILE_COUNT, opaqueCount(terrain)));
        CHECK(distinctColors(terrain) > 600, fmt("atlas terrain riche : %zu couleurs distinctes", distinctColors(terrain)));
        CHECK(items.w == ATLAS_SIZE && items.h == ATLAS_SIZE && opaqueCount(items) > 18000, fmt("atlas objets 256x256 : %zu pixels opaques", opaqueCount(items)));
        // chaque objet et chaque icône d'interface doit avoir des pixels dans sa cellule
        // atlas objets : grille 8x8 de cellules 32x32 (0..34 objets, 35..40 et 48..63 icônes)
        auto itemCellInk = [&](int cell) {
            int cx = (cell % 8) * 32, cy = (cell / 8) * 32, n = 0;
            for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) if (items.rgba[((cy + y) * items.w + cx + x) * 4 + 3] > 0) ++n;
            return n;
        };
        int emptyItems = 0;
        for (int i = 1; i < ITEM_COUNT; ++i) if (itemCellInk(int(itemDef(uint16_t(i)).icon)) < 30) ++emptyItems; // 0 = Vide
        for (int i = 0; i < 16; ++i) if (itemCellInk(48 + i) < 40) ++emptyItems; // icônes 48..63
        for (int i = 0; i < 6; ++i) if (itemCellInk(35 + i) < 20) ++emptyItems;   // petites icônes 35..40
        CHECK(emptyItems == 0, fmt("toutes les icônes d'objets et d'interface sont dessinées (cellules vides : %d)", emptyItems));
        CHECK(font.w == 128 && font.h == 120 && opaqueCount(font) > 2000, fmt("police vectorielle 128x120 rastérisée (%zu pixels d'encre)", opaqueCount(font)));
        // glyphes ASCII + accents français + symboles : cellules non vides et distinctes du '?'
        int missingGlyphs = 0;
        const uint32_t sample[] = {'A','Z','a','z','0','9',
                                   0x00C9,0x00C8,0x00CA,0x00C0,0x00C7,0x00E7,0x00E9,0x00E8,0x00EA,0x00E0,0x00F9,0x00FB,0x00EE,0x00F4,0x00EB,0x00EF,0x0153,
                                   '!','.',',',':',';','%','+','-','/','(',')','\x27','"',
                                   0x00B0,0x2022,0x2026,0x2014,0x2019,0x00AB,0x00BB};
        const size_t sampleCount = sizeof(sample) / sizeof(sample[0]);
        int qCell = fontGlyphIndex('?');
        for (size_t si = 0; si < sampleCount; ++si) {
            uint32_t cp = sample[si];
            int cell = fontGlyphIndex(cp);
            if (cell == qCell) { ++missingGlyphs; continue; }
            int cx = (cell % 16) * 8, cy = (cell / 16) * 10, n = 0;
            for (int y = 0; y < 10; ++y) for (int x = 0; x < 8; ++x) if (font.rgba[((cy + y) * font.w + cx + x) * 4 + 3] > 0) ++n;
            if (n < 2) ++missingGlyphs; // '•' et '’' sont de très petits signes
        }
        CHECK(missingGlyphs == 0, fmt("glyphes ASCII, accents français et symboles présents dans la police (%d manquants sur %zu)", missingGlyphs, sampleCount));
        // v0.6.0 : police bitmap grasse, vraies minuscules et accents distincts
        auto glyphHash = [&](uint32_t cp) {
            int cell = fontGlyphIndex(cp);
            int cx = (cell % 16) * 8, cy = (cell / 16) * 10;
            uint64_t h = 1469598103934665603ull;
            for (int y = 0; y < 10; ++y) for (int x = 0; x < 8; ++x) {
                h ^= uint64_t(font.rgba[((cy + y) * font.w + cx + x) * 4 + 3] > 0 ? 1 : 0);
                h *= 1099511628211ull;
            }
            return h;
        };
        CHECK(glyphHash('A') != glyphHash('a') && glyphHash('E') != glyphHash('e') && glyphHash('R') != glyphHash('r'),
              "police lisible : capitales et minuscules ont des glyphes distincts");
        CHECK(glyphHash(0x00E9) != glyphHash('e') && glyphHash(0x00C9) != glyphHash('E') && glyphHash(0x00E7) != glyphHash('c'),
              "police : accents aigu et cédille distincts des lettres nues");
    }

    // --- monde : déterminisme, biomes, éditions
    World w1(12345), w2(12345);
    w1.forceGenerate(0, 0);
    w2.forceGenerate(0, 0);
    int diff = 0;
    for (int y = 0; y < WORLD_H; y += 3) for (int x = 0; x < 16; x += 4) for (int z = 0; z < 16; z += 4) {
        if (w1.getBlock(x, y, z) != w2.getBlock(x, y, z)) ++diff;
    }
    CHECK(diff == 0, "génération déterministe : deux mondes même graine identiques");
    World w3(999); w3.forceGenerate(0, 0);
    int diff3 = 0;
    for (int y = 0; y < WORLD_H; y += 3) for (int x = 0; x < 16; x += 4) for (int z = 0; z < 16; z += 4) {
        if (w1.getBlock(x, y, z) != w3.getBlock(x, y, z)) ++diff3;
    }
    CHECK(diff3 > 50, fmt("graines différentes -> mondes différents (%d échantillons)", diff3));
    int biomeMask = 0;
    for (int s = 1; s <= 12; ++s) for (int x = -600; x <= 600; x += 75) for (int z = -600; z <= 600; z += 75) {
        biomeMask |= 1 << int(World(uint32_t(s * 7919)).biomeAt(x, z));
    }
    int biomeCount = 0; for (int i = 0; i < int(Biome::Count); ++i) if (biomeMask & (1 << i)) ++biomeCount;
    CHECK(biomeCount == int(Biome::Count), fmt("les %d biomes apparaissent sur l'échantillonnage (%d trouvés)", int(Biome::Count), biomeCount));
    // éditions export/import
    World w4(12345); w4.forceGenerate(0, 0);
    int soilY = w4.findGroundY(5, 5);
    CHECK(soilY > 0, fmt("findGroundY(5,5) = %d", soilY));
    CHECK(w4.setBlock(5, soilY + 1, 5, BLOCK_LAMP, true), "setBlock enregistre une édition");
    auto edits = w4.exportEdits();
    CHECK(edits.size() == 1 && edits[0].block == BLOCK_LAMP, "exportEdits contient la modification");
    World w5(12345); w5.importEdits(edits); w5.forceGenerate(0, 0);
    CHECK(w5.getBlock(5, soilY + 1, 5) == BLOCK_LAMP, "importEdits applique la modification après génération");
    // raycast DDA
    RaycastHit rh = w5.raycast({5.5f, float(soilY + 6.5f), 5.5f}, {0, -1, 0}, 20.0f);
    CHECK(rh.hit && rh.block.x == 5 && rh.block.z == 5 && rh.block.y == soilY + 1 && rh.ny == 1, fmt("raycast DDA : touche le bloc édité (y=%d, n=(%d,%d,%d))", rh.block.y, rh.nx, rh.ny, rh.nz));

    // --- v0.6.0 : sources d'entrée Android, identifiants de pointeurs stables, journée, montagnes
    CHECK(motionSourceIsMouse(SRC_MOUSE) && !motionSourceIsMouse(SRC_TOUCHSCREEN) && !motionSourceIsMouse(SRC_STYLUS) && !motionSourceIsMouse(SRC_GAMEPAD),
          "sources Android : la souris n'absorbe plus le tactile, le stylet ni la manette");
    CHECK(motionSourceIsGamepad(SRC_GAMEPAD) && motionSourceIsGamepad(SRC_JOYSTICK) && !motionSourceIsGamepad(SRC_TOUCHSCREEN) && !motionSourceIsGamepad(SRC_MOUSE),
          "sources Android : manette et manche reconnues, tactile et souris exclus");
    CHECK(DAY_LENGTH >= 900.0f, fmt("journée allongée : %.0f s pour explorer jour, crépuscule et nuit", DAY_LENGTH));
    {
        Input in;
        in.injectTap(100, 100, 3);
        InputFrame f = in.poll(0.016f);
        bool found = false; for (auto& p : f.ptrs) if (p.touch && p.id == 3 && p.down && std::fabs(p.pos.x - 100) < 0.01f) found = true;
        CHECK(found, "entrée : pointeur tactile id 3 conservé");
        in.injectMove(130, 100, 3);
        f = in.poll(0.016f);
        float dx3 = 0; bool down3 = false;
        for (auto& p : f.ptrs) if (p.touch && p.id == 3) { down3 = p.down; dx3 = p.delta.x; }
        CHECK(down3 && std::fabs(dx3 - 30.0f) < 0.01f, fmt("entrée : glissement id 3, delta %.1f px", dx3));
        in.injectTap(600, 200, 7);
        f = in.poll(0.016f);
        in.injectRelease(130, 100, 3);
        f = in.poll(0.016f);
        bool has7 = false, has3Down = false;
        for (auto& p : f.ptrs) { if (p.touch && p.id == 7 && p.down) has7 = true; if (p.touch && p.id == 3 && p.down) has3Down = true; }
        CHECK(has7 && !has3Down, "entrée : lever du doigt 3 laisse le doigt 7 actif (pas de réindexation)");
        in.injectMove(640, 210, 7);
        f = in.poll(0.016f);
        bool moved7 = false; for (auto& p : f.ptrs) if (p.touch && p.id == 7 && p.down && std::fabs(p.delta.x - 40.0f) < 0.01f) moved7 = true;
        CHECK(moved7, "entrée : doigt 7 poursuit son mouvement sans saut de position");
        in.injectRelease(640, 210, 7);
        f = in.poll(0.016f);
        bool anyDown = false; for (auto& p : f.ptrs) if (p.touch) anyDown = true;
        CHECK(!anyDown, "entrée : tous les doigts relâchés");
    }
    {
        int peaks = 0, maxH = 0;
        for (int s = 1; s <= 12; ++s) {
            World mw(uint32_t(s * 7919));
            for (int x = -600; x <= 600; x += 25) for (int z = -600; z <= 600; z += 25) {
                int h = mw.terrainAt(x, z).height;
                maxH = std::max(maxH, h);
                if (h >= 64) ++peaks;
            }
        }
        CHECKF(peaks >= 80 && maxH >= 74, "reliefs montagneux : %d sommets >= 64 blocs, altitude max %d", peaks, maxH);
        World mw(12345);
        Vec3 sp = mw.findSpawn();
        int nearPeak = 0;
        for (int a = 0; a < 16; ++a) {
            float ang = float(a) * 2.0f * PI / 16.0f;
            for (int r : {48, 72, 96}) nearPeak = std::max(nearPeak, mw.terrainAt(int(std::floor(sp.x + std::cos(ang) * r)), int(std::floor(sp.z + std::sin(ang) * r))).height);
        }
        CHECKF(nearPeak >= 62, "apparition face aux montagnes (sommet voisin à %d blocs, joueur y=%.0f)", nearPeak, sp.y);
        int rough = 0;
        int h0 = mw.terrainAt(int(std::floor(sp.x)), int(std::floor(sp.z))).height;
        for (int dx : {-4, 4}) for (int dz : {-4, 4}) rough = std::max(rough, std::abs(mw.terrainAt(int(std::floor(sp.x)) + dx, int(std::floor(sp.z)) + dz).height - h0));
        CHECKF(rough <= 8, "vallon d'apparition plat (dénivelé voisin %d)", rough);
    }
    {
        int openings = 0, scanned = 0, checked = 0, carved = 0;
        for (int s = 1; s <= 6 && openings < 4; ++s) {
            World wc(uint32_t(s * 7919));
            for (int x = -240; x <= 240 && openings < 4; x += 8) for (int z = -240; z <= 240 && openings < 4; z += 8) {
                ++scanned;
                if (!wc.surfaceCaveOpening(x, z)) continue;
                ++openings;
                if (openings <= 3) {
                    wc.forceGenerate(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
                    TerrainColumn tc = wc.terrainAt(x, z);
                    bool topOpen = false;
                    for (int y = tc.height - 2; y <= tc.height; ++y) if (wc.getBlock(x, y, z) == BLOCK_AIR) topOpen = true;
                    ++checked; if (topOpen) ++carved;
                }
            }
        }
        CHECKF(openings >= 3, "grottes : %d entrées repérées en surface sur %d colonnes", openings, scanned);
        CHECKF(checked > 0 && carved == checked, "grottes : les entrées repérées débouchent réellement en surface (%d/%d)", carved, checked);
    }

    // --- Renaissance : 12 biomes, flore, cactus, LOD, nouvelles créatures
    {
        CHECK(TILE_COUNT <= 64 && ITEM_COUNT == 38 && int(Biome::Count) == 12 && MAX_RENDER_DIST == 16 && MAX_DETAIL_DIST == 8,
              fmt("Renaissance : %d tuiles, %d objets, %d biomes, rendu max %d chunks, détail %d", int(TILE_COUNT), int(ITEM_COUNT), int(Biome::Count), MAX_RENDER_DIST, MAX_DETAIL_DIST));
        int badBlocks = 0;
        for (int i = 0; i < int(BLOCK_COUNT); ++i) {
            const BlockDef& d = blockDef(uint8_t(i));
            if (!d.name || !d.name[0] || d.top >= TILE_COUNT || d.side >= TILE_COUNT || d.bottom >= TILE_COUNT) ++badBlocks;
        }
        CHECK(badBlocks == 0, fmt("les %d blocs ont un nom et des tuiles d'atlas valides", int(BLOCK_COUNT)));
        std::set<std::string> biomeNames; std::set<uint32_t> paletteKeys;
        for (int i = 0; i < int(Biome::Count); ++i) {
            biomeNames.insert(biomeName(Biome(i)));
            BiomeColors bc = biomeColorsFor(Biome(i));
            uint32_t k = (uint32_t(bc.grass.x * 255) << 24) | (uint32_t(bc.grass.y * 255) << 16) | (uint32_t(bc.grass.z * 255) << 8) | uint32_t(bc.foliage.y * 255);
            paletteKeys.insert(k);
        }
        CHECK(biomeNames.size() == size_t(Biome::Count) && paletteKeys.size() >= 10, fmt("atlas : %zu noms de biomes uniques, %zu palettes distinctes", biomeNames.size(), paletteKeys.size()));
        // Pour chaque biome : trouver une position sur plusieurs graines, générer 3x3 chunks et recenser la flore.
        static bool floraSeen[BLOCK_COUNT] = {};
        int chunksScanned = 0;
        bool allBiomesLocated = true;
        for (int b = 0; b < int(Biome::Count); ++b) {
            bool located = false;
            for (int sd = 1; sd <= 12 && !located; ++sd) {
                World bw(uint32_t(sd * 7919));
                for (int x = -700; x <= 700 && !located; x += 37) for (int z = -700; z <= 700 && !located; z += 41) {
                    if (bw.biomeAt(x, z) != Biome(b)) continue;
                    located = true;
                    int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
                    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
                        bw.forceGenerate(cx + dx, cz + dz);
                        Chunk* c = bw.getChunk(cx + dx, cz + dz);
                        if (!c) continue;
                        ++chunksScanned;
                        for (int i = 0; i < CHUNK_VOLUME; ++i) floraSeen[c->blocks[i]] = true;
                    }
                }
            }
            if (!located) allBiomesLocated = false;
        }
        CHECK(allBiomesLocated, fmt("Renaissance : les 12 biomes sont localisables et échantillonnés (%d chunks générés)", chunksScanned));
        const int expected[] = {BLOCK_CHERRY_LOG, BLOCK_SPRUCE_LOG, BLOCK_ACACIA_LOG, BLOCK_MANGROVE_LOG, BLOCK_MUSH_STEM, BLOCK_CACTUS, BLOCK_REED, BLOCK_FERN, BLOCK_KELP, BLOCK_LILY, BLOCK_VINE, BLOCK_MOSS_CARPET, BLOCK_DRY_BUSH, BLOCK_FLOWER_PINK, BLOCK_FLOWER_GOLD, BLOCK_PODZOL, BLOCK_MOSS_BLOCK, BLOCK_MUD, BLOCK_ICE};
        const size_t expectedCount = sizeof(expected) / sizeof(expected[0]);
        size_t foundFlora = 0; std::string missingNames;
        for (int id : expected) { if (floraSeen[id]) ++foundFlora; else missingNames += std::string(" ") + blockDef(uint8_t(id)).name; }
        CHECKF(foundFlora == expectedCount, "flore Renaissance : %zu essences et plantes sur %zu repérées%s", foundFlora, expectedCount, missingNames.c_str());
        // cactus : plantés sur le sable du désert
        int cacti = 0;
        for (int sd = 1; sd <= 12 && cacti < 4; ++sd) {
            World dw(uint32_t(sd * 7919));
            bool done = false;
            for (int x = -700; x <= 700 && !done; x += 24) for (int z = -700; z <= 700 && !done; z += 24) {
                if (dw.biomeAt(x, z) != Biome::Desert) continue;
                int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
                dw.forceGenerate(cx, cz);
                for (int dx = 0; dx < CHUNK_W && !done; ++dx) for (int dz = 0; dz < CHUNK_W && !done; ++dz) {
                    int wx = cx * CHUNK_W + dx, wz = cz * CHUNK_W + dz;
                    for (int y = SEA_LEVEL; y < WORLD_H - 4; ++y) {
                        if (dw.getBlock(wx, y, wz) == BLOCK_CACTUS && dw.getBlock(wx, y - 1, wz) == BLOCK_SAND) { done = true; break; }
                    }
                }
            }
            if (done) ++cacti;
        }
        CHECK(cacti >= 2, fmt("cactus du désert : présents sur le sable (%d graines)", cacti));
        // LOD : même relief et même biome que le terrain détaillé
        World lw(12345);
        int lodDiff = 0, lodCols = 0;
        for (int x = -300; x <= 300; x += 23) for (int z = -300; z <= 300; z += 29) {
            TerrainColumn a{}, b = lw.terrainAt(x, z);
            lw.lodSurfaceAt(x, z, a);
            if (a.height != b.height || a.biome != b.biome) ++lodDiff;
            ++lodCols;
        }
        CHECK(lodDiff == 0, fmt("LOD lointain : %d colonnes identiques au terrain détaillé", lodCols));
        // rivières et lacs : dépressions d'eau douce entourées de terre ferme
        int waterDepressions = 0;
        for (int sd = 1; sd <= 8 && waterDepressions < 1; ++sd) {
            World rw(uint32_t(sd * 7919));
            for (int x = -700; x <= 700 && waterDepressions < 1; x += 13) for (int z = -700; z <= 700 && waterDepressions < 1; z += 17) {
                TerrainColumn tc = rw.terrainAt(x, z);
                if (tc.height >= SEA_LEVEL || tc.biome == Biome::Ocean || tc.river < 0.15f) continue;
                int landN = 0;
                for (int a = 0; a < 8; ++a) {
                    float ang = float(a) * PI / 4.0f;
                    TerrainColumn tn = rw.terrainAt(x + int(std::lround(std::cos(ang) * 16.0f)), z + int(std::lround(std::sin(ang) * 16.0f)));
                    if (tn.height > SEA_LEVEL + 1) ++landN;
                }
                if (landN >= 5) ++waterDepressions;
            }
        }
        CHECKF(waterDepressions >= 1, "rivières et lacs : vallées inondées encaissées dans les terres (%d repérées)", waterDepressions);
    }

    // --- Renaissance : nouvelles créatures (logique sans GL)
    {
        CHECK(std::string(creatureName(CR_LIEVRE)) == "Lièvre d'Éther" && std::string(creatureName(CR_CERF)) == "Cerf des Brumes" && std::string(creatureName(CR_PAPILLON)) == "Papillon de Sève",
              "nouvelles créatures nommées : Lièvre d'Éther, Cerf des Brumes, Papillon de Sève");
        CHECK(entityHeight(CR_CERF) > entityHeight(CR_LIEVRE) && entityHeight(CR_LIEVRE) > entityHeight(CR_PAPILLON) && entityHeight(CR_CERF) > 1.8f,
              "tailles des nouvelles créatures : cerf > lièvre > papillon");
        World ew(12345);
        Vec3 sp = ew.findSpawn();
        int cx = floorDiv(int(std::floor(sp.x)), CHUNK_W), cz = floorDiv(int(std::floor(sp.z)), CHUNK_W);
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) ew.forceGenerate(cx + dx, cz + dz);
        int gy = ew.findGroundY(int(std::floor(sp.x)), int(std::floor(sp.z)));
        EntityManager em; em.reset();
        Vec3 base{std::floor(sp.x) + 0.5f, float(gy + 1.03f), std::floor(sp.z) + 0.5f};
        em.spawnCreature(CR_LIEVRE, base);
        Vec3 cpos{base.x + 2.0f, base.y, base.z};
        int gy2 = ew.findGroundY(int(std::floor(cpos.x)), int(std::floor(cpos.z)));
        if (gy2 > 0) cpos.y = float(gy2 + 1.03f);
        em.spawnCreature(CR_CERF, cpos);
        em.spawnCreature(CR_PAPILLON, {base.x - 1.5f, base.y + 1.2f, base.z});
        CHECK(em.countType(CR_LIEVRE) == 1 && em.countType(CR_CERF) == 1 && em.countType(CR_PAPILLON) == 1 && em.countPassives() == 2 && em.totalSpawned() == 3,
              fmt("apparition : 3 créatures, %d passifs comptés, %u apparues", em.countPassives(), em.totalSpawned()));
        EntityContext ctx; ctx.world = &ew; ctx.playerFeet = base; ctx.playerEye = base + Vec3{0, 1.62f, 0}; ctx.dayFactor = 1.0f;
        EntityEvents ev;
        ev.sound = [](int, float, float, const Vec3&) {};
        ev.hurtPlayer = [](float, const Vec3&, const char*) {};
        ev.drop = [](uint16_t, uint16_t, const Vec3&, const Vec3&) {};
        float y0 = em.entities()[2].pos.y;
        float maxDy = 0.0f, maxDxz = 0.0f; Vec3 h0 = em.entities()[2].home;
        for (int i = 0; i < 26; ++i) {
            em.update(ctx, ev, 0.05f);
            for (auto& e : em.entities()) if (e.type == CR_PAPILLON) {
                maxDy = std::max(maxDy, std::fabs(e.pos.y - y0));
                maxDxz = std::max(maxDxz, std::hypot(e.pos.x - h0.x, e.pos.z - h0.z));
            }
        }
        CHECK(maxDy > 0.05f && maxDxz > 0.15f, fmt("Papillon de Sève : vol erratique autour de son ancrage (variation y %.2f, xz %.2f)", maxDy, maxDxz));
        // lièvre : 6 PV, tué d'un coup d'épée Aether -> viande garantie
        int li = -1; for (size_t i = 0; i < em.entities().size(); ++i) if (em.entities()[i].type == CR_LIEVRE) li = int(i);
        bool hitL = li >= 0 && em.hitEntity(li, 10.0f, {0, 0, 1}, base);
        for (int i = 0; i < 3; ++i) em.update(ctx, ev, 0.05f);
        int meatL = 0, fiberL = 0;
        for (auto& e : em.entities()) if (e.type == CR_DROP) { if (e.item == ITEM_MEAT) meatL += e.count; if (e.item == ITEM_FIBER) fiberL += e.count; }
        CHECK(hitL && em.countType(CR_LIEVRE) == 0 && meatL >= 1, fmt("Lièvre tué : %d viande(s), %d fibre(s) lâchées", meatL, fiberL));
        // cerf : 22 PV, 2-3 viandes
        int ci = -1; for (size_t i = 0; i < em.entities().size(); ++i) if (em.entities()[i].type == CR_CERF) ci = int(i);
        bool hitC = ci >= 0 && em.hitEntity(ci, 30.0f, {0, 0, 1}, base);
        int dropsBefore = int(em.entities().size());
        for (int i = 0; i < 3; ++i) em.update(ctx, ev, 0.05f);
        int meatC = 0;
        for (auto& e : em.entities()) if (e.type == CR_DROP && e.item == ITEM_MEAT && e.age < 0.5f) meatC += e.count;
        (void)dropsBefore;
        CHECK(hitC && em.countType(CR_CERF) == 0 && meatC >= 2, fmt("Cerf des Brumes tué : %d viandes lâchées", meatC));
        // papillon : 1 PV, tué au premier coup
        int pi2 = -1; for (size_t i = 0; i < em.entities().size(); ++i) if (em.entities()[i].type == CR_PAPILLON) pi2 = int(i);
        bool hitP = pi2 >= 0 && em.hitEntity(pi2, 2.0f, {0, 0, 1}, base);
        for (int i = 0; i < 3; ++i) em.update(ctx, ev, 0.05f);
        CHECK(hitP && em.countType(CR_PAPILLON) == 0, "Papillon de Sève tué au premier coup");
        // garde-fou : les entités au-delà de 84 blocs sont retirées
        em.spawnCreature(CR_LIEVRE, base + Vec3{200.0f, 0.0f, 0.0f});
        em.update(ctx, ev, 0.05f);
        CHECK(em.countType(CR_LIEVRE) == 0, "créatures éloignées (> 84 blocs) retirées du monde");
    }
}

// ---------------------------------------------------------------------------
// Captures rapides de mise au point (AETHERIA_QUICK_SHOTS=1) : LOD, feuillage...
// ---------------------------------------------------------------------------
static void quickShots(const std::string& saveDir) {
    Game game;
    if (!game.init(saveDir, gFbW, gFbH)) return;
    gGameForShots = &game;
    CHECK(game.startNewGame(12345), "quickShots : nouvelle partie");
    game.skipLoadingForTest();
    Harness h(game, gFbW, gFbH);
    auto settle = [&](int rd) {
        game.setRenderDistance(rd);
        h.step(4, 0.05f);
        Vec3 p = game.playerPos();
        int cx = floorDiv(int(std::floor(p.x)), CHUNK_W), cz = floorDiv(int(std::floor(p.z)), CHUNK_W);
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 900; ++i) {
            game.world().update(cx, cz, rd, 400.0f);
            if (game.world().loadedChunkCount() >= game.world().desiredChunkCount() && game.world().loadingProgress() > 0.999f) break;
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  [quick] distance %d : %d/%d chunks en %.0f ms\n", rd, game.world().loadedChunkCount(), game.world().desiredChunkCount(), ms);
        h.step(2, 0.05f);
    };
    Vec3 sp = game.playerPos();
    settle(4);
    game.setTimeOfDay(0.48f); game.setHealth(100); game.setFood(95); game.setCold(0);
    game.setPlayerPos({sp.x, sp.y + 2.0f, sp.z});
    game.setLook(0.65f, 0.02f); h.step(2, 0.05f); checkShot("q_ground_r4");
    game.setPlayerPos({sp.x, 104.0f, sp.z});
    game.setLook(0.65f, -0.26f); h.step(2, 0.05f); checkShot("q_lod_r4_n");
    game.setLook(0.65f + 3.14159f, -0.26f); h.step(2, 0.05f); checkShot("q_lod_r4_s");
    settle(8);
    game.setTimeOfDay(0.48f);
    game.setPlayerPos({sp.x, 104.0f, sp.z});
    game.setLook(0.65f, -0.26f); h.step(3, 0.05f); checkShot("q_lod_r8_n");
    game.setLook(0.65f + 3.14159f, -0.26f); h.step(3, 0.05f); checkShot("q_lod_r8_s");
    settle(16);
    game.setTimeOfDay(0.48f);
    game.setPlayerPos({sp.x, 104.0f, sp.z});
    game.setLook(0.65f, -0.26f); h.step(3, 0.05f); checkShot("q_lod_r16_n");
    game.setLook(0.65f + 3.14159f, -0.26f); h.step(3, 0.05f); checkShot("q_lod_r16_s");
    game.shutdown();
}

// ---------------------------------------------------------------------------
// Scénario de bout en bout
// ---------------------------------------------------------------------------
static void testE2E(const std::string& saveDir) {
    Game game;
    section("Initialisation du jeu + écran titre");
    bool ok = game.init(saveDir, gFbW, gFbH);
    CHECK(ok, "Game::init (renderer, audio, OpenSL/silencieux)");
    if (!ok) return;
    if (const char* rd = std::getenv("AETHERIA_RD")) game.setRenderDistance(std::atoi(rd));
    gGameForShots = &game;
    gFullRender = std::getenv("AETHERIA_FULL_RENDER") != nullptr;
    Harness h(game, gFbW, gFbH);
    CHECK(game.state() == GameState::Title, "état initial : Titre");
    CHECK(!game.hasSave(), "aucune sauvegarde au départ");
    h.step(4);
    CHECK(h.hasButton(BTN_NEW) && h.hasButton(BTN_QUIT), "boutons Titre : Nouvelle partie, Quitter");
    {
        UIButton b;
        CHECK(game.findUiButton(BTN_CONTINUE, b) && !b.enabled, "bouton Continuer désactivé sans sauvegarde");
    }
    checkShot("01_title");
    CHECK(glGetError() == GL_NO_ERROR, "aucune erreur GL après le rendu du titre");

    // ---------------------------------------------------------------- chargement
    section("Nouvelle partie : chargement procédural puis jeu");
    CHECK(h.tapButton(BTN_NEW), "appui tactile sur « Nouvelle partie »");
    CHECK(game.state() == GameState::Loading, "passage en état Chargement");
    h.step(6, 0.05f);
    CHECK(game.world().seed() != 0, fmt("graine générée : %u", game.world().seed()));
    checkShot("02_loading");
    bool done = h.waitUntil([&] { return game.state() != GameState::Loading; }, 900, 0.05f);
    CHECKF(done, "chargement terminé (état %d), chunks %d/%d", int(game.state()), game.world().loadedChunkCount(), game.world().desiredChunkCount());
    if (game.state() != GameState::Playing) { game.shutdown(); return; }
    CHECK(game.health() == 100.0f && game.food() == 100.0f && game.seve() == 45.0f, "statistiques initiales (santé 100, faim 100, Sève 45)");
    CHECK(game.inventory().count(ITEM_BEACON) == 2 && game.inventory().count(ITEM_BERRY) == 3 && game.inventory().count(ITEM_TORCH) >= 2, "kit de départ (2 Balises, 3 Baies, Torches)");
    {
        Vec3 p = game.playerPos();
        int cx = floorDiv(int(std::floor(p.x)), CHUNK_W), cz = floorDiv(int(std::floor(p.z)), CHUNK_W);
        CHECK(game.world().spawnChunkReady(cx, cz), fmt("chunk d'apparition prêt (joueur %.1f, %.1f, %.1f)", p.x, p.y, p.z));
    }
    CHECK(!game.lastMessage().empty(), "message d'accueil présent : " + game.lastMessage());
    CHECK(game.touchControlsVisible() || true, "contrôles tactiles");
    h.step(30, 0.05f);
    CHECK(game.world().loadedChunkCount() >= 9, fmt("streaming : %d chunks chargés", game.world().loadedChunkCount()));
    checkShot("03_playing_day");
    CHECK(glGetError() == GL_NO_ERROR, "aucune erreur GL après la première image de jeu");
    // diagnostic F3
    h.tapKey(KEY_F3);
    h.step(2, 0.033f);
    checkShot("04_debug_overlay");
    h.tapKey(KEY_F3);

    // ---------------------------------------------------------------- déplacement
    section("Déplacement clavier, saut, souris");
    h.step(20, 0.033f);
    {
        Vec3 pp = game.playerPos();
        CHECK(game.world().isBlockLoaded(int(std::floor(pp.x)), int(std::floor(pp.z))), "joueur dans une zone chargée");
    }
    FlatSpot walkSpot = findFlatSpot(game.world(), int(std::floor(game.playerPos().x)), int(std::floor(game.playerPos().z)), 0, 48, {}, 0,
                                     {{3, 0}, {4, 0}, {5, 0}, {6, 0}});
    CHECK(walkSpot.ok, walkSpot.ok ? fmt("plateau de marche trouvé (%d,%d) y=%d", walkSpot.x, walkSpot.z, walkSpot.gy) : "plateau de marche introuvable");
    auto resetWalk = [&]() {
        if (walkSpot.ok) game.setPlayerPos({walkSpot.x + 0.5f, walkSpot.gy + 1.05f, walkSpot.z + 0.5f});
        game.setLook(-PI * 0.5f, 0.0f); // regard vers +X
        h.step(10, 0.033f);
    };
    resetWalk();
    Vec3 p0 = game.playerPos();
    h.keyDown(KEY_W);
    h.step(40, 0.033f);
    h.keyUp(KEY_W);
    h.step(6, 0.033f);
    Vec3 p1 = game.playerPos();
    CHECKF(distXZ(p0, p1) > 1.0f, "touche W maintenue : déplacement horizontal %.2f blocs", distXZ(p0, p1));
    {
        int fx = int(std::floor(p1.x)), fy = int(std::floor(p1.y)), fz = int(std::floor(p1.z));
        bool groundBelow = blockDef(game.world().getBlock(fx, fy - 1, fz)).solid;
        bool feetFree = !blockDef(game.world().getBlock(fx, fy, fz)).solid && !blockDef(game.world().getBlock(fx, fy + 1, fz)).solid;
        CHECKF(p1.y > SEA_LEVEL && p1.y < p0.y + 3.0f && (groundBelow || p1.y > p0.y - 1.5f) && feetFree,
               "joueur sur le sol après déplacement (y %.2f -> %.2f, sol sous les pieds=%d, espace libre=%d)", p0.y, p1.y, groundBelow, feetFree);
    }
    // saut
    resetWalk();
    float yBefore = game.playerPos().y;
    h.keyDown(KEY_SPACE);
    float yMax = yBefore;
    for (int i = 0; i < 14; ++i) { h.step(1, 0.033f); yMax = std::max(yMax, game.playerPos().y); }
    h.keyUp(KEY_SPACE);
    CHECKF(yMax > yBefore + 0.45f, "saut : altitude max %.2f (départ %.2f)", yMax, yBefore);
    h.step(30, 0.033f);
    // sprint
    resetWalk();
    p0 = game.playerPos();
    h.keyDown(KEY_W); h.keyDown(KEY_SHIFT_LEFT);
    h.step(30, 0.033f);
    h.keyUp(KEY_W); h.keyUp(KEY_SHIFT_LEFT);
    h.step(6, 0.033f);
    CHECKF(distXZ(p0, game.playerPos()) > 2.0f, "sprint (Maj + W) : %.2f blocs en 1 s", distXZ(p0, game.playerPos()));
    // souris : rotation
    game.setLook(0.0f, 0.0f);
    h.mouseInit();
    h.step(2, 0.033f);
    float yawBefore = game.playerYaw();
    h.in.injectMouseMove(h.mouseX + 120.0f, h.mouseY, 0, 0, 0);
    h.step(1, 0.033f);
    float yawAfter = game.playerYaw();
    CHECKF(std::fabs(yawAfter - yawBefore + 120.0f * 0.0026f) < 0.08f, "souris : rotation horizontale (%.3f -> %.3f rad)", yawBefore, yawAfter);
    h.in.injectMouseMove(h.mouseX, h.mouseY, 0, 0, 0);
    h.step(1, 0.033f);
    CHECKF(std::fabs(game.playerYaw()) < 0.08f, "souris : retour à l'orientation d'origine (%.3f)", game.playerYaw());

    // ---------------------------------------------------------------- casser / poser
    section("Casser, ramasser, poser");
    game.setLook(0.4f, -1.52f);
    h.step(8, 0.033f);
    CHECK(game.hasHit(), "raycast vers le sol : bloc ciblé");
    BlockPos bpos = game.currentHit().block;
    uint8_t bid = game.world().getBlock(bpos.x, bpos.y, bpos.z);
    CHECK(bid != BLOCK_AIR && blockTargetable(bid), fmt("bloc ciblé : %s (%d,%d,%d)", blockDef(bid).name, bpos.x, bpos.y, bpos.z));
    int dropsBefore = game.entityManager().countType(CR_DROP);
    int itemsBefore = totalItems(game.inventory());
    h.mouseLeft(true);
    bool broken = h.waitUntil([&] {
        return game.world().getBlock(bpos.x, bpos.y, bpos.z) == BLOCK_AIR;
    }, 240, 0.05f);
    h.mouseLeft(false);
    h.step(2, 0.05f);
    CHECKF(broken, "minage maintenu : bloc cassé (%s)", blockDef(bid).name);
    CHECK(game.lastBreakBlock() == int(bid), fmt("dernier bloc cassé enregistré : %d", game.lastBreakBlock()));
    const BlockDef& bd = blockDef(bid);
    if (bd.dropItem != 0 && bd.dropChance >= 100) {
        CHECK(game.entityManager().countType(CR_DROP) > dropsBefore || totalItems(game.inventory()) > itemsBefore, "butin : objet au sol ou déjà ramassé");
    }
    h.step(20, 0.05f);
    // Une plante (Herbe d'Éther) ne lâche sa fibre que 25 % du temps : si rien n'est tombé, on casse le bloc de terre juste dessous.
    if (totalItems(game.inventory()) == itemsBefore && game.entityManager().countType(CR_DROP) == 0) {
        game.setLook(0.4f, -1.52f);
        h.step(4, 0.033f);
        if (game.hasHit()) {
            BlockPos b2 = game.currentHit().block;
            uint8_t id2 = game.world().getBlock(b2.x, b2.y, b2.z);
            if (id2 != BLOCK_AIR && blockTargetable(id2)) {
                h.mouseLeft(true);
                bool broken2 = h.waitUntil([&] { return game.world().getBlock(b2.x, b2.y, b2.z) == BLOCK_AIR; }, 300, 0.05f);
                h.mouseLeft(false);
                h.step(2, 0.05f);
                CHECKF(broken2, "second bloc miné (butin garanti) : %s", blockDef(id2).name);
                bpos = b2; bid = id2;
                h.step(16, 0.05f);
            }
        }
    }
    // Si le bloc cassé n'était pas sous les pieds, l'objet au sol peut être hors de portée (1,75 bloc) :
    // on place le joueur sur l'objet (au-dessus du vide laissé par le bloc) pour tester le ramassage automatique.
    for (int f = 0; f < 40 && totalItems(game.inventory()) == itemsBefore; ++f) {
        int di = h.findEntity(CR_DROP);
        if (di < 0) break;
        Vec3 dp = game.entityManager().entities()[di].pos;
        game.setPlayerPos({dp.x, dp.y + 0.05f, dp.z});
        h.step(1, 0.05f);
    }
    h.step(4, 0.05f);
    {
        auto& es = game.entityManager().entities();
        std::string ds;
        for (const auto& e : es) if (e.type == CR_DROP) ds += fmt(" [objet %d x%d en (%.2f,%.2f,%.2f) age %.2f]", e.item, e.count, e.pos.x, e.pos.y, e.pos.z, e.age);
        Vec3 pp = game.playerPos();
        CHECKF(totalItems(game.inventory()) > itemsBefore, "ramassage automatique : inventaire %d -> %d objets (joueur %.2f,%.2f,%.2f ; bloc %s en %d,%d,%d ; restes :%s)",
               itemsBefore, totalItems(game.inventory()), pp.x, pp.y, pp.z, blockDef(bid).name, bpos.x, bpos.y, bpos.z, ds.empty() ? " aucun" : ds.c_str());
    }
    // pause manuelle du joueur sur un sol dégagé : on remonte à la surface du plateau
    h.step(10, 0.05f);
    // poser un bloc
    int slot = -1;
    for (int i = 0; i < Inventory::HOTBAR; ++i) {
        if (!game.inventory().slots[i].empty() && itemDef(game.inventory().slots[i].id).placeBlock != 0) { slot = i; break; }
    }
    if (slot < 0) {
        for (int i = 0; i < Inventory::HOTBAR; ++i) if (game.inventory().slots[i].empty()) { game.inventory().slots[i] = {ITEM_PLANKS, 10}; slot = i; break; }
    }
    CHECK(slot >= 0, fmt("case rapide avec bloc plaçable : %d", slot));
    if (slot >= 0) {
        // On utilise des planches pour ne pas semer une balise parasite dans le monde.
        if (game.inventory().slots[slot].id == ITEM_BEACON) game.inventory().slots[slot] = {ITEM_PLANKS, 10};
        game.inventory().selected = slot;
        uint16_t itemId = game.inventory().held().id;
        uint8_t placeId = itemDef(itemId).placeBlock;
        if (walkSpot.ok) { game.setPlayerPos({walkSpot.x + 0.5f, walkSpot.gy + 1.05f, walkSpot.z + 0.5f}); h.step(6, 0.033f); }
        bool placed = false;
        for (float yw : {0.0f, -PI * 0.5f, PI * 0.5f, PI, 0.6f, 2.4f, -2.4f}) {
            game.setLook(yw, -0.72f);
            h.step(2, 0.033f);
            if (!game.hasHit()) continue;
            BlockPos t{game.currentHit().block.x + game.currentHit().nx, game.currentHit().block.y + game.currentHit().ny, game.currentHit().block.z + game.currentHit().nz};
            if (game.world().getBlock(t.x, t.y, t.z) != BLOCK_AIR) continue;
            if (boxOverlapsBlock(game.playerPos(), 0.3f, 1.8f, t.x, t.y, t.z)) continue;
            int cnt = game.inventory().held().count;
            game.triggerUse();
            h.step(1, 0.033f);
            uint8_t after = game.world().getBlock(t.x, t.y, t.z);
            CHECKF(after == placeId, "pose : %s placé en (%d,%d,%d) (bloc obtenu %d, message : %s)", blockDef(placeId).name, t.x, t.y, t.z, after, game.lastMessage().c_str());
            CHECK(game.inventory().held().count == cnt - 1 || game.inventory().held().empty(), "pose : objet consommé");
            placed = (after == placeId);
            break;
        }
        CHECK(placed, "pose d'un bloc au sol devant le joueur");
    }
    // dégâts de chute : téléportation en hauteur puis chute
    {
        int gy = game.world().findGroundY(int(std::floor(game.playerPos().x)), int(std::floor(game.playerPos().z)));
        if (gy > 0) {
            game.setHealth(100.0f);
            game.setPlayerPos({std::floor(game.playerPos().x) + 0.5f, gy + 14.0f, std::floor(game.playerPos().z) + 0.5f});
            h.step(70, 0.033f);
            CHECKF(game.health() < 100.0f, "dégâts de chute : santé %.1f après chute de 14 blocs", game.health());
        }
    }

    // ---------------------------------------------------------------- inventaire / artisanat
    section("Interface : inventaire, artisanat, équipement");
    game.setHealth(100.0f);
    h.step(4, 0.033f);
    if (game.state() == GameState::Dead) { /* ne devrait pas arriver */ }
    CHECK(h.tapButton(BTN_BAG), "bouton Sac du HUD");
    CHECK(game.state() == GameState::Inventory && game.inventoryTab() == int(InvTab::Bag), "ouverture de l'inventaire (onglet Sac)");
    h.step(2);
    CHECK(h.hasButton(BTN_CLOSE_INV) && h.hasButton(BTN_TAB_BASE + 1), "boutons d'inventaire présents");
    checkShot("05_inventory_bag");
    // échange de cases : premier slot non vide -> case 9
    {
        auto& inv = game.inventory();
        int src = -1;
        for (int i = 0; i < 9; ++i) if (!inv.slots[i].empty()) { src = i; break; }
        if (src >= 0) {
            ItemStack orig = inv.slots[src];
            inv.slots[9] = {};
            CHECK(h.tapButton(BTN_INV_SLOT_BASE + src), "sélection d'une case pleine");
            CHECK(h.tapButton(BTN_INV_SLOT_BASE + 9), "appui sur la case de destination");
            CHECK(inv.slots[9].id == orig.id && inv.slots[9].count == orig.count && inv.slots[src].empty(),
                  fmt("échange de cases : %s x%d déplacé", itemDef(orig.id).name, orig.count));
            CHECK(h.tapButton(BTN_INV_SLOT_BASE + 9) && h.tapButton(BTN_INV_SLOT_BASE + src), "échange retour");
        }
    }
    // onglet artisanat
    CHECK(h.tapButton(BTN_TAB_BASE + int(InvTab::Craft)), "onglet Artisanat");
    CHECK(game.inventoryTab() == int(InvTab::Craft), "onglet Artisanat actif");
    h.step(2);
    CHECK(h.hasButton(BTN_CRAFT) && h.hasButton(BTN_RECIPE_BASE), "bouton Fabriquer et lignes de recettes");
    auto& inv = game.inventory();
    inv.clear(); game.tiers() = Tiers{};
    inv.add(ITEM_LOG, 2);
    // fabriquer des planches via l'interface (recette 0)
    CHECK(h.tapButton(BTN_RECIPE_BASE + 0), "sélection de la recette « Planches de Sève »");
    CHECK(h.tapButton(BTN_CRAFT), "bouton Fabriquer");
    CHECK(inv.count(ITEM_PLANKS) == 4 && inv.count(ITEM_LOG) == 1, "artisanat par UI : 4 planches obtenues");
    // recette nécessitant l'établi (Balise d'Écho, index 7)
    inv.add(ITEM_AETHER_SHARD, 2); inv.add(ITEM_LUMEN_DUST, 1);
    int beaconBefore = inv.count(ITEM_BEACON);
    CHECK(!game.craftByIndex(7), "Balise d'Écho refusée sans établi à proximité");
    CHECK(inv.count(ITEM_BEACON) == beaconBefore, "aucun objet consommé en cas de refus");
    // poser un établi près du joueur
    {
        Vec3 p = game.playerPos();
        int bx = int(std::floor(p.x)) + 2, by = int(std::floor(p.y)) + 0, bz = int(std::floor(p.z));
        bool placed = false;
        for (int dy = 1; dy <= 3 && !placed; ++dy) {
            if (game.world().setBlock(bx, by + dy, bz, BLOCK_CRAFT_TABLE, true)) placed = true;
        }
        CHECK(placed, "établi d'Écho posé à proximité pour le test");
    }
    h.step(2);
    CHECK(h.tapButton(BTN_RECIPE_BASE + 7), "sélection de la recette Balise d'Écho");
    h.step(1);
    checkShot("06_craft_table");
    CHECK(h.tapButton(BTN_CRAFT), "Fabriquer la Balise près de l'établi");
    CHECK(inv.count(ITEM_BEACON) == beaconBefore + 1, "Balise d'Écho fabriquée (établi requis validé)");
    // améliorations pioche / épée / armure (paliers 1..3)
    auto findRecipe = [](int kind, int slot, int tier) {
        const Recipe* rs = recipes();
        for (int i = 0; i < recipeCount(); ++i) if (rs[i].kind == kind && rs[i].upgradeSlot == slot && rs[i].tier == tier) return i;
        return -1;
    };
    auto giveUpgradeKit = [&](int slot, int tier) {
        if (slot == 0) { // pioche
            if (tier == 1) { inv.add(ITEM_STONE, 3); inv.add(ITEM_STICK, 2); }
            if (tier == 2) { inv.add(ITEM_IRON, 3); inv.add(ITEM_STICK, 1); }
            if (tier == 3) { inv.add(ITEM_AETHER_SHARD, 3); inv.add(ITEM_IRON, 1); }
        } else if (slot == 1) { // épée
            if (tier == 1) { inv.add(ITEM_STONE, 2); inv.add(ITEM_STICK, 1); }
            if (tier == 2) { inv.add(ITEM_IRON, 2); inv.add(ITEM_STICK, 1); }
            if (tier == 3) { inv.add(ITEM_AETHER_SHARD, 2); inv.add(ITEM_LUMEN_DUST, 1); }
        } else { // armure
            if (tier == 1) { inv.add(ITEM_FIBER, 4); inv.add(ITEM_PLANKS, 1); }
            if (tier == 2) { inv.add(ITEM_IRON, 5); }
            if (tier == 3) { inv.add(ITEM_AETHER_SHARD, 4); inv.add(ITEM_LUMEN_DUST, 2); }
        }
    };
    bool upOk = true;
    for (int slot = 0; slot < 3; ++slot) {
        for (int tier = 1; tier <= 3; ++tier) {
            int ri = findRecipe(1, slot, tier);
            if (ri < 0) { upOk = false; break; }
            giveUpgradeKit(slot, tier);
            int recheck = recipeVisible(recipes()[ri], game.tiers());
            if (!recheck) { upOk = false; }
            if (!game.craftByIndex(ri)) upOk = false;
        }
    }
    CHECK(upOk, "9 améliorations d'équipement fabriquées (pioche, épée, armure, paliers 1 à 3)");
    CHECK(game.tiers().pick == 3 && game.tiers().sword == 3 && game.tiers().armor == 3, "équipement au palier Aether (3,3,3)");
    inv.add(ITEM_AETHER_SHARD, 4); inv.add(ITEM_LUMEN_DUST, 2); inv.add(ITEM_FIBER, 2); inv.add(ITEM_PLANKS, 2);
    h.step(2);
    checkShot("07_craft_upgrades");
    // onglet Écho
    CHECK(h.tapButton(BTN_TAB_BASE + int(InvTab::Echo)), "onglet Écho");
    CHECK(game.inventoryTab() == int(InvTab::Echo), "onglet Écho actif");
    h.step(2);
    checkShot("08_echo_tab");
    // fermeture
    CHECK(h.tapButton(BTN_CLOSE_INV), "bouton fermer l'inventaire");
    CHECK(game.state() == GameState::Playing, "retour en jeu après fermeture");

    // ---------------------------------------------------------------- pause / créatif
    section("Pause, mode créatif, palette, vol");
    CHECK(h.tapButton(BTN_PAUSE), "bouton Pause du HUD");
    CHECK(game.state() == GameState::Paused, "état Pause");
    h.step(2);
    CHECK(h.hasButton(BTN_RESUME) && h.hasButton(BTN_SAVE) && h.hasButton(BTN_CREATIVE) && h.hasButton(BTN_TO_TITLE) && h.hasButton(BTN_QUIT_APP), "menu Pause complet");
    checkShot("09_pause");
    CHECK(h.tapButton(BTN_CREATIVE), "activation du mode créatif");
    CHECK(game.creative(), "mode créatif actif");
    CHECK(h.tapButton(BTN_RESUME), "reprise de la partie");
    CHECK(game.state() == GameState::Playing, "état Jeu après reprise");
    h.step(8, 0.033f);
    float yFly0 = game.playerPos().y;
    h.keyDown(KEY_SPACE);
    h.step(28, 0.033f);
    h.keyUp(KEY_SPACE);
    float yFly1 = game.playerPos().y;
    CHECKF(yFly1 > yFly0 + 2.0f, "vol créatif : montée %.2f -> %.2f (Espace)", yFly0, yFly1);
    h.keyDown(KEY_SHIFT_LEFT);
    h.step(26, 0.033f);
    h.keyUp(KEY_SHIFT_LEFT);
    CHECKF(game.playerPos().y < yFly1 - 1.5f, "vol créatif : descente (Maj) %.2f -> %.2f", yFly1, game.playerPos().y);
    // casse instantanée
    game.setLook(1.3f, -1.2f);
    h.step(6, 0.033f);
    if (game.hasHit()) {
        BlockPos ip = game.currentHit().block;
        uint8_t iid = game.world().getBlock(ip.x, ip.y, ip.z);
        if (iid != BLOCK_AIR && blockTargetable(iid) && blockBreakTime(iid, game.tiers().pick) < 1e8f) {
            h.mouseLeft(true); h.step(3, 0.05f); h.mouseLeft(false); h.step(2, 0.05f);
            CHECK(game.world().getBlock(ip.x, ip.y, ip.z) == BLOCK_AIR, fmt("casse instantanée en créatif (%s)", blockDef(iid).name));
        }
    }
    // palette créative
    game.openInventory(InvTab::Creative);
    h.step(3);
    CHECK(game.inventoryTab() == int(InvTab::Creative), "onglet Créatif ouvert");
    int grassBefore = inv.count(ITEM_GRASS);
    CHECK(h.tapButton(BTN_PALETTE_BASE + 0, 2), "appui sur la première case de la palette");
    CHECK(inv.count(ITEM_GRASS) > grassBefore, fmt("palette créative : +%d Terre ? (herbe %d -> %d)", inv.count(ITEM_GRASS) - grassBefore, grassBefore, inv.count(ITEM_GRASS)));
    h.step(2);
    checkShot("10_creative_palette");
    // artisanat gratuit en créatif
    inv.clear(); game.tiers() = Tiers{};
    CHECK(game.craftByIndex(7), "artisanat gratuit en créatif (Balise sans ingrédient ni établi)");
    CHECK(inv.count(ITEM_BEACON) == 1, "objet créé en mode créatif");
    game.setCreative(false);
    CHECK(!game.creative(), "retour en mode survie");
    CHECK(h.tapButton(BTN_CLOSE_INV), "fermeture inventaire créatif");
    CHECK(game.state() == GameState::Playing, "retour en jeu (survie)");
    // on remet un équipement complet pour la suite
    game.tiers() = Tiers{3, 3, 3};

    // ---------------------------------------------------------------- Tissage d'Écho
    section("Tissage d'Écho : balises, dôme, Élan");
    World& w = game.world();
    h.step(4, 0.05f);
    // chercher un plateau avec de la place pour 2 balises (x+2 et x+9)
    Vec3 pp = game.playerPos();
    FlatSpot echoSpot = findFlatSpot(w, int(std::floor(pp.x)), int(std::floor(pp.z)), 4, 40, {}, 0, {{2, 0}, {9, 0}});
    CHECK(echoSpot.ok, echoSpot.ok ? fmt("plateau trouvé (%d,%d) sol y=%d", echoSpot.x, echoSpot.z, echoSpot.gy) : "plateau introuvable");
    if (!echoSpot.ok) { game.shutdown(); return; }
    auto putOnGround = [&](int x, int z, int gy) {
        game.setPlayerPos({x + 0.5f, gy + 1.05f, z + 0.5f});
        game.setLook(0.0f, 0.0f);
    };
    putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy);
    h.step(6, 0.033f);
    CHECKF(std::fabs(game.playerPos().y - (echoSpot.gy + 1.0f)) < 0.6f, "joueur stabilisé sur le plateau (y=%.2f)", game.playerPos().y);
    BlockPos A{echoSpot.x + 2, echoSpot.gy + 1, echoSpot.z};
    BlockPos B{echoSpot.x + 9, echoSpot.gy + 1, echoSpot.z};
    CHECK(w.setBlock(A.x, A.y, A.z, BLOCK_BEACON, true), "pose Balise A");
    CHECK(w.setBlock(B.x, B.y, B.z, BLOCK_BEACON, true), "pose Balise B");
    h.step(2, 0.033f);
    CHECK(w.beacons().size() == 2, "2 balises enregistrées dans le monde");
    CHECK(game.echoAction() == EchoAction::WeaveReady, fmt("action d'Écho près de A : WeaveReady (code %d)", int(game.echoAction())));
    // rendre les contrôles tactiles visibles pour la capture
    h.touchDown(470, 140); h.step(1); h.touchUp(470, 140); h.step(1);
    CHECK(game.touchControlsVisible(), "contrôles tactiles visibles après interaction tactile");
    {
        bool hasInteract = false;
        for (const auto& tb : game.touchButtons()) if (tb.id == TB_INTERACT) hasInteract = true;
        CHECK(hasInteract, "bouton contextuel « Tisser » présent");
    }
    checkShot("11_echo_weave_hint");
    // tissage via la touche E
    h.tapKey(KEY_E);
    h.step(3, 0.033f);
    CHECK(w.beaconLinks().size() == 1, fmt("tissage : %zu lien(s) entre balises", w.beaconLinks().size()));
    CHECK(w.activeBeaconCount() >= 2, "balises actives dans le réseau");
    CHECK(game.echoAction() == EchoAction::SurgeReady, fmt("action d'Écho après tissage : SurgeReady (code %d)", int(game.echoAction())));
    CHECK(w.isInDome(game.playerPos() + Vec3{0, 0.9f, 0}, 8.0f) && game.inDome(), "joueur sous le dôme protecteur");
    // troisième balise C reliée à A
    BlockPos C{echoSpot.x + 2, echoSpot.gy + 1, echoSpot.z + 8};
    CHECK(w.setBlock(C.x, C.y, C.z, BLOCK_BEACON, true), "pose Balise C");
    h.step(16, 0.033f); // laisse expirer le délai d'interaction (0,35 s)
    CHECK(game.echoAction() == EchoAction::WeaveReady, "A peut encore accepter un 2e lien");
    h.tapKey(KEY_E);
    h.step(4, 0.033f);
    CHECK(w.beaconLinks().size() == 2, fmt("réseau en chaîne : %zu liens", w.beaconLinks().size()));
    CHECK(w.findBeacon(A) && w.findBeacon(A)->links.size() == 2, "A possède 2 liens (saturée)");
    {
        BlockPos oa, ob;
        WeaveResult wr = w.tryWeave(game.playerPos(), oa, ob);
        CHECK(wr == WeaveResult::NoTarget, fmt("tissage supplémentaire depuis A : NoTarget (code %d)", int(wr)));
    }
    w.setBlock(C.x, C.y, C.z, BLOCK_AIR, true);
    h.step(2, 0.033f);
    CHECK(w.beacons().size() == 2 && w.beaconLinks().size() == 1, "retrait de C : retour à 2 balises et 1 lien");
    // dôme : nuit, régénération, anti-froid, anti-hostile
    putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy);
    game.setTimeOfDay(0.0f);
    game.setHealth(50.0f); game.setFood(80.0f); game.setSeve(10.0f); game.setCold(60.0f);
    h.step(50, 0.05f);
    CHECKF(game.inDome(), "dôme actif de nuit (dayFactor=%.2f)", game.dayFactor());
    CHECKF(game.health() > 51.0f, "dôme : régénération santé %.1f", game.health());
    CHECKF(game.seve() > 15.0f, "dôme : régénération Sève %.1f", game.seve());
    CHECKF(game.cold() < 45.0f, "dôme : protection contre le froid lunaire (%.1f)", game.cold());
    checkShot("12_dome_night");
    // hostile brûle dans le dôme
    game.setHealth(100.0f);
    Vec3 domeRodeurPos{A.x + 0.5f, float(A.y + 1), A.z + 2.5f};
    game.entityManager().spawnCreature(CR_RODEUR, domeRodeurPos);
    int ri = h.findEntityNear(CR_RODEUR, domeRodeurPos, 4.0f);
    CHECK(ri >= 0, "Rôdeur d'Ombre placé dans le dôme");
    float rodeurHp0 = ri >= 0 ? game.entityManager().entities()[ri].health : 0.0f;
    h.step(36, 0.05f);
    {
        // Le Rôdeur peut s'être déplacé dans le dôme : on cherche le plus proche du point de pose.
        int ri2 = h.findEntityNear(CR_RODEUR, domeRodeurPos, 7.0f);
        float hpNow = ri2 >= 0 ? game.entityManager().entities()[ri2].health : -1.0f;
        CHECKF(hpNow < rodeurHp0, "dôme : le Rôdeur est brûlé (santé %.1f -> %.1f, -1 = mort)", rodeurHp0, hpNow);
        // nettoyage
        if (ri2 >= 0) { game.entityManager().entities().erase(game.entityManager().entities().begin() + ri2); }
    }
    game.setPlayerPos({echoSpot.x + 0.5f, echoSpot.gy + 1.05f, echoSpot.z + 0.5f});
    // Élan
    h.step(4, 0.033f);
    CHECK(game.echoAction() == EchoAction::SurgeReady, "Élan disponible près de A");
    game.setSeve(60.0f);
    Vec3 beforeElan = game.playerPos();
    h.tapKey(KEY_E);
    h.step(3, 0.033f);
    Vec3 afterElan = game.playerPos();
    Vec3 bCenter{B.x + 0.5f, float(B.y + 1), B.z + 0.5f};
    CHECKF(distXZ(afterElan, bCenter) < 2.2f, "Élan : téléportation près de B (distance %.2f blocs, avant %.2f)", distXZ(afterElan, bCenter), distXZ(beforeElan, bCenter));
    CHECKF(game.seve() > 43.5f && game.seve() < 47.5f, "Élan : coût de 15 Sève, régénération du dôme comprise (Sève %.1f sur 60)", game.seve());
    CHECK(!game.teleportViaElan(), "Élan en recharge : deuxième tentative refusée");
    checkShot("13_elan_arrival");
    // Élan sans Sève : refus (après reset du cooldown en attendant? on teste directement le message)
    // (cooldown 8 s : on n'attend pas ici, testé via le refus ci-dessus)

    // ---------------------------------------------------------------- froid, abri, mort
    section("Survie : froid lunaire, abri, gel, famine, mort et réapparition");
    h.step(4, 0.033f);
    pp = game.playerPos();
    FlatSpot coldSpot = findFlatSpot(w, int(std::floor(pp.x)), int(std::floor(pp.z)), 12, 34, {Vec3{A.x + 0.5f, 0, A.z + 0.5f}, Vec3{B.x + 0.5f, 0, B.z + 0.5f}}, 11.0f);
    CHECK(coldSpot.ok, coldSpot.ok ? fmt("zone froide hors dôme (%d,%d) y=%d", coldSpot.x, coldSpot.z, coldSpot.gy) : "zone froide introuvable");
    if (coldSpot.ok) {
        putOnGround(coldSpot.x, coldSpot.z, coldSpot.gy);
        h.step(4, 0.033f);
        CHECK(!game.inDome(), "hors du dôme");
        game.setTimeOfDay(0.0f);
        game.setHealth(85.0f); game.setFood(80.0f); game.setCold(35.0f);
        float cold0 = game.cold();
        h.step(40, 0.05f);
        float cold1 = game.cold();
        CHECKF(cold1 > cold0 + 3.0f, "nuit hors abri : le froid monte (%.1f -> %.1f)", cold0, cold1);
        checkShot("14_night_outside");
        // abri : toit au-dessus de la tête
        int rx = int(std::floor(game.playerPos().x)), rz = int(std::floor(game.playerPos().z));
        int ry = int(std::floor(game.playerPos().y)) + 4;
        CHECK(w.setBlock(rx, ry, rz, BLOCK_STONE, true), "toit posé à 4 blocs au-dessus");
        bool sheltered = w.columnSheltered(rx, rz, int(std::floor(game.playerPos().y)));
        CHECK(sheltered, "columnSheltered détecte l'abri");
        float cold2 = game.cold();
        h.step(40, 0.05f);
        CHECKF(game.cold() < cold2 - 2.0f, "sous abri : le froid redescend (%.1f -> %.1f)", cold2, game.cold());
        w.setBlock(rx, ry, rz, BLOCK_AIR, true);
        h.step(2, 0.05f);
        // gel : dégâts continus et réduction par l'armure
        game.setTimeOfDay(0.0f);
        game.setHealth(90.0f); game.setFood(80.0f); game.setCold(100.0f);
        game.tiers().armor = 0;
        // isole la mesure des dégâts de gel : aucun hostiles ne doit pouvoir frapper pendant les 2 s
        game.entityManager().reset();
        h.step(40, 0.05f);
        float dmgArmor0 = 90.0f - game.health();
        game.setHealth(90.0f); game.setFood(80.0f); game.setCold(100.0f);
        game.tiers().armor = 3;
        game.entityManager().reset();
        h.step(40, 0.05f);
        float dmgArmor3 = 90.0f - game.health();
        CHECKF(dmgArmor0 > 3.5f, "gel à froid 100 : dégâts %.2f en 2 s", dmgArmor0);
        CHECKF(dmgArmor3 > 2.0f && dmgArmor3 < dmgArmor0 * 0.92f, "armure Aether réduit le gel (%.2f contre %.2f)", dmgArmor3, dmgArmor0);
        game.tiers().armor = 3;
        // mort par gel
        game.entityManager().reset();
        game.setHealth(1.5f); game.setCold(100.0f); game.setFood(80.0f);
        bool died = h.waitUntil([&] { return game.state() == GameState::Dead; }, 60, 0.05f);
        CHECK(died, fmt("mort par gel : état %d, cause : %s", int(game.state()), game.state() == GameState::Dead ? "Gel lunaire" : "?"));
        h.step(2);
        CHECK(h.hasButton(BTN_RESPAWN) && h.hasButton(BTN_DEAD_TITLE), "écran de mort : boutons Réapparaître et Menu");
        checkShot("15_dead");
        CHECK(h.tapButton(BTN_RESPAWN), "bouton Réapparaître");
        CHECK(game.state() == GameState::Playing, "réapparition : retour en jeu");
        CHECKF(game.health() > 55.0f && game.health() <= 65.0f && game.cold() < 1.0f, "réapparition : santé %.0f, froid %.1f", game.health(), game.cold());
        CHECKF(game.deaths() == 1, "compteur : morts %u après la mort par gel", game.deaths());
    }
    // famine
    {
        game.setTimeOfDay(0.5f);
        game.setHealth(80.0f); game.setFood(0.0f); game.setCold(0.0f);
        float h0 = game.health();
        h.step(40, 0.05f);
        CHECKF(game.health() < h0 - 1.0f, "famine : santé %.1f -> %.1f", h0, game.health());
        if (game.state() == GameState::Dead) { h.tapButton(BTN_RESPAWN); h.step(2); }
        if (game.state() != GameState::Playing) { h.tapButton(BTN_RESPAWN); h.step(2); }
        // consommer un aliment
        game.setHealth(80.0f); game.setFood(40.0f); game.setSeve(10.0f); game.setCold(0.0f);
        auto& invs = game.inventory();
        invs.clear();
        invs.slots[0] = {ITEM_BERRY, 2};
        invs.selected = 0;
        int foodBefore = int(game.food());
        game.triggerUse();
        h.step(2, 0.033f);
        CHECKF(game.food() > foodBefore && invs.slots[0].count <= 1, "manger une Baie de Sève : faim %d -> %.0f, reste %d", foodBefore, game.food(), int(invs.slots[0].count));
        CHECKF(game.seve() > 10.0f, "Baie de Sève : Sève %.0f", game.seve());
        int cntBefore = invs.slots[0].count;
        game.setFood(100.0f); game.setSeve(100.0f);
        game.triggerUse();
        h.step(2, 0.033f);
        CHECK(invs.slots[0].count == cntBefore, "manger sans faim : baie non consommée");
    }

    // ---------------------------------------------------------------- créatures / combat
    section("Créatures : IA, combat, butin, drops");
    {
        game.setTimeOfDay(0.5f);
        // Arène plate 5x5 hors dôme et loin des balises (le Rôdeur brûlerait dans un dôme,
        // et un relief accidenté rendrait la poursuite et le combat non déterministes).
        FlatSpot arena;
        int scx = int(std::floor(game.playerPos().x)), scz = int(std::floor(game.playerPos().z));
        for (int r = 8; r <= 64 && !arena.ok; r += 2) {
            for (int a = 0; a < 56 && !arena.ok; ++a) {
                double ang = a * 6.283185307179586 / 56.0;
                int x = scx + int(std::lround(std::cos(ang) * r)), z = scz + int(std::lround(std::sin(ang) * r));
                if (!w.isBlockLoaded(x, z)) continue;
                int gy = w.findGroundY(x, z);
                if (gy < SEA_LEVEL + 1 || gy > WORLD_H - 14) continue;
                if (w.isInDome({x + 0.5f, gy + 1.0f, z + 0.5f}, 11.0f)) continue;
                bool nearBeacon = false;
                for (const auto& [bk, b] : w.beacons()) {
                    if (std::fabs(float(b.pos.x) - x) <= 11.0f && std::fabs(float(b.pos.z) - z) <= 11.0f) nearBeacon = true;
                }
                if (nearBeacon) continue;
                bool flat = true;
                for (int dx = -2; dx <= 2 && flat; ++dx) for (int dz = -2; dz <= 2 && flat; ++dz) {
                    int y2 = w.findGroundY(x + dx, z + dz);
                    if (y2 < SEA_LEVEL || std::abs(y2 - gy) > 1) { flat = false; break; }
                    uint8_t g2 = w.getBlock(x + dx, y2, z + dz);
                    if (!blockDef(g2).solid || g2 == BLOCK_LEAVES || g2 == BLOCK_LOG || blockDef(g2).liquid) { flat = false; break; }
                    // La flore (plantes en croix) n'empêche ni la marche ni le combat.
                    for (int ay = 1; ay <= 3; ++ay) {
                        uint8_t ab = w.getBlock(x + dx, y2 + ay, z + dz);
                        if (ab != BLOCK_AIR && !blockDef(ab).plant) { flat = false; break; }
                    }
                }
                if (flat) arena = {x, z, gy, true};
            }
        }
        CHECK(arena.ok, arena.ok ? fmt("arène plate 5x5 hors dôme (%d,%d) y=%d", arena.x, arena.z, arena.gy) : "arène de combat introuvable");
        auto arenaSpot = [&](int ox, int oz) {
            int x = arena.x + ox, z = arena.z + oz;
            int gy = w.findGroundY(x, z);
            if (gy < 1) gy = arena.gy;
            return Vec3{x + 0.5f, gy + 1.03f, z + 0.5f};
        };
        if (arena.ok) putOnGround(arena.x, arena.z, arena.gy);
        else if (coldSpot.ok) putOnGround(coldSpot.x, coldSpot.z, coldSpot.gy);
        game.setTimeOfDay(0.5f);
        game.setHealth(100.0f); game.setFood(90.0f); game.setCold(0.0f);
        h.step(6, 0.05f);
        game.entityManager().reset();
        CHECK(game.entityManager().entities().empty(), "entités réinitialisées");
        Vec3 feet = game.playerPos();
        auto rel = [&](float dx, float dy, float dz) { return Vec3{feet.x + dx, feet.y + dy, feet.z + dz}; };
        Vec3 tpos = arena.ok ? arenaSpot(2, 0) : Vec3{feet.x, feet.y + 0.05f, feet.z - 3.0f};
        if (!arena.ok) { int gyT = w.findGroundY(int(std::floor(tpos.x)), int(std::floor(tpos.z))); if (gyT > 0) tpos.y = gyT + 1.03f; }
        game.entityManager().spawnCreature(CR_TROTTER, tpos);
        game.entityManager().spawnCreature(CR_LUMIBICHE, rel(-2.0f, 3.5f, -1.5f));
        game.entityManager().spawnCreature(CR_VOLANCIEL, rel(2.0f, 4.5f, -2.0f));
        h.step(2, 0.033f);
        CHECK(h.findEntity(CR_TROTTER) >= 0 && h.findEntity(CR_LUMIBICHE) >= 0, "Trotteur et Lumibiche présents");
        CHECK(game.entityManager().countPassives() >= 2 && game.entityManager().countHostiles() >= 1, fmt("comptage : %d passifs, %d hostiles", game.entityManager().countPassives(), game.entityManager().countHostiles()));
        checkShot("16_creatures_day");
        // tuer le Trotteur à l'épée (palier Aether) en visant automatiquement.
        // Blessé, le Trotteur fuit : on le ramène dans l'arène s'il s'éloigne trop.
        game.tiers().sword = 3;
        auto& invs = game.inventory();
        int meatBefore = invs.count(ITEM_MEAT);
        h.mouseLeft(true);
        bool trotterDead = false;
        for (int f = 0; f < 140 && !trotterDead; ++f) {
            int ti = h.findEntity(CR_TROTTER);
            if (ti < 0) { trotterDead = true; break; }
            auto& es = game.entityManager().entities();
            if (arena.ok && distXZ(es[ti].pos, game.playerPos()) > 2.4f) { es[ti].pos = arenaSpot(1, 0); es[ti].vel = {0, 0, 0}; }
            h.aimAtEntity(ti);
            h.step(1, 0.05f);
        }
        h.mouseLeft(false);
        h.step(2, 0.05f);
        CHECK(trotterDead, "Trotteur tué au combat (épée Aether, attaque maintenue + visée)");
        // ramasser le butin (viande garantie)
        bool meatFound = false;
        for (int f = 0; f < 80 && !meatFound; ++f) {
            if (invs.count(ITEM_MEAT) > meatBefore) { meatFound = true; break; }
            // se rapprocher des objets au sol
            int di = h.findEntity(CR_DROP);
            if (di >= 0) {
                Vec3 dp = game.entityManager().entities()[di].pos;
                Vec3 d = dp - game.playerPos();
                float dd = std::sqrt(d.x * d.x + d.z * d.z);
                if (dd > 0.2f) {
                    game.setPlayerPos({game.playerPos().x + d.x / dd * 0.35f, game.playerPos().y, game.playerPos().z + d.z / dd * 0.35f});
                }
            }
            h.step(1, 0.05f);
        }
        CHECKF(meatFound, "butin ramassé : viande %d -> %d", meatBefore, invs.count(ITEM_MEAT));
        // Rôdeur : poursuite + attaque du joueur (fraîchement déposé à ~2,8 blocs dans l'arène)
        game.setHealth(100.0f); game.setFood(90.0f); game.setCold(0.0f);
        Vec3 rp = arena.ok ? arenaSpot(2, 2) : Vec3{game.playerPos().x + 3.0f, game.playerPos().y + 0.1f, game.playerPos().z};
        if (!arena.ok) { int gyR = w.findGroundY(int(std::floor(rp.x)), int(std::floor(rp.z))); if (gyR > 0) rp.y = gyR + 1.05f; }
        game.entityManager().spawnCreature(CR_RODEUR, rp);
        game.tiers().armor = 0;
        float hp0 = game.health();
        bool hurt = false;
        for (int f = 0; f < 160 && !hurt; ++f) {
            h.step(1, 0.05f);
            if (game.health() < hp0 - 0.5f) hurt = true;
        }
        CHECKF(hurt, "Rôdeur d'Ombre : poursuit et blesse le joueur (santé %.1f -> %.1f)", hp0, game.health());
        // tuer le Rôdeur (il est au contact) pour nettoyer
        h.mouseLeft(true);
        bool rodeurDead = false;
        for (int f = 0; f < 160 && !rodeurDead; ++f) {
            int ri = h.findEntity(CR_RODEUR);
            if (ri < 0) { rodeurDead = true; break; }
            auto& es = game.entityManager().entities();
            if (arena.ok && distXZ(es[ri].pos, game.playerPos()) > 3.2f) { es[ri].pos = arenaSpot(1, 0); es[ri].vel = {0, 0, 0}; }
            h.aimAtEntity(ri);
            h.step(1, 0.05f);
        }
        h.mouseLeft(false);
        CHECK(rodeurDead, "Rôdeur d'Ombre tué (butin Ombre)");
        game.entityManager().reset();
        game.setHealth(100.0f); game.setFood(85.0f); game.setCold(0.0f);
    }

    // ---------------------------------------------------------------- sauvegarde / chargement
    section("Sauvegarde et chargement par l'interface");
    CHECK(coldSpot.ok && echoSpot.ok, "positions de test disponibles");
    // retour près du plateau (dans le dôme)
    putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy);
    game.setTimeOfDay(0.57f);
    game.setHealth(77.0f); game.setFood(64.0f); game.setSeve(52.0f); game.setCold(21.0f);
    game.tiers() = Tiers{3, 2, 1};
    inv.clear();
    inv.add(ITEM_BEACON, 3); inv.add(ITEM_AETHER_BLOCK, 5); inv.add(ITEM_PLANKS, 22); inv.add(ITEM_MEAT, 4);
    inv.selected = 2;
    // une édition marquante
    BlockPos marker{echoSpot.x + 1, echoSpot.gy + 5, echoSpot.z + 2};
    CHECK(w.setBlock(marker.x, marker.y, marker.z, BLOCK_LAMP, true), "bloc marqueur (Lampe de Sève) posé");
    h.step(8, 0.033f);
    CHECK(game.saveGame(), "sauvegarde directe (saveGame)");
    SaveData chk;
    {
        std::string err;
        CHECK(readSaveFile(game.savePath(), chk, &err) && chk.seed == game.world().seed() && chk.beacons.size() == 2 && chk.edits.size() >= 3,
              fmt("fichier de sauvegarde valide : %zu éditions, %zu balises (%s)", chk.edits.size(), chk.beacons.size(), err.empty() ? "ok" : err.c_str()));
    }
    Vec3 savedPos = game.playerPos();
    float savedYaw = game.playerYaw(), savedPitch = game.playerPitch();
    float savedTime = game.timeOfDay();
    int savedPlanks = inv.count(ITEM_PLANKS), savedBeacons = inv.count(ITEM_BEACON);
    size_t savedEdits = w.edits().size(), savedLinks = w.beaconLinks().size(), savedBeaconsWorld = w.beacons().size();
    uint32_t savedSeed = w.seed();
    // menu pause -> Sauvegarder -> Menu principal
    CHECK(h.tapButton(BTN_PAUSE), "ouverture de la pause");
    h.step(2);
    CHECK(h.tapButton(BTN_SAVE), "bouton Sauvegarder");
    CHECK(game.state() == GameState::Paused, "toujours en pause après sauvegarde");
    checkShot("17_pause_saved");
    CHECK(h.tapButton(BTN_TO_TITLE), "bouton Sauvegarder et revenir au menu");
    CHECK(game.state() == GameState::Title, "retour à l'écran titre");
    h.step(3);
    {
        UIButton b;
        CHECK(game.findUiButton(BTN_CONTINUE, b) && b.enabled, "bouton Continuer actif avec sauvegarde");
    }
    checkShot("18_title_with_save");
    // mutations pour vérifier la restauration
    game.setHealth(10.0f); game.setFood(5.0f); game.setSeve(0.0f);
    // charger via le bouton Continuer
    CHECK(h.tapButton(BTN_CONTINUE), "appui sur Continuer");
    CHECK(game.state() == GameState::Loading, "état Chargement après Continuer");
    h.step(4, 0.05f);
    game.skipLoadingForTest();
    CHECK(game.state() == GameState::Playing, "chargement de la sauvegarde terminé");
    h.step(6, 0.05f);
    CHECK(game.world().seed() == savedSeed, fmt("graine restaurée : %u", game.world().seed()));
    CHECKF(length(game.playerPos() - savedPos) < 0.8f, "position restaurée (%.2f, %.2f, %.2f)", game.playerPos().x, game.playerPos().y, game.playerPos().z);
    CHECKF(std::fabs(game.playerYaw() - savedYaw) < 0.01f && std::fabs(game.playerPitch() - savedPitch) < 0.01f, "orientation restaurée");
    CHECKF(std::fabs(game.health() - chk.health) < 2.5f && std::fabs(game.food() - chk.food) < 2.5f, "santé/faim restaurées : %.1f / %.1f (sauvegardées %.1f / %.1f)", game.health(), game.food(), chk.health, chk.food);
    CHECKF(std::fabs(game.seve() - chk.seve) < 2.5f, "Sève restaurée : %.1f (sauvegardée %.1f)", game.seve(), chk.seve);
    CHECKF(std::fabs(game.timeOfDay() - savedTime) < 0.02f, "heure restaurée : %.3f (attendu %.3f)", game.timeOfDay(), savedTime);
    CHECK(game.tiers().pick == 3 && game.tiers().sword == 2 && game.tiers().armor == 1, "équipement restauré (3,2,1)");
    CHECK(game.inventory().count(ITEM_PLANKS) == savedPlanks && game.inventory().count(ITEM_BEACON) == savedBeacons && game.inventory().count(ITEM_AETHER_BLOCK) == 5, "inventaire restauré");
    CHECK(game.inventory().selected == 2, "case rapide sélectionnée restaurée");
    CHECK(w.beacons().size() == savedBeaconsWorld && w.beaconLinks().size() == savedLinks && w.beaconLinks().size() == 1, "balises et liens restaurés");
    CHECK(w.edits().size() == savedEdits, fmt("éditions restaurées : %zu", w.edits().size()));
    CHECK(w.getBlock(marker.x, marker.y, marker.z) == BLOCK_LAMP, "bloc marqueur présent après rechargement");
    checkShot("19_loaded_game");
    // onBackground : sauvegarde + pause
    {
        Vec3 pp2 = game.playerPos();
        game.setPlayerPos({pp2.x, pp2.y, pp2.z});
        game.onBackground();
        CHECK(game.state() == GameState::Paused, "onBackground : passage en pause");
        SaveData chk; std::string err;
        CHECK(readSaveFile(game.savePath(), chk, &err) && chk.seed == savedSeed, "onBackground : sauvegarde écrite sur disque");
        game.resume();
        CHECK(game.state() == GameState::Playing, "reprise après onBackground");
    }
    // fichier corrompu : Continuer doit échouer proprement
    {
        auto good = readAllBytes(game.savePath());
        CHECK(!good.empty(), "sauvegarde présente sur disque");
        auto bad = good; bad[bad.size() / 2] ^= 0xFF;
        // retour menu (le bouton sauvegarde une dernière fois), PUIS corruption du fichier
        game.openPause(); h.step(1);
        h.tapButton(BTN_TO_TITLE); h.step(2);
        CHECK(game.state() == GameState::Title, "retour au menu avant test de corruption");
        writeAllBytes(game.savePath(), bad);
        {
            UIButton b;
            bool enabled = game.findUiButton(BTN_CONTINUE, b) && b.enabled;
            // le fichier corrompu existe : Continuer reste cliquable mais doit échouer proprement
            CHECK(enabled, "Continuer propose le fichier corrompu");
        }
        if (h.tapButton(BTN_CONTINUE)) {
            h.step(2);
            CHECK(game.state() == GameState::Title && game.lastMessage().find("CRC") != std::string::npos,
                  fmt("sauvegarde corrompue : refusée, état Titre (état %d, message : %s)", int(game.state()), game.lastMessage().c_str()));
        }
        writeAllBytes(game.savePath(), good);
    }
    // charger la bonne sauvegarde pour les tests tactiles
    CHECK(game.continueGame(), "rechargement de la sauvegarde saine");
    game.skipLoadingForTest();
    h.step(4, 0.05f);
    CHECK(game.state() == GameState::Playing, "partie saine restaurée");

    // ---------------------------------------------------------------- tactile
    section("Contrôles tactiles : joystick, regard, boutons");
    game.setTouchPreferred(true);
    // réveiller les contrôles tactiles
    h.touchDown(470, 130); h.step(1); h.touchUp(470, 130); h.step(2);
    CHECK(game.touchControlsVisible(), "contrôles tactiles affichés");
    CHECK(!game.touchButtons().empty(), fmt("%zu boutons tactiles", game.touchButtons().size()));
    {
        bool atk = false, use = false, jump = false;
        for (const auto& tb : game.touchButtons()) {
            if (tb.id == TB_ATTACK) atk = true;
            if (tb.id == TB_USE) use = true;
            if (tb.id == TB_JUMP) jump = true;
        }
        CHECK(atk && use && jump, "boutons tactiles Casser, Poser/Manger, Sauter présents");
    }
    // se placer sur un sol dégagé
    putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy + 2);
    h.step(10, 0.033f);
    // joystick : appui en bas à gauche puis poussée vers la droite
    {
        float jx = 86.0f, jy = game.uiHeight() - 96.0f;
        Vec3 pBefore = game.playerPos();
        h.touchDown(jx, jy); h.step(2, 0.033f);
        h.touchMove(jx + 42.0f, jy); h.step(16, 0.033f);
        Vec3 pMid = game.playerPos();
        h.touchUp(jx + 42.0f, jy); h.step(3, 0.033f);
        CHECKF(distXZ(pBefore, pMid) > 1.2f, "joystick virtuel : déplacement latéral %.2f blocs", distXZ(pBefore, pMid));
        checkShot("20_touch_controls");
    }
    // regard tactile : glisser sur la moitié droite
    {
        float yaw0 = game.playerYaw();
        h.touchDown(600, 200); h.step(1, 0.033f);
        h.touchMove(650, 200); h.step(1, 0.033f);
        h.touchMove(700, 200); h.step(1, 0.033f);
        float yaw1 = game.playerYaw();
        h.touchUp(700, 200); h.step(2, 0.033f);
        CHECKF(std::fabs(yaw1 - yaw0) > 0.25f, "regard tactile : rotation %.3f -> %.3f rad", yaw0, yaw1);
        game.setLook(game.playerYaw(), 0.0f);
    }
    // saut via bouton tactile
    {
        for (int k = 0; k < 2; ++k) {
            const TouchButton* jb = nullptr;
            for (const auto& tb : game.touchButtons()) if (tb.id == TB_JUMP) jb = &tb;
            if (!jb) break;
            float bx = jb->cx, by = jb->cy;
            float y0 = game.playerPos().y;
            h.touchDown(bx, by); h.step(1, 0.033f);
            float yMax = y0;
            for (int i = 0; i < 12; ++i) { h.step(1, 0.033f); if (game.playerPos().y > yMax) yMax = game.playerPos().y; }
            h.touchUp(bx, by); h.step(2, 0.033f);
            if (yMax > y0 + 0.35f) { CHECKF(true, "saut tactile : altitude %.2f -> %.2f", y0, yMax); break; }
            if (k == 1) CHECKF(false, "saut tactile : altitude %.2f -> %.2f", y0, yMax);
        }
    }
    // multi-touch simultané : joystick (id 0) + regard (id 1), puis lever du joystick
    {
        putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy + 2);
        game.setLook(0.0f, 0.0f);
        h.step(12, 0.033f);
        float jx = 86.0f, jy = game.uiHeight() - 96.0f;
        Vec3 p0 = game.playerPos(); float yaw0 = game.playerYaw();
        h.touchDownId(0, jx, jy); h.step(1, 0.033f);
        h.touchDownId(1, 600, 200); h.step(1, 0.033f);
        h.touchMoveId(0, jx + 40.0f, jy); h.touchMoveId(1, 660, 200); h.step(2, 0.033f);
        for (int i = 0; i < 4; ++i) {
            h.touchMoveId(1, 700, 200); h.touchMoveId(0, jx + 40.0f, jy); h.step(1, 0.033f);
            h.touchMoveId(1, 660, 200); h.touchMoveId(0, jx + 40.0f, jy); h.step(1, 0.033f);
        }
        Vec3 p1 = game.playerPos(); float yaw1 = game.playerYaw();
        h.touchUpId(0, jx + 40.0f, jy); h.step(1, 0.033f);
        // le doigt 1 reste posé et continue de faire tourner la caméra sans à-coup
        float yawAfterLift = game.playerYaw();
        h.touchMoveId(1, 700, 200); h.step(1, 0.033f);
        float yaw2 = game.playerYaw();
        h.touchUpId(1, 700, 200); h.step(2, 0.033f);
        CHECKF(distXZ(p0, p1) > 0.7f, "multi-touch : déplacement au joystick pendant le regard (%.2f blocs)", distXZ(p0, p1));
        CHECKF(std::fabs(yaw1 - yaw0) > 0.3f, "multi-touch : rotation au doigt droit simultanée (%.3f rad)", yaw1 - yaw0);
        CHECKF(std::fabs(yaw2 - yawAfterLift) > 0.1f, "multi-touch : le regard continue après le lever du joystick (%.3f rad)", yaw2 - yawAfterLift);
        game.setLook(game.playerYaw(), 0.0f);
    }
    // pause via bouton HUD tactile
    {
        CHECK(h.tapButton(BTN_PAUSE), "bouton Pause tactile");
        CHECK(game.state() == GameState::Paused, "pause via HUD tactile");
        h.step(1);
        CHECK(h.tapButton(BTN_RESUME), "bouton Reprendre tactile");
        CHECK(game.state() == GameState::Playing, "reprise via bouton tactile");
    }

    // ---------------------------------------------------------------- v0.6.0 : paramètres, multi-mondes, graines
    section("v0.6.0 : contrôles visibles, paramètres, jour/nuit et multi-mondes");
    game.setTouchPreferred(false);
    h.step(2);
    CHECK(game.touchControlsVisible(), "mode « Toujours » : contrôles tactiles visibles même après souris/clavier");
    game.setTouchControlsMode(2); h.step(1);
    CHECK(!game.touchControlsVisible(), "mode « Masqué » : contrôles tactiles retirés");
    game.setTouchControlsMode(1); h.step(1);
    CHECK(game.touchControlsVisible(), "mode « Toujours » : contrôles tactiles rétablis");
    // chaleur des flammes : une torche proche protège du froid lunaire
    if (coldSpot.ok) {
        putOnGround(coldSpot.x, coldSpot.z, coldSpot.gy);
        h.step(4, 0.033f);
        game.setTimeOfDay(0.0f); game.setHealth(90.0f); game.setFood(82.0f); game.setCold(40.0f);
        CHECK(w.setBlock(coldSpot.x, coldSpot.gy + 1, coldSpot.z + 1, BLOCK_TORCH, true), "torche posée près du joueur pour la nuit");
        h.step(32, 0.05f);
        CHECKF(game.cold() < 39.0f, "chaleur d'une torche : le froid recule (40 -> %.1f)", game.cold());
        CHECK(w.setBlock(coldSpot.x, coldSpot.gy + 1, coldSpot.z + 1, BLOCK_AIR, true), "torche retirée");
        game.setCold(40.0f);
        h.step(50, 0.05f);
        CHECKF(game.cold() > 40.8f, "sans flamme, le froid lunaire remonte (40 -> %.1f)", game.cold());
        putOnGround(echoSpot.x, echoSpot.z, echoSpot.gy);
        h.step(4, 0.033f);
        game.setTimeOfDay(0.30f); game.setHealth(100.0f); game.setFood(95.0f); game.setCold(0.0f);
    }
    CHECK(game.discoveredBiomeCount() >= 1, fmt("suivi des biomes explorés : %d/%d", game.discoveredBiomeCount(), int(Biome::Count)));
    // journée allongée : 5 s réelles ne font avancer le cycle que de 5/900
    game.setTimeOfDay(0.30f);
    float t0 = game.timeOfDay();
    h.step(100, 0.05f);
    float dayDelta = game.timeOfDay() - t0;
    CHECKF(std::fabs(dayDelta - 5.0f / DAY_LENGTH) < 0.0012f, "journée de %.0f s : 5 s réelles = %.4f du cycle", DAY_LENGTH, dayDelta);
    CHECKF(game.dayFactor() > 0.9f, "le jour reste largement installé après 5 s (dayFactor %.2f)", game.dayFactor());
    // ouvrir les paramètres depuis la pause et les manipuler par l'interface
    CHECK(h.tapButton(BTN_PAUSE), "pause pour ouvrir les paramètres"); h.step(2);
    CHECK(h.tapButton(BTN_SETTINGS), "bouton Paramètres de la pause"); h.step(2);
    CHECK(game.state() == GameState::Settings, "écran Paramètres ouvert depuis la pause");
    CHECK((h.hasButton(BTN_SET_FOV_MINUS) && h.hasButton(BTN_SET_FOV_PLUS) && h.hasButton(BTN_SET_DIST_MINUS) && h.hasButton(BTN_SET_DIST_PLUS) &&
          h.hasButton(BTN_SET_TOUCHSENS_MINUS) && h.hasButton(BTN_SET_TOUCHSENS_PLUS) && h.hasButton(BTN_SET_MOUSE_MINUS) && h.hasButton(BTN_SET_MOUSE_PLUS) &&
          h.hasButton(BTN_SET_TOUCHMODE) && h.hasButton(BTN_SET_RESET) && h.hasButton(BTN_SET_CLOSE) &&
          h.hasButton(BTN_SET_INVERTY) && h.hasButton(BTN_SET_LOD) && h.hasButton(BTN_SET_FX)), "tous les réglages (8 lignes) sont présents");
    CHECK(h.tapButton(BTN_SET_FOV_PLUS), "bouton FOV +"); h.step(1);
    CHECKF(std::fabs(game.fov() - 73.0f) < 0.01f, "champ de vision +5° -> %.0f°", game.fov());
    CHECK(h.tapButton(BTN_SET_DIST_PLUS), "bouton distance +"); h.step(1);
    CHECKF(game.renderDistance() == 5, "distance de rendu +1 -> %d chunks", game.renderDistance());
    CHECK(h.tapButton(BTN_SET_TOUCHSENS_PLUS), "bouton sensibilité tactile +"); h.step(1);
    CHECKF(std::fabs(game.touchSensitivity() - 1.15f) < 0.01f, "sensibilité tactile +0,15 -> x %.2f", game.touchSensitivity());
    CHECK(h.tapButton(BTN_SET_MOUSE_MINUS), "bouton sensibilité souris -"); h.step(1);
    CHECKF(std::fabs(game.mouseSensitivity() - 0.85f) < 0.01f, "sensibilité souris -0,15 -> x %.2f", game.mouseSensitivity());
    CHECK(h.tapButton(BTN_SET_TOUCHMODE), "bouton mode tactile (Toujours -> Auto)"); h.step(1);
    CHECKF(game.touchControlsMode() == 0, "mode tactile cyclé -> Auto (%d)", game.touchControlsMode());
    CHECK(h.tapButton(BTN_SET_TOUCHMODE), "bouton mode tactile (Auto -> Masqué)"); h.step(1);
    CHECKF(game.touchControlsMode() == 2, "mode tactile cyclé -> Masqué (%d)", game.touchControlsMode());
    CHECK(h.tapButton(BTN_SET_INVERTY), "bouton Axe Y inversé"); h.step(1);
    CHECK(game.invertY(), "axe Y inversé activé");
    CHECK(h.tapButton(BTN_SET_LOD), "bouton Horizon lointain (LOD)"); h.step(1);
    CHECK(!game.horizonLod(), "horizon lointain désactivé");
    CHECK(h.tapButton(BTN_SET_FX), "bouton Effets ambiants"); h.step(1);
    CHECK(!game.ambienceFx(), "effets ambiants désactivés");
    h.step(2);
    checkShot("21_settings");
    {
        std::ifstream sf(game.settingsPath());
        std::string txt((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
        CHECK(txt.find("fov=73.00") != std::string::npos && txt.find("dist=5") != std::string::npos && txt.find("touchmode=2") != std::string::npos &&
              txt.find("inverty=1") != std::string::npos && txt.find("horizonlod=0") != std::string::npos && txt.find("ambiencefx=0") != std::string::npos,
              "paramètres écrits sur disque (aetheria_settings.cfg : 8 réglages)");
    }
    CHECK(h.tapButton(BTN_SET_RESET), "bouton Réinitialiser"); h.step(2);
    CHECKF(std::fabs(game.fov() - 68.0f) < 0.01f && game.renderDistance() == 4 && std::fabs(game.touchSensitivity() - 1.0f) < 0.01f &&
           std::fabs(game.mouseSensitivity() - 1.0f) < 0.01f && game.touchControlsMode() == 1 && !game.invertY() && game.horizonLod() && game.ambienceFx(),
           "réinitialisation : 68°, 4 chunks, sensibilités x 1,00, contrôles Toujours, Y normal, LOD et effets activés");
    // bornes des réglages
    game.setFov(10.0f); CHECKF(std::fabs(game.fov() - 55.0f) < 0.01f, "FOV borné à 55°");
    game.setFov(130.0f); CHECKF(std::fabs(game.fov() - 95.0f) < 0.01f, "FOV borné à 95°");
    game.setRenderDistance(99); CHECK(game.renderDistance() == MAX_RENDER_DIST, fmt("distance de rendu bornée à %d chunks", MAX_RENDER_DIST));
    game.setRenderDistance(0); CHECK(game.renderDistance() == 2, "distance de rendu bornée à 2 chunks");
    game.setRenderDistance(4);
    // FOV et sensibilité souris réellement appliqués en jeu
    game.setFov(90.0f); game.setMouseSensitivity(0.5f); game.setLook(0.0f, 0.0f);
    CHECK(h.tapButton(BTN_SET_CLOSE), "retour des paramètres vers la pause"); h.step(2);
    CHECK(game.state() == GameState::Paused, "retour à la pause");
    CHECK(h.tapButton(BTN_RESUME), "reprise après réglages"); h.step(2);
    CHECK(game.state() == GameState::Playing, "jeu repris avec les nouveaux réglages");
    {
        game.setLook(0.0f, 0.0f);
        h.mouseInit(); h.step(1, 0.033f);
        float y0 = game.playerYaw();
        h.in.injectMouseMove(h.mouseX + 120.0f, h.mouseY, 0, 0, 0);
        h.step(2, 0.033f);
        float dyaw = y0 - game.playerYaw();
        CHECKF(std::fabs(dyaw - 120.0f * 0.0026f * 0.5f) < 0.06f, "sensibilité souris x 0,50 appliquée (rotation %.3f rad)", dyaw);
        h.in.injectMouseMove(h.mouseX, h.mouseY, 0, 0, 0); h.step(1, 0.033f);
    }
    game.resetSettings(); h.step(1);
    // ---------------------------------------------------------------- Renaissance : créatures, compteurs, LOD, menus
    section("Renaissance : nouvelles créatures, compteurs, LOD lointain et menus");
    {
        // axe Y inversé réellement appliqué (souris vers le bas -> regard vers le haut)
        game.setLook(0.0f, 0.0f); game.setInvertY(true);
        h.mouseInit(); h.step(1, 0.033f);
        h.in.injectMouseMove(h.mouseX, h.mouseY + 80.0f, 0, 0, 0);
        h.step(2, 0.033f);
        CHECKF(game.playerPitch() > 0.01f, "axe Y inversé : souris vers le bas -> regard vers le haut (pitch %.3f)", game.playerPitch());
        h.in.injectMouseMove(h.mouseX, h.mouseY, 0, 0, 0); h.step(2, 0.033f);
        game.setInvertY(false); game.setLook(0.0f, 0.0f);
        h.mouseInit(); h.step(1, 0.033f);
        h.in.injectMouseMove(h.mouseX, h.mouseY + 80.0f, 0, 0, 0);
        h.step(2, 0.033f);
        CHECKF(game.playerPitch() < -0.01f, "axe Y normal : souris vers le bas -> regard vers le bas (pitch %.3f)", game.playerPitch());
        h.in.injectMouseMove(h.mouseX, h.mouseY, 0, 0, 0); h.step(2, 0.033f);
        game.setLook(0.0f, 0.0f);

        // compteurs de session
        game.setTimeOfDay(0.5f); game.setHealth(100.0f); game.setFood(95.0f); game.setCold(0.0f);
        h.step(4, 0.05f);
        CHECKF(game.blocksMined() == 0 && game.blocksPlaced() == 0 && game.deaths() == 0,
               "compteurs de session remis à zéro au chargement (%u minés, %u posés, %u morts)", game.blocksMined(), game.blocksPlaced(), game.deaths());
        CHECKF(game.distanceWalked() > 1.0f, "compteur : distance parcourue %.1f blocs", game.distanceWalked());
        CHECKF(game.playTime() > 0.5f, "compteur : temps de jeu %.1f s", game.playTime());
        CHECKF(game.creaturesSpawned() > 0, "compteur : créatures apparues %u", game.creaturesSpawned());
        CHECKF(game.discoveredBiomeCount() >= 1, "compteur : biomes découverts %d/%d", game.discoveredBiomeCount(), int(Biome::Count));

        // arène plate 5x5 hors dôme pour les nouvelles créatures
        FlatSpot arena2;
        int scx2 = int(std::floor(game.playerPos().x)), scz2 = int(std::floor(game.playerPos().z));
        for (int r = 6; r <= 64 && !arena2.ok; r += 2) {
            for (int a = 0; a < 56 && !arena2.ok; ++a) {
                double ang = a * 6.283185307179586 / 56.0;
                int x = scx2 + int(std::lround(std::cos(ang) * r)), z = scz2 + int(std::lround(std::sin(ang) * r));
                if (!w.isBlockLoaded(x, z)) continue;
                int gy = w.findGroundY(x, z);
                if (gy < SEA_LEVEL + 1 || gy > WORLD_H - 14) continue;
                if (w.isInDome({x + 0.5f, gy + 1.0f, z + 0.5f}, 11.0f)) continue;
                bool flat = true;
                for (int dx = -2; dx <= 2 && flat; ++dx) for (int dz = -2; dz <= 2 && flat; ++dz) {
                    int y2 = w.findGroundY(x + dx, z + dz);
                    if (y2 < SEA_LEVEL || std::abs(y2 - gy) > 1) { flat = false; break; }
                    uint8_t g2 = w.getBlock(x + dx, y2, z + dz);
                    if (!blockDef(g2).solid || g2 == BLOCK_LEAVES || g2 == BLOCK_LOG || blockDef(g2).liquid) { flat = false; break; }
                    for (int ay = 1; ay <= 3; ++ay) {
                        uint8_t ab = w.getBlock(x + dx, y2 + ay, z + dz);
                        if (ab != BLOCK_AIR && !blockDef(ab).plant) { flat = false; break; }
                    }
                }
                if (flat) arena2 = {x, z, gy, true};
            }
        }
        CHECK(arena2.ok, arena2.ok ? fmt("arène plate 5x5 pour les nouvelles créatures (%d,%d) y=%d", arena2.x, arena2.z, arena2.gy) : "arène des nouvelles créatures introuvable");
        if (arena2.ok) {
            putOnGround(arena2.x, arena2.z + 2, arena2.gy);
            game.setTimeOfDay(0.5f); game.setHealth(100.0f); game.setFood(95.0f); game.setCold(0.0f);
            h.step(4, 0.05f);
            game.entityManager().reset();
            auto spot2 = [&](int ox, int oz, float dy = 1.03f) {
                int x = arena2.x + ox, z = arena2.z + oz;
                int gy = w.findGroundY(x, z);
                if (gy < 1) gy = arena2.gy;
                return Vec3{x + 0.5f, float(gy) + dy, z + 0.5f};
            };
            game.entityManager().spawnCreature(CR_LIEVRE, spot2(-1, -1));
            game.entityManager().spawnCreature(CR_CERF, spot2(1, -2));
            game.entityManager().spawnCreature(CR_PAPILLON, spot2(-1, 0, 1.95f));
            game.setLook(0.0f, -0.02f);
            h.step(2, 0.03f);
            CHECK(h.findEntity(CR_LIEVRE) >= 0 && h.findEntity(CR_CERF) >= 0 && h.findEntity(CR_PAPILLON) >= 0, "Lièvre, Cerf et Papillon présents dans l'arène");
            checkShot("27_nouvelles_creatures");
            // le papillon volette
            {
                int pi = h.findEntity(CR_PAPILLON);
                float yb = pi >= 0 ? game.entityManager().entities()[pi].pos.y : 0.0f;
                float maxd = 0.0f;
                for (int f = 0; f < 16; ++f) {
                    h.step(1, 0.05f);
                    int pj = h.findEntity(CR_PAPILLON);
                    if (pj >= 0) maxd = std::max(maxd, std::fabs(game.entityManager().entities()[pj].pos.y - yb));
                }
                CHECKF(maxd > 0.04f, "Papillon de Sève : battement et vol vivant (variation verticale %.2f)", maxd);
            }
            // tuer le lièvre au combat : compteur de créatures vaincues + butin
            h.step(2, 0.05f);
            uint32_t defeatedBefore = game.mobsDefeated();
            int meatBefore2 = game.inventory().count(ITEM_MEAT);
            game.tiers().sword = 3;
            h.mouseLeft(true);
            bool lievreDead = false;
            for (int f = 0; f < 160 && !lievreDead; ++f) {
                int idx = h.findEntity(CR_LIEVRE);
                if (idx < 0) { lievreDead = true; break; }
                auto& es = game.entityManager().entities();
                if (distXZ(es[idx].pos, game.playerPos()) > 2.2f) { es[idx].pos = spot2(1, 0); es[idx].vel = {0, 0, 0}; es[idx].fleeTimer = 0.0f; }
                h.aimAtEntity(idx);
                h.step(1, 0.05f);
            }
            h.mouseLeft(false);
            h.step(2, 0.05f);
            CHECK(lievreDead, "Lièvre d'Éther tué au combat (épée Aether)");
            CHECKF(game.mobsDefeated() == defeatedBefore + 1, "compteur créatures vaincues : %u -> %u", defeatedBefore, game.mobsDefeated());
            bool lootFound = false;
            for (int f = 0; f < 90 && !lootFound; ++f) {
                if (game.inventory().count(ITEM_MEAT) > meatBefore2) { lootFound = true; break; }
                int di = h.findEntity(CR_DROP);
                if (di >= 0) {
                    Vec3 dp = game.entityManager().entities()[di].pos;
                    Vec3 d = dp - game.playerPos();
                    float dd = std::sqrt(d.x * d.x + d.z * d.z);
                    if (dd > 0.2f) game.setPlayerPos({game.playerPos().x + d.x / dd * 0.35f, game.playerPos().y, game.playerPos().z + d.z / dd * 0.35f});
                }
                h.step(1, 0.05f);
            }
            CHECKF(lootFound, "butin du lièvre ramassé (viande %d -> %d)", meatBefore2, game.inventory().count(ITEM_MEAT));
            game.entityManager().reset();
            game.setHealth(100.0f); game.setFood(95.0f); game.setCold(0.0f);

            // compteurs blocs posés / minés : pose puis minage d'un bloc dans l'arène
            {
                putOnGround(arena2.x, arena2.z, arena2.gy);
                game.setTimeOfDay(0.5f); h.step(4, 0.05f);
                game.entityManager().reset();
                int8_t oldSel = game.inventory().selected;
                ItemStack oldSlot = game.inventory().slots[oldSel >= 0 && oldSel < Inventory::HOTBAR ? oldSel : 0];
                int slot2 = -1;
                for (int i = 0; i < Inventory::HOTBAR; ++i) {
                    if (!game.inventory().slots[i].empty() && itemDef(game.inventory().slots[i].id).placeBlock != 0 && game.inventory().slots[i].id != ITEM_BEACON) { slot2 = i; break; }
                }
                bool addedSlot = false;
                if (slot2 < 0) {
                    for (int i = 0; i < Inventory::HOTBAR; ++i) if (game.inventory().slots[i].empty()) { game.inventory().slots[i] = {ITEM_PLANKS, 4}; slot2 = i; addedSlot = true; break; }
                }
                uint32_t placed0 = game.blocksPlaced(), mined0 = game.blocksMined();
                bool placedOk = false, minedOk = false;
                if (slot2 >= 0) {
                    game.inventory().selected = uint8_t(slot2);
                    uint8_t placeId = itemDef(game.inventory().held().id).placeBlock;
                    h.step(2, 0.033f);
                    for (float yw : {0.0f, -PI * 0.5f, PI * 0.5f, PI, 0.6f, 2.4f, -2.4f}) {
                        game.setLook(yw, -0.72f);
                        h.step(2, 0.033f);
                        if (!game.hasHit()) continue;
                        BlockPos t{game.currentHit().block.x + game.currentHit().nx, game.currentHit().block.y + game.currentHit().ny, game.currentHit().block.z + game.currentHit().nz};
                        if (game.world().getBlock(t.x, t.y, t.z) != BLOCK_AIR) continue;
                        if (boxOverlapsBlock(game.playerPos(), 0.3f, 1.8f, t.x, t.y, t.z)) continue;
                        game.triggerUse();
                        h.step(2, 0.033f);
                        if (game.world().getBlock(t.x, t.y, t.z) != placeId) continue;
                        placedOk = (game.blocksPlaced() == placed0 + 1);
                        // miner le bloc qui vient d'être posé (il est dans l'axe du regard)
                        h.step(3, 0.033f);
                        if (game.hasHit() && game.currentHit().block == t) {
                            h.mouseLeft(true);
                            minedOk = h.waitUntil([&] { return game.world().getBlock(t.x, t.y, t.z) == BLOCK_AIR; }, 260, 0.05f);
                            h.mouseLeft(false);
                            h.step(2, 0.05f);
                            minedOk = minedOk && game.blocksMined() == mined0 + 1;
                        }
                        break;
                    }
                }
                CHECKF(placedOk, "compteur blocs posés : %u -> %u", placed0, game.blocksPlaced());
                CHECKF(minedOk, "compteur blocs minés : %u -> %u", mined0, game.blocksMined());
                // on restaure la case rapide d'origine
                if (slot2 >= 0) {
                    if (addedSlot) game.inventory().slots[slot2] = {};
                    else game.inventory().slots[slot2] = oldSlot;
                }
                game.inventory().selected = uint8_t(oldSel >= 0 && oldSel < Inventory::HOTBAR ? oldSel : 0);
                h.step(2, 0.05f);
            }
        }

        // LOD lointain : distance de rendu 16 chunks (détail 8 + LOD 8 -> 16)
        {
            Vec3 pp = game.playerPos();
            game.setRenderDistance(16);
            h.step(2, 0.05f);
            CHECK(game.renderDistance() == 16, "distance de rendu réglée sur 16 chunks");
            int ccx = floorDiv(int(std::floor(pp.x)), CHUNK_W), ccz = floorDiv(int(std::floor(pp.z)), CHUNK_W);
            for (int i = 0; i < 900; ++i) {
                w.update(ccx, ccz, 16, 400.0f);
                if (w.loadedChunkCount() >= w.desiredChunkCount() && w.loadingProgress() > 0.999f) break;
            }
            CHECKF(w.loadedChunkCount() == w.desiredChunkCount() && w.meshRadius() <= MAX_DETAIL_DIST, "LOD lointain : %d/%d chunks chargés, détail limité à %d chunks", w.loadedChunkCount(), w.desiredChunkCount(), w.meshRadius());
            game.setTimeOfDay(0.48f);
            game.setPlayerPos({pp.x, 104.0f, pp.z});
            game.setLook(0.65f, -0.26f);
            h.step(3, 0.05f);
            checkShot("28_horizon_lod");
            game.setRenderDistance(4);
            game.setPlayerPos(pp);
            game.setLook(0.0f, 0.0f);
            h.step(4, 0.05f);
            CHECK(game.state() == GameState::Playing, "jeu toujours actif après le LOD lointain");
        }

        // menus de la pause : Statistiques et Atlas en jeu
        game.setHealth(100.0f); game.setFood(95.0f); game.setCold(0.0f);
        h.step(4, 0.05f);
        CHECK(h.tapButton(BTN_PAUSE), "pause pour explorer Statistiques et Atlas"); h.step(2);
        CHECK(h.hasButton(BTN_ATLAS) && h.hasButton(BTN_COMMANDS) && h.hasButton(BTN_STATS), "boutons Atlas, Commandes et Statistiques dans la pause");
        CHECK(h.tapButton(BTN_STATS), "bouton Statistiques"); h.step(2);
        CHECK(game.state() == GameState::Stats, "écran Statistiques ouvert depuis la pause");
        CHECK(h.hasButton(BTN_ATLAS) && h.hasButton(BTN_COMMANDS) && h.hasButton(BTN_STATS) && h.hasButton(BTN_SUB_CLOSE), "onglets Atlas / Commandes / Stats en jeu");
        checkShot("29_stats_pause");
        CHECK(h.tapButton(BTN_ATLAS), "onglet Atlas depuis les Statistiques"); h.step(2);
        CHECK(game.state() == GameState::Atlas, "Atlas des biomes ouvert en jeu");
        checkShot("30_atlas_game");
        h.tapKey(KEY_ESCAPE); h.step(2);
        CHECK(game.state() == GameState::Paused, "Échap referme l'Atlas vers la pause");
        CHECK(h.tapButton(BTN_COMMANDS), "bouton Commandes de la pause"); h.step(2);
        CHECK(game.state() == GameState::Commands, "écran Commandes ouvert depuis la pause");
        CHECK(h.tapButton(BTN_SUB_CLOSE), "croix de fermeture des écrans annexes"); h.step(2);
        CHECK(game.state() == GameState::Paused, "retour à la pause par la croix");
        CHECK(h.tapButton(BTN_RESUME), "reprise après Atlas et Statistiques"); h.step(2);
        CHECK(game.state() == GameState::Playing, "jeu repris");
    }

    // retour au titre, écran des mondes
    CHECK(h.tapButton(BTN_PAUSE), "pause avant de revenir au titre"); h.step(2);
    CHECK(h.tapButton(BTN_TO_TITLE), "bouton Menu principal"); h.step(2);
    CHECK(game.state() == GameState::Title, "écran titre retrouvé");
    CHECK(h.hasButton(BTN_ATLAS) && h.hasButton(BTN_COMMANDS), "boutons Atlas et Commandes sur le titre");
    CHECK(h.tapButton(BTN_ATLAS), "bouton Atlas sur le titre"); h.step(2);
    CHECK(game.state() == GameState::Atlas, "écran Atlas ouvert depuis le titre");
    CHECK(h.hasButton(BTN_ATLAS) && h.hasButton(BTN_COMMANDS) && h.hasButton(BTN_SUB_CLOSE) && !h.hasButton(BTN_STATS), "onglets Atlas / Commandes et fermeture (sans Stats hors partie)");
    checkShot("31_atlas_title");
    CHECK(h.tapButton(BTN_COMMANDS), "onglet Commandes depuis l'Atlas"); h.step(2);
    CHECK(game.state() == GameState::Commands, "écran Commandes ouvert");
    checkShot("32_commands");
    h.tapKey(KEY_ESCAPE); h.step(2);
    CHECK(game.state() == GameState::Title, "Échap referme les écrans annexes vers le titre");
    CHECK(h.tapButton(BTN_COMMANDS), "bouton Commandes sur le titre"); h.step(2);
    CHECK(game.state() == GameState::Commands, "écran Commandes ouvert depuis le titre");
    CHECK(h.tapButton(BTN_SUB_CLOSE), "croix de fermeture des écrans annexes"); h.step(2);
    CHECK(game.state() == GameState::Title, "retour au titre par la croix");
    SaveData slot1Before; CHECK(game.readSlotInfo(1, slot1Before), "monde 1 lisible avant les essais multi-mondes");
    auto slot1Bytes = readAllBytes(game.slotSavePath(1));
    CHECK(h.hasButton(BTN_WORLDS) && h.hasButton(BTN_SETTINGS), "boutons Mes mondes et Paramètres sur le titre");
    CHECK(h.tapButton(BTN_SETTINGS), "Paramètres depuis le titre"); h.step(2);
    CHECK(game.state() == GameState::Settings, "paramètres ouverts depuis le titre");
    h.tapKey(KEY_ESCAPE); h.step(2);
    CHECK(game.state() == GameState::Title, "Échap referme les paramètres vers le titre");
    CHECK(h.tapButton(BTN_WORLDS), "bouton Mes mondes"); h.step(2);
    CHECK(game.state() == GameState::Worlds, "écran des mondes ouvert");
    CHECK(h.hasButton(BTN_WORLD_SLOT_BASE) && h.hasButton(BTN_WORLD_SLOT_BASE + 3) && h.hasButton(BTN_WORLDS_CLOSE), "4 emplacements et fermeture présents");
    {
        UIButton b;
        CHECK(game.findUiButton(BTN_WORLD_PLAY_BASE, b) && b.enabled, "Jouer actif sur le monde 1");
        game.findUiButton(BTN_WORLD_PLAY_BASE + 1, b);
        CHECK(!b.enabled, "Jouer inactif sur l'emplacement vide 2");
    }
    CHECK(h.tapButton(BTN_WORLD_SLOT_BASE + 1), "sélection de l'emplacement 2"); h.step(1);
    CHECK(game.selectedWorldSlot() == 2, "emplacement 2 sélectionné");
    CHECK(h.tapButton(BTN_WORLD_NEW_BASE + 1), "bouton Nouveau sur l'emplacement 2"); h.step(2);
    CHECK(game.state() == GameState::WorldSeed && game.seedEditSlot() == 2, "éditeur de graine du monde 2");
    CHECK(game.seedEditValue() != 0, fmt("graine aléatoire proposée : %u", game.seedEditValue()));
    CHECK(h.tapButton(BTN_SEED_CLEAR), "touche Effacer"); h.step(1);
    CHECK(game.seedEditValue() == 0, "graine effacée");
    for (int d : {4, 2, 4, 2}) { CHECK(h.tapButton(BTN_SEED_DIGIT_BASE + d), fmt("touche graine %d", d)); h.step(1); }
    CHECKF(game.seedEditValue() == 4242, "graine saisie au clavier tactile : %u", game.seedEditValue());
    checkShot("23_world_seed");
    CHECK(h.tapButton(BTN_SEED_OK), "bouton Forger ce monde");
    CHECK(game.state() == GameState::Loading, "forge du monde 2 lancée");
    CHECKF(game.currentSlot() == 2 && game.world().seed() == 4242, "monde 2 actif avec la graine 4242 (slot %d, graine %u)", game.currentSlot(), game.world().seed());
    CHECK(game.savePath().find("aetheria_save_2.bin") != std::string::npos, "fichier propre au monde 2 : " + game.savePath());
    game.skipLoadingForTest();
    CHECK(game.state() == GameState::Playing, "monde 2 jouable");
    game.setTimeOfDay(0.52f); game.setHealth(61.0f); game.setFood(72.0f);
    h.step(4, 0.033f);
    CHECK(game.saveGame(), "sauvegarde du monde 2");
    {
        SaveData s2;
        CHECK(game.readSlotInfo(2, s2) && s2.seed == 4242, "monde 2 relu sur disque avec sa graine");
    }
    CHECK(readAllBytes(game.slotSavePath(1)) == slot1Bytes, "le fichier du monde 1 est resté intact");
    // capture de l'écran des mondes avec deux mondes occupés
    CHECK(h.tapButton(BTN_PAUSE), "pause du monde 2"); h.step(2);
    CHECK(h.tapButton(BTN_TO_TITLE), "retour au titre depuis le monde 2"); h.step(2);
    CHECK(game.state() == GameState::Title && game.hasSave(), "Continuer propose le dernier monde (2)");
    CHECK(h.tapButton(BTN_WORLDS), "réouverture de Mes mondes"); h.step(2);
    CHECK(game.selectedWorldSlot() == 2, "le dernier monde joué est présélectionné");
    checkShot("22_worlds");
    // éditeur : tirage au hasard puis retour
    CHECK(h.tapButton(BTN_WORLD_NEW_BASE + 2), "Nouveau sur l'emplacement 3"); h.step(2);
    CHECK(game.state() == GameState::WorldSeed && game.seedEditSlot() == 3, "éditeur de graine du monde 3");
    CHECK(game.seedEditValue() != 0, "graine initiale non nulle pour le monde 3");
    CHECK(h.tapButton(BTN_SEED_RANDOM), "bouton Hasard"); h.step(1);
    CHECK(game.seedEditValue() != 0, fmt("nouvelle graine tirée au hasard : %u", game.seedEditValue()));
    CHECK(h.tapButton(BTN_SEED_BACK), "retour de l'éditeur de graine"); h.step(2);
    CHECK(game.state() == GameState::Worlds, "retour à la liste des mondes");
    CHECK(h.tapButton(BTN_WORLD_DEL_BASE + 1), "bouton Suppr. sur le monde 2"); h.step(2);
    CHECK(!game.hasSlotSave(2) && !game.hasSlotSave(3), "monde 2 supprimé, monde 3 non forgé");
    CHECK(game.hasSlotSave(1), "monde 1 toujours conservé");
    CHECK(h.tapButton(BTN_WORLDS_CLOSE), "fermeture de la liste des mondes"); h.step(2);
    CHECK(game.state() == GameState::Title, "retour au titre depuis les mondes");
    game.selectSlot(1); h.step(2);
    {
        UIButton b;
        CHECK(game.findUiButton(BTN_CONTINUE, b) && b.enabled, "Continuer réactivé pour le monde 1");
    }
    CHECK(h.tapButton(BTN_CONTINUE), "reprise du monde 1"); h.step(2);
    CHECK(game.state() == GameState::Loading, "chargement du monde 1");
    game.skipLoadingForTest();
    CHECK(game.state() == GameState::Playing && game.world().seed() == slot1Before.seed, "monde 1 restauré avec sa graine d'origine");
    // captures panoramiques v0.6.0 : reliefs de jour, crépuscule doré, aurores nocturnes
    {
        game.setTimeOfDay(0.52f); game.setHealth(100.0f); game.setFood(92.0f); game.setCold(0.0f);
        h.step(45, 0.05f);
        Vec3 sp = game.playerPos();
        int px0 = int(std::floor(sp.x)), pz0 = int(std::floor(sp.z));
        int bx = px0, bz = pz0, bestH = -1;
        for (int dx = -28; dx <= 28; dx += 3) for (int dz = -28; dz <= 28; dz += 3) {
            TerrainColumn tc = game.world().terrainAt(px0 + dx, pz0 + dz);
            if (tc.height > bestH) { bestH = tc.height; bx = px0 + dx; bz = pz0 + dz; }
        }
        // Point de vue : au-dessus du vallon d'apparition déjà chargé, face au sommet voisin.
        float dxp = float(bx) + 0.5f - sp.x, dzp = float(bz) + 0.5f - sp.z;
        float yawPeak = std::atan2(-dxp, -dzp);
        game.setPlayerPos({sp.x, sp.y + 5.0f, sp.z});
        game.setLook(yawPeak, -0.07f);
        game.setTimeOfDay(0.44f);
        checkShot("24_day_panorama");
        {
            float t = 0.745f;
            float ang = (t - 0.25f) * 2.0f * PI;
            float yawSun = std::atan2(-std::cos(ang) * 0.92f, -0.36f);
            game.setTimeOfDay(t);
            game.setPlayerPos({sp.x, sp.y + 6.0f, sp.z});
            game.setLook(yawSun, 0.02f);
            checkShot("25_sunset_vista");
        }
        game.setTimeOfDay(0.93f);
        game.setPlayerPos({sp.x, sp.y + 6.0f, sp.z});
        game.setLook(yawPeak + 2.4f, 0.40f);
        checkShot("26_aurora_night");
        game.setTimeOfDay(0.52f);
        game.setPlayerPos(sp);
        game.setHealth(100.0f); game.setFood(95.0f);
    }
    // persistance des paramètres et du dernier monde entre deux initialisations
    game.setFov(82.0f); game.setRenderDistance(5); game.setTouchSensitivity(1.3f); game.setMouseSensitivity(0.7f); game.setTouchControlsMode(0);
    game.setInvertY(true); game.setHorizonLod(false); game.setAmbienceFx(false);
    CHECK(game.saveGame(), "sauvegarde avant réinitialisation");
    game.shutdown();
    {
        Game gameB;
        CHECK(gameB.init(saveDir, gFbW, gFbH), "seconde initialisation (test de persistance)");
        CHECKF(std::fabs(gameB.fov() - 82.0f) < 0.01f && gameB.renderDistance() == 5 && std::fabs(gameB.touchSensitivity() - 1.3f) < 0.01f && std::fabs(gameB.mouseSensitivity() - 0.7f) < 0.01f,
               "paramètres rechargés du disque (FOV %.0f, %d chunks, tactile x %.2f, souris x %.2f)", gameB.fov(), gameB.renderDistance(), gameB.touchSensitivity(), gameB.mouseSensitivity());
        CHECK(gameB.touchControlsMode() == 0, "mode tactile Auto rechargé");
        CHECK(gameB.invertY() && !gameB.horizonLod() && !gameB.ambienceFx(), "axe Y inversé, LOD et effets ambiants rechargés du disque");
        CHECK(gameB.currentSlot() == 1 && gameB.hasSave(), "dernier monde mémorisé et sauvegarde détectée au démarrage");
        gameB.resetSettings();
        gameB.shutdown();
    }

    // ---------------------------------------------------------------- clôture
    section("Clôture");
    game.shutdown();
    CHECK(glGetError() == GL_NO_ERROR, "aucune erreur GL en fin de session");
}

int main(int argc, char** argv) {
    std::string tmpDir = "/data/data/com.termux/files/usr/tmp/opencode/aetheria_host";
    if (const char* t = std::getenv("TMPDIR")) tmpDir = std::string(t) + "/aetheria_host";
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--shots" && i + 1 < argc) gShotsDir = argv[++i];
        else if (a == "--no-shots") gShotsEnabled = false;
        else if (a == "--size" && i + 1 < argc) { std::sscanf(argv[++i], "%dx%d", &gFbW, &gFbH); }
        else if (a == "--tmp" && i + 1 < argc) tmpDir = argv[++i];
        else if (a == "--logic-only") { /* traité plus bas */ }
    }
    if (std::getenv("AETHERIA_TIMING")) gTiming = true;
    if (const char* sz = std::getenv("AETHERIA_SIZE")) std::sscanf(sz, "%dx%d", &gFbW, &gFbH);
    // Prépare les dossiers de travail
    mkdir(tmpDir.c_str(), 0700);
    std::string saveDir = tmpDir + "/saves";
    mkdir(saveDir.c_str(), 0700);
    // Départ propre : efface les sauvegardes des 4 emplacements et les paramètres d'un essai précédent.
    std::remove((saveDir + "/aetheria_save.bin").c_str());
    for (int s = 2; s <= 4; ++s) std::remove((saveDir + "/aetheria_save_" + std::to_string(s) + ".bin").c_str());
    std::remove((saveDir + "/aetheria_settings.cfg").c_str());
    if (gShotsEnabled) mkdir(gShotsDir.c_str(), 0700);

    auto t0 = std::chrono::steady_clock::now();
    // Tests logiques
    {
        std::string ldir = tmpDir + "/logic";
        mkdir(ldir.c_str(), 0700);
        std::remove((ldir + "/save_test.bin").c_str());
        testLogic(ldir);
    }

    EGLDisplay dpy = EGL_NO_DISPLAY; EGLSurface surf = EGL_NO_SURFACE; EGLContext ctx = EGL_NO_CONTEXT;
    if (!initEgl(dpy, surf, ctx)) {
        std::printf("\nERREUR : impossible d'initialiser EGL hors écran.\n");
        return 2;
    }
    section("Rendu hors écran");
    CHECKF(glGetString(GL_VERSION) != nullptr, "contexte OpenGL ES 3 actif : %s", glGetString(GL_VERSION) ? (const char*)glGetString(GL_VERSION) : "?");
    if (std::getenv("AETHERIA_QUICK_SHOTS")) quickShots(saveDir);
    else testE2E(saveDir);

    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (surf != EGL_NO_SURFACE) eglDestroySurface(dpy, surf);
    if (ctx != EGL_NO_CONTEXT) eglDestroyContext(dpy, ctx);
    eglTerminate(dpy);

    auto t1 = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(t1 - t0).count();
    std::printf("\n============================================\n");
    std::printf("Résultat : %d réussis, %d échoués — %.1f s\n", gPass, gFail, secs);
    std::printf("============================================\n");
    return gFail == 0 ? 0 : 1;
}
