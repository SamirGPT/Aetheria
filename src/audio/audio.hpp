#pragma once
#include <cstdint>
#include <mutex>
#include <vector>

namespace aetheria {

enum SoundId : int {
    SND_UI = 0, SND_STEP, SND_BREAK, SND_PLACE, SND_PICKUP, SND_CRAFT, SND_EAT, SND_HURT, SND_WEAVE, SND_TELEPORT,
    SND_MOB_TROTTER, SND_MOB_HURT, SND_MOB_RODEUR, SND_MOB_VOLANCIEL, SND_MOB_LUMI, SND_LAND, SND_SPLASH, SND_SWING,
    SND_FREEZE, SND_DENY, SND_COUNT
};

// Mixeur logiciel : toutes les sources sonores sont synthétisées par code au démarrage.
class AudioEngine {
public:
    void init(int sampleRate = 44100);
    void shutdown();
    void play(int sound, float volume = 1.0f, float pitch = 1.0f);
    // Remplit un tampon entrelacé (1 ou 2 canaux) en PCM 16 bits signé.
    void mix(int16_t* out, int frames, int channels);
    int sampleRate() const { return rate_; }
    bool hasSound(int id) const { return id >= 0 && id < int(sounds_.size()) && !sounds_[id].empty(); }
    size_t soundSamples(int id) const { return (id >= 0 && id < int(sounds_.size())) ? sounds_[id].size() : 0; }
    size_t soundBytes() const { size_t n = 0; for (auto& s : sounds_) n += s.size() * 2; return n; }
    void stopAll();
private:
    struct Voice { int sound = -1; float pos = 0, step = 1, vol = 1; };
    static constexpr int MAX_VOICES = 16;
    int rate_ = 44100;
    std::vector<std::vector<int16_t>> sounds_;
    Voice voices_[MAX_VOICES]{};
    int nextVoice_ = 0;
    std::mutex mutex_;
    void buildSounds();
};

} // namespace aetheria
