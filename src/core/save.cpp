#include "save.hpp"
#include <cstdio>
#include <cstring>

namespace aetheria {

uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

namespace {
struct Writer {
    std::vector<uint8_t> buf;
    void u8(uint8_t v) { buf.push_back(v); }
    void u16(uint16_t v) { buf.push_back(uint8_t(v)); buf.push_back(uint8_t(v >> 8)); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) buf.push_back(uint8_t(v >> (i * 8))); }
    void i32(int32_t v) { u32(uint32_t(v)); }
    void f32(float v) { uint32_t x; std::memcpy(&x, &v, 4); u32(x); }
};
struct Reader {
    const std::vector<uint8_t>& buf;
    size_t pos = 0;
    bool ok = true;
    explicit Reader(const std::vector<uint8_t>& b) : buf(b) {}
    bool need(size_t n) { if (pos + n > buf.size()) { ok = false; return false; } return true; }
    uint8_t u8() { if (!need(1)) return 0; return buf[pos++]; }
    uint16_t u16() { if (!need(2)) return 0; uint16_t v = uint16_t(buf[pos]) | uint16_t(buf[pos + 1]) << 8; pos += 2; return v; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(buf[pos + i]) << (i * 8); pos += 4; return v; }
    int32_t i32() { return int32_t(u32()); }
    float f32() { uint32_t x = u32(); float f; std::memcpy(&f, &x, 4); return f; }
};
} // namespace

std::vector<uint8_t> serializeSave(const SaveData& d) {
    Writer w;
    w.u32(SAVE_MAGIC);
    w.u32(SAVE_VERSION);
    w.u32(d.seed);
    w.f32(d.timeOfDay);
    w.u32(d.dayCount);
    w.f32(d.playerPos.x); w.f32(d.playerPos.y); w.f32(d.playerPos.z);
    w.f32(d.yaw); w.f32(d.pitch);
    w.f32(d.health); w.f32(d.food); w.f32(d.seve); w.f32(d.cold);
    w.f32(d.spawnPos.x); w.f32(d.spawnPos.y); w.f32(d.spawnPos.z);
    w.u8(d.creative ? 1 : 0);
    w.u8(d.tiers.pick); w.u8(d.tiers.sword); w.u8(d.tiers.armor);
    w.u8(d.selected);
    for (const auto& s : d.slots) { w.u16(s.id); w.u16(s.count); }
    w.u32(uint32_t(d.edits.size()));
    for (const auto& e : d.edits) { w.i32(e.x); w.i32(e.y); w.i32(e.z); w.u8(e.block); }
    w.u32(uint32_t(d.beacons.size()));
    for (const auto& b : d.beacons) {
        w.i32(b.pos.x); w.i32(b.pos.y); w.i32(b.pos.z);
        w.u32(uint32_t(b.links.size()));
        for (const auto& l : b.links) { w.i32(l.x); w.i32(l.y); w.i32(l.z); }
    }
    uint32_t crc = crc32(w.buf.data(), w.buf.size());
    w.u32(crc);
    return w.buf;
}

bool deserializeSave(const std::vector<uint8_t>& bytes, SaveData& out, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    if (bytes.size() < 12) return fail("fichier trop court");
    uint32_t storedCrc = 0;
    std::memcpy(&storedCrc, &bytes[bytes.size() - 4], 4);
    uint32_t calcCrc = crc32(bytes.data(), bytes.size() - 4);
    if (storedCrc != calcCrc) return fail("somme de contrôle CRC invalide");
    Reader r(bytes);
    if (r.u32() != SAVE_MAGIC) return fail("signature invalide");
    uint32_t ver = r.u32();
    if (ver != SAVE_VERSION) return fail("version de sauvegarde non prise en charge");
    SaveData d;
    d.seed = r.u32(); d.timeOfDay = r.f32(); d.dayCount = r.u32();
    d.playerPos = {r.f32(), r.f32(), r.f32()};
    d.yaw = r.f32(); d.pitch = r.f32();
    d.health = r.f32(); d.food = r.f32(); d.seve = r.f32(); d.cold = r.f32();
    d.spawnPos = {r.f32(), r.f32(), r.f32()};
    d.creative = r.u8() != 0;
    d.tiers.pick = r.u8(); d.tiers.sword = r.u8(); d.tiers.armor = r.u8();
    d.selected = r.u8();
    if (!r.ok) return fail("données joueur tronquées");
    if (d.selected >= Inventory::HOTBAR) d.selected = 0;
    for (auto& s : d.slots) { s.id = r.u16(); s.count = r.u16(); if (s.id >= ITEM_COUNT) { s.id = 0; s.count = 0; } }
    if (!r.ok) return fail("inventaire tronqué");
    uint32_t editCount = r.u32();
    if (editCount > 2000000u) return fail("trop de modifications");
    d.edits.reserve(editCount);
    for (uint32_t i = 0; i < editCount && r.ok; ++i) {
        EditEntry e; e.x = r.i32(); e.y = r.i32(); e.z = r.i32(); e.block = r.u8();
        if (e.block >= BLOCK_COUNT) return fail("bloc de modification invalide");
        d.edits.push_back(e);
    }
    uint32_t beaconCount = r.u32();
    if (beaconCount > 100000u) return fail("trop de balises");
    for (uint32_t i = 0; i < beaconCount && r.ok; ++i) {
        SavedBeacon b;
        b.pos = {r.i32(), r.i32(), r.i32()};
        uint32_t linkCount = r.u32();
        if (linkCount > 1000u) return fail("trop de liens");
        for (uint32_t k = 0; k < linkCount && r.ok; ++k) b.links.push_back({r.i32(), r.i32(), r.i32()});
        d.beacons.push_back(std::move(b));
    }
    if (!r.ok) return fail("données tronquées");
    // r.pos doit avoir atteint exactement bytes.size() - 4
    if (r.pos != bytes.size() - 4) return fail("octets excédentaires en fin de fichier");
    // Assainir les valeurs
    if (d.health <= 0) d.health = 100;
    d.health = clampf(d.health, 0, 100);
    d.food = clampf(d.food, 0, 100);
    d.seve = clampf(d.seve, 0, 100);
    d.cold = clampf(d.cold, 0, 100);
    if (d.tiers.pick > 3) d.tiers.pick = 3;
    if (d.tiers.sword > 3) d.tiers.sword = 3;
    if (d.tiers.armor > 3) d.tiers.armor = 3;
    d.timeOfDay = d.timeOfDay - std::floor(d.timeOfDay);
    out = std::move(d);
    return true;
}

bool writeSaveFile(const std::string& path, const SaveData& d, std::string* err) {
    std::vector<uint8_t> bytes = serializeSave(d);
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) { if (err) *err = "impossible d'ouvrir le fichier de sauvegarde"; return false; }
    size_t written = std::fwrite(bytes.data(), 1, bytes.size(), f);
    bool ok = (written == bytes.size());
    if (std::fclose(f) != 0) ok = false;
    if (!ok) { std::remove(tmp.c_str()); if (err) *err = "échec d'écriture de la sauvegarde"; return false; }
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) { std::remove(tmp.c_str()); if (err) *err = "échec du renommage de la sauvegarde"; return false; }
    return true;
}

bool readSaveFile(const std::string& path, SaveData& out, std::string* err) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { if (err) *err = "aucune sauvegarde"; return false; }
    std::fseek(f, 0, SEEK_END);
    long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 64 * 1024 * 1024) { std::fclose(f); if (err) *err = "taille de sauvegarde invalide"; return false; }
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    size_t rd = std::fread(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    if (rd != bytes.size()) { if (err) *err = "lecture incomplète"; return false; }
    return deserializeSave(bytes, out, err);
}

} // namespace aetheria
