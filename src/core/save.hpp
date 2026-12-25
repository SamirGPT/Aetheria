#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "world.hpp"
#include "inventory.hpp"

namespace aetheria {

constexpr uint32_t SAVE_VERSION = 1;
constexpr uint32_t SAVE_MAGIC = 0x48544541u; // "AETH" en little-endian

struct SavedBeacon {
    BlockPos pos;
    std::vector<BlockPos> links;
};

struct SaveData {
    uint32_t seed = 0;
    float timeOfDay = 0.3f;
    uint32_t dayCount = 1;
    Vec3 playerPos{0, 50, 0};
    float yaw = 0, pitch = 0;
    float health = 100, food = 100, seve = 100, cold = 0;
    Vec3 spawnPos{0, 50, 0};
    bool creative = false;
    Tiers tiers;
    uint8_t selected = 0;
    std::array<ItemStack, Inventory::SLOTS> slots{};
    std::vector<EditEntry> edits;
    std::vector<SavedBeacon> beacons;
};

uint32_t crc32(const uint8_t* data, size_t len);
std::vector<uint8_t> serializeSave(const SaveData& d);
bool deserializeSave(const std::vector<uint8_t>& bytes, SaveData& out, std::string* err = nullptr);
bool writeSaveFile(const std::string& path, const SaveData& d, std::string* err = nullptr);
bool readSaveFile(const std::string& path, SaveData& out, std::string* err = nullptr);

} // namespace aetheria
