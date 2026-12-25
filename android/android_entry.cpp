// AETHERIA — glue NativeActivity (aucune classe Java, android:hasCode="false").
// Thread principal (UI Android) : callbacks de cycle de vie + entrées.
// Thread de rendu : EGL/GLES3 + Game::frame().
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <android/window.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <jni.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "core/input.hpp"
#include "game/game.hpp"

#define ALOG_TAG "Aetheria"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, ALOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, ALOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, ALOG_TAG, __VA_ARGS__)

using namespace aetheria;

namespace {

struct App {
    ANativeActivity* activity = nullptr;

    // Correspondance identifiant Android stable (pointerId) → slot tactile Aetheria (0..9).
    // Android réutilise les pointerId et peut dépasser 9 : les slots restent stables pour
    // chaque doigt, y compris quand un autre doigt se lève (multi-touch joystick + regard).
    // Accédé uniquement depuis le thread de lecture de la file d'entrée.
    std::array<int32_t, 10> ptrSlotPid{};
    App() { ptrSlotPid.fill(-1); }

    // Fenêtre (protégée par winMutex)
    std::mutex winMutex;
    ANativeWindow* window = nullptr;
    int winW = 0, winH = 0;

    // Cycle de vie
    std::atomic<bool> running{true};
    std::atomic<bool> paused{false};
    std::atomic<bool> destroyed{false};

    // File d'entrée
    std::mutex inputMutex;
    AInputQueue* queue = nullptr;
    std::atomic<bool> inputRunning{false};
    std::thread inputThread;

    Input input;
    std::string saveDir;
    std::thread renderThread;
};

// ---------------------------------------------------------------------------
// JNI : mode immersif plein écran (collage sticky) + écran maintenu allumé.
// ---------------------------------------------------------------------------
void applyImmersive(JNIEnv* env, jobject activityObj) {
    if (!env || !activityObj) return;
    jclass actCls = env->GetObjectClass(activityObj);
    if (!actCls) return;
    jmethodID getWindow = env->GetMethodID(actCls, "getWindow", "()Landroid/view/Window;");
    if (getWindow) {
        jobject win = env->CallObjectMethod(activityObj, getWindow);
        if (win) {
            jclass winCls = env->GetObjectClass(win);
            if (winCls) {
                jmethodID addFlags = env->GetMethodID(winCls, "addFlags", "(I)V");
                if (addFlags) env->CallVoidMethod(win, addFlags, 128 /* FLAG_KEEP_SCREEN_ON */);
                jmethodID getDecor = env->GetMethodID(winCls, "getDecorView", "()Landroid/view/View;");
                if (getDecor) {
                    jobject decor = env->CallObjectMethod(win, getDecor);
                    if (decor) {
                        jclass viewCls = env->GetObjectClass(decor);
                        if (viewCls) {
                            jmethodID setVis = env->GetMethodID(viewCls, "setSystemUiVisibility", "(I)V");
                            if (setVis) env->CallVoidMethod(decor, setVis, 0x1706 /* immersive sticky */);
                            jmethodID setKeep = env->GetMethodID(viewCls, "setKeepScreenOn", "(Z)V");
                            if (setKeep) env->CallVoidMethod(decor, setKeep, JNI_TRUE);
                            env->DeleteLocalRef(viewCls);
                        }
                        env->DeleteLocalRef(decor);
                    }
                }
                env->DeleteLocalRef(winCls);
            }
            env->DeleteLocalRef(win);
        }
    }
    env->DeleteLocalRef(actCls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void applyImmersiveFromThread(ANativeActivity* a) {
    if (!a || !a->vm || !a->clazz) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (a->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (a->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }
    applyImmersive(env, a->clazz);
    if (attached) a->vm->DetachCurrentThread();
}

// ---------------------------------------------------------------------------
// Conversion des événements Android → RawEvent Aetheria
// ---------------------------------------------------------------------------
int slotForPointerId(App* app, int32_t pid, bool allocate) {
    for (int s = 0; s < 10; ++s) if (app->ptrSlotPid[s] == pid) return s;
    if (!allocate) return -1;
    for (int s = 0; s < 10; ++s) {
        if (app->ptrSlotPid[s] < 0) { app->ptrSlotPid[s] = pid; return s; }
    }
    return -1;
}
void releasePointerId(App* app, int32_t pid) {
    for (int s = 0; s < 10; ++s) if (app->ptrSlotPid[s] == pid) app->ptrSlotPid[s] = -1;
}
void releaseAllPointerIds(App* app) { app->ptrSlotPid.fill(-1); }

int32_t handleInputEvent(App* app, AInputEvent* ev) {
    if (!ev) return 0;
    const int32_t type = AInputEvent_getType(ev);
    if (type == AINPUT_EVENT_TYPE_KEY) {
        const int32_t action = AKeyEvent_getAction(ev);
        const int32_t kc = AKeyEvent_getKeyCode(ev);
        if (AKeyEvent_getRepeatCount(ev) > 0) return 1;
        RawEvent r;
        r.type = (action == AKEY_EVENT_ACTION_DOWN) ? RawType::KeyDown : RawType::KeyUp;
        r.keyCode = kc;
        r.metaState = AKeyEvent_getMetaState(ev);
        // Volume : laisser le système gérer.
        if (kc == AKEYCODE_VOLUME_UP || kc == AKEYCODE_VOLUME_DOWN || kc == AKEYCODE_VOLUME_MUTE || kc == AKEYCODE_POWER) return 0;
        app->input.push(r);
        return 1;
    }
    if (type == AINPUT_EVENT_TYPE_MOTION) {
        const int32_t source = AInputEvent_getSource(ev);
        const int32_t action = AMotionEvent_getAction(ev);
        const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;

        // --- manette
        if (motionSourceIsGamepad(source)) {
            RawEvent r;
            r.type = RawType::GamepadMotion;
            r.axes[GPAX_X] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_X, 0);
            r.axes[GPAX_Y] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_Y, 0);
            r.axes[GPAX_Z] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_Z, 0);
            r.axes[GPAX_RZ] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_RZ, 0);
            r.axes[GPAX_RX] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_RX, 0);
            r.axes[GPAX_RY] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_RY, 0);
            r.axes[GPAX_HATX] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_HAT_X, 0);
            r.axes[GPAX_HATY] = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_HAT_Y, 0);
            app->input.push(r);
            return 1;
        }

        // --- souris / trackpad (masque complet : le tactile partage le bit 0x2)
        if (motionSourceIsMouse(source)) {
            RawEvent r;
            r.type = RawType::Motion;
            r.mouse = true;
            r.action = 2;
            r.numPointers = 1;
            r.pointers[0] = {0, AMotionEvent_getX(ev, 0), AMotionEvent_getY(ev, 0)};
            int32_t bs = AMotionEvent_getButtonState(ev);
            int32_t mapped = 0;
            if (bs & AMOTION_EVENT_BUTTON_PRIMARY) mapped |= 1;
            if (bs & AMOTION_EVENT_BUTTON_SECONDARY) mapped |= 2;
            if (bs & AMOTION_EVENT_BUTTON_TERTIARY) mapped |= 4;
            // Certains ACTION_DOWN/UP de souris n'exposent pas encore le buttonState : compléter avec l'action.
            if (masked == AMOTION_EVENT_ACTION_DOWN && (AMotionEvent_getButtonState(ev) & 0x1f) == 0) mapped |= 1;
            if (masked == AMOTION_EVENT_ACTION_UP && mapped == 0) mapped = 0;
            r.buttonState = mapped;
            // La position absolue fournit déjà le déplacement ; AXIS_RELATIVE_X/Y s'y ajouterait
            // et doublerait la rotation de la caméra sur les appareils qui exposent les deux.
            r.relativeX = 0;
            r.relativeY = 0;
            app->input.push(r);
            return 1;
        }

        // --- tactile (et stylet traité comme tactile)
        RawEvent r;
        r.type = RawType::Motion;
        r.mouse = false;
        const int changedIndex = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        size_t n = AMotionEvent_getPointerCount(ev);
        if (n > 10) n = 10;
        r.numPointers = int32_t(n);
        if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            r.action = 0;
            int changedSlot = -1;
            for (size_t i = 0; i < n; ++i) {
                int32_t pid = AMotionEvent_getPointerId(ev, i);
                int slot = slotForPointerId(app, pid, true);
                if (slot < 0) slot = int(i) % 10;
                if (int(i) == changedIndex) changedSlot = slot;
                r.pointers[i] = {slot, AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i)};
            }
            r.changedIndex = changedSlot >= 0 ? changedSlot : 0;
        } else if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_POINTER_UP) {
            r.action = 1;
            int changedSlot = -1;
            for (size_t i = 0; i < n; ++i) {
                int32_t pid = AMotionEvent_getPointerId(ev, i);
                int slot = slotForPointerId(app, pid, false);
                if (slot < 0) slot = int(i) % 10;
                if (int(i) == changedIndex) changedSlot = slot;
                r.pointers[i] = {slot, AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i)};
            }
            r.changedIndex = changedSlot >= 0 ? changedSlot : 0;
            if (size_t(changedIndex) < size_t(AMotionEvent_getPointerCount(ev))) {
                releasePointerId(app, AMotionEvent_getPointerId(ev, changedIndex));
            }
        } else if (masked == AMOTION_EVENT_ACTION_MOVE) {
            r.action = 2;
            r.changedIndex = 0;
            for (size_t i = 0; i < n; ++i) {
                int32_t pid = AMotionEvent_getPointerId(ev, i);
                int slot = slotForPointerId(app, pid, true);
                if (slot < 0) slot = int(i) % 10;
                r.pointers[i] = {slot, AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i)};
            }
        } else {
            r.action = 5; // cancel / outside
            for (size_t i = 0; i < n; ++i) r.pointers[i] = {int32_t(i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i)};
            releaseAllPointerIds(app);
        }
        app->input.push(r);
        return 1;
    }
    return 0;
}

void drainInputQueue(App* app, AInputQueue* q) {
    AInputEvent* ev = nullptr;
    while (AInputQueue_getEvent(q, &ev) >= 0) {
        if (AInputQueue_preDispatchEvent(q, ev)) continue;
        int32_t handled = handleInputEvent(app, ev);
        AInputQueue_finishEvent(q, ev, handled);
    }
}

int inputLooperCallback(int /*fd*/, int /*events*/, void* data) {
    struct Ctx { App* app; AInputQueue* q; }* ctx = static_cast<Ctx*>(data);
    drainInputQueue(ctx->app, ctx->q);
    return 1;
}

void inputThreadMain(App* app, AInputQueue* q) {
    ALooper* looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    if (!looper) return;
    struct Ctx { App* app; AInputQueue* q; } ctx{app, q};
    AInputQueue_attachLooper(q, looper, 1, inputLooperCallback, &ctx);
    while (app->inputRunning.load(std::memory_order_acquire)) {
        int outFd = 0, outEvents = 0; void* outData = nullptr;
        ALooper_pollOnce(60, &outFd, &outEvents, &outData);
    }
    AInputQueue_detachLooper(q);
    drainInputQueue(app, q);
}

// ---------------------------------------------------------------------------
// EGL
// ---------------------------------------------------------------------------
struct EglCtx {
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLConfig cfg = nullptr;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLSurface surf = EGL_NO_SURFACE;
    int w = 0, h = 0;

    bool initDisplay() {
        if (dpy != EGL_NO_DISPLAY) return true;
        dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (dpy == EGL_NO_DISPLAY) return false;
        EGLint maj = 0, min = 0;
        if (!eglInitialize(dpy, &maj, &min)) { dpy = EGL_NO_DISPLAY; return false; }
        EGLint attr[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
            EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
            EGL_NONE
        };
        EGLint n = 0;
        if (!eglChooseConfig(dpy, attr, &cfg, 1, &n) || n < 1) {
            EGLint attr2[] = {
                EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE
            };
            if (!eglChooseConfig(dpy, attr2, &cfg, 1, &n) || n < 1) return false;
        }
        EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
        if (ctx == EGL_NO_CONTEXT) return false;
        ALOGI("EGL %d.%d — %s | %s", maj, min, (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER));
        return true;
    }

    bool ensureSurface(ANativeWindow* win, int width, int height) {
        if (!initDisplay()) return false;
        if (surf != EGL_NO_SURFACE && (w != width || h != height)) {
            eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroySurface(dpy, surf);
            surf = EGL_NO_SURFACE;
        }
        if (surf == EGL_NO_SURFACE) {
            surf = eglCreateWindowSurface(dpy, cfg, reinterpret_cast<EGLNativeWindowType>(win), nullptr);
            if (surf == EGL_NO_SURFACE) { ALOGE("eglCreateWindowSurface: 0x%x", eglGetError()); return false; }
            w = width; h = height;
        }
        if (eglGetCurrentContext() != ctx || eglGetCurrentSurface(EGL_DRAW) != surf) {
            if (!eglMakeCurrent(dpy, surf, surf, ctx)) { ALOGE("eglMakeCurrent: 0x%x", eglGetError()); return false; }
        }
        return true;
    }

    void destroySurface() {
        if (dpy == EGL_NO_DISPLAY) return;
        if (surf != EGL_NO_SURFACE) {
            eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroySurface(dpy, surf);
            surf = EGL_NO_SURFACE;
        }
        w = h = 0;
    }

    void teardown() {
        if (dpy == EGL_NO_DISPLAY) return;
        destroySurface();
        if (ctx != EGL_NO_CONTEXT) { eglDestroyContext(dpy, ctx); ctx = EGL_NO_CONTEXT; }
        eglTerminate(dpy);
        dpy = EGL_NO_DISPLAY;
        cfg = nullptr;
    }
};

void renderThreadMain(App* app) {
    EglCtx egl;
    Game game;
    bool gameInited = false;
    bool savedOnPause = false;
    bool quitSent = false;
    auto last = std::chrono::steady_clock::now();

    while (app->running.load(std::memory_order_acquire)) {
        // Récupère la fenêtre courante
        ANativeWindow* win = nullptr;
        {
            std::lock_guard<std::mutex> lk(app->winMutex);
            win = app->window;
            if (win) ANativeWindow_acquire(win);
        }
        if (!win) {
            if (egl.surf != EGL_NO_SURFACE) egl.destroySurface();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }
        int w = ANativeWindow_getWidth(win), h = ANativeWindow_getHeight(win);
        if (w <= 0 || h <= 0) { ANativeWindow_release(win); std::this_thread::sleep_for(std::chrono::milliseconds(16)); continue; }

        if (app->paused.load(std::memory_order_acquire)) {
            if (gameInited && !savedOnPause) {
                // Quitte le premier plan : sauvegarde + passage en pause.
                game.onBackground();
                savedOnPause = true;
            }
            ANativeWindow_release(win);
            std::this_thread::sleep_for(std::chrono::milliseconds(24));
            last = std::chrono::steady_clock::now();
            continue;
        }
        savedOnPause = false;

        if (!egl.ensureSurface(win, w, h)) {
            ANativeWindow_release(win);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        if (!gameInited) {
            std::string dir = app->saveDir.empty() ? "/data/data/com.aetheria.echoes/files" : app->saveDir;
            if (!game.init(dir, w, h)) {
                ALOGE("Game::init a échoué");
                ANativeWindow_release(win);
                break;
            }
            gameInited = true;
            last = std::chrono::steady_clock::now();
            ALOGI("Aetheria initialisé (%dx%d), sauvegarde: %s", w, h, game.savePath().c_str());
        } else if (w != egl.w || h != egl.h) {
            game.resize(w, h);
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt < 0.0f) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f; // évite les grands sauts après une pause

        InputFrame f = app->input.poll(dt);
        game.frame(f, dt);
        if (game.quitRequested()) {
            if (!quitSent) {
                quitSent = true;
                ANativeActivity_finish(app->activity);
            }
        }
        eglSwapBuffers(egl.dpy, egl.surf);
        ANativeWindow_release(win);
    }

    if (gameInited) game.shutdown();
    egl.teardown();
}

// ---------------------------------------------------------------------------
// Callbacks NativeActivity
// ---------------------------------------------------------------------------
void onStart(ANativeActivity*) {}
void onResume(ANativeActivity* activity) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    app->paused.store(false, std::memory_order_release);
    applyImmersiveFromThread(activity);
}
void* onSaveInstanceState(ANativeActivity*, size_t* outLen) { if (outLen) *outLen = 0; return nullptr; }
void onPause(ANativeActivity* activity) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    app->paused.store(true, std::memory_order_release);
}
void onStop(ANativeActivity*) {}
void onDestroy(ANativeActivity* activity) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    app->running.store(false, std::memory_order_release);
    if (app->renderThread.joinable()) app->renderThread.join();
    if (app->inputThread.joinable()) {
        app->inputRunning.store(false, std::memory_order_release);
        app->inputThread.join();
    }
    activity->instance = nullptr;
    delete app;
    ALOGI("Aetheria détruit");
}
void onWindowFocusChanged(ANativeActivity* activity, int hasFocus) {
    if (hasFocus) applyImmersiveFromThread(activity);
}
void onNativeWindowCreated(ANativeActivity* activity, ANativeWindow* window) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app || !window) return;
    // On conserve notre propre référence tant que la fenêtre est publiée : le thread de rendu
    // peut ainsi l'acquérir sous verrou sans course avec la destruction côté thread principal.
    ANativeWindow_acquire(window);
    std::lock_guard<std::mutex> lk(app->winMutex);
    if (app->window) ANativeWindow_release(app->window);
    app->window = window;
    app->winW = ANativeWindow_getWidth(window);
    app->winH = ANativeWindow_getHeight(window);
}
void onNativeWindowResized(ANativeActivity* activity, ANativeWindow* window) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    std::lock_guard<std::mutex> lk(app->winMutex);
    app->winW = ANativeWindow_getWidth(window);
    app->winH = ANativeWindow_getHeight(window);
}
void onNativeWindowRedrawNeeded(ANativeActivity*, ANativeWindow*) {}
void onNativeWindowDestroyed(ANativeActivity* activity, ANativeWindow*) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    ANativeWindow* old = nullptr;
    {
        std::lock_guard<std::mutex> lk(app->winMutex);
        old = app->window;
        app->window = nullptr;
        app->winW = app->winH = 0;
    }
    if (old) ANativeWindow_release(old); // le thread de rendu garde sa propre référence s'il travaille encore
}
void onInputQueueCreated(ANativeActivity* activity, AInputQueue* queue) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    // Arrête une éventuelle ancienne file
    if (app->inputThread.joinable()) {
        app->inputRunning.store(false, std::memory_order_release);
        app->inputThread.join();
    }
    {
        std::lock_guard<std::mutex> lk(app->inputMutex);
        app->queue = queue;
    }
    app->inputRunning.store(true, std::memory_order_release);
    app->inputThread = std::thread(inputThreadMain, app, queue);
}
void onInputQueueDestroyed(ANativeActivity* activity, AInputQueue*) {
    auto* app = static_cast<App*>(activity->instance);
    if (!app) return;
    app->inputRunning.store(false, std::memory_order_release);
    if (app->inputThread.joinable()) app->inputThread.join();
    std::lock_guard<std::mutex> lk(app->inputMutex);
    app->queue = nullptr;
}

} // namespace

extern "C" __attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity* activity, void* /*savedState*/, size_t /*savedStateSize*/) {
    if (!activity) return;
    auto* app = new App();
    app->activity = activity;
    activity->instance = app;

    if (activity->internalDataPath && activity->internalDataPath[0]) {
        app->saveDir = activity->internalDataPath;
    } else {
        app->saveDir = "/data/data/com.aetheria.echoes/files";
    }

    activity->callbacks->onStart = onStart;
    activity->callbacks->onResume = onResume;
    activity->callbacks->onSaveInstanceState = onSaveInstanceState;
    activity->callbacks->onPause = onPause;
    activity->callbacks->onStop = onStop;
    activity->callbacks->onDestroy = onDestroy;
    activity->callbacks->onWindowFocusChanged = onWindowFocusChanged;
    activity->callbacks->onNativeWindowCreated = onNativeWindowCreated;
    activity->callbacks->onNativeWindowResized = onNativeWindowResized;
    activity->callbacks->onNativeWindowRedrawNeeded = onNativeWindowRedrawNeeded;
    activity->callbacks->onNativeWindowDestroyed = onNativeWindowDestroyed;
    activity->callbacks->onInputQueueCreated = onInputQueueCreated;
    activity->callbacks->onInputQueueDestroyed = onInputQueueDestroyed;

    ANativeActivity_setWindowFlags(activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    applyImmersiveFromThread(activity);
    ALOGI("Aetheria NativeActivity créée — données: %s", app->saveDir.c_str());

    app->renderThread = std::thread(renderThreadMain, app);
}
