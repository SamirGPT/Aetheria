#include "game.hpp"
#include "../audio/audio_device.hpp"
#include "../core/physics.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace aetheria {

static bool fileExists(const std::string& p) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

static const float kSwordDamage[4] = {2.0f, 4.6f, 6.8f, 10.0f};
static const float kArmorReduce[4] = {0.0f, 0.15f, 0.32f, 0.50f};

Game::Game() = default;

Game::~Game() {
    shutdown();
}

bool Game::init(const std::string& saveDir, int fbW, int fbH) {
    saveDir_ = saveDir;
    fbW_ = fbW; fbH_ = fbH;
    renderer_.resize(fbW_, fbH_);
    updateLayout();
    if (!renderer_.init()) return false;
    audio_.init(44100);
    audioDev_ = new AudioDevice();
    if (!audioDev_->start(&audio_)) {
        // Le son est optionnel : le jeu reste jouable en silence.
        delete audioDev_;
        audioDev_ = nullptr;
    }
    loadSettings();
    savePath_ = slotSavePath(currentSlot_);
    hasSave_ = fileExists(savePath_);
    state_ = GameState::Title;
    initialized_ = true;
    quitRequested_ = false;
    return true;
}

void Game::shutdown() {
    if (!initialized_) {
        if (audioDev_) { audioDev_->stop(); delete audioDev_; audioDev_ = nullptr; }
        return;
    }
    if (state_ == GameState::Playing || state_ == GameState::Paused || state_ == GameState::Inventory) {
        saveGame();
    }
    if (audioDev_) { audioDev_->stop(); delete audioDev_; audioDev_ = nullptr; }
    audio_.shutdown();
    renderer_.shutdown();
    initialized_ = false;
}

void Game::resize(int fbW, int fbH) {
    if (fbW <= 0 || fbH <= 0) return;
    fbW_ = fbW; fbH_ = fbH;
    renderer_.resize(fbW_, fbH_);
    updateLayout();
}

void Game::updateLayout() {
    uiScale_ = clampf(float(fbH_) / 540.0f, 0.5f, 4.0f);
    uiW_ = std::round(float(fbW_) / uiScale_);
    uiH_ = std::round(float(fbH_) / uiScale_);
}

bool Game::hasSave() const {
    return fileExists(savePath_);
}

// ---------------------------------------------------------------------------
// Paramètres persistants & multi-mondes
// ---------------------------------------------------------------------------
void Game::loadSettings() {
    fov_ = 68.0f; renderDist_ = 4; touchSens_ = 1.0f; mouseSens_ = 1.0f; touchMode_ = 1; currentSlot_ = 1;
    invertY_ = false; horizonLod_ = true; ambienceFx_ = true;
    FILE* f = std::fopen(settingsPath().c_str(), "rb");
    if (!f) return;
    char line[160];
    while (std::fgets(line, sizeof(line), f)) {
        char key[48], val[64];
        if (std::sscanf(line, "%47[^=]=%63s", key, val) != 2) continue;
        if (std::strcmp(key, "dist") == 0) renderDist_ = std::clamp(std::atoi(val), 2, MAX_RENDER_DIST);
        else if (std::strcmp(key, "touchmode") == 0) touchMode_ = std::clamp(std::atoi(val), 0, 2);
        else if (std::strcmp(key, "slot") == 0) currentSlot_ = std::clamp(std::atoi(val), 1, SAVE_SLOTS);
        else if (std::strcmp(key, "fov") == 0) fov_ = clampf(float(std::atof(val)), 55.0f, 95.0f);
        else if (std::strcmp(key, "touchsens") == 0) touchSens_ = clampf(float(std::atof(val)), 0.4f, 2.0f);
        else if (std::strcmp(key, "mousesens") == 0) mouseSens_ = clampf(float(std::atof(val)), 0.4f, 2.0f);
        else if (std::strcmp(key, "inverty") == 0) invertY_ = std::atoi(val) != 0;
        else if (std::strcmp(key, "horizonlod") == 0) horizonLod_ = std::atoi(val) != 0;
        else if (std::strcmp(key, "ambiencefx") == 0) ambienceFx_ = std::atoi(val) != 0;
    }
    std::fclose(f);
}

void Game::saveSettings() const {
    if (saveDir_.empty()) return;
    std::string tmp = settingsPath() + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "fov=%.2f\ndist=%d\ntouchsens=%.3f\nmousesens=%.3f\ntouchmode=%d\nslot=%d\ninverty=%d\nhorizonlod=%d\nambiencefx=%d\n",
                 fov_, renderDist_, touchSens_, mouseSens_, touchMode_, currentSlot_,
                 invertY_ ? 1 : 0, horizonLod_ ? 1 : 0, ambienceFx_ ? 1 : 0);
    std::fclose(f);
    std::rename(tmp.c_str(), settingsPath().c_str());
}

void Game::setTouchControlsMode(int m) {
    touchMode_ = std::clamp(m, 0, 2);
    saveSettings();
    updateTouchVisibility();
}

void Game::resetSettings() {
    fov_ = 68.0f; renderDist_ = 4; touchSens_ = 1.0f; mouseSens_ = 1.0f; touchMode_ = 1;
    invertY_ = false; horizonLod_ = true; ambienceFx_ = true;
    saveSettings();
    updateTouchVisibility();
}

std::string Game::slotSavePath(int slot) const {
    if (slot <= 1) return saveDir_ + "/aetheria_save.bin";
    return saveDir_ + "/aetheria_save_" + std::to_string(slot) + ".bin";
}

bool Game::hasSlotSave(int slot) const {
    if (slot < 1 || slot > SAVE_SLOTS) return false;
    return fileExists(slotSavePath(slot));
}

bool Game::readSlotInfo(int slot, SaveData& out) const {
    if (slot < 1 || slot > SAVE_SLOTS) return false;
    std::string err;
    return readSaveFile(slotSavePath(slot), out, &err);
}

void Game::refreshWorldInfos() {
    for (int i = 0; i < SAVE_SLOTS; ++i) {
        WorldSlotInfo& info = worldInfos_[i];
        info = WorldSlotInfo{};
        std::string p = slotSavePath(i + 1);
        FILE* f = std::fopen(p.c_str(), "rb");
        if (!f) continue;
        std::fclose(f);
        info.exists = true;
        SaveData d;
        if (readSaveFile(p, d, nullptr)) {
            info.readable = true;
            info.seed = d.seed; info.dayCount = d.dayCount; info.timeOfDay = d.timeOfDay;
            info.health = d.health; info.edits = d.edits.size();
        }
    }
}

bool Game::deleteSlot(int slot) {
    if (slot < 1 || slot > SAVE_SLOTS) return false;
    std::string p = slotSavePath(slot);
    bool existed = fileExists(p);
    std::remove(p.c_str());
    if (slot == currentSlot_) hasSave_ = fileExists(savePath_);
    if (existed) refreshWorldInfos();
    return existed;
}

void Game::selectSlot(int slot) {
    currentSlot_ = std::clamp(slot, 1, SAVE_SLOTS);
    savePath_ = slotSavePath(currentSlot_);
    hasSave_ = fileExists(savePath_);
    saveSettings();
}

void Game::openSettings() {
    if (state_ == GameState::Settings) return;
    settingsReturn_ = state_;
    state_ = GameState::Settings;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.6f);
}

void Game::openWorlds() {
    if (state_ != GameState::Title) return;
    worldsReturn_ = state_;
    selectedWorldSlot_ = currentSlot_;
    refreshWorldInfos();
    state_ = GameState::Worlds;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.6f);
}

void Game::openSeedEditor(int slot) {
    seedEditSlot_ = std::clamp(slot, 1, SAVE_SLOTS);
    uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff);
    seed = uint32_t(hash32(seed ^ 0x9E3779B9u) & 0x7fffffffu);
    if (seed == 0) seed = 1;
    seedEditValue_ = seed;
    seedEditText_ = std::to_string(seedEditValue_);
    state_ = GameState::WorldSeed;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.6f);
}

void Game::openSubScreen(GameState s) {
    if (s != GameState::Atlas && s != GameState::Commands && s != GameState::Stats) return;
    settingsReturn_ = state_;
    state_ = s;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.6f);
}

void Game::seedEditorAppend(int digit) {
    if (digit < 0 || digit > 9) return;
    uint64_t val = uint64_t(seedEditValue_) * 10ull + uint64_t(digit);
    if (val > 0xFFFFFFFFull) return;
    if (seedEditValue_ == 0 && digit == 0) { seedEditText_.clear(); seedEditValue_ = 0; return; }
    seedEditValue_ = uint32_t(val);
    seedEditText_ = std::to_string(seedEditValue_);
}

void Game::commitSeedEditor() {
    uint32_t seed = seedEditValue_;
    if (seed == 0) {
        seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff);
        seed = uint32_t(hash32(seed ^ 0xA53C9E1u) & 0x7fffffffu);
        if (seed == 0) seed = 1;
    }
    int slot = seedEditSlot_;
    audio_.play(SND_UI, 0.7f);
    startNewGameInSlot(slot, seed);
}

int Game::discoveredBiomeCount() const {
    int n = 0;
    for (int i = 0; i < int(Biome::Count); ++i) if (discoveredBiomes_ & (1u << i)) ++n;
    return n;
}

void Game::updateDayFactor() {
    float sunH = std::sin((timeOfDay_ - 0.25f) * 2.0f * PI);
    dayFactor_ = smoothstepf(-0.12f, 0.16f, sunH);
}

void Game::onBackground() {
    if (state_ == GameState::Playing) {
        saveGame();
        state_ = GameState::Paused;
        touchRoles_.clear();
    } else if (state_ == GameState::Inventory || (state_ == GameState::Settings && settingsReturn_ == GameState::Paused)) {
        saveGame();
    }
}

// ---------------------------------------------------------------------------
// Cycle de partie
// ---------------------------------------------------------------------------
bool Game::startNewGame(uint32_t seed) {
    return startNewGameInSlot(currentSlot_, seed);
}

bool Game::startNewGameInSlot(int slot, uint32_t seed) {
    if (!initialized_) return false;
    if (slot < 1 || slot > SAVE_SLOTS) slot = 1;
    // Une nouvelle partie dans un emplacement remplace l'ancien monde qui y dormait.
    if (slot == currentSlot_) {
        std::remove(savePath_.c_str());
        hasSave_ = false;
    } else {
        selectSlot(slot);
        std::remove(savePath_.c_str());
        hasSave_ = false;
    }
    saveSettings();
    pendingSeed_ = seed ? seed : 1;
    pendingHasSave_ = false;
    world_.reset(pendingSeed_);
    entities_.reset();
    inv_.clear();
    tiers_ = {};
    creative_ = false;
    inv_.add(ITEM_BEACON, 2);
    inv_.add(ITEM_BERRY, 3);
    inv_.add(ITEM_TORCH, 4);
    inv_.add(ITEM_PLANKS, 8);
    inv_.selected = 0;
    pos_ = world_.findSpawn();
    spawnPos_ = pos_;
    vel_ = {};
    yaw_ = 0.0f; pitch_ = 0.0f;
    health_ = 100; food_ = 100; seve_ = 45; cold_ = 0;
    timeOfDay_ = 0.30f; dayCount_ = 1;
    updateDayFactor();
    hurtFlash_ = healFlash_ = 0; handSwingT_ = 0; attackCd_ = useCd_ = interactCd_ = elanCd_ = 0;
    breakHeld_ = false; breakProgress_ = 0; coldWarn_ = 0; autosaveTimer_ = 0;
    echoPulse_ = 0; worldTime_ = 8.0f; toasts_.clear(); uiButtons_.clear(); touchButtons_.clear(); touchRoles_.clear();
    invTab_ = InvTab::Bag; invSelectedSlot_ = -1; selectedRecipe_ = 0; recipePage_ = 0; craftMessage_.clear();
    echoAction_ = EchoAction::None; inDome_ = false; hit_ = {}; lastBreakBlock_ = 0;
    discoveredBiomes_ = 0; lastBiome_ = -1; biomeCheckTimer_ = 0.0f;
    nearWarmth_ = false; warmthCheckTimer_ = 0.0f; warmthMsgCd_ = 0.0f;
    loadingTime_ = 0.0f; loadingPct_ = 0.0f;
    blocksMined_ = blocksPlaced_ = mobsDefeated_ = deaths_ = 0;
    distanceWalked_ = 0.0f; playTime_ = 0.0f;
    state_ = GameState::Loading;
    return true;
}

void Game::fillSaveData(SaveData& d) const {
    d = SaveData{};
    d.seed = world_.seed();
    d.timeOfDay = timeOfDay_; d.dayCount = dayCount_;
    d.playerPos = pos_; d.yaw = yaw_; d.pitch = pitch_;
    d.health = health_; d.food = food_; d.seve = seve_; d.cold = cold_;
    d.spawnPos = spawnPos_;
    d.creative = creative_;
    d.tiers = tiers_;
    d.selected = uint8_t(inv_.selected);
    d.slots = inv_.slots;
    d.edits = world_.exportEdits();
    for (const auto& [key, b] : world_.beacons()) {
        SavedBeacon sb; sb.pos = b.pos;
        for (uint64_t lk : b.links) sb.links.push_back({unpackX(lk), unpackY(lk), unpackZ(lk)});
        d.beacons.push_back(std::move(sb));
    }
}

void Game::applySaveData(const SaveData& d) {
    pos_ = d.playerPos; spawnPos_ = d.spawnPos;
    yaw_ = d.yaw; pitch_ = clampf(d.pitch, -1.55f, 1.55f);
    health_ = clampf(d.health, 1.0f, 100.0f); food_ = clampf(d.food, 0, 100);
    seve_ = clampf(d.seve, 0, 100); cold_ = clampf(d.cold, 0, 100);
    timeOfDay_ = d.timeOfDay - std::floor(d.timeOfDay); dayCount_ = std::max(1u, d.dayCount);
    creative_ = d.creative; tiers_ = d.tiers;
    inv_.slots = d.slots; inv_.selected = d.selected < Inventory::HOTBAR ? d.selected : 0;
    vel_ = {};
    updateDayFactor();
}

bool Game::continueGame() {
    return continueSlot(currentSlot_);
}

bool Game::continueSlot(int slot) {
    if (!initialized_) return false;
    if (slot < 1 || slot > SAVE_SLOTS) return false;
    if (slot != currentSlot_) selectSlot(slot);
    SaveData d; std::string err;
    if (!readSaveFile(savePath_, d, &err)) {
        addMessage("Lecture impossible : " + err, 0xFF6A6AFFu);
        return false;
    }
    pendingSave_ = d;
    pendingHasSave_ = true;
    pendingSeed_ = d.seed;
    world_.reset(pendingSeed_);
    world_.importEdits(d.edits);
    for (const auto& b : d.beacons) world_.importBeacon(b.pos, b.links);
    applySaveData(d);
    entities_.reset();
    hurtFlash_ = healFlash_ = 0; handSwingT_ = 0; attackCd_ = useCd_ = interactCd_ = elanCd_ = 0;
    breakHeld_ = false; breakProgress_ = 0; coldWarn_ = 0; autosaveTimer_ = 0;
    echoPulse_ = 0; worldTime_ = 0; toasts_.clear(); uiButtons_.clear(); touchButtons_.clear(); touchRoles_.clear();
    invTab_ = InvTab::Bag; invSelectedSlot_ = -1; selectedRecipe_ = 0; recipePage_ = 0; craftMessage_.clear();
    echoAction_ = EchoAction::None; inDome_ = false; hit_ = {};
    discoveredBiomes_ = 0; lastBiome_ = -1; biomeCheckTimer_ = 0.0f;
    nearWarmth_ = false; warmthCheckTimer_ = 0.0f; warmthMsgCd_ = 0.0f;
    blocksMined_ = blocksPlaced_ = mobsDefeated_ = deaths_ = 0;
    distanceWalked_ = 0.0f; playTime_ = 0.0f;
    loadingTime_ = 0.0f; loadingPct_ = 0.0f;
    state_ = GameState::Loading;
    return true;
}

bool Game::saveGame() {
    bool active = state_ == GameState::Playing || state_ == GameState::Paused || state_ == GameState::Inventory ||
                  (state_ == GameState::Settings && settingsReturn_ == GameState::Paused);
    if (!active) return false;
    SaveData d; fillSaveData(d);
    std::string err;
    if (!writeSaveFile(savePath_, d, &err)) {
        addMessage("Échec de sauvegarde : " + err, 0xFF6A6AFFu);
        return false;
    }
    hasSave_ = true;
    saveFlash_ = 2.2f; saveFlashMsg_ = "Partie sauvegardée";
    return true;
}

void Game::enterPlayingFromLoading() {
    // Si la position sauvegardée est bloquée, remonter doucement.
    for (int k = 0; k < 6 && boxCollides(world_, pos_, 0.3f, 1.8f); ++k) pos_.y += 1.0f;
    if (pos_.y < 1.0f) { pos_ = world_.findSpawn(); spawnPos_ = pos_; }
    state_ = GameState::Playing;
    autosaveTimer_ = 0;
    attackCd_ = useCd_ = interactCd_ = elanCd_ = 0;
    touchRoles_.clear();
    updateTouchVisibility();
    // Le biome d'apparition est connu d'office (sans message ni bonus).
    lastBiome_ = int(world_.biomeAt(int(std::floor(pos_.x)), int(std::floor(pos_.z))));
    discoveredBiomes_ = (lastBiome_ >= 0 && lastBiome_ < int(Biome::Count)) ? (1u << lastBiome_) : 0;
    biomeCheckTimer_ = 0.0f;
    nearWarmth_ = false; warmthCheckTimer_ = 0.0f; warmthMsgCd_ = 0.0f;
    updateAim();
    if (pendingHasSave_) {
        addMessage("Partie restaurée — bon retour en Aetheria.");
    } else {
        spawnInitialCreatures();
        addMessage("Bienvenue en Aetheria. Récoltez, fabriquez, survivez à la Nuit Lunaire.");
        addMessage("Tissez deux Balises d'Écho (bouton Tisser / E) pour former un dôme protecteur.", 0xFFE8C878u);
    }
    pendingHasSave_ = false;
}

void Game::skipLoadingForTest() {
    if (state_ != GameState::Loading) return;
    int cx = floorDiv(int(std::floor(pos_.x)), CHUNK_W), cz = floorDiv(int(std::floor(pos_.z)), CHUNK_W);
    for (int i = 0; i < 600 && !world_.spawnChunkReady(cx, cz); ++i) {
        world_.update(cx, cz, renderDist_, 60.0f);
        loadingPct_ = world_.loadingProgress();
    }
    loadingPct_ = 1.0f;
    enterPlayingFromLoading();
}

void Game::updateLoading(float dt) {
    loadingTime_ += dt;
    int cx = floorDiv(int(std::floor(pos_.x)), CHUNK_W), cz = floorDiv(int(std::floor(pos_.z)), CHUNK_W);
    world_.update(cx, cz, renderDist_, 18.0f);
    loadingPct_ = world_.loadingProgress();
    if (world_.spawnChunkReady(cx, cz) && loadingTime_ > 0.15f) {
        loadingPct_ = 1.0f;
        enterPlayingFromLoading();
    }
}

// ---------------------------------------------------------------------------
// Messages, mort, résurrection
// ---------------------------------------------------------------------------
void Game::addMessage(const std::string& s, uint32_t color) {
    if (s.empty()) return;
    for (auto& t : toasts_) if (t.text == s && t.age < 1.2f) return;
    toasts_.push_back({s, color, 0.0f});
    while (toasts_.size() > 5) toasts_.pop_front();
}

const std::string& Game::lastMessage() const {
    static const std::string empty;
    return toasts_.empty() ? empty : toasts_.back().text;
}

void Game::die(const char* cause) {
    if (state_ != GameState::Playing) return;
    health_ = 0;
    ++deaths_;
    deathCause_ = cause ? cause : "Cause inconnue";
    state_ = GameState::Dead;
    breakHeld_ = false; breakProgress_ = 0;
    vel_ = {};
    frameAttackHeld_ = false; frameUseHeld_ = false;
    touchRoles_.clear();
    audio_.play(SND_HURT, 0.9f, 0.7f);
}

void Game::respawn() {
    if (state_ != GameState::Dead) return;
    pos_ = spawnPos_;
    if (!world_.isBlockLoaded(int(std::floor(pos_.x)), int(std::floor(pos_.z)))) {
        pos_ = world_.findSpawn();
        spawnPos_ = pos_;
    }
    for (int k = 0; k < 8 && boxCollides(world_, pos_, 0.3f, 1.8f); ++k) pos_.y += 1.0f;
    vel_ = {};
    health_ = 60; food_ = 45; seve_ = 25; cold_ = 0; coldWarn_ = 0;
    hurtFlash_ = healFlash_ = 0; handSwingT_ = 0;
    state_ = GameState::Playing;
    addMessage("Vous reprenez connaissance près du point d'apparition.");
}

void Game::setCreative(bool c) {
    if (creative_ == c) return;
    creative_ = c;
    if (c) {
        cold_ = 0; coldWarn_ = 0;
        addMessage("Mode créatif activé : vol libre, casse instantanée, artisanat gratuit.", 0xFF9AE8F0u);
    } else {
        addMessage("Mode créatif désactivé : la survie reprend ses droits.", 0xFFFFFFFFu);
    }
}

void Game::openPause() {
    if (state_ != GameState::Playing) return;
    saveGame();
    state_ = GameState::Paused;
    touchRoles_.clear();
    frameAttackHeld_ = frameUseHeld_ = false;
    audio_.play(SND_UI, 0.6f);
}

void Game::resume() {
    if (state_ != GameState::Paused) return;
    state_ = GameState::Playing;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.6f);
}

void Game::openInventory(InvTab tab) {
    if (state_ != GameState::Playing) return;
    if (tab == InvTab::Creative && !creative_) tab = InvTab::Bag;
    invTab_ = tab;
    invSelectedSlot_ = -1;
    craftMessage_.clear();
    if (tab == InvTab::Craft) {
        // Sélectionner la première recette visible de la page 1
        const Recipe* rs = recipes();
        for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) { selectedRecipe_ = i; break; }
        recipePage_ = 0;
    }
    state_ = GameState::Inventory;
    touchRoles_.clear();
    frameAttackHeld_ = frameUseHeld_ = false;
    audio_.play(SND_UI, 0.6f);
}

void Game::closeInventory() {
    if (state_ != GameState::Inventory) return;
    state_ = GameState::Playing;
    invSelectedSlot_ = -1;
    touchRoles_.clear();
    audio_.play(SND_UI, 0.5f);
}

bool Game::nearCraftTable() const {
    int px = int(std::floor(pos_.x)), py = int(std::floor(pos_.y)), pz = int(std::floor(pos_.z));
    for (int dy = -3; dy <= 3; ++dy) for (int dz = -5; dz <= 5; ++dz) for (int dx = -5; dx <= 5; ++dx) {
        if (world_.getBlock(px + dx, py + dy, pz + dz) == BLOCK_CRAFT_TABLE) return true;
    }
    return false;
}

bool Game::nearHeatSource() const {
    // Torches, lampes de Sève et poches de braise rayonnent une chaleur vivifiante.
    int px = int(std::floor(pos_.x)), py = int(std::floor(pos_.y)), pz = int(std::floor(pos_.z));
    for (int dy = -2; dy <= 2; ++dy) for (int dz = -4; dz <= 4; ++dz) for (int dx = -4; dx <= 4; ++dx) {
        if (dx * dx + dz * dz > 20) continue;
        uint8_t b = world_.getBlock(px + dx, py + dy, pz + dz);
        if (b == BLOCK_TORCH || b == BLOCK_LAMP || b == BLOCK_EMBER) return true;
    }
    return false;
}

void Game::updateTouchVisibility() {
    if (touchMode_ == 1) touchControlsVisible_ = true;
    else if (touchMode_ == 2) touchControlsVisible_ = false;
    else touchControlsVisible_ = (preferTouch_ && !hardwareSeen_) || (uiClock_ - lastTouchTime_ < 8.0f);
}

void Game::updateDiscovery(float dt) {
    biomeCheckTimer_ -= dt;
    if (biomeCheckTimer_ > 0.0f) return;
    biomeCheckTimer_ = 0.6f;
    int b = int(world_.biomeAt(int(std::floor(pos_.x)), int(std::floor(pos_.z))));
    if (b < 0 || b >= int(Biome::Count)) return;
    if (b != lastBiome_) {
        bool isNew = (discoveredBiomes_ & (1u << b)) == 0;
        lastBiome_ = b;
        if (isNew && discoveredBiomes_ != 0) {
            discoveredBiomes_ |= (1u << b);
            addMessage(std::string("Nouveau biome exploré : ") + biomeName(Biome(b)) + " (" + std::to_string(discoveredBiomeCount()) + "/" + std::to_string(int(Biome::Count)) + ")", 0xFF9AE8F0u);
            audio_.play(SND_CRAFT, 0.35f, 1.15f);
        } else {
            discoveredBiomes_ |= (1u << b);
        }
    }
}

bool Game::craftByIndex(int idx) {
    if (idx < 0 || idx >= recipeCount()) return false;
    const Recipe& r = recipes()[idx];
    bool nearTable = nearCraftTable();
    if (craftRecipe(r, inv_, tiers_, nearTable || creative_, creative_)) {
        craftMessage_ = std::string("Fabriqué : ") + r.name;
        craftMessageTimer_ = 3;
        audio_.play(SND_CRAFT, 0.8f);
        invSelectedSlot_ = -1;
        return true;
    }
    if (!recipeVisible(r, tiers_)) craftMessage_ = "Équipement déjà au niveau supérieur.";
    else if (r.needsTable && !nearTable) craftMessage_ = "Établi d'Écho requis à proximité (4 blocs).";
    else craftMessage_ = "Ingrédients insuffisants.";
    craftMessageTimer_ = 3;
    audio_.play(SND_DENY, 0.6f);
    return false;
}

// ---------------------------------------------------------------------------
// Ciblage, attaque, casse, pose, interaction
// ---------------------------------------------------------------------------
int Game::findEntityInCrosshair(float maxDist) const {
    Vec3 eye = playerEye(), dir = CameraView{eye, yaw_, pitch_}.forward();
    float bestT = maxDist; int best = -1;
    for (size_t i = 0; i < entities_.entities().size(); ++i) {
        const Entity& e = entities_.entities()[i];
        if (e.type == CR_DROP) continue;
        float hh = entityHeight(e.type), hw = entityHalfWidth(e.type);
        Vec3 c = e.pos + Vec3{0, hh * 0.55f, 0};
        float t = dot(c - eye, dir);
        if (t < 0.15f || t > bestT) continue;
        Vec3 closest = eye + dir * t;
        float d = length(closest - c);
        float rad = hw + 0.42f;
        if (d < rad) {
            // occlusion par un bloc proche
            if (hit_.hit && hit_.dist < t - 0.35f) continue;
            bestT = t; best = int(i);
        }
    }
    return best;
}

void Game::updateAim() {
    Vec3 eye = playerEye();
    Vec3 dir = CameraView{eye, yaw_, pitch_}.forward();
    hit_ = world_.raycast(eye, dir, 5.5f);
    hitEntityIndex_ = findEntityInCrosshair(4.8f);
    hitEntityValid_ = hitEntityIndex_ >= 0;
    echoAction_ = world_.echoActionNear(pos_, &echoBeacon_, &echoTarget_);
    inDome_ = world_.isInDome(pos_ + Vec3{0, 0.9f, 0}, 8.0f, &domeBeacon_);
}

void Game::doAttackOnce() {
    if (attackCd_ > 0.0f) return;
    updateAim();
    if (hitEntityValid_ && hitEntityIndex_ >= 0) {
        int tier = std::clamp<int>(tiers_.sword, 0, 3);
        Vec3 dir = CameraView{playerEye(), yaw_, pitch_}.forward();
        uint8_t etype = entities_.entities()[hitEntityIndex_].type;
        if (entities_.hitEntity(hitEntityIndex_, kSwordDamage[tier], dir, pos_)) {
            if (hitEntityIndex_ < int(entities_.entities().size()) && entities_.entities()[hitEntityIndex_].health <= 0.0f) ++mobsDefeated_;
            audio_.play(SND_SWING, 0.7f, 0.95f + 0.1f * float(tier));
            audio_.play(SND_MOB_HURT, 0.6f, etype == CR_RODEUR ? 0.7f : 1.15f);
            handSwingT_ = 0.01f;
            attackCd_ = 0.42f;
            if (etype == CR_TROTTER || etype == CR_LIEVRE || etype == CR_CERF) audio_.play(SND_MOB_TROTTER, 0.55f, etype == CR_CERF ? 0.8f : 1.3f);
            if (etype == CR_LUMIBICHE) audio_.play(SND_MOB_LUMI, 0.4f, 1.2f);
        }
    }
}

void Game::doBreakBlock(BlockPos p, uint8_t id, bool creativeBreak) {
    if (id == BLOCK_AIR) return;
    const BlockDef& d = blockDef(id);
    auto dropFor = [&](const Vec3& at, uint8_t bid) {
        if (creativeBreak) return;
        const BlockDef& bd = blockDef(bid);
        if (bd.dropItem == 0 || bd.dropMin == 0) return;
        uint32_t r = (hash32(uint32_t(p.x * 73856093) ^ uint32_t(p.y * 19349663) ^ uint32_t(p.z * 83492791) ^ uint32_t(worldTime_ * 100.0f))) % 100u;
        if (int(r) >= int(bd.dropChance)) return;
        int span = std::max(1, int(bd.dropMax) - int(bd.dropMin) + 1);
        int cnt = int(bd.dropMin) + int((r / 7u) % uint32_t(span));
        Vec3 v{(float((r >> 3) & 15) / 15.0f - 0.5f) * 2.0f, 2.2f + float((r >> 7) & 7) * 0.15f, (float((r >> 11) & 15) / 15.0f - 0.5f) * 2.0f};
        entities_.spawnDrop(bd.dropItem, uint16_t(cnt), at, v);
    };
    Vec3 center{p.x + 0.5f, p.y + 0.4f, p.z + 0.5f};
    dropFor(center, id);
    if (world_.setBlock(p.x, p.y, p.z, BLOCK_AIR, true)) {
        lastBreakBlock_ = id;
        ++blocksMined_;
        // Les plantes posées au-dessus tombent avec leur support
        uint8_t above = world_.getBlock(p.x, p.y + 1, p.z);
        if (above != BLOCK_AIR && blockDef(above).plant) {
            dropFor({p.x + 0.5f, p.y + 1.3f, p.z + 0.5f}, above);
            world_.setBlock(p.x, p.y + 1, p.z, BLOCK_AIR, true);
        }
        if (id == BLOCK_BEACON) addMessage("Balise d'Écho retirée : ses liens sont rompus.", 0xFFE0A060u);
    }
    (void)d;
    audio_.play(SND_BREAK, 0.8f, 0.9f + 0.2f * float(hash32(uint32_t(p.x * 31 + p.y * 17 + p.z)) & 255) / 255.0f);
    handSwingT_ = 0.01f;
}

void Game::updateBlockBreaking(float dt, bool attackHeld) {
    if (!attackHeld || (hitEntityValid_ && hit_.hit && hitEntityIndex_ >= 0)) {
        breakHeld_ = false; breakProgress_ = 0; breakTarget_ = {}; breakBlockId_ = 0; breakPos_ = {};
        return;
    }
    if (!hit_.hit) { breakHeld_ = false; breakProgress_ = 0; breakBlockId_ = 0; return; }
    uint8_t id = world_.getBlock(hit_.block.x, hit_.block.y, hit_.block.z);
    if (id == BLOCK_AIR || !blockTargetable(id)) { breakHeld_ = false; breakProgress_ = 0; return; }
    if (creative_) {
        if (attackCd_ <= 0.0f) {
            doBreakBlock(hit_.block, id, true);
            breakProgress_ = 0; breakHeld_ = false;
            attackCd_ = 0.16f;
        }
        return;
    }
    float total = blockBreakTime(id, tiers_.pick);
    if (total > 1e8f) {
        if (!breakHeld_ || breakPos_ != hit_.block) {
            breakHeld_ = true; breakPos_ = hit_.block; breakBlockId_ = id; breakProgress_ = 0;
            addMessage("Ce bloc est indestructible.", 0xFFE0A060u);
        }
        return;
    }
    if (!breakHeld_ || breakPos_ != hit_.block || breakBlockId_ != id) {
        breakHeld_ = true; breakPos_ = hit_.block; breakBlockId_ = id; breakProgress_ = 0; breakTarget_ = hit_.block;
        handSwingT_ = 0.01f;
    }
    breakProgress_ += dt;
    if (breakProgress_ >= total) {
        doBreakBlock(hit_.block, id, false);
        breakHeld_ = false; breakProgress_ = 0; breakBlockId_ = 0; breakTarget_ = {};
        attackCd_ = std::max(attackCd_, 0.12f);
    }
}

void Game::triggerUse() {
    if (state_ != GameState::Playing) return;
    if (useCd_ > 0.0f) return;
    updateAim();
    const ItemStack& held = inv_.held();
    if (held.empty()) {
        // Mains nues : interagir avec une balise si elle est à portée
        if (echoAction_ == EchoAction::WeaveReady || echoAction_ == EchoAction::SurgeReady) triggerInteract();
        return;
    }
    const ItemDef& def = itemDef(held.id);
    if (def.placeBlock != 0) {
        doPlace();
    } else if (def.food > 0 || def.seve > 0) {
        doEat();
    }
}

void Game::doPlace() {
    if (!hit_.hit) return;
    const ItemStack& held = inv_.held();
    if (held.empty()) return;
    const ItemDef& def = itemDef(held.id);
    if (def.placeBlock == 0) return;
    int tx = hit_.block.x + hit_.nx, ty = hit_.block.y + hit_.ny, tz = hit_.block.z + hit_.nz;
    if (hit_.nx == 0 && hit_.ny == 0 && hit_.nz == 0) return;
    if (ty < 1 || ty >= WORLD_H) return;
    uint8_t existing = world_.getBlock(tx, ty, tz);
    if (existing != BLOCK_AIR && !blockDef(existing).liquid && !blockDef(existing).plant) {
        addMessage("Cet emplacement est occupé.", 0xFFE0A060u);
        audio_.play(SND_DENY, 0.4f);
        useCd_ = 0.25f;
        return;
    }
    uint8_t placeBlock = def.placeBlock;
    if (blockDef(placeBlock).solid && boxOverlapsBlock(pos_, 0.3f, 1.8f, tx, ty, tz)) {
        addMessage("Vous ne pouvez pas poser un bloc sur vous-même.", 0xFFE0A060u);
        audio_.play(SND_DENY, 0.4f);
        useCd_ = 0.25f;
        return;
    }
    if (!world_.setBlock(tx, ty, tz, placeBlock, true)) return;
    ++blocksPlaced_;
    if (!creative_) inv_.consumeSelected(1);
    audio_.play(SND_PLACE, 0.75f, 0.9f + 0.2f * float(hash32(uint32_t(tx * 17 + ty * 31 + tz)) & 255) / 255.0f);
    handSwingT_ = 0.01f;
    useCd_ = 0.22f;
    if (placeBlock == BLOCK_BEACON) {
        addMessage("Balise d'Écho posée. Approchez-vous (6 blocs) puis utilisez Tisser (E / bouton Tisser).", 0xFF9AE8F0u);
    }
    updateAim();
}

void Game::doEat() {
    const ItemStack& held = inv_.held();
    if (held.empty()) return;
    const ItemDef& def = itemDef(held.id);
    if (def.food == 0 && def.seve == 0) return;
    if (food_ >= 100.0f && seve_ >= 100.0f) {
        addMessage("Vous n'avez plus faim ni soif de Sève.", 0xFFC8D0D8u);
        audio_.play(SND_DENY, 0.4f);
        useCd_ = 0.3f;
        return;
    }
    if (!creative_) inv_.consumeSelected(1);
    food_ = clampf(food_ + float(def.food), 0, 100);
    seve_ = clampf(seve_ + float(def.seve), 0, 100);
    audio_.play(SND_EAT, 0.7f, 1.0f);
    healFlash_ = std::max(healFlash_, 0.45f);
    addMessage(std::string("Consommé : ") + def.name + " (+" + std::to_string(int(def.food)) + " faim" + (def.seve ? ", +" + std::to_string(int(def.seve)) + " Sève" : "") + ").", 0xFFB8E890u);
    useCd_ = 0.45f;
    updateAim();
}

void Game::triggerInteract() {
    if (state_ != GameState::Playing) return;
    updateAim();
    if (echoAction_ == EchoAction::WeaveReady) {
        BlockPos a, b;
        WeaveResult r = world_.tryWeave(pos_, a, b);
        if (r == WeaveResult::Linked) {
            audio_.play(SND_WEAVE, 0.95f, 1.0f);
            echoPulse_ = 1.0f; echoPulsePos_ = {b.x + 0.5f, b.y + 0.6f, b.z + 0.5f};
            healFlash_ = std::max(healFlash_, 0.5f);
            addMessage("Tissage d'Écho réussi ! Les balises liées déploient un dôme protecteur (rayon 8).", 0xFF9AE8F0u);
            addMessage("Utilisez Élan près d'une balise liée pour voyager dans le réseau (15 Sève).", 0xFFE8C878u);
        } else if (r == WeaveResult::TooFar) {
            addMessage("Aucune balise libre à moins de 28 blocs. Posez-en une seconde plus près.", 0xFFE0A060u);
            audio_.play(SND_DENY, 0.5f);
        } else if (r == WeaveResult::NoTarget) {
            addMessage("Cette balise a déjà deux liens : le réseau est saturé ici.", 0xFFE0A060u);
            audio_.play(SND_DENY, 0.5f);
        } else {
            addMessage("Aucune balise d'Écho à portée (6 blocs).", 0xFFC8D0D8u);
            audio_.play(SND_DENY, 0.4f);
        }
        interactCd_ = 0.35f;
        updateAim();
        return;
    }
    if (echoAction_ == EchoAction::SurgeReady) {
        teleportViaElan();
        interactCd_ = 0.5f;
        return;
    }
    if (echoAction_ == EchoAction::WeaveTooFar) {
        addMessage("Balise isolée : posez une autre Balise d'Écho à moins de 28 blocs pour la tisser.", 0xFFE0A060u);
        audio_.play(SND_DENY, 0.4f);
        interactCd_ = 0.4f;
        return;
    }
    // Établi à portée de regard : ouvrir l'artisanat
    if (hit_.hit && hit_.blockId == BLOCK_CRAFT_TABLE) {
        openInventory(InvTab::Craft);
        return;
    }
    if (interactCd_ <= 0.0f) {
        audio_.play(SND_DENY, 0.35f);
        addMessage("Rien à tisser ici : approchez-vous d'une Balise d'Écho (6 blocs).", 0xFFC8D0D8u);
    }
    interactCd_ = 0.4f;
}

bool Game::teleportViaElan() {
    if (state_ != GameState::Playing) return false;
    updateAim();
    if (echoAction_ != EchoAction::SurgeReady) {
        addMessage("Placez-vous près d'une balise liée pour utiliser l'Élan.", 0xFFE0A060u);
        return false;
    }
    if (!creative_ && seve_ < 15.0f) {
        addMessage("Sève insuffisante pour l'Élan (15 requis).", 0xFFE0A060u);
        audio_.play(SND_DENY, 0.5f);
        return false;
    }
    if (elanCd_ > 0.0f) {
        addMessage("L'Élan se recharge encore (" + std::to_string(int(std::ceil(elanCd_))) + " s).", 0xFFC8D0D8u);
        audio_.play(SND_DENY, 0.4f);
        return false;
    }
    BlockPos from = echoBeacon_, to;
    if (!world_.teleportTarget(from, to)) {
        addMessage("Aucune autre balise tissée accessible dans ce réseau.", 0xFFE0A060u);
        audio_.play(SND_DENY, 0.5f);
        return false;
    }
    Vec3 dst{to.x + 0.5f, to.y + 1.02f, to.z + 0.5f};
    for (int k = 0; k < 6 && boxCollides(world_, dst, 0.3f, 1.8f); ++k) dst.y += 1.0f;
    pos_ = dst; vel_ = {}; onGround_ = false;
    if (!creative_) seve_ = clampf(seve_ - 15.0f, 0, 100);
    elanCd_ = 8.0f;
    echoPulse_ = 1.0f; echoPulsePos_ = {to.x + 0.5f, to.y + 0.7f, to.z + 0.5f};
    audio_.play(SND_TELEPORT, 0.95f, 1.0f);
    healFlash_ = std::max(healFlash_, 0.5f);
    addMessage("Élan ! Vous êtes transporté vers une balise du réseau.", 0xFF9AE8F0u);
    updateAim();
    return true;
}

// ---------------------------------------------------------------------------
// Boucle de jeu
// ---------------------------------------------------------------------------
void Game::updateTime(float dt) {
    timeOfDay_ += dt / DAY_LENGTH;
    if (timeOfDay_ >= 1.0f) {
        timeOfDay_ -= 1.0f;
        ++dayCount_;
        addMessage("Jour " + std::to_string(dayCount_) + " — le soleil se lève sur Aetheria.", 0xFFE8D890u);
    }
    updateDayFactor();
}

void Game::spawnInitialCreatures() {
    int trotters = 0, lumis = 0, lievres = 0, cerfs = 0, papillons = 0;
    for (int i = 0; i < 56 && (trotters < 3 || lumis < 2 || lievres < 2 || cerfs < 2 || papillons < 3); ++i) {
        uint32_t h = hash32(uint32_t(i) * 9176u + world_.seed() * 131u + 7u);
        float ang = float(h & 1023) / 1024.0f * 2.0f * PI;
        float rad = 7.0f + float((h >> 10) & 255) / 255.0f * 13.0f;
        int x = int(std::floor(pos_.x + std::cos(ang) * rad)), z = int(std::floor(pos_.z + std::sin(ang) * rad));
        if (!world_.isBlockLoaded(x, z)) continue;
        int gy = world_.findGroundY(x, z);
        if (gy < 1) continue;
        uint8_t ground = world_.getBlock(x, gy, z);
        Biome b = world_.biomeAt(x, z);
        const bool grass = (ground == BLOCK_GRASS || ground == BLOCK_PODZOL || ground == BLOCK_MOSS_BLOCK);
        const bool flowerB = (b == Biome::Cerisiers || b == Biome::Plaines || b == Biome::Foret || b == Biome::Jungle || b == Biome::Savane || b == Biome::Marais);
        if (trotters < 3 && ground == BLOCK_GRASS && (b == Biome::Plaines || b == Biome::Foret || b == Biome::Savane) && ((h >> 18) & 3) != 0) {
            entities_.spawnCreature(CR_TROTTER, {x + 0.5f, gy + 1.03f, z + 0.5f});
            ++trotters;
        } else if (lievres < 2 && (grass || ground == BLOCK_SNOW) && (b == Biome::Plaines || b == Biome::Savane || b == Biome::Toundra) && ((h >> 19) & 1)) {
            entities_.spawnCreature(CR_LIEVRE, {x + 0.5f, gy + 1.03f, z + 0.5f});
            ++lievres;
        } else if (cerfs < 2 && grass && (b == Biome::Foret || b == Biome::Cerisiers || b == Biome::Taiga)) {
            entities_.spawnCreature(CR_CERF, {x + 0.5f, gy + 1.03f, z + 0.5f});
            ++cerfs;
        } else if (papillons < 3 && flowerB && ((h >> 21) & 1)) {
            entities_.spawnCreature(CR_PAPILLON, {x + 0.5f, gy + 1.7f, z + 0.5f});
            ++papillons;
        } else if (lumis < 2 && (b == Biome::Foret || (b == Biome::Plaines && ((h >> 20) & 1)))) {
            entities_.spawnCreature(CR_LUMIBICHE, {x + 0.5f, gy + 3.0f, z + 0.5f});
            ++lumis;
        }
    }
}

void Game::damagePlayer(float dmg, const Vec3& /*source*/, const char* cause) {
    if (creative_ || state_ != GameState::Playing) return;
    int tier = std::clamp<int>(tiers_.armor, 0, 3);
    dmg *= (1.0f - kArmorReduce[tier]);
    if (dmg <= 0.0f) return;
    health_ -= dmg;
    hurtFlash_ = std::max(hurtFlash_, 0.75f);
    audio_.play(SND_HURT, 0.75f, 0.9f + 0.2f * float(hash32(uint32_t(worldTime_ * 10.0f)) & 255) / 255.0f);
    if (health_ <= 0.0f) die(cause);
}

void Game::playSpatial(int sound, float vol, float pitch, const Vec3& p) {
    float d = length(p - playerEye());
    float a = clampf(1.0f - d / 30.0f, 0.0f, 1.0f);
    a = a * a;
    if (a > 0.02f) audio_.play(sound, vol * a, pitch);
}

void Game::updateDropsAndPickups(float dt) {
    (void)dt;
    auto& es = entities_.entities();
    for (size_t i = 0; i < es.size();) {
        Entity& e = es[i];
        if (e.type == CR_DROP && e.age > 0.35f) {
            Vec3 target = pos_ + Vec3{0, 0.9f, 0};
            Vec3 d = target - (e.pos + Vec3{0, 0.18f, 0});
            if (lengthSq(d) < 1.75f * 1.75f) {
                int rem = inv_.add(e.item, e.count);
                if (rem < int(e.count)) {
                    int taken = int(e.count) - rem;
                    audio_.play(SND_PICKUP, 0.5f, 0.95f + 0.1f * float(taken % 3));
                    addMessage("+" + std::to_string(taken) + " " + itemDef(e.item).name, 0xFFD8E8B8u);
                }
                if (rem == 0) {
                    e = std::move(es.back()); es.pop_back();
                    continue;
                } else {
                    e.count = uint16_t(rem);
                }
            }
        }
        ++i;
    }
}

void Game::updateSurvival(float dt) {
    if (creative_) return;
    int armorTier = std::clamp<int>(tiers_.armor, 0, 3);
    float armorFactor = 1.0f - kArmorReduce[armorTier] * 0.35f;
    int bx = int(std::floor(pos_.x)), bz = int(std::floor(pos_.z));
    if (inDome_) {
        seve_ = clampf(seve_ + 6.0f * dt, 0, 100);
        cold_ = clampf(cold_ - 24.0f * dt, 0, 100);
        if (food_ > 15.0f) health_ = clampf(health_ + 1.25f * dt, 0, 100);
    } else {
        seve_ = clampf(seve_ + 0.22f * dt, 0, 100);
        bool night = dayFactor_ < 0.36f;
        bool sheltered = world_.columnSheltered(bx, bz, int(std::floor(pos_.y)));
        bool warmed = night && nearWarmth_;
        if (night && !sheltered && !warmed) {
            Biome b = world_.biomeAt(bx, bz);
            // Nuit longue mais progressive : 50 s pour atteindre l'engelure, plus dans les Pics.
            float rate = 2.0f;
            if (b == Biome::Pics) rate += 2.8f;
            else if (b == Biome::Foret) rate += 0.3f;
            else if (b == Biome::Desert || b == Biome::Braise) rate -= 0.9f;
            cold_ = clampf(cold_ + rate * dt, 0, 100);
        } else {
            float warmRate = sheltered ? 10.0f : 15.0f;
            if (warmed) warmRate = 18.0f;
            cold_ = clampf(cold_ - warmRate * dt, 0, 100);
        }
        // avertissements progressifs
        int level = cold_ > 92.0f ? 3 : (cold_ > 68.0f ? 2 : (cold_ > 35.0f ? 1 : 0));
        if (level > coldWarn_) {
            if (level == 1) addMessage("Le froid lunaire s'installe… cherchez un abri, un feu ou un dôme d'Écho.", 0xFFB8D8F0u);
            else if (level == 2) addMessage("Engelure proche ! Un toit, une flamme ou un dôme d'Écho vous réchauffera.", 0xFF9AC8F0u);
            else addMessage("Froid critique ! La glace vous ronge.", 0xFF7AB0F0u);
            coldWarn_ = level;
            audio_.play(SND_DENY, 0.35f, 0.7f);
        } else if (cold_ < 12.0f) coldWarn_ = 0;

        if (cold_ >= 99.0f) {
            health_ -= 2.4f * armorFactor * dt;
            freezeSndCd_ -= dt;
            if (freezeSndCd_ <= 0.0f) { audio_.play(SND_FREEZE, 0.55f, 1.0f); freezeSndCd_ = 4.5f; }
        } else if (food_ > 50.0f && cold_ < 55.0f) {
            health_ = clampf(health_ + 0.55f * dt, 0, 100);
            food_ = clampf(food_ - 0.035f * dt, 0, 100);
        }
    }
    // La famine frappe partout, y compris sous un dôme protecteur.
    if (food_ <= 0.0f) health_ -= 0.85f * dt;
    if (health_ <= 0.0f) {
        if (cold_ >= 99.0f) die("Gel lunaire");
        else die("Famine");
    }
    health_ = clampf(health_, 0, 100);
    food_ = clampf(food_, 0, 100);
    seve_ = clampf(seve_, 0, 100);
    cold_ = clampf(cold_, 0, 100);
}

void Game::updatePlayer(float dt, float moveX, float moveY, bool jump, bool descend, bool sprint) {
    const Vec3 prevPos = pos_;
    moveX = clampf(moveX, -1, 1); moveY = clampf(moveY, -1, 1);
    Vec3 fwdH{-std::sin(yaw_), 0, -std::cos(yaw_)};
    Vec3 rightH{std::cos(yaw_), 0, -std::sin(yaw_)};
    Vec3 wish = fwdH * moveY + rightH * moveX;
    float wishLen = length(wish);
    if (wishLen > 1.0f) wish = wish / wishLen;
    float preVy = vel_.y;
    bool wasGround = onGround_, wasWater = inWater_;

    if (creative_) {
        float horizSpeed = sprint ? 13.0f : 9.0f;
        float ky = jump ? 6.8f : (descend ? -6.8f : 0.0f);
        float k = 1.0f - std::exp(-8.5f * dt);
        vel_.x += (wish.x * horizSpeed - vel_.x) * k;
        vel_.z += (wish.z * horizSpeed - vel_.z) * k;
        vel_.y += (ky - vel_.y) * (1.0f - std::exp(-9.0f * dt));
    } else {
        bool swimming = blockDef(world_.getBlock(int(std::floor(pos_.x)), int(std::floor(pos_.y + 0.4f)), int(std::floor(pos_.z)))).liquid;
        float targetSpeed = (sprint && moveY > 0.1f && food_ > 8.0f) ? 5.65f : 4.35f;
        if (swimming || inWater_) targetSpeed *= 0.62f;
        float k;
        if (swimming || inWater_) k = 1.0f - std::exp(-7.0f * dt);
        else if (onGround_) k = 1.0f - std::exp(-13.0f * dt);
        else k = 1.0f - std::exp(-3.6f * dt);
        vel_.x += (wish.x * targetSpeed - vel_.x) * k;
        vel_.z += (wish.z * targetSpeed - vel_.z) * k;
        if (swimming || inWater_) {
            if (jump) vel_.y += 27.0f * dt;
            vel_.y -= 7.5f * dt;
            vel_.y *= std::exp(-2.2f * dt);
            vel_.y = clampf(vel_.y, -3.4f, 4.2f);
        } else {
            if (jump && onGround_) {
                vel_.y = 8.7f;
                onGround_ = false;
                food_ = clampf(food_ - 0.12f, 0, 100);
            }
            vel_.y -= 25.0f * dt;
            if (vel_.y < -42.0f) vel_.y = -42.0f;
        }
        // consommation de faim liée à l'activité
        float hspeed = std::sqrt(vel_.x * vel_.x + vel_.z * vel_.z);
        float drain = 0.040f + 0.050f * clampf(hspeed / 4.35f, 0.0f, 1.4f);
        if (sprint && moveY > 0.1f) drain += 0.075f;
        if (jump) drain += 0.025f;
        food_ = clampf(food_ - drain * dt, 0, 100);
    }

    float halfW = 0.3f, height = 1.8f;
    MoveOut m = moveBox(world_, pos_, vel_, halfW, height, dt);
    onGround_ = m.onGround;
    inWater_ = m.inWater;
    {
        float ddx = pos_.x - prevPos.x, ddz = pos_.z - prevPos.z;
        distanceWalked_ += std::sqrt(ddx * ddx + ddz * ddz);
    }

    if (!wasWater && inWater_ && preVy < -2.0f) audio_.play(SND_SPLASH, 0.7f, 0.95f + 0.1f * float(hash32(uint32_t(worldTime_ * 100.0f)) & 255) / 255.0f);
    if (m.onGround && !wasGround && !creative_) {
        if (preVy < -10.5f) {
            float dmg = (-preVy - 10.5f) * 3.2f;
            damagePlayer(dmg, pos_, "Chute");
            audio_.play(SND_LAND, 0.9f, 0.8f);
            if (state_ != GameState::Playing) return;
        } else if (preVy < -4.0f) {
            audio_.play(SND_LAND, 0.45f, 1.0f);
        }
    }
    // pas
    if (!creative_ && onGround_ && !inWater_) {
        float hs = std::sqrt(vel_.x * vel_.x + vel_.z * vel_.z);
        if (hs > 0.5f) {
            stepDist_ += hs * dt;
            if (stepDist_ > 2.15f) {
                stepDist_ = 0.0f;
                audio_.play(SND_STEP, 0.32f, 0.9f + 0.2f * float(hash32(uint32_t(worldTime_ * 1000.0f)) & 255) / 255.0f);
            }
        }
    }
    if (pos_.y < -10.0f) {
        if (creative_) { pos_ = spawnPos_; vel_ = {}; }
        else die("Chute dans le vide");
    }
}

void Game::updatePlaying(float dt) {
    worldTime_ += dt;
    playTime_ += dt;
    updateTime(dt);
    int cx = floorDiv(int(std::floor(pos_.x)), CHUNK_W), cz = floorDiv(int(std::floor(pos_.z)), CHUNK_W);
    world_.update(cx, cz, renderDist_, 5.0f);

    attackCd_ = std::max(0.0f, attackCd_ - dt);
    useCd_ = std::max(0.0f, useCd_ - dt);
    interactCd_ = std::max(0.0f, interactCd_ - dt);
    elanCd_ = std::max(0.0f, elanCd_ - dt);
    freezeSndCd_ = std::max(0.0f, freezeSndCd_ - dt);
    hurtFlash_ = std::max(0.0f, hurtFlash_ - dt * 1.8f);
    healFlash_ = std::max(0.0f, healFlash_ - dt * 1.6f);
    echoPulse_ = std::max(0.0f, echoPulse_ - dt * 0.75f);
    saveFlash_ = std::max(0.0f, saveFlash_ - dt);
    warmthMsgCd_ = std::max(0.0f, warmthMsgCd_ - dt);
    if (handSwingT_ > 0.0f) { handSwingT_ += dt / 0.28f; if (handSwingT_ >= 1.0f) handSwingT_ = 0.0f; }
    if (craftMessageTimer_ > 0) --craftMessageTimer_;
    // Chaleur des flammes (torches, lampes, braise) et découverte des biomes.
    if (dayFactor_ < 0.42f) {
        warmthCheckTimer_ -= dt;
        if (warmthCheckTimer_ <= 0.0f) {
            warmthCheckTimer_ = 0.25f;
            bool warm = nearHeatSource();
            if (warm && !nearWarmth_ && cold_ > 18.0f && warmthMsgCd_ <= 0.0f && !inDome_) {
                addMessage("La chaleur d'une flamme repousse le froid lunaire.", 0xFFF0C890u);
                warmthMsgCd_ = 30.0f;
            }
            nearWarmth_ = warm;
        }
    } else {
        nearWarmth_ = false;
        warmthCheckTimer_ = 0.0f;
    }
    updateDiscovery(dt);

    updateAim();

    // Attaque au clic / toucher maintenu
    if (frameAttackHeld_ && attackCd_ <= 0.0f && hitEntityValid_ && hitEntityIndex_ >= 0) doAttackOnce();
    updateBlockBreaking(dt, frameAttackHeld_);
    if (frameUseHeld_ && useCd_ <= 0.0f) triggerUse();
    if (state_ != GameState::Playing) return;

    updatePlayer(dt, frameMoveX_, frameMoveY_, frameJump_, frameDescend_, frameSprint_);
    if (state_ != GameState::Playing) return;
    updateAim();

    // Entités
    EntityContext ctx;
    ctx.world = &world_;
    ctx.playerFeet = pos_; ctx.playerEye = playerEye();
    ctx.playerCreative = creative_; ctx.playerDead = state_ == GameState::Dead;
    ctx.dayFactor = dayFactor_;
    EntityEvents ev;
    ev.hurtPlayer = [this](float dmg, const Vec3& src, const char* cause) { damagePlayer(dmg, src, cause); };
    ev.sound = [this](int s, float v, float p, const Vec3& at) { playSpatial(s, v, p, at); };
    ev.drop = [this](uint16_t item, uint16_t count, const Vec3& at, const Vec3& v) { entities_.spawnDrop(item, count, at, v); };
    if (state_ == GameState::Playing) entities_.update(ctx, ev, dt);
    if (state_ != GameState::Playing) return;

    updateDropsAndPickups(dt);
    updateSurvival(dt);
    if (state_ != GameState::Playing) return;

    // âge des messages
    for (auto& t : toasts_) t.age += dt;
    while (!toasts_.empty() && toasts_.front().age > 6.0f) toasts_.pop_front();

    autosaveTimer_ += dt;
    if (autosaveTimer_ >= 45.0f) {
        autosaveTimer_ = 0.0f;
        SaveData d; fillSaveData(d); std::string err;
        if (writeSaveFile(savePath_, d, &err)) { hasSave_ = true; saveFlash_ = 2.0f; saveFlashMsg_ = "Sauvegarde automatique"; }
    }
}

const char* Game::phaseName() const {
    if (dayFactor_ < 0.16f) return "Nuit lunaire";
    if (timeOfDay_ >= 0.20f && timeOfDay_ < 0.31f) return "Aube";
    if (timeOfDay_ >= 0.69f && timeOfDay_ < 0.82f) return "Crépuscule";
    return "Jour";
}

// ---------------------------------------------------------------------------
// Entrées
// ---------------------------------------------------------------------------
const UIButton* Game::hitUi(float lx, float ly) const {
    for (const auto& b : uiButtons_) if (b.enabled && b.r.contains(lx, ly)) return &b;
    return nullptr;
}

const TouchButton* Game::hitTouch(float lx, float ly) const {
    for (const auto& b : touchButtons_) {
        if (!b.enabled) continue;
        float dx = lx - b.cx, dy = ly - b.cy;
        if (dx * dx + dy * dy <= (b.r * 1.22f) * (b.r * 1.22f)) return &b;
    }
    return nullptr;
}

bool Game::findUiButton(int id, UIButton& out) const {
    for (const auto& b : uiButtons_) if (b.id == id) { out = b; return true; }
    return false;
}

void Game::handleTouchPress(float lx, float ly) {
    const UIButton* b = hitUi(lx, ly);
    if (b) { handleUiAction(b->id); return; }
}

void Game::updateTouchRoles(const InputFrame& in) {
    touchAttackPressedNow_ = touchUsePressedNow_ = touchInteractPressedNow_ = false;
    for (auto& [id, r] : touchRoles_) r.seen = false;
    bool joyActive = false; Vec2 joyVec{0, 0};
    for (const auto& p : in.ptrs) {
        if (!p.touch || !p.down) continue;
        lastTouchTime_ = uiClock_;
        float lx = p.pos.x / uiScale_, ly = p.pos.y / uiScale_;
        auto it = touchRoles_.find(p.id);
        if (it == touchRoles_.end()) {
            TouchRole role;
            if (const UIButton* b = hitUi(lx, ly)) {
                touchRoles_[p.id] = TouchRole{3, b->id, {0, 0}, true};
                handleUiAction(b->id);
                if (state_ != GameState::Playing) return;
                continue;
            }
            const TouchButton* tb = hitTouch(lx, ly);
            if (tb) {
                role.type = 2; role.button = tb->id;
                if (tb->id == TB_ATTACK) touchAttackPressedNow_ = true;
                if (tb->id == TB_USE) touchUsePressedNow_ = true;
                if (tb->id == TB_INTERACT) touchInteractPressedNow_ = true;
            } else if (lx < 195.0f && ly > uiH_ - 205.0f) {
                role.type = 0; role.anchor = {lx, ly};
                touchJoyAnchor_ = role.anchor;
            } else {
                role.type = 1;
            }
            role.seen = true;
            it = touchRoles_.emplace(p.id, role).first;
        }
        TouchRole& r = it->second;
        r.seen = true;
        if (r.type == 0) {
            float dx = (lx - r.anchor.x) / 50.0f, dy = (ly - r.anchor.y) / 50.0f;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.0f) { dx /= len; dy /= len; }
            joyActive = true; joyVec = {dx, dy};
        } else if (r.type == 1) {
            if (p.delta.x != 0 || p.delta.y != 0) {
                float sens = BASE_TOUCH_SENS * touchSens_;
                yaw_ -= (p.delta.x / uiScale_) * sens;
                pitch_ += (invertY_ ? 1.0f : -1.0f) * (p.delta.y / uiScale_) * sens;
                pitch_ = clampf(pitch_, -1.55f, 1.55f);
            }
        } else if (r.type == 2) {
            if (r.button == TB_ATTACK) touchAttackPressedNow_ = touchAttackPressedNow_ || false;
            if (r.button == TB_USE) { /* clic déjà traité à l'appui */ }
        }
    }
    // Nettoyage des rôles dont le pointeur a disparu
    for (auto it = touchRoles_.begin(); it != touchRoles_.end();) {
        if (!it->second.seen) it = touchRoles_.erase(it); else ++it;
    }
    touchJoystickActive_ = joyActive;
    touchJoyVec_ = joyVec;
    touchAttackHeld_ = touchUseHeld_ = touchJumpHeld_ = touchDescendHeld_ = false;
    for (const auto& [id, r] : touchRoles_) {
        if (r.type != 2) continue;
        if (r.button == TB_ATTACK) touchAttackHeld_ = true;
        else if (r.button == TB_USE) touchUseHeld_ = true;
        else if (r.button == TB_JUMP) touchJumpHeld_ = true;
        else if (r.button == TB_DESCEND) touchDescendHeld_ = true;
    }
}

void Game::handlePlayingInput(const InputFrame& in, float dt) {
    frameMoveX_ = frameMoveY_ = 0; frameJump_ = frameDescend_ = frameSprint_ = false;
    frameAttackHeld_ = frameUseHeld_ = false;
    bool attackPressedEdge = false, usePressedEdge = false, interactPressedEdge = false;

    updateTouchRoles(in);
    if (state_ != GameState::Playing) return;

    // --- souris
    for (const auto& p : in.ptrs) {
        if (p.id != -2) continue;
        hardwareSeen_ = true;
        float lx = p.pos.x / uiScale_, ly = p.pos.y / uiScale_;
        uint32_t buttons = p.buttons;
        bool leftPressed = p.pressed || ((buttons & 1u) && !(prevMouseButtons_ & 1u));
        bool rightPressed = (buttons & 2u) && !(prevMouseButtons_ & 2u);
        bool uiConsumed = false;
        if (leftPressed) {
            if (const UIButton* b = hitUi(lx, ly)) { handleUiAction(b->id); uiConsumed = true; }
        }
        if (in.mouseDX != 0 || in.mouseDY != 0) {
            float sens = BASE_MOUSE_SENS * mouseSens_;
            yaw_ -= in.mouseDX * sens;
            pitch_ += (invertY_ ? 1.0f : -1.0f) * in.mouseDY * sens;
            pitch_ = clampf(pitch_, -1.55f, 1.55f);
        }
        if (!uiConsumed && leftPressed) attackPressedEdge = true;
        if (!uiConsumed && (buttons & 1u)) frameAttackHeld_ = true;
        if (!uiConsumed && rightPressed) usePressedEdge = true;
        if (!uiConsumed && (buttons & 2u)) frameUseHeld_ = true;
        prevMouseButtons_ = buttons;
    }

    // --- clavier
    bool keyFwd = in.anyKeyDown(KEY_W) || in.anyKeyDown(KEY_DPAD_UP);
    bool keyBack = in.anyKeyDown(KEY_S) || in.anyKeyDown(KEY_DPAD_DOWN);
    bool keyLeft = in.anyKeyDown(KEY_A) || in.anyKeyDown(KEY_DPAD_LEFT);
    bool keyRight = in.anyKeyDown(KEY_D) || in.anyKeyDown(KEY_DPAD_RIGHT);
    float kx = (keyRight ? 1.0f : 0.0f) - (keyLeft ? 1.0f : 0.0f);
    float ky = (keyFwd ? 1.0f : 0.0f) - (keyBack ? 1.0f : 0.0f);
    bool shift = in.anyKeyDown(KEY_SHIFT_LEFT) || in.anyKeyDown(KEY_SHIFT_RIGHT) || in.anyKeyDown(KEY_CTRL_LEFT) || in.anyKeyDown(KEY_CTRL_RIGHT);
    bool jumpKey = in.anyKeyDown(KEY_SPACE);
    bool gpJump = in.anyKeyDown(KEY_GP_A);
    bool gpUse = in.anyKeyDown(KEY_GP_B);
    bool gpAttack = in.anyKeyDown(KEY_GP_X) || in.anyKeyDown(KEY_GP_R2);
    bool gpInteract = in.anyKeyDown(KEY_GP_Y);

    if (in.anyKeyPressed(KEY_TAB) || in.anyKeyPressed(KEY_I)) { openInventory(InvTab::Bag); return; }
    if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK)) { openPause(); return; }
    for (int i = 0; i < 9; ++i) {
        if (in.anyKeyPressed(KEY_1 + i)) {
            inv_.selected = i;
            audio_.play(SND_UI, 0.35f, 1.0f + 0.06f * float(i));
        }
    }
    if (in.anyKeyPressed(KEY_GP_L1)) { inv_.selected = (inv_.selected + 8) % 9; audio_.play(SND_UI, 0.35f, 0.95f); }
    if (in.anyKeyPressed(KEY_GP_R1)) { inv_.selected = (inv_.selected + 1) % 9; audio_.play(SND_UI, 0.35f, 1.05f); }
    if (in.anyKeyPressed(KEY_F3)) debugOverlay_ = !debugOverlay_;
    if (in.anyKeyPressed(KEY_GP_START)) { openPause(); return; }
    if (in.anyKeyPressed(KEY_GP_SELECT)) { openInventory(InvTab::Bag); return; }
    if (in.anyKeyPressed(KEY_E) || (in.keyPressed[KEY_GP_Y])) interactPressedEdge = true;
    if (in.anyKeyPressed(KEY_F) || (in.keyPressed[KEY_GP_B])) usePressedEdge = true;

    if (in.gpMoveX != 0 || in.gpMoveY != 0 || in.gpLookX != 0 || in.gpLookY != 0) hardwareSeen_ = true;
    if (in.anyKeyPressed(KEY_W) || in.anyKeyPressed(KEY_A) || in.anyKeyPressed(KEY_S) || in.anyKeyPressed(KEY_D) || in.anyKeyPressed(KEY_SPACE)) hardwareSeen_ = true;

    // --- gamepad
    if (in.gpLookX != 0) yaw_ -= in.gpLookX * 2.5f * dt;
    if (in.gpLookY != 0) { pitch_ += (invertY_ ? 1.0f : -1.0f) * in.gpLookY * 1.8f * dt; pitch_ = clampf(pitch_, -1.55f, 1.55f); }
    kx += in.gpMoveX; ky += in.gpMoveY;

    // --- tactile
    if (touchAttackPressedNow_) attackPressedEdge = true;
    if (touchUsePressedNow_) usePressedEdge = true;
    if (touchInteractPressedNow_) interactPressedEdge = true;

    frameMoveX_ = clampf(kx + touchJoyVec_.x, -1.0f, 1.0f);
    frameMoveY_ = clampf(ky - touchJoyVec_.y, -1.0f, 1.0f);
    frameJump_ = jumpKey || gpJump || touchJumpHeld_;
    frameDescend_ = shift || touchDescendHeld_;
    frameSprint_ = shift && !creative_;
    frameAttackHeld_ = frameAttackHeld_ || gpAttack || touchAttackHeld_;
    frameUseHeld_ = frameUseHeld_ || gpUse || touchUseHeld_;
    (void)gpInteract;

    // Les actions utilisent l'orientation de cette trame
    if (yaw_ > PI) yaw_ -= 2.0f * PI; else if (yaw_ < -PI) yaw_ += 2.0f * PI;
    updateAim();
    if (interactPressedEdge && interactCd_ <= 0.0f) triggerInteract();
    if (state_ != GameState::Playing) return;
    if (usePressedEdge && useCd_ <= 0.0f) triggerUse();
    if (state_ != GameState::Playing) return;
    if (attackPressedEdge && attackCd_ <= 0.0f) doAttackOnce();
}

void Game::handleMenuInput(const InputFrame& in) {
    // Souris / tactile : appui sur un bouton
    for (const auto& p : in.ptrs) {
        if (p.touch && p.down && p.pressed) {
            lastTouchTime_ = uiClock_;
            float lx = p.pos.x / uiScale_, ly = p.pos.y / uiScale_;
            if (const UIButton* b = hitUi(lx, ly)) handleUiAction(b->id);
        } else if (p.id == -2) {
            hardwareSeen_ = true;
            uint32_t buttons = p.buttons;
            bool leftPressed = p.pressed || ((buttons & 1u) && !(prevMouseButtons_ & 1u));
            if (leftPressed) {
                float lx = p.pos.x / uiScale_, ly = p.pos.y / uiScale_;
                if (const UIButton* b = hitUi(lx, ly)) handleUiAction(b->id);
            }
            prevMouseButtons_ = buttons;
        }
    }

    if (state_ == GameState::Title) {
        if (in.anyKeyPressed(KEY_BACK) || in.anyKeyPressed(KEY_ESCAPE)) quitRequested_ = true;
        if (in.anyKeyPressed(KEY_ENTER)) {
            if (hasSave_) continueGame();
            else {
                uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff);
                startNewGame(seed ? seed : 1);
            }
        }
    } else if (state_ == GameState::Paused) {
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK) || in.anyKeyPressed(KEY_ENTER)) resume();
    } else if (state_ == GameState::Inventory) {
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK) || in.anyKeyPressed(KEY_TAB) || in.anyKeyPressed(KEY_I)) closeInventory();
    } else if (state_ == GameState::Dead) {
        if (in.anyKeyPressed(KEY_ENTER) || in.anyKeyPressed(KEY_SPACE)) respawn();
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK)) { state_ = GameState::Title; hasSave_ = hasSlotSave(currentSlot_); touchRoles_.clear(); }
    } else if (state_ == GameState::Settings || state_ == GameState::Atlas || state_ == GameState::Commands || state_ == GameState::Stats) {
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK)) { state_ = settingsReturn_; touchRoles_.clear(); audio_.play(SND_UI, 0.5f); }
    } else if (state_ == GameState::Worlds) {
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK)) { state_ = GameState::Title; hasSave_ = hasSlotSave(currentSlot_); touchRoles_.clear(); audio_.play(SND_UI, 0.5f); }
    } else if (state_ == GameState::WorldSeed) {
        if (in.anyKeyPressed(KEY_ESCAPE) || in.anyKeyPressed(KEY_BACK)) { state_ = GameState::Worlds; touchRoles_.clear(); audio_.play(SND_UI, 0.5f); }
        if (in.anyKeyPressed(KEY_ENTER)) commitSeedEditor();
    }
}

void Game::handleUiAction(int id) {
    if (state_ == GameState::Title) {
        if (id == BTN_NEW) {
            audio_.play(SND_UI, 0.7f);
            uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff);
            startNewGame(seed ? seed : 1);
        } else if (id == BTN_CONTINUE) {
            audio_.play(SND_UI, 0.7f);
            if (!continueGame()) hasSave_ = hasSlotSave(currentSlot_);
        } else if (id == BTN_WORLDS) {
            openWorlds();
        } else if (id == BTN_SETTINGS) {
            openSettings();
        } else if (id == BTN_ATLAS) {
            openSubScreen(GameState::Atlas);
        } else if (id == BTN_COMMANDS) {
            openSubScreen(GameState::Commands);
        } else if (id == BTN_QUIT) {
            quitRequested_ = true;
        }
    } else if (state_ == GameState::Playing) {
        if (id == BTN_PAUSE) openPause();
        else if (id == BTN_BAG) openInventory(InvTab::Bag);
        else if (id >= BTN_HOTBAR_BASE && id < BTN_HOTBAR_BASE + 9) {
            inv_.selected = id - BTN_HOTBAR_BASE;
            audio_.play(SND_UI, 0.45f, 1.0f + 0.05f * float(inv_.selected));
        }
    } else if (state_ == GameState::Paused) {
        if (id == BTN_RESUME) resume();
        else if (id == BTN_SAVE) { if (saveGame()) audio_.play(SND_CRAFT, 0.6f); }
        else if (id == BTN_CREATIVE) { setCreative(!creative_); audio_.play(SND_UI, 0.7f); }
        else if (id == BTN_SETTINGS) { openSettings(); }
        else if (id == BTN_ATLAS) { openSubScreen(GameState::Atlas); }
        else if (id == BTN_COMMANDS) { openSubScreen(GameState::Commands); }
        else if (id == BTN_STATS) { openSubScreen(GameState::Stats); }
        else if (id == BTN_TO_TITLE) {
            saveGame();
            state_ = GameState::Title; hasSave_ = hasSlotSave(currentSlot_); toasts_.clear(); touchRoles_.clear(); audio_.play(SND_UI, 0.6f);
        } else if (id == BTN_QUIT_APP) {
            saveGame(); quitRequested_ = true;
        }
    } else if (state_ == GameState::Inventory) {
        if (id == BTN_CLOSE_INV) closeInventory();
        else if (id >= BTN_TAB_BASE && id <= BTN_TAB_BASE + 3) {
            int t = id - BTN_TAB_BASE;
            if (t == int(InvTab::Creative) && !creative_) return;
            invTab_ = InvTab(t);
            invSelectedSlot_ = -1;
            craftMessage_.clear(); craftMessageTimer_ = 0;
            if (invTab_ == InvTab::Craft) {
                const Recipe* rs = recipes();
                for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) { selectedRecipe_ = i; break; }
                recipePage_ = 0;
            }
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_PAGE_PREV || id == BTN_PAGE_NEXT) {
            const Recipe* rs = recipes();
            int n = 0; for (int i = 0; i < recipeCount(); ++i) if (recipeVisible(rs[i], tiers_)) ++n;
            int pages = std::max(1, (n + 7) / 8);
            if (id == BTN_PAGE_NEXT) recipePage_ = (recipePage_ + 1) % pages;
            else recipePage_ = (recipePage_ + pages - 1) % pages;
            // sélectionne la première recette visible de la page
            int vis = 0;
            for (int i = 0; i < recipeCount(); ++i) {
                if (!recipeVisible(rs[i], tiers_)) continue;
                if (vis / 8 == recipePage_) { selectedRecipe_ = i; break; }
                ++vis;
            }
            craftMessage_.clear();
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_CRAFT) {
            if (!craftByIndex(selectedRecipe_)) { /* message déjà posé */ }
        } else if (id >= BTN_INV_SLOT_BASE && id < BTN_INV_SLOT_BASE + Inventory::SLOTS) {
            int i = id - BTN_INV_SLOT_BASE;
            if (invSelectedSlot_ < 0) {
                if (!inv_.slots[i].empty()) invSelectedSlot_ = i;
            } else if (invSelectedSlot_ == i) {
                invSelectedSlot_ = -1;
            } else {
                inv_.swapSlots(invSelectedSlot_, i);
                invSelectedSlot_ = -1;
            }
            audio_.play(SND_UI, 0.4f);
        } else if (id >= BTN_RECIPE_BASE && id < BTN_RECIPE_BASE + 64) {
            int idx = id - BTN_RECIPE_BASE;
            if (idx >= 0 && idx < recipeCount() && recipeVisible(recipes()[idx], tiers_)) {
                selectedRecipe_ = idx; craftMessage_.clear(); craftMessageTimer_ = 0;
                audio_.play(SND_UI, 0.45f);
            }
        } else if (int(id) >= int(BTN_PALETTE_BASE) && id < int(BTN_PALETTE_BASE) + ITEM_COUNT) {
            int idx = id - BTN_PALETTE_BASE;
            int itemId = idx + 1;
            if (itemId > 0 && itemId < ITEM_COUNT) {
                int addCount = std::max(1, int(itemDef(uint16_t(itemId)).maxStack));
                if (inv_.selected < Inventory::HOTBAR && inv_.slots[inv_.selected].empty()) {
                    // remplit d'abord la case tenue si elle est vide
                }
                paletteLast_ = idx;
                int rem = inv_.add(uint16_t(itemId), addCount);
                if (rem == addCount) { craftMessage_ = "Sac plein : impossible d'ajouter " + std::string(itemDef(uint16_t(itemId)).name); craftMessageTimer_ = 3; audio_.play(SND_DENY, 0.5f); }
                else { craftMessage_ = "Ajouté : " + std::string(itemDef(uint16_t(itemId)).name) + " ×" + std::to_string(addCount - rem); craftMessageTimer_ = 2; audio_.play(SND_PICKUP, 0.5f, 1.0f); }
            }
        }
    } else if (state_ == GameState::Dead) {
        if (id == BTN_RESPAWN) { audio_.play(SND_UI, 0.6f); respawn(); }
        else if (id == BTN_DEAD_TITLE) { gameToTitleHelper(); }
    } else if (state_ == GameState::Settings) {
        if (id == BTN_SET_CLOSE) {
            state_ = settingsReturn_;
            touchRoles_.clear();
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_SET_RESET) {
            resetSettings();
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_SET_FOV_MINUS) { setFov(fov_ - 5.0f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_FOV_PLUS) { setFov(fov_ + 5.0f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_DIST_MINUS) { setRenderDistance(renderDist_ - 1); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_DIST_PLUS) { setRenderDistance(renderDist_ + 1); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_TOUCHSENS_MINUS) { setTouchSensitivity(touchSens_ - 0.15f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_TOUCHSENS_PLUS) { setTouchSensitivity(touchSens_ + 0.15f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_MOUSE_MINUS) { setMouseSensitivity(mouseSens_ - 0.15f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_MOUSE_PLUS) { setMouseSensitivity(mouseSens_ + 0.15f); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_TOUCHMODE) { setTouchControlsMode(touchMode_ == 1 ? 0 : (touchMode_ == 0 ? 2 : 1)); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_INVERTY) { setInvertY(!invertY_); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_LOD) { setHorizonLod(!horizonLod_); audio_.play(SND_UI, 0.4f); }
        else if (id == BTN_SET_FX) { setAmbienceFx(!ambienceFx_); audio_.play(SND_UI, 0.4f); }
    } else if (state_ == GameState::Atlas || state_ == GameState::Commands || state_ == GameState::Stats) {
        if (id == BTN_SUB_CLOSE) {
            state_ = settingsReturn_;
            touchRoles_.clear();
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_ATLAS) { state_ = GameState::Atlas; audio_.play(SND_UI, 0.45f); }
        else if (id == BTN_COMMANDS) { state_ = GameState::Commands; audio_.play(SND_UI, 0.45f); }
        else if (id == BTN_STATS) { state_ = GameState::Stats; audio_.play(SND_UI, 0.45f); }
    } else if (state_ == GameState::Worlds) {
        if (id >= BTN_WORLD_SLOT_BASE && id < BTN_WORLD_SLOT_BASE + SAVE_SLOTS) {
            selectedWorldSlot_ = id - BTN_WORLD_SLOT_BASE + 1;
            audio_.play(SND_UI, 0.4f);
        } else if (id >= BTN_WORLD_PLAY_BASE && id < BTN_WORLD_PLAY_BASE + SAVE_SLOTS) {
            int slot = id - BTN_WORLD_PLAY_BASE + 1;
            if (hasSlotSave(slot)) { audio_.play(SND_UI, 0.7f); continueSlot(slot); }
        } else if (id >= BTN_WORLD_NEW_BASE && id < BTN_WORLD_NEW_BASE + SAVE_SLOTS) {
            openSeedEditor(id - BTN_WORLD_NEW_BASE + 1);
        } else if (id >= BTN_WORLD_DEL_BASE && id < BTN_WORLD_DEL_BASE + SAVE_SLOTS) {
            int slot = id - BTN_WORLD_DEL_BASE + 1;
            deleteSlot(slot);
            audio_.play(SND_UI, 0.5f);
        } else if (id == BTN_WORLDS_CLOSE) {
            state_ = GameState::Title;
            hasSave_ = hasSlotSave(currentSlot_);
            touchRoles_.clear();
            audio_.play(SND_UI, 0.5f);
        }
    } else if (state_ == GameState::WorldSeed) {
        if (id >= BTN_SEED_DIGIT_BASE && id < BTN_SEED_DIGIT_BASE + 10) {
            seedEditorAppend(id - BTN_SEED_DIGIT_BASE);
            audio_.play(SND_UI, 0.35f, 0.95f + 0.04f * float(id - BTN_SEED_DIGIT_BASE));
        } else if (id == BTN_SEED_CLEAR) {
            seedEditValue_ = 0; seedEditText_.clear();
            audio_.play(SND_UI, 0.45f);
        } else if (id == BTN_SEED_RANDOM) {
            uint32_t seed = uint32_t(hash32(uint32_t(uiClock_ * 1000.0f) ^ uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()) ^ 0xBADC0DEu) & 0x7fffffffu);
            if (seed == 0) seed = 1;
            seedEditValue_ = seed; seedEditText_ = std::to_string(seed);
            audio_.play(SND_UI, 0.55f, 1.05f);
        } else if (id == BTN_SEED_OK) {
            commitSeedEditor();
        } else if (id == BTN_SEED_BACK) {
            state_ = GameState::Worlds;
            touchRoles_.clear();
            audio_.play(SND_UI, 0.5f);
        }
    }
}

void Game::gameToTitleHelper() {
    state_ = GameState::Title;
    hasSave_ = hasSlotSave(currentSlot_);
    toasts_.clear(); touchRoles_.clear();
}

void Game::handleInput(const InputFrame& in, float dt) {
    for (const auto& p : in.ptrs) if (p.touch && p.down) { lastTouchTime_ = uiClock_; }
    if (state_ == GameState::Playing) handlePlayingInput(in, dt);
    else if (state_ != GameState::Loading) handleMenuInput(in);
}

void Game::update(float dt) {
    if (state_ == GameState::Loading) updateLoading(dt);
    else if (state_ == GameState::Playing) updatePlaying(dt);
    updateTouchVisibility();
}

void Game::frame(const InputFrame& in, float dt) {
    if (!initialized_) return;
    dt = clampf(dt, 0.0f, 0.05f);
    uiClock_ += dt;
    frameTime_ = dt;
    if (dt > 0.0001f) fpsSmooth_ = fpsSmooth_ * 0.9f + (1.0f / dt) * 0.1f;
    updateLayout();

    // 1. contexte visuel (boutons tactiles & cibles) avant les entrées
    if (state_ == GameState::Playing) updateAim();
    updateTouchVisibility();
    computeTouchButtons();
    buildUiButtons();

    // 2. entrées (peuvent changer d'état)
    handleInput(in, dt);
    updateLayout();

    // 3. logique
    update(dt);

    // 4. reconstruction des boutons pour l'état courant, puis rendu
    if (state_ == GameState::Playing) updateAim();
    computeTouchButtons();
    buildUiButtons();
    if (renderEnabled_) render();
}

void Game::buildUiButtons() {
    uiButtons_.clear();
    const float W = uiW_, H = uiH_;
    auto rnd = [](float v) { return std::round(v); };
    if (state_ == GameState::Title) {
        const float bw = 360, bh = 40, x = rnd(W * 0.5f - bw * 0.5f), y0 = 224, gap = 4;
        addButton(BTN_NEW, x, y0, bw, bh, "Nouvelle partie", 0, ICON_STAR, true, true, "Forger un nouveau monde");
        addButton(BTN_CONTINUE, x, y0 + (bh + gap), bw, bh, "Continuer", 0, ICON_BOOK, hasSave_, false, hasSave_ ? "Reprendre la dernière sauvegarde" : "Aucune sauvegarde pour l'instant");
        addButton(BTN_WORLDS, x, y0 + (bh + gap) * 2, bw, bh, "Mes mondes", 0, ICON_EYE, true, false, "Sauvegardes, graines et nouveaux mondes");
        addButton(BTN_SETTINGS, x, y0 + (bh + gap) * 3, bw, bh, "Paramètres", 0, ICON_GEAR, true, false, "Rendu, horizon lointain, sensibilités, tactile");
        addButton(BTN_QUIT, x, y0 + (bh + gap) * 4, bw, bh, "Quitter", 0, ICON_CROSS, true, false, "");
        const float hw = (bw - 6) * 0.5f, hy = y0 + (bh + gap) * 5;
        addButton(BTN_ATLAS, x, hy, hw, 36, "Atlas", 0, ICON_EYE, true, false, "Les 12 biomes d'Aetheria");
        addButton(BTN_COMMANDS, x + hw + 6, hy, hw, 36, "Commandes", 0, ICON_BOOK, true, false, "Clavier, tactile, manette");
    } else if (state_ == GameState::Playing) {
        addButton(BTN_BAG, W - 90, 24, 38, 38, "", 3, ICON_SACK, true, false, "");
        addButton(BTN_PAUSE, W - 46, 24, 38, 38, "", 3, ICON_PAUSE, true, false, "");
        const float total = 9 * 44 + 8 * 3;
        float hx = rnd(W * 0.5f - total * 0.5f), hy = H - 56;
        for (int i = 0; i < 9; ++i) {
            int icon = -1, cnt = 0;
            if (!inv_.slots[i].empty()) { icon = inv_.slots[i].id < ITEM_COUNT ? int(itemDef(inv_.slots[i].id).icon) : int(ICON_HAND); cnt = inv_.slots[i].count; }
            addSlot(BTN_HOTBAR_BASE + i, hx + i * 47, hy, 42, icon, cnt, inv_.selected == i, true);
        }
    } else if (state_ == GameState::Paused) {
        const float pw = 476, ph = 388, px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        const float cw = (pw - 44 - 8) * 0.5f, x0 = px + 22, x1 = x0 + cw + 8, bh = 38, gap = 5, by = py + 96;
        auto ry = [&](int r) { return by + r * (bh + gap); };
        addButton(BTN_RESUME, x0, ry(0), cw, bh, "Reprendre", 0, ICON_HAND, true, true, "");
        addButton(BTN_SAVE, x1, ry(0), cw, bh, "Sauvegarder", 0, ICON_BOOK, true, false, "");
        addButton(BTN_CREATIVE, x0, ry(1), cw, bh, "Mode créatif", 0, ICON_STAR, true, false, creative_ ? "Activé : vol libre" : "Désactivé");
        addButton(BTN_SETTINGS, x1, ry(1), cw, bh, "Paramètres", 0, ICON_GEAR, true, false, "");
        addButton(BTN_ATLAS, x0, ry(2), cw, bh, "Atlas des biomes", 0, ICON_EYE, true, false, "");
        addButton(BTN_COMMANDS, x1, ry(2), cw, bh, "Commandes", 0, ICON_BOOK, true, false, "");
        addButton(BTN_STATS, x0, ry(3), cw, bh, "Statistiques", 0, ICON_STAR, true, false, "");
        addButton(BTN_TO_TITLE, x1, ry(3), cw, bh, "Menu principal", 0, ICON_ARROW, true, false, "");
        addButton(BTN_QUIT_APP, x0, ry(4), cw * 2 + 8, bh, "Quitter le jeu", 0, ICON_CROSS, true, false, "");
    } else if (state_ == GameState::Inventory) {
        const float pw = std::min(W - 32.0f, 920.0f), ph = 436;
        const float px = rnd(W * 0.5f - pw * 0.5f), py = rnd((H - ph) * 0.5f + 6);
        // Onglets
        const float tabW = 134, tabH = 38, tabY = py - 42, tabX0 = px + 18;
        addButton(BTN_TAB_BASE + int(InvTab::Bag), tabX0, tabY, tabW, tabH, "Sac", 2, ICON_SACK, true, false);
        addButton(BTN_TAB_BASE + int(InvTab::Craft), tabX0 + (tabW + 6), tabY, tabW, tabH, "Artisanat", 2, ICON_BOOK, true, false);
        addButton(BTN_TAB_BASE + int(InvTab::Echo), tabX0 + (tabW + 6) * 2, tabY, tabW, tabH, "Écho", 2, ICON_EYE, true, false);
        if (creative_) addButton(BTN_TAB_BASE + int(InvTab::Creative), tabX0 + (tabW + 6) * 3, tabY, tabW, tabH, "Créatif", 2, ICON_STAR, true, false);
        for (auto& b : uiButtons_) if (b.id >= BTN_TAB_BASE && b.id <= BTN_TAB_BASE + 3) b.selected = (b.id - BTN_TAB_BASE == int(invTab_));
        addButton(BTN_CLOSE_INV, px + pw - 52, py + 10, 38, 38, "", 3, ICON_CROSS, true, false);
        if (invTab_ == InvTab::Bag) {
            const float cell = 42, gap = 3;
            float gx = px + 30, gy = py + 76;
            for (int i = 0; i < Inventory::SLOTS; ++i) {
                int col = i % 9, row = i / 9;
                float x = gx + col * (cell + gap), y = gy + row * (cell + gap) + (row >= 3 ? 24 : 0);
                int icon = -1, cnt = 0;
                if (!inv_.slots[i].empty()) {
                    uint16_t id = inv_.slots[i].id;
                    icon = int(itemDef(id).icon);
                    if (id == ITEM_NONE) icon = -1;
                    cnt = inv_.slots[i].count;
                }
                addSlot(BTN_INV_SLOT_BASE + i, x, y, cell, icon, cnt, invSelectedSlot_ == i || (i < 9 && inv_.selected == i && invSelectedSlot_ < 0 && false));
                if (invSelectedSlot_ == i) uiButtons_.back().accent = true;
                if (i == inv_.selected) uiButtons_.back().tint = 0xFFE0F8FFu;
            }
        } else if (invTab_ == InvTab::Craft) {
            const Recipe* rs = recipes();
            int vis = 0, shown = 0; float listX = px + 24, rowY = py + 68, rowW = pw * 0.50f, rowH = 37;
            for (int i = 0; i < recipeCount(); ++i) {
                if (!recipeVisible(rs[i], tiers_)) continue;
                int page = vis / 8;
                if (page == recipePage_) {
                    const Recipe& r = rs[i];
                    bool can = recipeCraftable(r, inv_, tiers_, nearCraftTable() || creative_, creative_);
                    UIButton b;
                    b.id = BTN_RECIPE_BASE + i; b.style = 4; b.enabled = true; b.selected = (selectedRecipe_ == i);
                    b.r = {listX, rowY + shown * (rowH + 3), rowW, rowH};
                    b.label = r.name;
                    b.sub = recipeIngredientsText(r, tiers_);
                    b.icon = (r.kind == 1) ? int(r.icon) : int(itemDef(r.out).icon);
                    b.tint = can ? 0xFF9AE8C8u : 0xFF98A4B0u;
                    if (r.needsTable && !nearCraftTable() && !creative_) b.sub += "  [Établi]";
                    uiButtons_.push_back(b);
                    ++shown;
                }
                ++vis;
            }
            int pages = std::max(1, (vis + 7) / 8);
            if (pages > 1) {
                addButton(BTN_PAGE_PREV, px + 24 + rowW - 78, py + 12, 32, 28, "<", 3, -1, true, false);
                addButton(BTN_PAGE_NEXT, px + 24 + rowW - 42, py + 12, 32, 28, ">", 3, -1, true, false);
            }
            // bouton Fabriquer
            addButton(BTN_CRAFT, px + pw * 0.56f + 10, py + ph - 64, 190, 44, "Fabriquer", 0, ICON_STAR, true, true);
        } else if (invTab_ == InvTab::Creative) {
            // Palette : tous les objets (1..ITEM_COUNT-1), 2 rangées adaptées à la largeur
            const int rows = 2, cellSz = 40, cellGap = 3;
            const int cols = std::clamp(int((pw - 60 + cellGap) / (cellSz + cellGap)), 8, 18);
            const int perPage = cols * rows;
            int total = ITEM_COUNT - 1;
            int pages = (total + perPage - 1) / perPage;
            if (palettePage_ >= pages) palettePage_ = 0;
            if (palettePage_ < 0) palettePage_ = pages - 1;
            float gx = px + 30, gy = py + 78, cell = float(cellSz), gap = float(cellGap);
            for (int k = 0; k < perPage; ++k) {
                int idx = palettePage_ * perPage + k;
                if (idx >= total) break;
                uint16_t id = uint16_t(idx + 1);
                int c = k % cols, rw = k / cols;
                UIButton b;
                b.id = BTN_PALETTE_BASE + idx; b.style = 1;
                b.r = {gx + c * (cell + gap), gy + rw * (cell + gap + 6), cell, cell};
                b.icon = int(itemDef(id).icon); b.count = 0; b.enabled = true;
                uiButtons_.push_back(b);
            }
            if (pages > 1) {
                addButton(BTN_PAGE_PREV, px + 30, py + ph - 50, 34, 32, "<", 3, -1, true, false);
                addButton(BTN_PAGE_NEXT, px + 76, py + ph - 50, 34, 32, ">", 3, -1, true, false);
            }
        }
    } else if (state_ == GameState::Dead) {
        const float pw = 430, ph = 300, px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        addButton(BTN_RESPAWN, px + 46, py + 176, pw - 92, 44, "Réapparaître", 0, ICON_HEART, true, true, "");
        addButton(BTN_DEAD_TITLE, px + 46, py + 228, pw - 92, 40, "Menu principal", 0, ICON_ARROW, true, false, "");
    } else if (state_ == GameState::Settings) {
        const float pw = std::min(W - 24.0f, 720.0f), ph = 488, px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        const float rowH = 43, y0 = py + 68;
        const float btnM = px + pw - 206, btnP = px + pw - 92;
        for (int r = 0; r < 4; ++r) {
            float ry = y0 + r * rowH + 4;
            addButton(BTN_SET_FOV_MINUS + r * 2, btnM, ry, 40, 31, "-", 3, -1, true, false);
            addButton(BTN_SET_FOV_MINUS + r * 2 + 1, btnP, ry, 40, 31, "+", 3, -1, true, false);
        }
        // Lignes 4 à 7 : interrupteurs (Changer / Basculer)
        addButton(BTN_SET_TOUCHMODE, btnM, y0 + 4 * rowH + 4, 154, 31, "Changer", 3, -1, true, false);
        addButton(BTN_SET_INVERTY, btnM, y0 + 5 * rowH + 4, 154, 31, "Basculer", 3, -1, true, false);
        addButton(BTN_SET_LOD, btnM, y0 + 6 * rowH + 4, 154, 31, "Basculer", 3, -1, true, false);
        addButton(BTN_SET_FX, btnM, y0 + 7 * rowH + 4, 154, 31, "Basculer", 3, -1, true, false);
        addButton(BTN_SET_CLOSE, px + pw - 218, py + ph - 52, 190, 38, "Retour", 0, ICON_ARROW, true, true, "");
        addButton(BTN_SET_RESET, px + 28, py + ph - 52, 210, 38, "Réinitialiser", 0, ICON_GEAR, true, false, "");
    } else if (state_ == GameState::Atlas || state_ == GameState::Commands || state_ == GameState::Stats) {
        const float pw = state_ == GameState::Atlas ? std::min(W - 24.0f, 900.0f) : (state_ == GameState::Commands ? std::min(W - 24.0f, 860.0f) : std::min(W - 24.0f, 640.0f));
        const float ph = state_ == GameState::Atlas ? 470.0f : (state_ == GameState::Commands ? 420.0f : 468.0f);
        const float px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        const bool inGame = settingsReturn_ != GameState::Title;
        const int nTabs = inGame ? 3 : 2;
        const float tw = 122, tg = 5, th = 32;
        const float x0 = px + pw - 48 - 10 - (nTabs * tw + (nTabs - 1) * tg);
        const float ty = py + 12;
        addButton(BTN_ATLAS, x0, ty, tw, th, "Atlas", 2, ICON_EYE, true, false);
        addButton(BTN_COMMANDS, x0 + (tw + tg), ty, tw, th, "Commandes", 2, ICON_BOOK, true, false);
        if (inGame) addButton(BTN_STATS, x0 + (tw + tg) * 2, ty, tw, th, "Stats", 2, ICON_STAR, true, false);
        for (auto& b : uiButtons_) if (b.style == 2) b.selected = (b.id == BTN_ATLAS && state_ == GameState::Atlas) || (b.id == BTN_COMMANDS && state_ == GameState::Commands) || (b.id == BTN_STATS && state_ == GameState::Stats);
        addButton(BTN_SUB_CLOSE, px + pw - 48, py + 12, 36, 36, "", 3, ICON_CROSS, true, false);
    } else if (state_ == GameState::Worlds) {
        const float pw = std::min(W - 32.0f, 900.0f), ph = 478, px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        addButton(BTN_WORLDS_CLOSE, px + pw - 52, py + 12, 38, 38, "", 3, ICON_CROSS, true, false);
        const float rowX = px + 22, rowW = pw - 44, rowH = 76, y0 = py + 72, gap = 6;
        const float actW = 68, actH = 32, actGap = 5;
        const float actTotal = actW * 3 + actGap * 2;
        const float cardW = rowW - actTotal - 10;
        for (int i = 0; i < SAVE_SLOTS; ++i) {
            int slot = i + 1;
            float ry = y0 + i * (rowH + gap);
            bool has = worldInfos_[i].exists;
            bool readable = has && worldInfos_[i].readable;
            // Carte (dessin personnalisé dans renderWorlds, style 99 = non dessiné par drawButton)
            UIButton card; card.id = BTN_WORLD_SLOT_BASE + i; card.style = 99; card.r = {rowX, ry, cardW, rowH};
            card.enabled = true; card.selected = (selectedWorldSlot_ == slot); card.accent = (currentSlot_ == slot);
            uiButtons_.push_back(card);
            float ax = rowX + cardW + 10;
            addButton(BTN_WORLD_PLAY_BASE + i, ax, ry + 22, actW, actH, "Jouer", 3, -1, readable, false);
            addButton(BTN_WORLD_NEW_BASE + i, ax + (actW + actGap), ry + 22, actW, actH, "Nouveau", 3, -1, true, false);
            addButton(BTN_WORLD_DEL_BASE + i, ax + (actW + actGap) * 2, ry + 22, actW, actH, "Suppr.", 3, -1, has, false);
        }
    } else if (state_ == GameState::WorldSeed) {
        const float pw = 560, ph = 452, px = rnd(W * 0.5f - pw * 0.5f), py = rnd(H * 0.5f - ph * 0.5f);
        const float kw = 62, kh = 42, kg = 6;
        const float x0 = rnd(px + pw * 0.5f - (kw * 4 + kg * 3) * 0.5f);
        const float y0 = py + 156;
        const int keys[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0, BTN_SEED_CLEAR, BTN_SEED_RANDOM};
        for (int k = 0; k < 12; ++k) {
            int col = k % 4, row = k / 4;
            int id = keys[k];
            bool digit = id >= 0 && id <= 9;
            std::string label = digit ? std::to_string(id) : (id == BTN_SEED_CLEAR ? "Effacer" : "Hasard");
            addButton(digit ? BTN_SEED_DIGIT_BASE + id : id, x0 + col * (kw + kg), y0 + row * (kh + kg), kw, kh, label, 3, -1, true, !digit);
        }
        addButton(BTN_SEED_OK, rnd(px + pw * 0.5f - 165), py + 312, 330, 46, "Forger ce monde", 0, ICON_STAR, true, true, "");
        addButton(BTN_SEED_BACK, rnd(px + pw * 0.5f - 95), py + 370, 190, 38, "Retour", 0, ICON_ARROW, true, false, "");
    }
}

void Game::addButton(int id, float x, float y, float w, float h, const std::string& label, int style, int icon, bool enabled, bool accent, const std::string& sub) {
    UIButton b; b.id = id; b.r = {x, y, w, h}; b.label = label; b.style = style; b.icon = icon; b.enabled = enabled; b.accent = accent; b.sub = sub;
    uiButtons_.push_back(b);
}

void Game::addSlot(int id, float x, float y, float size, int icon, int count, bool selected, bool enabled) {
    UIButton b; b.id = id; b.style = 1; b.r = {x, y, size, size}; b.icon = icon; b.count = count; b.selected = selected; b.enabled = enabled;
    uiButtons_.push_back(b);
}

void Game::computeTouchButtons() {
    touchButtons_.clear();
    if (state_ != GameState::Playing) return;
    const float W = uiW_, H = uiH_;
    TouchButton c1{TB_ATTACK, W - 76, H - 92, 39, ICON_PICK, "Casser", true, false, 0};
    // icône contextuelle : arme si entité visée
    if (hitEntityValid_) { c1.icon = ICON_SWORD; c1.label = "Attaquer"; c1.color = 0xFFFF8A70u; }
    else if (hit_.hit && hit_.blockId != BLOCK_AIR) c1.icon = ICON_PICK;
    else c1.icon = ICON_SWORD;
    touchButtons_.push_back(c1);


    TouchButton c2{TB_USE, W - 164, H - 156, 30, ICON_HAND, "Poser", true, false, 0};
    if (!inv_.held().empty()) {
        const ItemDef& def = itemDef(inv_.held().id);
        if (def.placeBlock != 0) { c2.icon = int(def.icon); c2.label = "Poser"; }
        else if (def.food > 0 || def.seve > 0) { c2.icon = ICON_FOOD; c2.label = "Manger"; c2.color = 0xFFB8E890u; }
        else { c2.icon = int(def.icon); c2.label = "Objet"; c2.enabled = false; }
    } else { c2.enabled = false; c2.label = "Main"; }
    touchButtons_.push_back(c2);

    TouchButton c3{TB_JUMP, W - 64, H - 184, 29, ICON_ARROW, creative_ ? "Monter" : "Sauter", true, false, 0};
    touchButtons_.push_back(c3);
    if (creative_) {
        TouchButton c4{TB_DESCEND, W - 134, H - 40, 21, ICON_ARROW, "Bas", true, false, 0};
        touchButtons_.push_back(c4);
    }
    if (echoAction_ == EchoAction::WeaveReady || echoAction_ == EchoAction::SurgeReady) {
        TouchButton c5{TB_INTERACT, W - 236, H - 112, 29, ICON_ELAN, echoAction_ == EchoAction::WeaveReady ? "Tisser" : "Élan", true, false, 0xFF7AE8F2u};
        touchButtons_.push_back(c5);
    }
    // Les contrôles tactiles doivent rester visibles même quand un clavier/souris a déjà été vu
    // (mode « Toujours » par défaut) ; le mode Auto masque après 8 s sans toucher.
}

} // namespace aetheria
