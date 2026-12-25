#include "audio_device.hpp"
#include "audio.hpp"
#include <vector>

#if defined(__ANDROID__) && !defined(AETHERIA_HOST)
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#endif

namespace aetheria {

#if defined(__ANDROID__) && !defined(AETHERIA_HOST)

struct AudioDevice::Impl {
    AudioEngine* engine = nullptr;
    SLObjectItf engineObj = nullptr, mixObj = nullptr, playerObj = nullptr;
    SLEngineItf eng = nullptr;
    SLPlayItf play = nullptr;
    SLAndroidSimpleBufferQueueItf queue = nullptr;
    SLVolumeItf volume = nullptr;
    static constexpr int FRAMES = 1024;
    std::vector<int16_t> bufs[2];
    int next = 0;
    bool active = false;

    static void bqCallback(SLAndroidSimpleBufferQueueItf q, void* ctx) {
        (void)q;
        auto* d = static_cast<Impl*>(ctx);
        if (!d || !d->active || !d->engine || !d->queue) return;
        auto& b = d->bufs[d->next];
        d->next ^= 1;
        d->engine->mix(b.data(), FRAMES, 2);
        (*d->queue)->Enqueue(d->queue, b.data(), b.size() * sizeof(int16_t));
    }

    void destroy() {
        active = false;
        if (play) (*play)->SetPlayState(play, SL_PLAYSTATE_STOPPED);
        if (playerObj) { (*playerObj)->Destroy(playerObj); playerObj = nullptr; }
        queue = nullptr; play = nullptr; volume = nullptr;
        if (mixObj) { (*mixObj)->Destroy(mixObj); mixObj = nullptr; }
        if (engineObj) { (*engineObj)->Destroy(engineObj); engineObj = nullptr; }
        eng = nullptr;
    }
};

AudioDevice::AudioDevice() = default;
AudioDevice::~AudioDevice() { stop(); }
bool AudioDevice::running() const { return impl_ && impl_->active; }

bool AudioDevice::start(AudioEngine* engine) {
    stop();
    if (!engine) return false;
    auto* d = new Impl();
    d->engine = engine;
    d->bufs[0].assign(Impl::FRAMES * 2, 0);
    d->bufs[1].assign(Impl::FRAMES * 2, 0);
    impl_ = d;

    bool ok = true;
    if (slCreateEngine(&d->engineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) ok = false;
    if (ok && (*d->engineObj)->Realize(d->engineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) ok = false;
    if (ok && (*d->engineObj)->GetInterface(d->engineObj, SL_IID_ENGINE, &d->eng) != SL_RESULT_SUCCESS) ok = false;
    if (ok && (*d->eng)->CreateOutputMix(d->eng, &d->mixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) ok = false;
    if (ok && (*d->mixObj)->Realize(d->mixObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) ok = false;

    if (ok) {
        SLDataLocator_AndroidSimpleBufferQueue locBq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2};
        SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_44_1, SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                                SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN};
        SLDataSource src = {&locBq, &fmt};
        SLDataLocator_OutputMix locOut = {SL_DATALOCATOR_OUTPUTMIX, d->mixObj};
        SLDataSink sink = {&locOut, nullptr};
        SLInterfaceID ids[] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE, SL_IID_VOLUME};
        SLboolean req[] = {SL_BOOLEAN_TRUE, SL_BOOLEAN_TRUE};
        if ((*d->eng)->CreateAudioPlayer(d->eng, &d->playerObj, &src, &sink, 2, ids, req) != SL_RESULT_SUCCESS) ok = false;
        if (ok && (*d->playerObj)->Realize(d->playerObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) ok = false;
        if (ok && (*d->playerObj)->GetInterface(d->playerObj, SL_IID_PLAY, &d->play) != SL_RESULT_SUCCESS) ok = false;
        if (ok && (*d->playerObj)->GetInterface(d->playerObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &d->queue) != SL_RESULT_SUCCESS) ok = false;
        if (ok && (*d->playerObj)->GetInterface(d->playerObj, SL_IID_VOLUME, &d->volume) != SL_RESULT_SUCCESS) d->volume = nullptr;
        if (ok && (*d->queue)->RegisterCallback(d->queue, &Impl::bqCallback, d) != SL_RESULT_SUCCESS) ok = false;
        if (ok && (*d->play)->SetPlayState(d->play, SL_PLAYSTATE_PLAYING) != SL_RESULT_SUCCESS) ok = false;
    }
    if (ok) {
        d->active = true;
        for (int i = 0; i < 2; ++i) {
            auto& b = d->bufs[d->next]; d->next ^= 1;
            engine->mix(b.data(), Impl::FRAMES, 2);
            if ((*d->queue)->Enqueue(d->queue, b.data(), b.size() * sizeof(int16_t)) != SL_RESULT_SUCCESS) { ok = false; break; }
        }
    }
    if (!ok) { d->destroy(); delete d; impl_ = nullptr; return false; }
    return true;
}

void AudioDevice::stop() {
    if (!impl_) return;
    impl_->destroy();
    delete impl_;
    impl_ = nullptr;
}

#else

struct AudioDevice::Impl { bool active = false; };
AudioDevice::AudioDevice() = default;
AudioDevice::~AudioDevice() { stop(); }
bool AudioDevice::running() const { return impl_ && impl_->active; }
bool AudioDevice::start(AudioEngine* engine) {
    (void)engine;
    stop();
    impl_ = new Impl();
    impl_->active = true;
    return true;
}
void AudioDevice::stop() {
    if (!impl_) return;
    delete impl_;
    impl_ = nullptr;
}

#endif

} // namespace aetheria
