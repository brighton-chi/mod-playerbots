/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "MagMultipliers.h"
#include "ChooseTargetActions.h"
#include "EncounterHelpers.h"
#include "FollowActions.h"
#include "HunterActions.h"
#include "MagActions.h"
#include "MagHelpers.h"
#include "MageActions.h"
#include "MovementActions.h"
#include "Playerbots.h"
#include "ReachTargetActions.h"

using namespace MagHelpers;
using namespace EncounterHelpers;

float MagtheridonUseManticronCubeMultiplier::GetValueInEncounter(Action* action)
{
    if (dynamic_cast<AttackAction*>(action) ||
        dynamic_cast<MagtheridonUseManticronCubeAction*>(action))
    {
        return 1.0f;
    }

    if (!dynamic_cast<MovementAction*>(action) &&
        !dynamic_cast<CastReachTargetSpellAction*>(action) &&
        !dynamic_cast<CastBlinkBackAction*>(action) &&
        !dynamic_cast<CastDisengageAction*>(action))
    {
        return 1.0f;
    }

    if (!IsCubeClicker(bot))
        return 1.0f;

    Unit* magtheridon = GetMagtheridon(bot);
    if (!magtheridon || !IsMagtheridonActive(magtheridon))
        return 1.0f;

    return IsBlastNovaInterimOver(bot->GetInstanceId()) ? 0.0f : 1.0f;
}

float MagtheridonHoldDpsMultiplier::GetValueInEncounter(Action* action)
{
    if (!IsDpsHoldCandidate(bot, action))
        return 1.0f;

    Unit* magtheridon = GetMagtheridon(bot);
    if (!IsMagtheridonDpsHoldActive(bot, magtheridon))
        return 1.0f;

    // It is technically possible to take so long that Magtheridon releases before all of the
    // Channelers die, if you are doing something like fighting him with no weapons equipped.
    if (IsAnyChannelerAlive(bot) && action->GetTarget() != magtheridon)
        return 1.0f;

    return GetDpsHoldValue(bot, action);
}

// Between the last Channeler's death and Magtheridon's release, bots keep their dead targets so
// they stay in their combat engines.
float MagtheridonKeepInCombatBeforeReleaseMultiplier::GetValueInEncounter(Action* action)
{
    bool const isDropTarget = dynamic_cast<DropTargetAction*>(action);
    if (!isDropTarget && !dynamic_cast<ReachTargetAction*>(action))
        return 1.0f;

    if (!isDropTarget)
    {
        Unit* target = action->GetTarget();
        return target && !target->IsAlive() ? 0.0f : 1.0f;
    }

    Unit* magtheridon = GetMagtheridon(bot);
    return magtheridon && IsMagtheridonReleasePending(bot, magtheridon) ? 0.0f : 1.0f;
}

float MagtheridonControlTankActionsMultiplier::GetValueInEncounter(Action* action)
{
    if (botAI->GetState() == BOT_STATE_NON_COMBAT)
        return 1.0f;

    if (!PlayerbotAI::IsTank(bot))
        return 1.0f;

    if (dynamic_cast<CombatFormationMoveAction*>(action) || IsTauntAction(bot, action) ||
        dynamic_cast<TankAssistAction*>(action))
    {
        return 0.0f;
    }

    bool const isAvoidAoe = dynamic_cast<AvoidAoeAction*>(action);
    if (!isAvoidAoe && !dynamic_cast<CastReachTargetSpellAction*>(action))
        return 1.0f;

    Unit* magtheridon = GetMagtheridon(bot);
    if (!magtheridon)
        return 1.0f;

    if (isAvoidAoe)
        return magtheridon->GetVictim() == bot ? 0.0f : 1.0f;

    // Block the main tank from charging the assist tanks' Channelers while moving to the waiting
    // position.
    return PlayerbotAI::IsMainTank(bot) && !IsMagtheridonActive(magtheridon) ? 0.0f : 1.0f;
}

float MagtheridonAvoidDebrisDangerMultiplier::GetValueInEncounter(Action* action)
{
    if (dynamic_cast<AttackAction*>(action) ||
        dynamic_cast<MagtheridonUseManticronCubeAction*>(action) ||
        dynamic_cast<MagtheridonMoveOutOfDebrisAction*>(action))
    {
        return 1.0f;
    }

    if (!dynamic_cast<MovementAction*>(action) &&
        !dynamic_cast<CastReachTargetSpellAction*>(action))
    {
        return 1.0f;
    }

    if (!IsCeilingCollapsed(bot))
        return 1.0f;

    Unit* magtheridon = GetMagtheridon(bot);
    if (!magtheridon || !IsMagtheridonActive(magtheridon))
        return 1.0f;

    return IsPositionInActiveDebris(
        botAI, bot->GetPositionX(), bot->GetPositionY(), DEBRIS_SUPPRESSION_RADIUS) ? 0.0f : 1.0f;
}
