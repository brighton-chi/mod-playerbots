/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SWPActions.h"
#include "EncounterHelpers.h"
#include "Pet.h"
#include "Playerbots.h"
#include "SWPEncounter_Twins.h"
#include "SWPShared.h"
#include "ThreatHelpers.h"

using namespace SwpHelpers;
using namespace EncounterHelpers;

bool EredarTwinsAnnounceClassRolesAction::Execute(Event /*event*/)
{
    return UpdateEredarTwinsClassRoleAnnouncement(botAI);
}

bool EredarTwinsAnnounceClassRolesAction::isUseful()
{
    return IsMechanicTrackerBot(bot, SWP_MAP_ID);
}

// While Sacrolash lives, everyone lands on her side, a ranged bot she is chasing included so she
// comes back to her tanks; the Alythess tank lands on Alythess's side, as does everyone in phase 2.
// Each then moves on to its position.
bool EredarTwinsJumpFromBalconyAction::Execute(Event /*event*/)
{
    Position const& jumpPosition = EREDAR_TWINS_P1_RANGED_POSITION;
    if (bot->GetExactDist2d(jumpPosition) > SWP_ARRIVAL_DISTANCE)
    {
        float moveX;
        float moveY;
        bool backwards;
        if (!GetStepToPosition(
                bot, jumpPosition, SWP_ARRIVAL_DISTANCE, nullptr, moveX, moveY, backwards))
        {
            return false;
        }

        return MoveTo(
            SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
            MovementPriority::MOVEMENT_FORCED, true, false);
    }

    Position const& landingPosition =
        FindSacrolash(bot) && !IsAlythessTank(bot) ?
        EREDAR_TWINS_SACROLASH_LANDING_POSITION : EREDAR_TWINS_ALYTHESS_LANDING_POSITION;

    return JumpTo(
        SWP_MAP_ID, landingPosition.GetPositionX(), landingPosition.GetPositionY(),
        landingPosition.GetPositionZ(), MovementPriority::MOVEMENT_FORCED);
}

// At the pull the first bot hunter gives Alythess to her tank and the rest give Sacrolash to her
// first tank. Then every hunter feeds Sacrolash's second tank, whom Confounding Blow sends her to
// and whose threat sets the DPS cap.
bool EredarTwinsMisdirectToTanksAction::Execute(Event /*event*/)
{
    Unit* sacrolash = FindSacrolash(bot);
    if (!sacrolash)
        return false;

    Unit* boss = sacrolash;
    Player* tank = nullptr;
    if (sacrolash->GetHealthPct() <= BOSS_ENGAGED_HEALTH_PCT)
    {
        tank = GetSacrolashSecondTank(bot, sacrolash);
    }
    else if (IsAlythessPullMisdirectHunter(bot))
    {
        boss = FindAlythess(bot);
        tank = GetAlythessTank(bot);
    }
    else
    {
        tank = GetSacrolashFirstTank(bot);
    }

    if (!boss || !tank || !tank->IsAlive())
        return false;

    return MisdirectTargetToTank(botAI, boss, tank);
}

bool EredarTwinsPositionSacrolashTanksAction::Execute(Event /*event*/)
{
    Unit* sacrolash = FindSacrolash(bot);
    if (!sacrolash)
        return false;

    if (AI_VALUE(Unit*, "current target") != sacrolash)
        return Attack(sacrolash);

    // At the pull the tanks go and grab her. Once one of them holds her in its melee range, the
    // tank she is hitting draws her along the line, and the other tank simply joins it.
    Unit* victim = sacrolash->GetVictim();
    Player* victimPlayer = victim ? victim->ToPlayer() : nullptr;
    if (!victimPlayer || !IsSacrolashTank(victimPlayer) ||
        !victimPlayer->IsWithinMeleeRange(sacrolash))
    {
        return false;
    }

    // Backwards only for the tank she is hitting, when the step leads away from her.
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, SACROLASH_TANK_POSITION, SACROLASH_TANK_ARRIVAL_DISTANCE, sacrolash, moveX,
            moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool EredarTwinsAlythessTankMoveOutOfBlazeAction::Execute(Event /*event*/)
{
    Unit* alythess = FindAlythess(bot);
    if (!alythess)
        return false;

    if (AI_VALUE(Unit*, "current target") != alythess)
        return Attack(alythess);

    uint8 index = _alythessTankStep.value_or(ALYTHESS_TANK_FIRST_INDEX);
    if (!IsAlythessTankPositionSafe(botAI, GetAlythessTankPosition(alythess, index)))
    {
        uint8 next = index;
        do
        {
            next = static_cast<uint8>((next + 1) % ALYTHESS_TANK_POSITIONS.size());
        } while (next != index &&
                 !IsAlythessTankPositionSafe(botAI, GetAlythessTankPosition(alythess, next)));

        if (next == index)
            return false;

        index = next;
        _alythessTankStep = index;
    }

    // From its landing it goes to its first position whether or not it holds her yet, to melee
    // her for threat; after that it moves only while she is hitting it.
    if (alythess->GetVictim() != bot && _alythessTankStep)
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, GetAlythessTankPosition(alythess, index), ALYTHESS_TANK_ARRIVAL_DISTANCE,
            alythess, moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool EredarTwinsRangedStackAtBalconyEdgeAction::Execute(Event /*event*/)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, EREDAR_TWINS_P1_RANGED_POSITION, EREDAR_TWINS_BALCONY_ARRIVAL_DISTANCE, nullptr,
            moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool EredarTwinsRangedStackAtBalconyEdgeAction::isUseful()
{
    return bot->GetExactDist2d(EREDAR_TWINS_P1_RANGED_POSITION) >
        EREDAR_TWINS_BALCONY_ARRIVAL_DISTANCE;
}

bool EredarTwinsStackBehindAlythessAction::Execute(Event /*event*/)
{
    Unit* alythess = FindAlythess(bot);
    if (!alythess)
        return false;

    // The route moves on to the next waypoint before the bot is this close to the last one.
    Position const position = GetEredarTwinsPhase2RouteTarget(botAI, alythess);
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, position, EREDAR_TWINS_P2_STACK_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool EredarTwinsStepAsideFromStackAction::Execute(Event /*event*/)
{
    Unit* alythess = FindAlythess(bot);
    if (!alythess)
        return false;

    Position const position = GetEredarTwinsStepAsidePosition(
        alythess, bot->GetPositionZ() > EREDAR_TWINS_BALCONY_Z);
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, position, EREDAR_TWINS_STEP_ASIDE_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

bool EredarTwinsDpsPrioritizeSacrolashAction::Execute(Event /*event*/)
{
    // Start the 8s clock for tanks to get aggro first.
    EmplaceIfUnset(EredarTwinsState(bot->GetInstanceId()).dpsHoldStartMs, getMSTime());
    Unit* sacrolash = FindSacrolash(bot);
    Unit* twinTarget = sacrolash ? sacrolash : FindAlythess(bot);

    if (!twinTarget)
        return false;

    EredarTwinsThreatHolds const holds =
        AI_VALUE(EredarTwinsThreatHolds, "eredar twins threat holds");
    bool const shouldHoldThreat =
        (sacrolash ? holds.sacrolash : holds.alythess) == twinTarget->GetGUID();

    if (shouldHoldThreat)
    {
        return IsAttackingTarget(bot, twinTarget) ? StopAttackingTarget(bot, twinTarget) :
            SelectTarget(botAI, twinTarget);
    }

    if (AI_VALUE(Unit*, "current target") == twinTarget)
        return false;

    // Select a target without attacking while the DPS hold is active.
    return IsEredarTwinsStartHoldActive(bot) ? SelectTarget(botAI, twinTarget) :
        Attack(twinTarget);
}

bool EredarTwinsSetPetStanceAction::Execute(Event /*event*/)
{
    return SetMinionStancesForHold(
        bot, IsEredarTwinsStartHoldWindowActive(bot), _previousReactStates);
}

bool EredarTwinsSetPetStanceAction::ResetPetStance()
{
    bool const restored = SetMinionStancesForHold(bot, false, _previousReactStates);
    _previousReactStates.clear();
    return restored;
}

bool EredarTwinsVanishFromConflagrationAction::Execute(Event /*event*/)
{
    return botAI->CanCastSpell("vanish", bot) && botAI->CastSpell("vanish", bot);
}

bool EredarTwinsVanishFromConflagrationAction::isUseful()
{
    return bot->getClass() == CLASS_ROGUE;
}

bool EredarTwinsConflagrationTargetMoveFromGroupAction::Execute(Event /*event*/)
{
    // By level, not role: a ranged bot on the floor can't reach the balcony in time.
    Position const& position = bot->GetPositionZ() > EREDAR_TWINS_BALCONY_Z ?
        EREDAR_TWINS_BALCONY_CONFLAG_POSITION : EREDAR_TWINS_FLOOR_CONFLAG_POSITION;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, position, EREDAR_TWINS_CONFLAG_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

bool EredarTwinsMoveAwayFromSacrolashVictimAction::Execute(Event /*event*/)
{
    bot->CastStop();
    return MoveFromGroup(CONFLAGRATION_CLEARANCE);
}

bool EredarTwinsMoveAwayFromSacrolashVictimAction::isUseful()
{
    Unit* sacrolash = FindSacrolash(bot);
    Unit* victim = sacrolash ? sacrolash->GetVictim() : nullptr;
    return victim && bot->GetExactDist2d(victim) < CONFLAGRATION_CLEARANCE;
}

bool EredarTwinsDispelConflagrationTargetAction::Execute(Event /*event*/)
{
    Player* target = FindEredarTwinsStunnedConflagrationTarget(bot);
    if (!target)
        return false;

    // Rank 1 Dispel Magic removes one effect, all the stun needs.
    uint32 const spellId = Id(bot->getClass() == CLASS_PALADIN ?
        SwpSpells::SPELL_CLEANSE : SwpSpells::SPELL_DISPEL_MAGIC_RANK_1);

    return IsInSpellReach(bot, target, spellId) && botAI->CanCastSpell(spellId, target) &&
        botAI->CastSpell(spellId, target);
}
