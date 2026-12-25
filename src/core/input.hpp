#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>
#include "math.hpp"

namespace aetheria {

// Classification des sources d'événements de mouvement Android (valeurs NDK stables).
// AINPUT_SOURCE_TOUCHSCREEN = 0x1002 et AINPUT_SOURCE_MOUSE = 0x2002 partagent le bit 0x2 :
// un simple test `source & AINPUT_SOURCE_MOUSE` classait donc tout toucher comme souris.
// Il faut comparer le masque complet. Fonctions constexpr pour être testées sur l'hôte.
constexpr int32_t SRC_TOUCHSCREEN = 0x1002;
constexpr int32_t SRC_MOUSE = 0x2002;
constexpr int32_t SRC_STYLUS = 0x4002;
constexpr int32_t SRC_GAMEPAD = 0x401;
constexpr int32_t SRC_JOYSTICK = 0x01000010;
constexpr bool motionSourceIsMouse(int32_t source) { return (source & SRC_MOUSE) == SRC_MOUSE; }
constexpr bool motionSourceIsGamepad(int32_t source) {
    return (source & SRC_GAMEPAD) == SRC_GAMEPAD || (source & SRC_JOYSTICK) == SRC_JOYSTICK;
}

// Codes de touches = valeurs Android AKEYCODE utilisées par le jeu.
enum KeyCode : int {
    KEY_BACK = 4, KEY_1 = 8, KEY_2 = 9, KEY_3 = 10, KEY_4 = 11, KEY_5 = 12, KEY_6 = 13, KEY_7 = 14, KEY_8 = 15, KEY_9 = 16,
    KEY_DPAD_UP = 19, KEY_DPAD_DOWN = 20, KEY_DPAD_LEFT = 21, KEY_DPAD_RIGHT = 22,
    KEY_A = 29, KEY_B = 30, KEY_C = 31, KEY_D = 32, KEY_E = 33, KEY_F = 34, KEY_G = 35, KEY_H = 36, KEY_I = 37, KEY_J = 38,
    KEY_K = 39, KEY_L = 40, KEY_M = 41, KEY_N = 42, KEY_O = 43, KEY_P = 44, KEY_Q = 45, KEY_R = 46, KEY_S = 47, KEY_T = 48,
    KEY_U = 49, KEY_V = 50, KEY_W = 51, KEY_X = 52, KEY_Y = 53, KEY_Z = 54, KEY_COMMA = 55, KEY_PERIOD = 56,
    KEY_ALT_LEFT = 57, KEY_ALT_RIGHT = 58, KEY_SHIFT_LEFT = 59, KEY_SHIFT_RIGHT = 60, KEY_TAB = 61, KEY_SPACE = 62,
    KEY_ENTER = 66, KEY_DEL = 67, KEY_ESCAPE = 111, KEY_CTRL_LEFT = 113, KEY_CTRL_RIGHT = 114,
    KEY_GP_A = 96, KEY_GP_B = 97, KEY_GP_C = 98, KEY_GP_X = 99, KEY_GP_Y = 100, KEY_GP_L1 = 102, KEY_GP_R1 = 103,
    KEY_GP_L2 = 104, KEY_GP_R2 = 105, KEY_GP_THUMBL = 106, KEY_GP_THUMBR = 107, KEY_GP_START = 108, KEY_GP_SELECT = 109,
    KEY_F1 = 131, KEY_F2 = 132, KEY_F3 = 133, KEY_COUNT = 256
};

enum GamepadAxis : int { GPAX_X = 0, GPAX_Y, GPAX_RX, GPAX_RY, GPAX_Z, GPAX_RZ, GPAX_HATX, GPAX_HATY, GPAX_COUNT };

// RawEvent est produit par la couche plateforme (Android ou harnais hôte).
enum class RawType : uint8_t { Motion = 0, KeyDown = 1, KeyUp = 2, GamepadMotion = 3 };

struct RawPointer { int32_t id = 0; float x = 0, y = 0; };

struct RawEvent {
    RawType type = RawType::Motion;
    // Tactile : action 0=down(pointer), 1=up(pointer), 2=move, 5=cancel. changedIndex = index du pointeur concerné.
    // Souris : action 2, mouse=true, pointers[0] = position, buttonState = masque de boutons.
    int32_t action = 0;
    bool mouse = false;
    int32_t changedIndex = 0;
    int32_t buttonState = 0; // bit0 principal, bit1 secondaire, bit2 tiers
    float relativeX = 0, relativeY = 0;
    int32_t numPointers = 0;
    RawPointer pointers[10]{};
    float axes[GPAX_COUNT]{};
    int32_t keyCode = 0;
    int32_t metaState = 0;
    int32_t repeat = 0;
};

struct FramePointer {
    int32_t id = 0;       // 0..9 tactile, -2 souris
    Vec2 pos, delta;      // pixels physiques, y vers le bas
    bool down = false, pressed = false, released = false;
    bool touch = true;
    uint32_t buttons = 0;
};

struct InputFrame {
    std::vector<FramePointer> ptrs;
    std::array<bool, KEY_COUNT> keyDown{};
    std::array<bool, KEY_COUNT> keyPressed{};
    std::array<bool, KEY_COUNT> keyReleased{};
    float mouseDX = 0, mouseDY = 0; // pixels relatifs souris
    float gpMoveX = 0, gpMoveY = 0; // stick gauche (x droite, y avant positif)
    float gpLookX = 0, gpLookY = 0; // stick droit
    bool touchActive = false;       // au moins un doigt tactile posé
    bool anyKeyPressed(int k) const { return k >= 0 && k < KEY_COUNT && keyPressed[k]; }
    bool anyKeyDown(int k) const { return k >= 0 && k < KEY_COUNT && keyDown[k]; }
};

class Input {
public:
    void push(const RawEvent& ev);
    InputFrame poll(float dt);
    void reset(); // efface l'état (changement d'écran)
    // Injecte directement une touche (tests / harnais)
    void injectKey(int keyCode, bool down);
    void injectTap(float x, float y, int32_t id = 0, bool touch = true);
    void injectMove(float x, float y, int32_t id = 0, bool touch = true);
    void injectRelease(float x, float y, int32_t id = 0, bool touch = true);
    void injectMouseMove(float x, float y, float rdx, float rdy, uint32_t buttons);
    void injectMouseButton(float x, float y, uint32_t buttons, bool down);
private:
    struct PtrState { bool active = false, down = false; Vec2 pos, lastPos; uint32_t buttons = 0, lastButtons = 0; };
    std::mutex mutex_;
    std::deque<RawEvent> queue_;
    std::array<PtrState, 10> touch_{};
    PtrState mouse_{};
    bool mouseActive_ = false;
    std::array<bool, KEY_COUNT> keysDown_{};
    std::array<float, GPAX_COUNT> axes_{};
    float mouseAccumX_ = 0, mouseAccumY_ = 0;
};

} // namespace aetheria
