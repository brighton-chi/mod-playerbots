/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ACTriggers.h"
#include "ACShared.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"

using namespace ACShared;
using namespace EncounterHelpers;

// Shirrak the Dead Watcher

bool ShirrakShouldBeTankedTrigger::IsActiveInEncounter()
{
    return PlayerbotAI::IsTank(bot);
}

bool ShirrakCastsFocusFireTrigger::IsActiveInEncounter()
{
    Creature* focusFire = GetNearbyFocusFire(bot);
    return focusFire && bot->GetExactDist2d(focusFire) < FOCUS_FIRE_CLEARANCE;
}

// Inhibit Magic slows casting more the closer a player is to Shirrak: 4 stacks within 15 yd, 3
// within 25 yd, and 2 within 35 yd, edge to edge.
bool ShirrakRangedShouldKeepDistanceTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsRanged(bot))
        return false;

    float const backAwayRange = GetStandardSpellRange(botAI) - SHIRRAK_RANGED_STEP_DISTANCE;
    return IsWithinStandardSpellRange(bot, GetEncounterBoss(), backAwayRange);
}

bool ShirrakVictimOutOfReachOfRangedTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsRanged(bot))
        return false;

    Unit* shirrak = GetEncounterBoss();
    if (!shirrak)
        return false;

    Unit* victim = shirrak->GetVictim();
    return victim && victim != bot && !IsInHealingReach(bot, victim);
}
