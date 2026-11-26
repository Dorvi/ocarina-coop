#include <libultraship/bridge/consolevariablebridge.h>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "macros.h"
extern PlayState* gPlayState;
}

/**
 * Rules that data mods can turn on through their CVars (see ModLoader.cpp).
 */

// MARK: - Levitate on A (same as the Moon Jump cheat, on A instead of L)

#define CVAR_LEVITATE_ON_A_NAME "gMods.LevitateOnA"
#define CVAR_LEVITATE_ON_A_VALUE CVarGetInteger(CVAR_LEVITATE_ON_A_NAME, 0)

void OnPlayerUpdateLevitateOnA() {
    Player* player = GET_PLAYER(gPlayState);

    if (player != nullptr && CHECK_BTN_ANY(gPlayState->state.input[0].cur.button, BTN_A)) {
        player->actor.velocity.y = 6.34375f;
    }
}

void RegisterLevitateOnA() {
    COND_HOOK(OnPlayerUpdate, CVAR_LEVITATE_ON_A_VALUE, OnPlayerUpdateLevitateOnA);
}

static RegisterShipInitFunc initFunc(RegisterLevitateOnA, { CVAR_LEVITATE_ON_A_NAME });
