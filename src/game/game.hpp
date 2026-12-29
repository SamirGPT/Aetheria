#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>
#include "../core/world.hpp"
#include "../core/inventory.hpp"
#include "../core/entities.hpp"
#include "../core/input.hpp"
#include "../core/save.hpp"
#include "../audio/audio.hpp"
#include "../gfx/renderer.hpp"

namespace aetheria {

class AudioDevice;

enum class GameState : uint8_t { Title, Loading, Playing, Paused, Inventory, Dead, Settings, Worlds, WorldSeed, Atlas, Commands, Stats };
enum class InvTab : uint8_t { Bag = 0, Craft, Echo, Creative };

// Identifiants d'actions UI (boutons tactiles et menus)
enum ButtonId : int {
    BTN_NEW = 100, BTN_CONTINUE, BTN_QUIT,
    BTN_PAUSE, BTN_BAG, BTN_HOTBAR_BASE = 400,
    BTN_RESUME = 110, BTN_SAVE, BTN_CREATIVE, BTN_TO_TITLE, BTN_QUIT_APP,
    BTN_CLOSE_INV = 119, BTN_TAB_BASE = 120, BTN_CRAFT = 124, BTN_PAGE_PREV, BTN_PAGE_NEXT,
    BTN_RESPAWN = 130, BTN_DEAD_TITLE,
    BTN_SETTINGS = 136, BTN_WORLDS = 137,
    BTN_SET_CLOSE = 138, BTN_SET_RESET = 139,
    BTN_INV_SLOT_BASE = 500, BTN_RECIPE_BASE = 600, BTN_PALETTE_BASE = 700,
    BTN_SET_FOV_MINUS = 810, BTN_SET_FOV_PLUS, BTN_SET_DIST_MINUS, BTN_SET_DIST_PLUS,
    BTN_SET_TOUCHSENS_MINUS, BTN_SET_TOUCHSENS_PLUS, BTN_SET_MOUSE_MINUS, BTN_SET_MOUSE_PLUS,
    BTN_SET_TOUCHMODE = 830, BTN_SET_INVERTY = 832, BTN_SET_LOD = 833, BTN_SET_FX = 834,
    BTN_WORLD_SLOT_BASE = 840, BTN_WORLD_PLAY_BASE = 844, BTN_WORLD_NEW_BASE = 848,
    BTN_WORLD_DEL_BASE = 852, BTN_WORLDS_CLOSE = 856,
    BTN_SEED_DIGIT_BASE = 860, BTN_SEED_CLEAR = 870, BTN_SEED_RANDOM = 871, BTN_SEED_OK = 872, BTN_SEED_BACK = 873,
    BTN_ATLAS = 880, BTN_COMMANDS = 881, BTN_STATS = 882, BTN_SUB_CLOSE = 883,
};

enum TouchButtonId : int { TB_ATTACK = 1, TB_USE, TB_JUMP, TB_DESCEND, TB_INTERACT };

struct UIButton {
    int id = 0;
    UIRect r{};
    int style = 0;        // 0 = bouton, 1 = case d'inventaire, 2 = onglet, 3 = icône HUD, 4 = ligne de recette
    std::string label, sub;
    int icon = -1;
    int count = 0;
    bool enabled = true;
    bool selected = false;
    bool accent = false;
    uint32_t tint = 0xFFFFFFFFu;
};

struct TouchButton {
    int id = 0;
    float cx = 0, cy = 0, r = 28;
    int icon = ICON_HAND;
    std::string label;
    bool enabled = true;
    bool active = false;
    uint32_t color = 0;
};

struct TouchRole {
    int type = 0;      // 0 joystick, 1 regard, 2 bouton
    int button = 0;
    Vec2 anchor{0, 0};
    bool seen = false;
};

struct Toast {
    std::string text;
    uint32_t color = 0xFFFFFFFFu;
    float age = 0.0f;
};

#ifndef AETHERIA_GAME_VERSION
#define AETHERIA_GAME_VERSION "0.6.0"
#endif
constexpr const char* GAME_VERSION = AETHERIA_GAME_VERSION;
// Journée complète (jour + crépuscule + nuit) : 15 minutes, pour explorer sans être surpris.
constexpr float DAY_LENGTH = 900.0f;
constexpr int SAVE_SLOTS = 4;
constexpr float BASE_TOUCH_SENS = 0.0072f;
constexpr float BASE_MOUSE_SENS = 0.0026f;

class Game {
public:
    Game();
    ~Game();

    bool init(const std::string& saveDir, int fbW, int fbH);
    void shutdown();
    void resize(int fbW, int fbH);
    void frame(const InputFrame& in, float dt);       // met à jour puis dessine
    void onBackground();                              // sauvegarde + pause (cycle de vie Android)

    // --- actions / accès (utilisés par l'UI, le harnais et les tests) ---
    bool startNewGame(uint32_t seed);
    bool startNewGameInSlot(int slot, uint32_t seed);
    bool continueGame();                              // charge la sauvegarde puis lance le chargement
    bool continueSlot(int slot);
    bool saveGame();
    bool hasSave() const;
    bool quitRequested() const { return quitRequested_; }
    void clearQuitRequest() { quitRequested_ = false; }

    GameState state() const { return state_; }
    bool isLoadingDone() const { return state_ != GameState::Loading; }
    void skipLoadingForTest();                        // termine le chargement immédiatement (harnais)
    World& world() { return world_; }
    const World& world() const { return world_; }
    EntityManager& entityManager() { return entities_; }
    const EntityManager& entityManager() const { return entities_; }
    Inventory& inventory() { return inv_; }
    const Inventory& inventory() const { return inv_; }
    Tiers& tiers() { return tiers_; }
    const Tiers& tiers() const { return tiers_; }
    AudioEngine& audio() { return audio_; }
    Vec3 playerPos() const { return pos_; }
    Vec3 playerEye() const { return pos_ + Vec3{0, 1.62f, 0}; }
    float playerYaw() const { return yaw_; }
    float playerPitch() const { return pitch_; }
    float health() const { return health_; }
    float food() const { return food_; }
    float seve() const { return seve_; }
    float cold() const { return cold_; }
    float timeOfDay() const { return timeOfDay_; }
    float dayFactor() const { return dayFactor_; }
    uint32_t dayCount() const { return dayCount_; }
    bool creative() const { return creative_; }
    void setCreative(bool c);
    void setPlayerPos(const Vec3& p) { pos_ = p; vel_ = {}; }
    void setLook(float yaw, float pitch) { yaw_ = yaw; pitch_ = clampf(pitch, -1.55f, 1.55f); }
    void setTimeOfDay(float t) { timeOfDay_ = t - std::floor(t); updateDayFactor(); }
    void setHealth(float h) { health_ = clampf(h, 0, 100); }
    void setFood(float f) { food_ = clampf(f, 0, 100); }
    void setCold(float c) { cold_ = clampf(c, 0, 100); }
    void setSeve(float s) { seve_ = clampf(s, 0, 100); }
    void setRenderDistance(int r) { renderDist_ = std::clamp(r, 2, MAX_RENDER_DIST); saveSettings(); }
    // Hooks de test (harnais hôte) : le rendu peut être différé pour accélérer les simulations.
    void setRenderEnabledForTest(bool e) { renderEnabled_ = e; }
    void renderNowForTest() { render(); }
    void setTouchPreferred(bool t) { preferTouch_ = t; }
    int renderDistance() const { return renderDist_; }
    // --- paramètres persistants ---
    float fov() const { return fov_; }
    void setFov(float f) { fov_ = clampf(f, 55.0f, 95.0f); saveSettings(); }
    float touchSensitivity() const { return touchSens_; }
    void setTouchSensitivity(float s) { touchSens_ = clampf(s, 0.4f, 2.0f); saveSettings(); }
    float mouseSensitivity() const { return mouseSens_; }
    void setMouseSensitivity(float s) { mouseSens_ = clampf(s, 0.4f, 2.0f); saveSettings(); }
    int touchControlsMode() const { return touchMode_; } // 0 auto, 1 toujours, 2 masqué
    void setTouchControlsMode(int m);
    bool invertY() const { return invertY_; }
    void setInvertY(bool v) { invertY_ = v; saveSettings(); }
    bool horizonLod() const { return horizonLod_; }
    void setHorizonLod(bool v) { horizonLod_ = v; saveSettings(); }
    bool ambienceFx() const { return ambienceFx_; }
    void setAmbienceFx(bool v) { ambienceFx_ = v; saveSettings(); }
    // Statistiques de la session (menu Statistiques & harnais)
    uint32_t blocksMined() const { return blocksMined_; }
    uint32_t blocksPlaced() const { return blocksPlaced_; }
    uint32_t mobsDefeated() const { return mobsDefeated_; }
    uint32_t deaths() const { return deaths_; }
    uint32_t creaturesSpawned() const { return entities_.totalSpawned(); }
    float distanceWalked() const { return distanceWalked_; }
    float playTime() const { return playTime_; }
    void resetSettings();
    std::string settingsPath() const { return saveDir_ + "/aetheria_settings.cfg"; }
    // --- multi-mondes ---
    std::string slotSavePath(int slot) const;
    bool hasSlotSave(int slot) const;
    bool readSlotInfo(int slot, SaveData& out) const;
    bool deleteSlot(int slot);
    int currentSlot() const { return currentSlot_; }
    void selectSlot(int slot);
    int selectedWorldSlot() const { return selectedWorldSlot_; }
    uint32_t seedEditValue() const { return seedEditValue_; }
    int seedEditSlot() const { return seedEditSlot_; }
    int discoveredBiomeCount() const;
    void openSettings();
    void openWorlds();
    void openSeedEditor(int slot);
    void openSubScreen(GameState s); // Atlas, Commandes ou Statistiques
    int uiScaleInt() const { return int(uiScale_ + 0.5f); }
    int uiWidth() const { return int(uiW_); }
    int uiHeight() const { return int(uiH_); }
    const RaycastHit& currentHit() const { return hit_; }
    bool hasHit() const { return hit_.hit; }
    EchoAction echoAction() const { return echoAction_; }
    bool inDome() const { return inDome_; }
    bool inventoryOpen() const { return state_ == GameState::Inventory; }
    bool touchControlsVisible() const { return touchControlsVisible_; }
    int inventoryTab() const { return int(invTab_); }
    void openInventory(InvTab tab = InvTab::Bag);
    void closeInventory();
    void openPause();
    void resume();
    const std::string& lastMessage() const;
    std::string savePath() const { return savePath_; }
    int lastBreakBlock() const { return lastBreakBlock_; }
    // Boutons UI de la dernière image (tests d'interface)
    const std::vector<UIButton>& uiButtons() const { return uiButtons_; }
    const std::vector<TouchButton>& touchButtons() const { return touchButtons_; }
    bool findUiButton(int id, UIButton& out) const;
    // Fabrique une recette par index (test)
    bool craftByIndex(int recipeIndex);
    // Exécute une action d'interface directement (tests / rappel)
    void triggerUse();
    void triggerInteract();
    bool teleportViaElan();

private:
    // --- mise en page ---
    void updateLayout();
    void computeTouchButtons();
    void buildUiButtons();
    void addButton(int id, float x, float y, float w, float h, const std::string& label, int style = 0, int icon = -1, bool enabled = true, bool accent = false, const std::string& sub = "");
    void addSlot(int id, float x, float y, float size, int icon, int count, bool selected, bool enabled = true);
    const UIButton* hitUi(float lx, float ly) const;
    const TouchButton* hitTouch(float lx, float ly) const;

    // --- entrées ---
    void handleInput(const InputFrame& in, float dt);
    void handlePlayingInput(const InputFrame& in, float dt);
    void handleMenuInput(const InputFrame& in);
    void handleUiAction(int id);
    void handleTouchPress(float lx, float ly);
    void updateTouchRoles(const InputFrame& in);

    // --- logique ---
    void update(float dt);
    void updateLoading(float dt);
    void updatePlaying(float dt);
    void updatePlayer(float dt, float moveX, float moveY, bool jump, bool descend, bool sprint);
    void updateTime(float dt);
    void updateAim();
    void updateSurvival(float dt);
    void updateDropsAndPickups(float dt);
    void updateBlockBreaking(float dt, bool attackHeld);
    void doAttackOnce();
    void doBreakBlock(BlockPos p, uint8_t id, bool creativeBreak);
    void doPlace();
    void doEat();
    void addMessage(const std::string& text, uint32_t color = 0xFFFFFFFFu);
    void die(const char* cause);
    void respawn();
    void gameToTitleHelper();
    void enterPlayingFromLoading();
    void fillSaveData(SaveData& d) const;
    void applySaveData(const SaveData& d);
    void spawnInitialCreatures();
    void updateDayFactor();
    void updateTouchVisibility();
    void updateDiscovery(float dt);
    bool nearCraftTable() const;
    bool nearHeatSource() const;
    struct WorldSlotInfo {
        bool exists = false, readable = false;
        uint32_t seed = 0, dayCount = 1;
        float timeOfDay = 0.3f, health = 100.0f;
        size_t edits = 0;
    };
    void refreshWorldInfos();
    void loadSettings();
    void saveSettings() const;
    void commitSeedEditor();
    void seedEditorAppend(int digit);
    int findEntityInCrosshair(float maxDist) const;
    void damagePlayer(float dmg, const Vec3& source, const char* cause);
    void playSpatial(int sound, float vol, float pitch, const Vec3& pos);
    const char* phaseName() const;

    // --- rendu ---
    void render();
    void renderBackdropScene();
    void renderTitle();
    void renderLoading();
    void renderHud();
    void renderTouchControls();
    void renderPause();
    void renderInventory();
    void renderInvBag();
    void renderInvCraft();
    void renderInvEcho();
    void renderInvCreative();
    void renderDead();
    void renderSettings();
    void renderWorlds();
    void renderWorldSeed();
    void renderAtlas();
    void renderCommands();
    void renderStats();
    void drawButtons(int styleFilter);
    void drawButton(const UIButton& b);
    void drawPanel(float x, float y, float w, float h, uint32_t accent = 0xFFD9B36Au);
    void drawHotbar();
    // helpers de dessin en unités logiques
    void rect(float x, float y, float w, float h, uint32_t c) { renderer_.uiRect(x * uiScale_, y * uiScale_, w * uiScale_, h * uiScale_, c); }
    void frameRect(float x, float y, float w, float h, uint32_t fill, uint32_t border, float bw = 0) { renderer_.uiFrame(x * uiScale_, y * uiScale_, w * uiScale_, h * uiScale_, fill, border, bw * uiScale_); }
    void rectGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) { renderer_.uiRectGrad(x * uiScale_, y * uiScale_, w * uiScale_, h * uiScale_, top, bottom); }
    void icon(int ic, float x, float y, float size, uint32_t tint = 0xFFFFFFFFu) { renderer_.uiIcon(ic, x * uiScale_, y * uiScale_, size * uiScale_, tint); }
    void text(const std::string& s, float x, float y, float px, uint32_t color, int align = 0, float maxW = 0.0f) { renderer_.uiText(s, x * uiScale_, y * uiScale_, px * uiScale_, color, align, maxW * uiScale_); }
    float textW(const std::string& s, float px) const { return renderer_.uiTextWidth(s, px * uiScale_) / uiScale_; }
    void buildView(ViewState& v) const;

    // --- constantes & outils ---
    static uint32_t col(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24); }

    Renderer renderer_;
    AudioEngine audio_;
    AudioDevice* audioDev_ = nullptr;
    std::string saveDir_, savePath_;
    bool initialized_ = false;
    bool preferTouch_ = true;

    GameState state_ = GameState::Title;
    bool quitRequested_ = false;
    bool hasSave_ = false;
    int fbW_ = 1280, fbH_ = 720;
    float uiScale_ = 1.333f, uiW_ = 960.0f, uiH_ = 540.0f;

    // monde / joueur
    World world_{0};
    EntityManager entities_;
    Inventory inv_;
    Tiers tiers_;
    uint32_t pendingSeed_ = 1;
    bool pendingHasSave_ = false;
    SaveData pendingSave_{};
    int renderDist_ = 4;
    // Paramètres (persistés dans aetheria_settings.cfg)
    float fov_ = 68.0f;
    float touchSens_ = 1.0f;
    float mouseSens_ = 1.0f;
    int touchMode_ = 1; // 1 = toujours visibles (tactile), 0 = auto, 2 = masqués
    bool invertY_ = false;
    bool horizonLod_ = true;
    bool ambienceFx_ = true;
    int currentSlot_ = 1;
    int selectedWorldSlot_ = 1;
    int seedEditSlot_ = 1;
    std::string seedEditText_;
    uint32_t seedEditValue_ = 1;
    GameState settingsReturn_ = GameState::Title;
    GameState worldsReturn_ = GameState::Title;
    std::array<WorldSlotInfo, SAVE_SLOTS> worldInfos_{};
    // Découverte des biomes & chaleur des flammes
    uint32_t discoveredBiomes_ = 0;
    // Statistiques de session
    uint32_t blocksMined_ = 0, blocksPlaced_ = 0, mobsDefeated_ = 0, deaths_ = 0;
    float distanceWalked_ = 0.0f, playTime_ = 0.0f;
    int lastBiome_ = -1;
    float biomeCheckTimer_ = 0.0f;
    bool nearWarmth_ = false;
    float warmthCheckTimer_ = 0.0f;
    float warmthMsgCd_ = 0.0f;
    bool renderEnabled_ = true;
    float loadingTime_ = 0.0f;
    float loadingPct_ = 0.0f;

    Vec3 pos_{0, 50, 0}, vel_{0, 0, 0}, spawnPos_{0, 50, 0};
    float yaw_ = 0.0f, pitch_ = 0.0f;
    bool onGround_ = false, inWater_ = false, wasInWater_ = false;
    float health_ = 100, food_ = 100, seve_ = 45, cold_ = 0;
    float timeOfDay_ = 0.30f, dayFactor_ = 1.0f;
    uint32_t dayCount_ = 1;
    bool creative_ = false;
    float hurtFlash_ = 0.0f, healFlash_ = 0.0f;
    float stepDist_ = 0.0f;
    float handSwingT_ = 0.0f;
    float attackCd_ = 0.0f;
    float useCd_ = 0.0f;
    float interactCd_ = 0.0f;
    float elanCd_ = 0.0f;
    float freezeSndCd_ = 0.0f;
    float coldWarn_ = 0.0f;
    float autosaveTimer_ = 0.0f;
    float worldTime_ = 0.0f;
    float echoPulse_ = 0.0f;
    Vec3 echoPulsePos_{};
    int lastBreakBlock_ = 0;
    bool inDome_ = false;
    BlockPos domeBeacon_{};
    bool debugOverlay_ = false;
    float fpsSmooth_ = 60.0f;
    float frameTime_ = 0.016f;
    std::string deathCause_ = "Chute";
    std::string targetName_;

    // ciblage / écho
    RaycastHit hit_;
    bool hitEntityValid_ = false;
    int hitEntityIndex_ = -1;
    EchoAction echoAction_ = EchoAction::None;
    BlockPos echoBeacon_{}, echoTarget_{};
    bool breakHeld_ = false;
    BlockPos breakPos_{}, breakTarget_{};
    uint8_t breakBlockId_ = 0;
    float breakProgress_ = 0.0f;

    // UI
    InvTab invTab_ = InvTab::Bag;
    int invSelectedSlot_ = -1;
    int selectedRecipe_ = 0;
    int recipePage_ = 0;
    int craftMessageTimer_ = 0;
    std::string craftMessage_;
    int palettePage_ = 0;
    int paletteLast_ = -1;
    std::vector<UIButton> uiButtons_;
    std::vector<TouchButton> touchButtons_;
    std::unordered_map<int, TouchRole> touchRoles_;
    bool touchJoystickActive_ = false;
    Vec2 touchJoyAnchor_{86, 444}, touchJoyVec_{0, 0};
    float touchLookDX_ = 0, touchLookDY_ = 0;
    bool touchAttackHeld_ = false, touchUseHeld_ = false, touchJumpHeld_ = false, touchDescendHeld_ = false;
    bool touchUsePressedNow_ = false, touchInteractPressedNow_ = false, touchAttackPressedNow_ = false;
    bool touchUiConsumed_ = false;
    bool touchControlsVisible_ = true;
    bool hardwareSeen_ = false;
    float uiClock_ = 0.0f;
    float lastTouchTime_ = -100.0f;
    // état d'entrée de la trame (rempli par handlePlayingInput)
    float frameMoveX_ = 0, frameMoveY_ = 0;
    bool frameJump_ = false, frameDescend_ = false, frameSprint_ = false;
    bool frameAttackHeld_ = false, frameUseHeld_ = false;
    float mouseAccumX_ = 0, mouseAccumY_ = 0;
    uint32_t prevMouseButtons_ = 0;
    std::deque<Toast> toasts_;
    float saveFlash_ = 0.0f;
    std::string saveFlashMsg_;
    int echoGraphTimer_ = 0;
};

} // namespace aetheria
