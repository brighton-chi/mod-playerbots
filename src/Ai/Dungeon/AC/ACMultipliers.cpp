/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ACMultipliers.h"
#include "ACActions.h"
#include "ACShared.h"
#include "AttackAction.h"
#include "EncounterHelpers.h"
#include "MovementActions.h"
#include "Playerbots.h"
#include "ReachTargetActions.h"

using namespace ACShared;
using namespace EncounterHelpers;

// Shirrak the Dead Watcher

float ShirrakStayOutOfFocusFireMultiplier::GetValueInEncounter(Action* action)
{
    bool const isMovementSpell = dynamic_cast<CastReachTargetSpellAction*>(action) ||
        IsBlinkOrDisengage(bot, action) || IsKillingSpree(bot, action);

    if (!isMovementSpell && !dynamic_cast<MovementAction*>(action))
        return 1.0f;

    if (dynamic_cast<ShirrakFleeFocusFireAction*>(action))
        return 1.0f;

    // Attacks don't move the bot, except for the action that takes Shirrak to the tank position.
    if (dynamic_cast<AttackAction*>(action) &&
        !dynamic_cast<ShirrakTankPositionBossAction*>(action))
    {
        return 1.0f;
    }

    Creature* focusFire = GetNearbyFocusFire(bot);
    if (!focusFire)
        return 1.0f;

    if (isMovementSpell)
        return 0.0f;

    return bot->GetExactDist2d(focusFire) < FOCUS_FIRE_HOLD_DISTANCE ? 0.0f : 1.0f;
}
