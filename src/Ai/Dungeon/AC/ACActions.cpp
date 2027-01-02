/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ACActions.h"
#include "ACShared.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"
#include <algorithm>
#include <cmath>

using namespace ACShared;
using namespace EncounterHelpers;

// Shirrak the Dead Watcher

bool ShirrakTankPositionBossAction::Execute(Event /*event*/)
{
    Unit* shirrak = GetACBoss(bot, ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER);
    if (!shirrak)
        return false;

    if (AI_VALUE(Unit*, "current target") != shirrak)
        return Attack(shirrak);

    if (shirrak->GetVictim() != bot || !bot->IsWithinMeleeRange(shirrak))
        return false;

    float stepX;
    float stepY;
    bool backwards;
    if (!GetStepToPosition(
            bot, SHIRRAK_TANK_POSITION, SHIRRAK_TANK_ARRIVAL_DISTANCE, shirrak, stepX, stepY,
            backwards))
    {
        return false;
    }

    // Healers below the stairs can't see a tank that has gone over the top, so wait for them.
    if (!HasHealerInReach(bot))
        return false;

    return MoveTo(
        MAP_AUCHINDOUN_AUCHENAI_CRYPTS, stepX, stepY, bot->GetPositionZ(), false, false,
        false, false, MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool ShirrakFleeFocusFireAction::Execute(Event /*event*/)
{
    Creature* focusFire = GetNearbyFocusFire(bot);
    if (!focusFire)
        return false;

    bot->InterruptSpell(CURRENT_CHANNELED_SPELL);

    // The stairs are too narrow to get clear by running sideways.
    if (PlayerbotAI::IsRanged(bot) && bot->GetPositionX() < SHIRRAK_STAIRS_TOP_X)
        return RunSideways(focusFire);

    return MoveAway(focusFire, FOCUS_FIRE_CLEARANCE - bot->GetExactDist2d(focusFire));
}

// Run straight east or west. Focus Fire appears right under its target, and MoveAway sends a bot
// standing there due north, which for ranged is down the stairs and out of range of the tank.
bool ShirrakFleeFocusFireAction::RunSideways(Creature* focusFire)
{
    float const offsetX = bot->GetPositionX() - focusFire->GetPositionX();
    float const offsetY = bot->GetPositionY() - focusFire->GetPositionY();

    // Run toward the middle of the hall, unless the bot is already well to one side of Focus Fire.
    bool const runWest = std::fabs(offsetY) < FOCUS_FIRE_CROSSING_DISTANCE ?
        focusFire->GetPositionY() < SHIRRAK_HALL_CENTER_Y : offsetY > 0.0f;

    float const sideDistance = std::sqrt(std::max(
        0.0f, FOCUS_FIRE_CLEARANCE * FOCUS_FIRE_CLEARANCE - offsetX * offsetX));
    Position const destination(
        bot->GetPositionX(),
        focusFire->GetPositionY() + (runWest ? sideDistance : -sideDistance),
        bot->GetPositionZ());

    float stepX;
    float stepY;
    bool backwards;
    if (!GetStepToPosition(bot, destination, 0.0f, nullptr, stepX, stepY, backwards))
        return false;

    return MoveTo(
        MAP_AUCHINDOUN_AUCHENAI_CRYPTS, stepX, stepY, bot->GetPositionZ(), false, false,
        false, false, MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

// Back away to the north, wherever Shirrak is held, unless the next step would lose sight of him or
// his victim, such as at the top of the stairs.
bool ShirrakRangedKeepDistanceAction::Execute(Event /*event*/)
{
    Unit* shirrak = GetACBoss(bot, ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER);
    if (!shirrak)
        return false;

    Unit* victim = shirrak->GetVictim();
    if (!victim || victim == bot)
        return false;

    constexpr float lookAhead = 10.0f;
    float const destX = bot->GetPositionX() + lookAhead;
    float const destY = std::clamp(
        bot->GetPositionY(), SHIRRAK_HALL_CENTER_Y - SHIRRAK_RANGED_LANE_HALF_WIDTH,
        SHIRRAK_HALL_CENTER_Y + SHIRRAK_RANGED_LANE_HALF_WIDTH);

    float stepX;
    float stepY;
    float stepZ;
    if (!CanTakeStepTowards(
            bot, destX, destY, SHIRRAK_RANGED_STEP_DISTANCE, stepX, stepY, stepZ))
    {
        return false;
    }

    // IsWithinLOS adds the height of the unit that calls it to the point's Z, not the bot's height.
    auto const canSeeStep = [&](Unit* unit)
    {
        float const heightOffset = bot->GetCollisionHeight() - unit->GetCollisionHeight();
        return unit->IsWithinLOS(stepX, stepY, stepZ + heightOffset);
    };

    if (victim->GetExactDist(stepX, stepY, stepZ) > SHIRRAK_HEALER_MAX_DISTANCE ||
        !canSeeStep(shirrak) || !canSeeStep(victim))
    {
        return false;
    }

    return MoveTo(
        MAP_AUCHINDOUN_AUCHENAI_CRYPTS, stepX, stepY, stepZ, false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

// Healers don't consider healing a player they can't see, so without this, they would stay below
// the stairs after the tank goes over the top.
bool ShirrakRangedMoveWithinReachOfVictimAction::Execute(Event /*event*/)
{
    Unit* shirrak = GetACBoss(bot, ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER);
    if (!shirrak)
        return false;

    Unit* victim = shirrak->GetVictim();
    if (!victim)
        return false;

    float stepX;
    float stepY;
    if (!GetPathStepTowardUnit(
            bot, victim, CONTACT_DISTANCE, SHIRRAK_PATH_STEP_DISTANCE, stepX, stepY))
    {
        return false;
    }

    return MoveTo(
        MAP_AUCHINDOUN_AUCHENAI_CRYPTS, stepX, stepY, bot->GetPositionZ(), false, false,
        false, false, MovementPriority::MOVEMENT_COMBAT, true, false);
}
