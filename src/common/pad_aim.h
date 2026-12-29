// Modern aiming on a controller (src/common/pad_aim.cpp)
#pragma once
#include <cstdint>

#include "core/input.h"

namespace eon {
// the setting on and the controller in use (not the keyboard and mouse)
bool PadPlays();
// free aim's buttons (1 fires, 2 aims): the mouse's, or the controller's triggers while PadPlays
uint32_t AimButtons();
// controller 1 as polled, before the game sees it: LT aims rather than locks on, the right stick's click locks on
void PadAimPoll(input::Pad& p, bool menu, int64_t now);
// Bond's update (src/game/free_aim.cpp): foot, free aim can play here; locked, he is locked on or aims a gadget; slow,
// how much a target under the crosshair slows the stick, 0 to 1
void PadAimState(bool foot, bool locked, float slow, int64_t now);
// the right stick since the last call as degrees, right and up positive (src/game/mouse.cpp); aiming: LT is held
void PadLook(float dt, bool aiming, float& right, float& up);
}  // namespace eon
