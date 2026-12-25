#pragma once
namespace aetheria {
class AudioEngine;
// Sortie audio concrète : OpenSL ES sur Android, silencieuse sur l'hôte (les tests vérifient le mixeur).
class AudioDevice {
public:
    AudioDevice();
    ~AudioDevice();
    bool start(AudioEngine* engine);
    void stop();
    bool running() const;
private:
    struct Impl;
    Impl* impl_ = nullptr;
};
} // namespace aetheria
