#include "input.hpp"
#include <algorithm>
#include <cmath>

namespace aetheria {

void Input::push(const RawEvent& ev) {
    std::lock_guard<std::mutex> lk(mutex_);
    queue_.push_back(ev);
}

static FramePointer* findPtr(std::vector<FramePointer>& v, int32_t id) {
    for (auto& p : v) if (p.id == id) return &p;
    return nullptr;
}

InputFrame Input::poll(float /*dt*/) {
    std::deque<RawEvent> local;
    { std::lock_guard<std::mutex> lk(mutex_); local.swap(queue_); }
    InputFrame f;
    // Les touches maintenues restent enfoncées d'une trame à l'autre.
    f.keyDown = keysDown_;
    // Les pointeurs actifs sont reportés à chaque frame (utile pour l'UI retenue).
    for (int i = 0; i < 10; ++i) {
        if (touch_[i].active && touch_[i].down) {
            FramePointer p; p.id = i; p.pos = touch_[i].pos; p.down = true; p.touch = true;
            f.ptrs.push_back(p);
        }
    }
    if (mouseActive_) {
        FramePointer p; p.id = -2; p.pos = mouse_.pos; p.down = (mouse_.buttons & 1) != 0; p.touch = false; p.buttons = mouse_.buttons;
        f.ptrs.push_back(p);
    }
    auto getTouch = [&](int id) -> FramePointer* { return findPtr(f.ptrs, id); };
    auto getMouse = [&]() -> FramePointer* { return findPtr(f.ptrs, -2); };

    for (const auto& ev : local) {
        if (ev.type == RawType::KeyDown || ev.type == RawType::KeyUp) {
            int k = ev.keyCode;
            if (k < 0 || k >= KEY_COUNT) continue;
            bool down = ev.type == RawType::KeyDown;
            if (down) {
                if (!keysDown_[k]) { keysDown_[k] = true; f.keyPressed[k] = true; }
                f.keyDown[k] = true;
            } else {
                if (keysDown_[k]) { keysDown_[k] = false; f.keyReleased[k] = true; }
            }
        } else if (ev.type == RawType::GamepadMotion) {
            for (int i = 0; i < GPAX_COUNT; ++i) axes_[i] = ev.axes[i];
        } else if (ev.type == RawType::Motion && ev.mouse) {
            if (!mouseActive_) {
                mouseActive_ = true;
                mouse_.active = true; mouse_.down = false; mouse_.pos = {ev.pointers[0].x, ev.pointers[0].y};
                mouse_.lastPos = mouse_.pos; mouse_.buttons = 0; mouse_.lastButtons = 0;
                FramePointer p; p.id = -2; p.pos = mouse_.pos; p.touch = false; f.ptrs.push_back(p);
            }
            Vec2 newPos{ev.pointers[0].x, ev.pointers[0].y};
            uint32_t newButtons = uint32_t(ev.buttonState);
            float dx = (newPos.x - mouse_.pos.x) + ev.relativeX;
            float dy = (newPos.y - mouse_.pos.y) + ev.relativeY;
            f.mouseDX += dx; f.mouseDY += dy;
            mouse_.pos = newPos; mouse_.buttons = newButtons;
            FramePointer* mp = getMouse();
            if (!mp) { FramePointer p; p.id = -2; p.touch = false; f.ptrs.push_back(p); mp = &f.ptrs.back(); }
            mp->pos = newPos; mp->delta = mp->delta + Vec2{dx, dy}; mp->down = (newButtons & 1) != 0; mp->buttons = newButtons;
            if (!(mouse_.lastButtons & 1) && (newButtons & 1)) mp->pressed = true;
            if ((mouse_.lastButtons & 1) && !(newButtons & 1)) mp->released = true;
            mouse_.lastButtons = newButtons;
        } else if (ev.type == RawType::Motion) {
            // Tactile
            auto ensure = [&](int id, float x, float y) -> FramePointer& {
                FramePointer* p = getTouch(id);
                if (!p) { FramePointer np; np.id = id; np.pos = {x, y}; np.touch = true; f.ptrs.push_back(np); p = &f.ptrs.back(); }
                return *p;
            };
            if (ev.action == 5) { // cancel: relâcher tous
                for (int i = 0; i < 10; ++i) if (touch_[i].active && touch_[i].down) {
                    touch_[i].down = false; touch_[i].active = false;
                    FramePointer* p = getTouch(i); if (p) { p->down = false; p->released = true; }
                }
                continue;
            }
            if (ev.action == 0) { // down d'un pointeur
                int ci = std::clamp(ev.changedIndex, 0, 9);
                for (int k = 0; k < ev.numPointers && k < 10; ++k) {
                    int id = std::clamp(ev.pointers[k].id, 0, 9);
                    Vec2 np{ev.pointers[k].x, ev.pointers[k].y};
                    bool isNew = (id == ci);
                    bool wasDown = touch_[id].active && touch_[id].down;
                    touch_[id].pos = np; touch_[id].active = true;
                    if (isNew) {
                        touch_[id].down = true; touch_[id].lastPos = np;
                        FramePointer& p = ensure(id, np.x, np.y); p.pos = np; p.down = true; p.pressed = true;
                    } else if (wasDown) {
                        FramePointer& p = ensure(id, np.x, np.y); p.pos = np; p.down = true;
                        p.delta = np - touch_[id].lastPos; touch_[id].lastPos = np;
                    }
                }
            } else if (ev.action == 2) { // move
                for (int k = 0; k < ev.numPointers && k < 10; ++k) {
                    int id = std::clamp(ev.pointers[k].id, 0, 9);
                    if (!(touch_[id].active && touch_[id].down)) continue;
                    Vec2 np{ev.pointers[k].x, ev.pointers[k].y};
                    FramePointer& p = ensure(id, np.x, np.y);
                    p.pos = np; p.down = true; p.delta = p.delta + (np - touch_[id].pos);
                    touch_[id].pos = np;
                }
            } else if (ev.action == 1) { // up d'un pointeur
                int ci = std::clamp(ev.changedIndex, 0, 9);
                for (int k = 0; k < ev.numPointers && k < 10; ++k) {
                    int id = std::clamp(ev.pointers[k].id, 0, 9);
                    touch_[id].pos = {ev.pointers[k].x, ev.pointers[k].y};
                    FramePointer* p = getTouch(id); if (p) p->pos = touch_[id].pos;
                }
                if (touch_[ci].active) {
                    touch_[ci].down = false; touch_[ci].active = false;
                    FramePointer* p = getTouch(ci);
                    if (!p) { // le pointeur n'était pas dans la liste des actifs
                        FramePointer np; np.id = ci; np.pos = touch_[ci].pos; np.touch = true; f.ptrs.push_back(np); p = &f.ptrs.back();
                    }
                    p->down = false; p->released = true;
                }
            }
        }
    }
    // Deltas tactiles: accumulés via p.delta pendant le traitement; retirer les pointeurs relâchés après cette frame.
    f.ptrs.erase(std::remove_if(f.ptrs.begin(), f.ptrs.end(), [](const FramePointer& p) {
        return p.touch && !p.down && p.released;
    }), f.ptrs.end());
    // Les pointeurs tactiles relevés lors d'une frame précédente ne sont plus actifs.
    for (int i = 0; i < 10; ++i) if (touch_[i].active && !touch_[i].down) touch_[i].active = false;

    f.touchActive = false;
    for (const auto& p : f.ptrs) if (p.touch && p.down) f.touchActive = true;

    auto dz = [](float v) { return std::fabs(v) < 0.18f ? 0.0f : (v - std::copysign(0.18f, v)) / 0.82f; };
    float gx = dz(axes_[GPAX_X]) + (axes_[GPAX_HATX] > 0.5f ? 1.0f : (axes_[GPAX_HATX] < -0.5f ? -1.0f : 0.0f));
    float gy = dz(axes_[GPAX_Y]) + (axes_[GPAX_HATY] < -0.5f ? -1.0f : (axes_[GPAX_HATY] > 0.5f ? 1.0f : 0.0f));
    f.gpMoveX = clampf(gx, -1, 1);
    f.gpMoveY = clampf(-gy, -1, 1);
    f.gpLookX = clampf(dz(axes_[GPAX_Z]) + dz(axes_[GPAX_RX]) * 0.0f, -1, 1);
    f.gpLookY = clampf(dz(axes_[GPAX_RZ]) + dz(axes_[GPAX_RY]) * 0.0f, -1, 1);

    // Boutons gamepad -> touches virtuelles
    const struct { int key; } gpMap[] = {{KEY_GP_A}, {KEY_GP_B}, {KEY_GP_X}, {KEY_GP_Y}, {KEY_GP_L1}, {KEY_GP_R1}, {KEY_GP_L2}, {KEY_GP_R2}, {KEY_GP_START}, {KEY_GP_SELECT}};
    (void)gpMap;
    return f;
}

void Input::reset() {
    std::lock_guard<std::mutex> lk(mutex_);
    queue_.clear();
    for (auto& t : touch_) t = PtrState{};
    mouse_ = PtrState{}; mouseActive_ = false;
    keysDown_.fill(false);
    axes_.fill(0);
    mouseAccumX_ = mouseAccumY_ = 0;
}

void Input::injectKey(int keyCode, bool down) {
    RawEvent ev; ev.type = down ? RawType::KeyDown : RawType::KeyUp; ev.keyCode = keyCode; push(ev);
}
void Input::injectTap(float x, float y, int32_t id, bool touch) {
    id = std::clamp(id, 0, 9);
    if (touch) {
        RawEvent ev; ev.type = RawType::Motion; ev.action = 0; ev.changedIndex = id; ev.numPointers = 1; ev.pointers[0] = {id, x, y}; push(ev);
    } else {
        RawEvent mv; mv.type = RawType::Motion; mv.mouse = true; mv.action = 2; mv.pointers[0] = {0, x, y}; push(mv);
        injectMouseButton(x, y, 1, true);
    }
}
void Input::injectMove(float x, float y, int32_t id, bool touch) {
    id = std::clamp(id, 0, 9);
    RawEvent ev; ev.type = RawType::Motion; ev.action = 2; ev.changedIndex = id; ev.numPointers = 1; ev.pointers[0] = {(touch ? id : 0), x, y};
    if (!touch) ev.mouse = true;
    push(ev);
}
void Input::injectRelease(float x, float y, int32_t id, bool touch) {
    id = std::clamp(id, 0, 9);
    if (touch) {
        RawEvent ev; ev.type = RawType::Motion; ev.action = 1; ev.changedIndex = id; ev.numPointers = 1; ev.pointers[0] = {id, x, y}; push(ev);
    } else {
        injectMouseButton(x, y, 0, false);
    }
}
void Input::injectMouseMove(float x, float y, float rdx, float rdy, uint32_t buttons) {
    RawEvent ev; ev.type = RawType::Motion; ev.mouse = true; ev.action = 2; ev.pointers[0] = {0, x, y}; ev.buttonState = int32_t(buttons); ev.relativeX = rdx; ev.relativeY = rdy; push(ev);
}
void Input::injectMouseButton(float x, float y, uint32_t buttons, bool down) {
    RawEvent ev; ev.type = RawType::Motion; ev.mouse = true; ev.action = 2; ev.pointers[0] = {0, x, y}; ev.buttonState = int32_t(down ? buttons : 0); push(ev);
}

} // namespace aetheria
