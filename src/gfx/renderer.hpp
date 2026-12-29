#pragma once
#include <GLES3/gl3.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "../core/world.hpp"

namespace aetheria {

struct CameraView {
    Vec3 eye{0, 50, 0};
    float yaw = 0.0f, pitch = 0.0f; // radians ; yaw=0 regarde vers -Z
    float fovDeg = 68.0f;
    float aspect = 16.0f / 9.0f;
    Vec3 forward() const;
    Vec3 right() const;
    Vec3 up() const;
};

struct EntityDraw {
    Vec3 feet;
    float yaw = 0;
    uint8_t type = 0;
    float phase = 0;      // cycle de marche
    float scale = 1;
    float hurt = 0;       // 0..1 flash rouge
    bool attacking = false;
    bool burning = false;
    float alpha = 1;
    uint16_t variant = 0; // pour les objets au sol (type 4) : ItemId
    uint32_t color = 0;   // teinte optionnelle (objets au sol)
};

struct ViewState {
    World* world = nullptr;
    CameraView cam;
    float timeOfDay = 0.5f;     // 0 = minuit, 0.25 = lever, 0.5 = midi, 0.75 = coucher
    float dayFactor = 1.0f;
    Vec3 fogColor{0.62f, 0.78f, 0.9f};
    float fogStart = 56.0f, fogEnd = 150.0f;
    int nearRadiusChunks = 0;   // rayon des chunks détaillés (carré)
    int farRadiusChunks = 0;    // rayon du LOD lointain (horizon)
    bool underwater = false;
    bool hasSelection = false;
    BlockPos selection;
    float breakProgress = 0.0f;
    std::vector<EntityDraw> entities;
    bool showHand = true;
    float handSwing = 0.0f;
    uint16_t heldItem = 0;
    float hurtFlash = 0.0f;
    float healFlash = 0.0f;
    float domeTime = 0.0f;
    bool drawBeacons = true;
    bool ambienceFx = true; // lucioles & pollen
    Vec3 echoPulsePos;      // pour un anneau d'onde au tissage
    float echoPulse = 0.0f; // 0 = inactif
    int entityCountHint = 0;
};

struct UIRect { float x, y, w, h; bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

class Renderer {
public:
    Renderer();
    ~Renderer();
    bool init();
    void shutdown();
    void resize(int w, int h) { fbW_ = w; fbH_ = h; }
    int width() const { return fbW_; }
    int height() const { return fbH_; }

    // Rendu 3D
    void renderWorld(const ViewState& view);
    // Rendu d'un écran de chargement (fond uni + logo) : utilisé avant l'init du monde
    void renderBackdrop(const ViewState& view);
    // UI 2D : coordonnées en pixels physiques, origine en haut à gauche
    void uiBegin(int fbW, int fbH);
    void uiRect(float x, float y, float w, float h, uint32_t color);
    void uiRectGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
    void uiDisc(float cx, float cy, float r, uint32_t color);
    void uiRing(float cx, float cy, float rOuter, float rInner, uint32_t color);
    void uiFrame(float x, float y, float w, float h, uint32_t fill, uint32_t border, float borderPx = 0.0f);
    void uiIcon(int icon, float x, float y, float size, uint32_t tint = 0xFFFFFFFFu);
    void uiIconUV(int icon, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint = 0xFFFFFFFFu);
    void uiText(const std::string& utf8, float x, float y, float px, uint32_t color, int align = 0, float maxWidth = 0.0f);
    float uiTextWidth(const std::string& utf8, float px) const;
    float uiLineHeight(float px) const { return px * 10.0f; }
    void uiFlush();
    uint32_t uiDrawCalls() const { return uiDrawCalls_; }
    void setScissor(float x, float y, float w, float h); // pixels physiques, y bas→haut
    void clearScissor();

    static constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24);
    }

private:
    struct GpuMesh { GLuint vao = 0, vbo = 0; int count = 0; uint32_t revision = 0; bool built = false; };
    struct UiVert { float x, y, u, v, r, g, b, a; };
    enum class UiTex : uint8_t { White = 0, Terrain, Items, Font };

    GLuint compile(GLenum type, const char* src);
    GLuint link(const char* vs, const char* fs);
    void buildCubeAndLineBuffers();
    void uploadMesh(GpuMesh& mesh, const std::vector<Vertex>& verts);
    void drawChunks(const ViewState& v, const Mat4& viewProj, bool water);
    void drawFarTerrain(const ViewState& v, const Mat4& viewProj, bool water);
    void rebuildFarTerrain(const ViewState& v);
    void drawSky(const ViewState& v);
    void drawEntities(const ViewState& v, const Mat4& viewProj);
    void drawParticles(const ViewState& v, const Mat4& viewProj);
    void emitCube(const Mat4& mvp, const Mat4& model, Vec3 localMin, Vec3 size, uint32_t color, float light, const Vec3& camPos, float fogStart, float fogEnd, const Vec3& fogColor, float alpha = 1.0f);
    void emitRotatedCube(const Mat4& mvp, const Mat4& parent, float ox, float oy, float oz, float sx, float sy, float sz, float rx, float ry, float rz, uint32_t color, const Vec3& camPos, float fogStart, float fogEnd, const Vec3& fogColor, float alpha = 1.0f);
    void line(const Vec3& a, const Vec3& b, uint32_t color);
    void flushLines(const Mat4& mvp);
    void drawEchoStructures(const ViewState& v, const Mat4& viewProj);
    void drawSelection(const ViewState& v, const Mat4& viewProj);
    void drawHand(const ViewState& v, const Mat4& viewProj);
    void uiVertex(UiTex tex, float x, float y, float u, float v, uint32_t color);
    void uiFlushBatch();
    void skyColors(const ViewState& v, Vec3& zenith, Vec3& horizon, Vec3& sunDir, float& day) const;

    int fbW_ = 0, fbH_ = 0;
    // programmes
    GLuint worldProg_ = 0, skyProg_ = 0, cubeProg_ = 0, lineProg_ = 0, uiProg_ = 0, particleProg_ = 0;
    struct ParticleUniforms { GLint viewProj, camPos, time, day, pixelScale; } pu_{};
    GLuint particleVao_ = 0;
    struct WorldUniforms { GLint viewProj, camPos, atlas, day, fogColor, fogStart, fogEnd, time, mode, dayAmbient, nightTint; } wu_{};
    struct SkyUniforms { GLint fwd, right, up, tanHalf, aspect, sunDir, day, zenithDay, horizonDay, zenithNight, horizonNight, fog, underwater, time; } su_{};
    struct CubeUniforms { GLint mvp, model, color, normalMat, camPos, fogColor, fogStart, fogEnd, daylight; } cu_{};
    struct LineUniforms { GLint mvp; } lu_{};
    struct UiUniforms { GLint screen, tex; } uu_{};
    GLuint atlasTex_ = 0, itemTex_ = 0, fontTex_ = 0, whiteTex_ = 0;
    // monde
    std::unordered_map<uint64_t, GpuMesh> solidMeshes_, waterMeshes_;
    // LOD lointain : paysage grossier (cellules de 16×16, une par chunk) construit à partir de terrainAt.
    GpuMesh farSolid_, farWater_;
    uint64_t farKey_ = 0;
    bool farBuilt_ = false;
    std::vector<Vertex> farSolidCpu_, farWaterCpu_;
    Vec3 tileAvg_[64]{}; // couleur moyenne de chaque tuile de l'atlas (pour le LOD lointain)
    GLuint skyVao_ = 0, skyVbo_ = 0;
    GLuint cubeVao_ = 0, cubeVbo_ = 0;
    GLuint lineVao_ = 0, lineVbo_ = 0;
    struct LineVert { float x, y, z, r, g, b, a; };
    std::vector<LineVert> lines_;
    // UI
    GLuint uiVao_ = 0, uiVbo_ = 0;
    std::vector<UiVert> uiVerts_;
    UiTex currentTex_ = UiTex::White;
    bool uiBatchOpen_ = false;
    uint32_t uiDrawCalls_ = 0;
    Vec3 dLastCam_{};
    Vec3 dLastFogColor_{};
};

} // namespace aetheria
