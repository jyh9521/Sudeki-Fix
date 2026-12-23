// Aiming skills with the right stick (implemented in skillaim.cpp).
#pragma once
#include "core.hpp"

namespace sfx {

void InstallSkillAim();
// Whether the right stick is taken for aiming, so the camera must not follow
// it. Stays true after the skill until the stick is let go.
bool SkillAimHoldsCamera();

}  // namespace sfx
