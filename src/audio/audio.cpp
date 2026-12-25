#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include "../core/math.hpp"

namespace aetheria {

namespace {

struct Synth {
    int rate;
    std::vector<float> buf;
    explicit Synth(int r, float seconds) : rate(r), buf(size_t(r * seconds) + 8, 0.0f) {}
    void ensure(float t) {
        size_t need = size_t(std::max(0.0f, t) * rate) + 2;
        if (buf.size() < need) buf.resize(need, 0.0f);
    }
    float wave(int type, float phase) {
        float p = phase - std::floor(phase);
        switch (type) {
            case 0: return std::sin(2.0f * PI * p);
            case 1: return p < 0.5f ? 1.0f : -1.0f;
            case 2: return 2.0f * p - 1.0f;
            case 3: return p < 0.25f ? p * 4.0f : (p < 0.75f ? 2.0f - p * 4.0f : p * 4.0f - 4.0f);
            default: return std::sin(2.0f * PI * p);
        }
    }
    // Onde avec glissement de fréquence f0→f1, enveloppe attaque/déclin exponentiel.
    void tone(float t0, float dur, float f0, float f1, float amp, int type = 0, float attack = 0.005f, float curve = 1.0f, float vibratoHz = 0, float vibratoAmt = 0, float decayPow = 1.0f) {
        ensure(t0 + dur);
        size_t start = size_t(std::max(0.0f, t0) * rate);
        size_t n = size_t(dur * rate);
        float phase = 0;
        for (size_t i = 0; i < n; ++i) {
            float u = float(i) / float(n);
            float f = lerpf(f0, f1, std::pow(u, curve));
            if (vibratoHz > 0) f *= 1.0f + vibratoAmt * std::sin(2.0f * PI * vibratoHz * float(i) / rate);
            phase += f / float(rate);
            float env = 1.0f;
            float tt = float(i) / rate;
            if (tt < attack) env = tt / std::max(attack, 1e-4f);
            env *= std::pow(1.0f - u, decayPow * 0.8f);
            float fadeOut = std::min(1.0f, float(n - i) / (0.004f * rate));
            env *= fadeOut;
            if (start + i < buf.size()) buf[start + i] += wave(type, phase) * amp * env;
        }
    }
    // Bruit filtré passe-bas (coef 0..1) avec enveloppe.
    void noise(float t0, float dur, float amp, float lpCoef = 0.25f, uint32_t seed = 1, float attack = 0.004f, float decayPow = 1.0f, float hpCoef = 0.0f) {
        ensure(t0 + dur);
        size_t start = size_t(std::max(0.0f, t0) * rate);
        size_t n = size_t(dur * rate);
        uint32_t s = seed * 2654435761u + 12345u;
        float lp = 0, hp = 0;
        for (size_t i = 0; i < n; ++i) {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            float white = float(int32_t(s)) / 2147483648.0f;
            lp += (white - lp) * lpCoef;
            float v = lp;
            if (hpCoef > 0) { hp += (v - hp) * hpCoef; v = v - hp; }
            float u = float(i) / float(n);
            float tt = float(i) / rate;
            float env = tt < attack ? tt / std::max(attack, 1e-4f) : 1.0f;
            env *= std::pow(1.0f - u, decayPow * 0.8f);
            env *= std::min(1.0f, float(n - i) / (0.004f * rate));
            if (start + i < buf.size()) buf[start + i] += v * amp * env;
        }
    }
    std::vector<int16_t> finish(float gain = 1.0f) {
        float peak = 0.0001f;
        for (float v : buf) peak = std::max(peak, std::fabs(v));
        float k = 0.86f * gain / peak;
        std::vector<int16_t> out(buf.size());
        for (size_t i = 0; i < buf.size(); ++i) {
            float v = clampf(buf[i] * k, -1.0f, 1.0f);
            out[i] = int16_t(std::lround(v * 32767.0f));
        }
        // coupe le silence final
        size_t end = out.size();
        while (end > 0 && std::abs(int(out[end - 1])) < 8) --end;
        out.resize(std::min(out.size(), end + 32));
        return out;
    }
};

} // namespace

void AudioEngine::buildSounds() {
    sounds_.assign(SND_COUNT, {});
    int r = rate_;
    { Synth s(r, 0.08f); s.tone(0.0f, 0.06f, 880, 1320, 0.5f, 0, 0.003f, 0.6f, 0, 0, 1.6f); sounds_[SND_UI] = s.finish(0.8f); }
    { Synth s(r, 0.14f); s.noise(0.0f, 0.11f, 0.5f, 0.10f, 11, 0.004f, 1.5f); s.tone(0.0f, 0.07f, 105, 70, 0.5f, 0, 0.004f, 0.8f, 0, 0, 1.5f); sounds_[SND_STEP] = s.finish(0.55f); }
    { Synth s(r, 0.26f); s.noise(0.0f, 0.22f, 0.8f, 0.22f, 21, 0.003f, 1.2f); s.tone(0.0f, 0.14f, 170, 70, 0.7f, 0, 0.003f, 0.7f, 0, 0, 1.6f); sounds_[SND_BREAK] = s.finish(0.85f); }
    { Synth s(r, 0.14f); s.tone(0.0f, 0.1f, 190, 95, 0.7f, 0, 0.003f, 0.7f, 0, 0, 1.8f); s.noise(0.0f, 0.06f, 0.4f, 0.18f, 31, 0.002f, 1.6f); sounds_[SND_PLACE] = s.finish(0.75f); }
    { Synth s(r, 0.16f); s.tone(0.0f, 0.06f, 700, 760, 0.5f, 3, 0.003f, 1.0f, 0, 0, 1.0f); s.tone(0.055f, 0.08f, 1040, 1400, 0.55f, 3, 0.003f, 1.0f, 0, 0, 1.2f); sounds_[SND_PICKUP] = s.finish(0.75f); }
    { Synth s(r, 0.34f); s.tone(0.0f, 0.1f, 523, 523, 0.5f, 3, 0.003f, 1, 0, 0, 1.1f); s.tone(0.085f, 0.1f, 659, 659, 0.5f, 3, 0.003f, 1, 0, 0, 1.1f); s.tone(0.17f, 0.13f, 784, 1047, 0.55f, 3, 0.003f, 1, 0, 0, 1.0f); sounds_[SND_CRAFT] = s.finish(0.8f); }
    { Synth s(r, 0.34f); for (int k = 0; k < 4; ++k) s.noise(0.02f + k * 0.07f, 0.06f, 0.6f, 0.32f, 41 + k * 7, 0.004f, 1.4f); sounds_[SND_EAT] = s.finish(0.65f); }
    { Synth s(r, 0.32f); s.tone(0.0f, 0.26f, 340, 105, 0.7f, 2, 0.003f, 0.8f, 22, 0.05f, 1.1f); s.noise(0.0f, 0.14f, 0.5f, 0.4f, 51, 0.002f, 1.4f); sounds_[SND_HURT] = s.finish(0.85f); }
    { Synth s(r, 1.05f); s.noise(0.0f, 0.8f, 0.25f, 0.08f, 61, 0.05f, 0.6f, 0.02f); const float notes[5] = {523, 659, 784, 1047, 1319}; for (int k = 0; k < 5; ++k) { s.tone(0.02f + k * 0.11f, 0.36f, notes[k], notes[k], 0.5f, 0, 0.004f, 1, 0, 0, 2.2f); s.tone(0.02f + k * 0.11f, 0.3f, notes[k] * 2.0f, notes[k] * 2.0f, 0.22f, 0, 0.004f, 1, 0, 0, 2.4f); } sounds_[SND_WEAVE] = s.finish(0.9f); }
    { Synth s(r, 0.8f); s.tone(0.0f, 0.34f, 200, 1500, 0.5f, 0, 0.02f, 0.7f, 9, 0.03f, 0.5f); s.tone(0.3f, 0.3f, 1500, 280, 0.4f, 0, 0.01f, 0.8f, 6, 0.03f, 0.8f); s.tone(0.5f, 0.22f, 1800, 2400, 0.3f, 0, 0.003f, 1, 0, 0, 1.6f); s.noise(0.0f, 0.5f, 0.25f, 0.1f, 71, 0.05f, 0.7f, 0.01f); sounds_[SND_TELEPORT] = s.finish(0.85f); }
    { Synth s(r, 0.42f); s.tone(0.0f, 0.34f, 400, 330, 0.6f, 0, 0.02f, 1.0f, 14, 0.045f, 1.1f); s.tone(0.0f, 0.3f, 800, 660, 0.18f, 0, 0.02f, 1.0f, 14, 0.045f, 1.3f); s.noise(0.0f, 0.1f, 0.25f, 0.2f, 81, 0.02f, 1.2f); sounds_[SND_MOB_TROTTER] = s.finish(0.6f); }
    { Synth s(r, 0.24f); s.tone(0.0f, 0.18f, 560, 250, 0.6f, 0, 0.004f, 0.8f, 18, 0.04f, 1.3f); sounds_[SND_MOB_HURT] = s.finish(0.75f); }
    { Synth s(r, 0.55f); s.tone(0.0f, 0.45f, 100, 68, 0.6f, 2, 0.03f, 1.0f, 17, 0.08f, 1.2f); s.noise(0.0f, 0.42f, 0.45f, 0.14f, 91, 0.04f, 1.0f, 0.03f); s.tone(0.0f, 0.4f, 140, 95, 0.25f, 1, 0.03f, 1.0f, 22, 0.1f, 1.3f); sounds_[SND_MOB_RODEUR] = s.finish(0.75f); }
    { Synth s(r, 0.48f); s.tone(0.0f, 0.4f, 1300, 480, 0.55f, 2, 0.01f, 0.7f, 26, 0.06f, 1.0f); s.noise(0.0f, 0.35f, 0.3f, 0.45f, 101, 0.01f, 1.2f); sounds_[SND_MOB_VOLANCIEL] = s.finish(0.7f); }
    { Synth s(r, 0.3f); s.tone(0.0f, 0.12f, 1568, 1568, 0.45f, 0, 0.003f, 1, 0, 0, 1.8f); s.tone(0.09f, 0.16f, 2093, 2093, 0.4f, 0, 0.003f, 1, 0, 0, 2.0f); s.tone(0.0f, 0.12f, 3136, 3136, 0.15f, 0, 0.003f, 1, 0, 0, 2.2f); sounds_[SND_MOB_LUMI] = s.finish(0.55f); }
    { Synth s(r, 0.16f); s.tone(0.0f, 0.13f, 115, 55, 0.8f, 0, 0.003f, 0.8f, 0, 0, 1.6f); s.noise(0.0f, 0.07f, 0.4f, 0.12f, 111, 0.002f, 1.5f); sounds_[SND_LAND] = s.finish(0.7f); }
    { Synth s(r, 0.42f); s.noise(0.0f, 0.36f, 0.8f, 0.2f, 121, 0.03f, 1.0f, 0.035f); s.noise(0.02f, 0.25f, 0.4f, 0.5f, 122, 0.02f, 1.1f, 0.1f); sounds_[SND_SPLASH] = s.finish(0.7f); }
    { Synth s(r, 0.16f); s.noise(0.0f, 0.13f, 0.7f, 0.3f, 131, 0.025f, 1.1f, 0.22f); sounds_[SND_SWING] = s.finish(0.5f); }
    { Synth s(r, 0.36f); s.noise(0.0f, 0.3f, 0.5f, 0.6f, 141, 0.01f, 1.0f, 0.12f); s.tone(0.0f, 0.3f, 1400, 520, 0.4f, 0, 0.005f, 0.8f, 24, 0.04f, 1.0f); sounds_[SND_FREEZE] = s.finish(0.65f); }
    { Synth s(r, 0.22f); s.tone(0.0f, 0.07f, 190, 170, 0.5f, 1, 0.003f, 1, 0, 0, 0.7f); s.tone(0.09f, 0.09f, 150, 130, 0.5f, 1, 0.003f, 1, 0, 0, 0.7f); sounds_[SND_DENY] = s.finish(0.55f); }
}

void AudioEngine::init(int sampleRate) {
    rate_ = sampleRate > 8000 ? sampleRate : 44100;
    for (auto& v : voices_) v = {};
    nextVoice_ = 0;
    buildSounds();
}

void AudioEngine::shutdown() {
    std::lock_guard<std::mutex> lk(mutex_);
    sounds_.clear();
    for (auto& v : voices_) v = {};
}

void AudioEngine::play(int sound, float volume, float pitch) {
    if (sound < 0 || sound >= int(sounds_.size()) || sounds_[sound].empty()) return;
    std::lock_guard<std::mutex> lk(mutex_);
    // voix libre ou volée (round-robin)
    int idx = -1;
    for (int i = 0; i < MAX_VOICES; ++i) if (voices_[i].sound < 0) { idx = i; break; }
    if (idx < 0) { idx = nextVoice_; nextVoice_ = (nextVoice_ + 1) % MAX_VOICES; }
    Voice& v = voices_[idx];
    v.sound = sound; v.pos = 0.0f; v.step = clampf(pitch, 0.25f, 4.0f); v.vol = clampf(volume, 0.0f, 1.5f);
}

void AudioEngine::stopAll() {
    std::lock_guard<std::mutex> lk(mutex_);
    for (auto& v : voices_) v.sound = -1;
}

void AudioEngine::mix(int16_t* out, int frames, int channels) {
    for (int i = 0; i < frames * channels; ++i) out[i] = 0;
    std::unique_lock<std::mutex> lk(mutex_, std::try_to_lock);
    if (!lk.owns_lock()) return;
    float acc[2] = {0, 0};
    for (int c = 0; c < 2; ++c) {
        (void)c;
        float sum = 0;
        // mélange en flottant par trame
        (void)sum;
    }
    (void)acc;
    // On mélange voix par voix dans un tampon flottant pour éviter les saturations.
    static thread_local std::vector<float> mixBuf;
    mixBuf.assign(size_t(frames), 0.0f);
    for (auto& v : voices_) {
        if (v.sound < 0) continue;
        const auto& pcm = sounds_[v.sound];
        float pos = v.pos;
        for (int i = 0; i < frames; ++i) {
            size_t idx = size_t(pos);
            if (idx + 1 >= pcm.size()) { v.sound = -1; break; }
            float frac = pos - float(idx);
            float a = float(pcm[idx]), b = float(pcm[idx + 1]);
            mixBuf[size_t(i)] += (a + (b - a) * frac) * v.vol / 32768.0f;
            pos += v.step;
        }
        v.pos = pos;
    }
    for (int i = 0; i < frames; ++i) {
        float s = clampf(mixBuf[size_t(i)], -1.0f, 1.0f);
        int16_t v16 = int16_t(std::lround(s * 32767.0f));
        for (int c = 0; c < channels; ++c) out[i * channels + c] = v16;
    }
}

} // namespace aetheria
