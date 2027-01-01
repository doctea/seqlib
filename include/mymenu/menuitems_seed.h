#pragma once

#ifdef ENABLE_SCREEN

#include "menu.h"
#include "menuitems.h"
#include "submenuitem_bar.h"
#include "menuitems_lambda.h"

// A "Random" bar for anything with its own ModuleRng and a reseed(uint32_t):
//   Seed     choose the sequence (same range as the Euclidean seed)
//   Restart  play the current seed from its beginning
template<class TargetClass>
SubMenuItemBar *create_seed_controls(TargetClass *target, bool can_restart = true) {
    SubMenuItemBar *bar = new SubMenuItemBar("Random", true, false);
    bar->add(new LambdaNumberControl<int>(
        "Seed",
        [=](int v) -> void { target->reseed((uint32_t)v); },
        [=]() -> int { return (int)target->rng.get_seed(); },
        nullptr, 0, 16384, true, false
    ));
    if (can_restart)
        bar->add(new LambdaActionItem("Restart", [=]() -> void { target->reseed(target->rng.get_seed()); }));
    return bar;
}

#endif
