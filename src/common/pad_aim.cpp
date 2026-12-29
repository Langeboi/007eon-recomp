// Modern aiming on a controller: free aim (src/game/free_aim.cpp), which was the mouse's alone, on the right stick.
//
// The game's own pad play locks on with LT and turns the camera with a stick whose speed eases in and out. Here, on foot:
//   LT held    aims over the shoulder, as the right mouse button: the crosshair, the strafe, a scope's view
//   RT         fires at the middle of the view, from the hip too, as the left mouse button
//   RS         turns the camera directly (src/game/camera.cpp), as the mouse does, at a rate of its own (PadLook)
//   RS click   while aiming, the game's lock-on (its LT) until LT is let go or it is clicked again; with nothing to
//              lock on to, or once the target is gone, back to aiming
// What LT does is settled as it is pressed: where free aim does not play (a mounted gun, a gadget's aim, a cutscene, the
// driving missions) it is the game's until let go. Off (pad_free_aim), or on the keyboard and mouse, nothing changes.
#include "common/pad_aim.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "app/app.h"

namespace eon {
bool pad_free_aim = true;       // the setting: off, the controller plays as on the console
uint32_t pad_look_speed = 100;  // the camera's speed on the right stick, percent
uint32_t pad_aim_speed = 50;    // the same while LT aims, percent of pad_look_speed
bool pad_aim_slowdown = true;   // the stick slows as the crosshair passes a target
}  // namespace eon

namespace {

enum class Trigger { kUp, kAim, kLock, kGame };  // what LT is held as

constexpr uint8_t kPress = 60, kLetGo = 40;  // LT's, of 255: apart, so a finger resting between does not flicker
constexpr uint8_t kFire = 30;                // RT's
constexpr int64_t kStale = 500;              // ms: Bond's update last ran longer ago: not in play
constexpr int64_t kLockWait = 400;           // ms without a lock before LT aims again
constexpr uint16_t kStickClick = 1u << input::kRThumb;

constexpr float kYawRate = 200, kPitchRate = 130;  // degrees a second at full throw, 100%
constexpr float kDeadZone = 0.12f;                 // where the settings have none: a worn stick's drift
constexpr float kFullThrow = 0.95f;                // held past this, from the hip, a turn speeds up:
constexpr float kBoost = 0.5f, kBoostAfter = 0.25f, kBoostOver = 0.35f;  // by this, after and over these seconds
constexpr float kSlowest = 0.55f;                  // the stick's share of its speed right on a target

std::atomic<uint32_t> g_buttons{0};
std::atomic<float> g_rx{0}, g_ry{0}, g_slow{0};
std::atomic<bool> g_foot{false};
std::atomic<int64_t> g_state_ms{-1000000}, g_locked_ms{-1000000};

}  // namespace

namespace eon {

bool PadPlays() { return pad_free_aim && !input::UsingKeyboard(); }

uint32_t AimButtons() { return PadPlays() ? g_buttons.load() : input::MouseButtons(); }

void PadAimState(bool foot, bool locked, float slow, int64_t now) {
    g_foot = foot;
    g_slow = slow;
    if (locked) g_locked_ms = now;
    g_state_ms = now;
}

void PadAimPoll(input::Pad& p, bool menu, int64_t now) {
    static Trigger trigger = Trigger::kUp;
    static bool click_was = false;
    static int64_t lock_from = 0;
    const bool click = p.buttons & kStickClick, clicked = click && !click_was;
    click_was = click;
    g_rx = p.rx / 32767.0f;
    g_ry = p.ry / 32767.0f;
    if (menu || !PadPlays()) {
        trigger = Trigger::kUp;
        g_buttons = 0;
        return;
    }
    uint8_t& lt = p.analog[input::kLT - input::kA];
    uint8_t& rt = p.analog[input::kRT - input::kA];
    const bool running = now - g_state_ms < kStale, foot = g_foot && running;
    if (trigger == Trigger::kUp) {
        if (lt >= kPress) trigger = foot ? Trigger::kAim : Trigger::kGame;
    } else if (lt < kLetGo) {
        trigger = Trigger::kUp;
    }
    if (trigger == Trigger::kAim && clicked && foot) {
        trigger = Trigger::kLock;
        lock_from = now;
    } else if (trigger == Trigger::kLock &&
               (clicked || (running && now - std::max<int64_t>(lock_from, g_locked_ms) > kLockWait))) {
        trigger = Trigger::kAim;
    }
    if (trigger == Trigger::kLock) {
        lt = 255;
        p.buttons &= uint16_t(~kStickClick);  // else the game swings the camera behind Bond
        g_buttons = 0;
        return;
    }
    if (trigger == Trigger::kGame) {
        g_buttons = 0;
        return;
    }
    const bool aims = trigger == Trigger::kAim, fires = rt >= kFire && (aims || foot);
    if (aims) p.buttons &= uint16_t(~kStickClick);
    if (aims || foot) lt = 0;  // the light part of a pull too: the game would take it for a tap of the lock
    if (fires) rt = 255;
    g_buttons = (fires ? 1u : 0u) | (aims ? 2u : 0u);
}

void PadLook(float dt, bool aiming, float& right, float& up) {
    static float full_for = 0;
    right = up = 0;
    float x = g_rx, y = g_ry, m = std::hypot(x, y);
    const float dz = app::Get().stick_deadzone[1] ? 0.0f : kDeadZone;  // the settings' own is taken off already
    if (m <= dz || m == 0) {
        full_for = 0;
        return;
    }
    const float throw_ = std::min((m - dz) / (1 - dz), 1.0f);
    full_for = !aiming && throw_ >= kFullThrow ? full_for + dt : 0;
    // squared: fine near the middle, full speed at the edge
    float rate = throw_ * throw_ * float(std::clamp(pad_look_speed, 10u, 500u)) / 100;
    if (aiming) rate *= float(std::clamp(pad_aim_speed, 10u, 200u)) / 100;
    if (pad_aim_slowdown) rate *= 1 - (1 - kSlowest) * std::clamp(g_slow.load(), 0.0f, 1.0f);
    const float boost = 1 + kBoost * std::clamp((full_for - kBoostAfter) / kBoostOver, 0.0f, 1.0f);
    right = x / m * rate * boost * kYawRate * dt;
    up = y / m * rate * kPitchRate * dt;
}

}  // namespace eon
