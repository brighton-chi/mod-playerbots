/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "HyjalActions.h"
#include "EncounterHelpers.h"
#include "HyjalHelpers.h"
#include "Playerbots.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <vector>

using namespace HyjalHelpers;
using namespace EncounterHelpers;

// Shared

bool HyjalResetEncounterStatesAction::Execute(Event /*event*/)
{
    bool reset = false;

    Action* winterchillAction = context->GetAction("rage winterchill spread ranged in circle");
    if (winterchillAction && static_cast<RageWinterchillSpreadRangedInCircleAction*>(
            winterchillAction)->ResetWinterchillPositionReached())
    {
        reset = true;
    }

    Action* anetheronAction = context->GetAction("anetheron spread ranged in circle");
    if (anetheronAction && static_cast<AnetheronSpreadRangedInCircleAction*>(
            anetheronAction)->ResetAnetheronPositionReached())
    {
        reset = true;
    }

    Action* kazrogalAction = context->GetAction("kaz'rogal move away from group");
    if (kazrogalAction && static_cast<KazrogalMoveAwayFromGroupAction*>(
            kazrogalAction)->ResetBelowManaThreshold())
    {
        reset = true;
    }

    if (!IsMechanicTrackerBot(bot, HYJAL_MAP_ID))
        return reset;

    reset |= HyjalResetInstance(bot->GetInstanceId());

    return reset;
}

bool HyjalMisdirectBossToMainTankAction::Execute(Event /*event*/)
{
    Unit* boss = GetHyjalBoss(bot, _boss);
    if (!boss)
        return false;

    Player* mainTank = GetGroupMainTank(bot);
    if (!mainTank || !mainTank->IsAlive())
        return false;

    return MisdirectToTank(botAI, boss, mainTank);
}

bool HyjalMainTankPositionBossAction::Execute(Event /*event*/)
{
    Unit* boss = GetHyjalBoss(bot, _boss);
    if (!boss)
        return false;

    if (AI_VALUE(Unit*, "current target") != boss)
        return Attack(boss);

    if (boss->GetVictim() != bot || !bot->IsWithinMeleeRange(boss))
        return false;

    if (bot->GetHealthPct() < _bailBelowHealthPct)
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(bot, _position, HYJAL_ARRIVAL_DISTANCE, boss, moveX, moveY, backwards))
        return false;

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool HyjalClearDebuffWithImmunityAction::Execute(Event /*event*/)
{
    uint32 const spellId = GetSelfImmunitySpell(bot);
    return spellId && botAI->CanCastSpell(spellId, bot) && botAI->CastSpell(spellId, bot);
}

// Rage Winterchill

// Spread ranged DPS in a circle initially. After the initial spread, movement is free.
bool RageWinterchillSpreadRangedInCircleAction::Execute(Event /*event*/)
{
    if (_winterchillPositionReached)
        return false;

    constexpr MovementPriority priority = MovementPriority::MOVEMENT_COMBAT;
    if (IsWaitingForLastMove(priority))
        return false;

    float moveX;
    float moveY;
    float moveZ;
    if (!GetRangedRingStep(
            bot, WINTERCHILL_TANK_POSITION, WINTERCHILL_HEALER_RING_RADIUS,
            WINTERCHILL_RANGED_DPS_RING_RADIUS, moveX, moveY, moveZ, _winterchillPositionReached))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, moveZ, false, false, false, false, priority, true, false);
}

// Melee look for an open position within Winterchill's melee range. If there isn't one, which is
// likely when Death and Decay lands on melee, they take the shortest way out of it and wait.
bool RageWinterchillMeleeManeuverThroughDeathAndDecayAction::Execute(Event /*event*/)
{
    constexpr MovementPriority priority = MovementPriority::MOVEMENT_COMBAT;
    if (IsWaitingForLastMove(priority))
        return false;

    Unit* winterchill = GetHyjalBoss(bot, HyjalBosses::DATA_RAGE_WINTERCHILL);
    if (!winterchill)
        return false;

    Position pool;
    if (!GetDeathAndDecayPosition(botAI, pool))
        return false;

    float moveX;
    float moveY;
    float moveZ;
    if (!GetMeleeHazardManeuverStep(
            bot, winterchill, { pool }, DEATH_AND_DECAY_HAZARD_RADIUS, {}, moveX, moveY, moveZ))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, moveZ, false, false, false, false, priority, true, false);
}

// Avoid aoe skips Death and Decay, because its 20 yd radius is over Playerbots.MaxAoeAvoidRadius
// (15 yd by default). Ranged instead move to a point 1.5 yd past its edge that keeps them in range
// of their target, the way avoid aoe leaves smaller pools, or fall back to FleePosition if there's
// no such point.
bool RageWinterchillRangedGetOutOfDeathAndDecayAction::Execute(Event /*event*/)
{
    Position pool;
    if (!GetDeathAndDecayPosition(botAI, pool))
        return false;

    constexpr uint32 minInterval = 0;
    return StepOutOfArea(pool, DEATH_AND_DECAY_HAZARD_RADIUS, {}, minInterval) ||
        FleePosition(pool, DEATH_AND_DECAY_HAZARD_RADIUS, minInterval);
}

// Anetheron

bool AnetheronMisdirectBossAndInfernalsToTanksAction::Execute(Event /*event*/)
{
    Unit* anetheron = GetHyjalBoss(bot, HyjalBosses::DATA_ANETHERON);
    if (!anetheron)
        return false;

    Player* tank = nullptr;
    Unit* enemy = nullptr;
    if (anetheron->GetHealthPct() > BOSS_ENGAGED_HEALTH_PCT)
    {
        tank = GetGroupMainTank(bot);
        enemy = anetheron;
    }
    else if (Unit* infernal = GetLooseInfernal(botAI))
    {
        tank = GetInfernalTank(bot);
        enemy = infernal;
    }

    if (!enemy || !tank || !tank->IsAlive())
        return false;

    return MisdirectToTank(botAI, enemy, tank);
}

// As with Winterchill, the circle is just an initial spread, but against Anetheron, bots keep
// spreading a little all fight with FleePosition because of Carrion Swarm.
bool AnetheronSpreadRangedInCircleAction::Execute(Event /*event*/)
{
    if (_anetheronPositionReached)
    {
        constexpr uint32 minInterval = 2 * IN_MILLISECONDS;
        if (Player* nearestPlayer = GetNearestPlayerInRadius(bot, ANETHERON_RANGED_SPREAD_DISTANCE))
        {
            return FleePosition(
                nearestPlayer->GetPosition(), ANETHERON_RANGED_SPREAD_DISTANCE, minInterval);
        }

        return false;
    }

    constexpr MovementPriority priority = MovementPriority::MOVEMENT_COMBAT;
    if (IsWaitingForLastMove(priority))
        return false;

    float moveX;
    float moveY;
    float moveZ;
    if (!GetRangedRingStep(
            bot, ANETHERON_TANK_POSITION, ANETHERON_HEALER_RING_RADIUS,
            ANETHERON_RANGED_DPS_RING_RADIUS, moveX, moveY, moveZ, _anetheronPositionReached))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, moveZ, false, false, false, false, priority, true, false);
}

// Everyone standing near Inferno's target is about to be stunned, since the Infernal lands on the
// targeted player. The 3.5s cast is the whole window, and stepping out during the cast also gets
// bots out of the Infernal's Immolation radius before the damage begins.
bool AnetheronMoveAwayFromInfernoTargetAction::Execute(Event /*event*/)
{
    Unit* anetheron = GetHyjalBoss(bot, HyjalBosses::DATA_ANETHERON);
    if (!anetheron)
        return false;

    Player* infernoTarget = GetInfernoTarget(anetheron);
    if (!infernoTarget || infernoTarget == bot)
        return false;

    constexpr uint32 minInterval = 0;
    return FleePosition(infernoTarget->GetPosition(), INFERNAL_CLEARANCE, minInterval);
}

// The Inferno target, and anybody else an Infernal attacks, runs to the Infernal position nearer
// the Infernal tank, so that the Infernal lands there or follows them there.
bool AnetheronBringInfernalToInfernalTankAction::Execute(Event /*event*/)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, GetInfernalTankPosition(bot), HYJAL_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

// An Infernal burns everybody within 10 yd with Immolation, so everybody but the tanks and the
// Infernal's target moves out of it.
bool AnetheronGetOutOfImmolationAction::Execute(Event /*event*/)
{
    Unit* infernal = GetNearestInfernal(botAI);
    if (!infernal)
        return false;

    constexpr uint32 minInterval = 0;
    return FleePosition(infernal->GetPosition(), INFERNAL_CLEARANCE, minInterval);
}

// Note that Infernals cannot be taunted.
bool AnetheronInfernalTankTakePositionAction::Execute(Event /*event*/)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, GetInfernalTankPosition(bot), HYJAL_ARRIVAL_DISTANCE,
            GetInfernalTargetingBot(botAI), moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

// Melee stay on Anetheron throughout. Ranged attack Infernals if they are reasonably nearby.
bool AnetheronAssignDpsPriorityAction::Execute(Event /*event*/)
{
    Unit* anetheron = GetHyjalBoss(bot, HyjalBosses::DATA_ANETHERON);
    if (!anetheron)
        return false;

    if (PlayerbotAI::IsMelee(bot))
        return AI_VALUE(Unit*, "current target") != anetheron && Attack(anetheron);

    if (Unit* infernal = GetInfernalToAttack(botAI, anetheron))
    {
        // Wait for the tank to pick up the Infernal before attacking it.
        Player* infernalTank = GetInfernalTank(bot);
        if (!infernalTank || infernal->GetVictim() == infernalTank)
            return AI_VALUE(Unit*, "current target") != infernal && Attack(infernal);
    }

    return AI_VALUE(Unit*, "current target") != anetheron && Attack(anetheron);
}

// Kaz'rogal

bool KazrogalAssistTanksMoveInFrontAction::Execute(Event /*event*/)
{
    Player* mainTank = GetGroupMainTank(bot);
    if (!mainTank)
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, mainTank->GetPosition(), KAZROGAL_ASSIST_TANK_ARRIVAL_DISTANCE, nullptr, moveX,
            moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool KazrogalSpreadRangedInArcAction::Execute(Event /*event*/)
{
    constexpr MovementPriority priority = MovementPriority::MOVEMENT_COMBAT;
    if (IsWaitingForLastMove(priority))
        return false;

    std::vector<Player*> const rangedMembers = GetRangedMembers(bot);
    auto findIt = std::find(rangedMembers.begin(), rangedMembers.end(), bot);
    if (findIt == rangedMembers.end())
        return false;

    size_t const count = rangedMembers.size();
    size_t const botIndex = std::distance(rangedMembers.begin(), findIt);

    Unit* kazrogal = GetHyjalBoss(bot, HyjalBosses::DATA_KAZROGAL);
    if (!kazrogal)
        return false;

    float const arcRadius = GetKazrogalRangedArcRadius(kazrogal);
    float const arcSpan = GetKazrogalRangedArcSpan(arcRadius);
    float const arcStart = KAZROGAL_RANGED_ARC_CENTER - arcSpan / 2.0f;

    float const angle = (count == 1) ? KAZROGAL_RANGED_ARC_CENTER :
        (arcStart + arcSpan * static_cast<float>(botIndex) / static_cast<float>(count - 1));

    float const targetX = kazrogal->GetPositionX() + arcRadius * std::cos(angle);
    float const targetY = kazrogal->GetPositionY() + arcRadius * std::sin(angle);
    if (bot->GetExactDist2d(targetX, targetY) <= HYJAL_ARRIVAL_DISTANCE)
        return false;

    constexpr float moveDist = 3.5f;
    float moveX;
    float moveY;
    float moveZ;
    if (!CanTakeStepTowards(bot, targetX, targetY, moveDist, moveX, moveY, moveZ))
        return false;

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, moveZ, false, false, false, false, priority, true, false);
}

// Once a bot drops to MARK_DANGER_MANA, it stays away from the group until it's back above
// MARK_REJOIN_MANA, so it doesn't run back and forth while its mana hovers near one level.
bool KazrogalMoveAwayFromGroupAction::Execute(Event /*event*/)
{
    if (bot->GetPower(POWER_MANA) > MARK_REJOIN_MANA)
    {
        _belowManaThreshold = false;
        return false;
    }

    _belowManaThreshold = true;

    Player* nearestPlayer = GetNearestPlayerInRadius(bot, MARK_EXPLOSION_CLEARANCE);
    if (!nearestPlayer)
        return false;

    float const step = MARK_EXPLOSION_CLEARANCE - bot->GetExactDist2d(nearestPlayer);

    // Away from whoever is nearest. This combination of away from Kaz'rogal and nearest player
    // gets the bots a distance away from the boss before spreading sideways.
    Unit* kazrogal = GetHyjalBoss(bot, HyjalBosses::DATA_KAZROGAL);
    if (kazrogal && nearestPlayer->GetExactDist2d(kazrogal) > bot->GetExactDist2d(kazrogal))
        return MoveAway(kazrogal, step);

    return MoveAway(nearestPlayer, step);
}

// The bot is staying away from the group until its mana recovers.
bool KazrogalMoveAwayFromGroupAction::IsBelowManaThreshold(AiObjectContext* botContext)
{
    Action* action = botContext->GetAction("kaz'rogal move away from group");
    return action && static_cast<KazrogalMoveAwayFromGroupAction*>(action)->_belowManaThreshold;
}

bool KazrogalActivateAspectOfTheViperAction::Execute(Event /*event*/)
{
    return botAI->CanCastSpell(Id(HyjalSpells::SPELL_ASPECT_OF_THE_VIPER), bot) &&
        botAI->CastSpell(Id(HyjalSpells::SPELL_ASPECT_OF_THE_VIPER), bot);
}

bool KazrogalCancelImmunityAction::Execute(Event /*event*/)
{
    uint32 const spellId = GetSelfImmunitySpell(bot);
    if (!spellId || !bot->HasAura(spellId))
        return false;

    bot->RemoveOwnedAura(spellId, ObjectGuid::Empty, 0, AURA_REMOVE_BY_CANCEL);
    return true;
}

// Life Tap first, then cast Shadow Ward if there isn't enough health to do so
bool KazrogalWarlockManageManaAction::Execute(Event /*event*/)
{
    if (bot->GetPower(POWER_MANA) <= MARK_LIFE_TAP_MANA &&
        botAI->CanCastSpell("life tap", bot) && botAI->CastSpell("life tap", bot))
    {
        return true;
    }

    if (!HasMarkOfKazrogal(bot))
        return false;

    return botAI->CanCastSpell("shadow ward", bot) && botAI->CastSpell("shadow ward", bot);
}

// Azgalor

// Ranged keep away from Azgalor and out of a Lesser Doomguard's War Stomp, and spread from each
// other unless they're attacking the Doomguard.
bool AzgalorSpreadRangedAction::Execute(Event /*event*/)
{
    Unit* azgalor = GetHyjalBoss(bot, HyjalBosses::DATA_AZGALOR);
    if (!azgalor)
        return false;

    constexpr uint32 minInterval = 0;
    if (bot->GetExactDist2d(azgalor) < AZGALOR_RANGED_MIN_DISTANCE &&
        FleePosition(azgalor->GetPosition(), AZGALOR_RANGED_MIN_DISTANCE, minInterval))
    {
        return true;
    }

    Unit* doomguard = GetLesserDoomguard(botAI);
    if (doomguard && bot->GetExactDist2d(doomguard) < DOOMGUARD_WAR_STOMP_HAZARD_RADIUS)
    {
        return FleePosition(
            doomguard->GetPosition(), DOOMGUARD_WAR_STOMP_HAZARD_RADIUS, minInterval);
    }

    if (doomguard && AI_VALUE(Unit*, "current target") == doomguard)
        return false;

    Player* nearestPlayer = GetNearestPlayerInRadius(bot, AZGALOR_RANGED_SPREAD_DISTANCE);
    return nearestPlayer &&
        FleePosition(nearestPlayer->GetPosition(), AZGALOR_RANGED_SPREAD_DISTANCE);
}

// As with Winterchill, melee look for an open position within Azgalor's melee range, but never in
// his front, because of Cleave. If there isn't one, they take the shortest way out of Rain of Fire
// that stays out of Cleave.
bool AzgalorMeleeManeuverThroughFireAction::Execute(Event /*event*/)
{
    constexpr MovementPriority priority = MovementPriority::MOVEMENT_COMBAT;
    if (IsWaitingForLastMove(priority))
        return false;

    Unit* azgalor = GetHyjalBoss(bot, HyjalBosses::DATA_AZGALOR);
    if (!azgalor)
        return false;

    std::vector<Position> const& pools = GetRainOfFirePositions(botAI);
    if (pools.empty())
        return false;

    std::vector<BlockedArc> const cleaveArc = {
        { azgalor->GetOrientation(), CLEAVE_ARC_CLEARANCE / 2.0f } };

    auto cleaveSafe = [azgalor](float x, float y)
    {
        return IsSafeFromAzgalorCleave(azgalor, x, y);
    };

    float moveX;
    float moveY;
    float moveZ;
    if (!GetMeleeHazardManeuverStep(
            bot, azgalor, pools, RAIN_OF_FIRE_HAZARD_RADIUS, cleaveArc, moveX, moveY, moveZ,
            cleaveSafe))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, moveZ, false, false, false, false, priority, true, false);
}

// Avoid aoe is held for the whole Azgalor fight. Ranged instead move to a point 1.5 yd past Rain of
// Fire's edge that keeps them in range of their target, or fall back to FleePosition if there's no
// such point.
bool AzgalorRangedGetOutOfRainOfFireAction::Execute(Event /*event*/)
{
    std::vector<Position> const& pools = GetRainOfFirePositions(botAI);
    if (pools.empty())
        return false;

    Position const& pool = pools.front();
    constexpr uint32 minInterval = 0;
    return StepOutOfArea(pool, RAIN_OF_FIRE_HAZARD_RADIUS, {}, minInterval) ||
        FleePosition(pool, RAIN_OF_FIRE_HAZARD_RADIUS, minInterval);
}

bool AzgalorMoveToDoomguardTankAction::Execute(Event /*event*/)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, AZGALOR_DOOMGUARD_POSITION, HYJAL_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

bool AzgalorTankPositionDoomguardAction::Execute(Event /*event*/)
{
    Position const& position = AZGALOR_DOOMGUARD_POSITION;

    Unit* doomguard = GetLesserDoomguard(botAI);
    if (doomguard)
    {
        if (AI_VALUE(Unit*, "current target") != doomguard)
            return Attack(doomguard);

        if (doomguard->GetVictim() != bot || !bot->IsWithinMeleeRange(doomguard))
            return false;
    }
    else if (bot->GetExactDist2d(position) <= HYJAL_ARRIVAL_DISTANCE)
    {
        // If at position and still no Doomguard, just wait.
        return true;
    }

    // With no Doomguard up, this moves to the tanking position preemptively.
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, position, HYJAL_ARRIVAL_DISTANCE, doomguard, moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool AzgalorAssignDpsPriorityAction::Execute(Event /*event*/)
{
    Unit* azgalor = GetHyjalBoss(bot, HyjalBosses::DATA_AZGALOR);
    if (!azgalor)
        return false;

    if (PlayerbotAI::IsMelee(bot))
        return AI_VALUE(Unit*, "current target") != azgalor && Attack(azgalor);

    Unit* target = GetAzgalorRangedTarget(botAI, azgalor);
    return AI_VALUE(Unit*, "current target") != target && Attack(target);
}

bool AzgalorCommandPetTargetAction::Execute(Event /*event*/)
{
    Guardian* pet = bot->GetGuardianPet();
    if (!pet)
        return false;

    Unit* target = GetAzgalorPetTarget(botAI, pet);
    return target && CommandPetAttack(pet, target);
}

// Archimonde

bool ArchimondeSetTremorTotemAction::isUseful()
{
    return !AI_VALUE2(bool, "has totem", "tremor totem");
}

bool ArchimondeSetTremorTotemAction::Execute(Event /*event*/)
{
    constexpr uint32 tremorTotem = Id(HyjalSpells::SPELL_TREMOR_TOTEM);
    return botAI->CanCastSpell(tremorTotem, bot) && botAI->CastSpell(tremorTotem, bot);
}

// Air Burst knocks everyone around its target into the air. Losing the whole melee group at once
// is what has to be avoided, since Archimonde starts wagging his fat finger and one-shotting ranged
// when nobody is left in melee range. Thus, the avoidance is to get away from the tank.
bool ArchimondeKeepAirBurstAwayFromTankAction::Execute(Event /*event*/)
{
    Unit* archimonde = GetHyjalBoss(bot, HyjalBosses::DATA_ARCHIMONDE);
    if (!archimonde)
        return false;

    Unit* activeTank = archimonde->GetVictim();
    if (!activeTank)
        return false;

    AirBurstData airBurst;
    if (!GetPendingAirBurstCast(bot->GetInstanceId(), airBurst))
        return false;

    if (airBurst.targetGuid != activeTank->GetGUID() && airBurst.targetGuid != bot->GetGUID())
        return false;

    float const distanceToActiveTank = bot->GetExactDist2d(activeTank);
    if (distanceToActiveTank >= AIR_BURST_CLEARANCE)
        return false;

    return MoveAway(activeTank, AIR_BURST_CLEARANCE - distanceToActiveTank);
}

bool ArchimondeSpreadRangedAction::Execute(Event /*event*/)
{
    Player* nearestPlayer = GetNearestPlayerInRadius(bot, ARCHIMONDE_RANGED_SPREAD_DISTANCE);
    if (!nearestPlayer)
        return false;

    constexpr uint32 minInterval = 3000;
    return FleePosition(
        nearestPlayer->GetPosition(), ARCHIMONDE_RANGED_SPREAD_DISTANCE, minInterval);
}

bool ArchimondeAvoidDoomfireAction::Execute(Event /*event*/)
{
    MovementPriority const escapePriority = PlayerbotAI::IsHeal(bot) ?
        MovementPriority::MOVEMENT_COMBAT : MovementPriority::MOVEMENT_FORCED;
    // Never below the approach's priority, so this can't refuse a move the approach could make.
    if (IsWaitingForLastMove(escapePriority))
        return false;

    std::vector<Position> const& trail = GetDoomfirePositions(botAI);

    float const botX = bot->GetPositionX();
    float const botY = bot->GetPositionY();

    Position const* nearest = nullptr;
    float nearestDistance = std::numeric_limits<float>::max();
    float totalDx = 0.0f;
    float totalDy = 0.0f;

    for (Position const& patch : trail)
    {
        float const d = bot->GetExactDist2d(patch);
        if (d >= DOOMFIRE_FIELD_RADIUS)
            continue;

        if (d < nearestDistance)
        {
            nearest = &patch;
            nearestDistance = d;
        }

        if (d > 0.0f)
        {
            float const weight = (DOOMFIRE_FIELD_RADIUS - d) / DOOMFIRE_FIELD_RADIUS;
            totalDx += (botX - patch.GetPositionX()) / d * weight;
            totalDy += (botY - patch.GetPositionY()) / d * weight;
        }
    }

    float norm = std::sqrt(totalDx * totalDx + totalDy * totalDy);
    float moveDist = (nearest && nearestDistance < DOOMFIRE_DANGER_RADIUS) ?
        DOOMFIRE_DANGER_RADIUS - nearestDistance : 0.0f;

    constexpr float minFieldStrength = 0.05f;
    if (nearest && nearestDistance < DOOMFIRE_BURN_RADIUS && norm < minFieldStrength)
    {
        constexpr uint8 fanSteps = 12;
        constexpr float escapeStep = 10.0f;
        bool found = false;

        for (uint8 pass = 0; pass < 2 && !found; ++pass)
        {
            bool const validate = (pass == 0);
            float bestClearance = -1.0f;

            for (uint8 i = 0; i < fanSteps; ++i)
            {
                float const angle = 2.0f * static_cast<float>(M_PI) * i / fanSteps;
                float const testX = botX + std::cos(angle) * DOOMFIRE_DANGER_RADIUS;
                float const testY = botY + std::sin(angle) * DOOMFIRE_DANGER_RADIUS;

                float clearance = DOOMFIRE_FIELD_RADIUS;
                for (Position const& patch : trail)
                    clearance = std::min(clearance, patch.GetExactDist2d(testX, testY));

                if (clearance <= bestClearance)
                    continue;

                float stepX = testX;
                float stepY = testY;
                float stepZ = bot->GetPositionZ();
                if (validate &&
                    !CanTakeStepTowards(bot, testX, testY, escapeStep, stepX, stepY, stepZ))
                {
                    continue;
                }

                bestClearance = clearance;
                totalDx = stepX - botX;
                totalDy = stepY - botY;
                found = true;
            }
        }

        norm = std::sqrt(totalDx * totalDx + totalDy * totalDy);
        moveDist = norm;
    }

    Unit* archimonde = GetHyjalBoss(bot, HyjalBosses::DATA_ARCHIMONDE);
    if (!archimonde)
        return false;

    if (norm > 0.0f && moveDist >= 0.5f)
    {
        float const targetX = botX + (totalDx / norm) * moveDist;
        float const targetY = botY + (totalDy / norm) * moveDist;

        bool const backwards = archimonde->GetVictim() == bot;

        return MoveTo(
            HYJAL_MAP_ID, targetX, targetY, bot->GetPositionZ(), false, false,
            false, false, escapePriority, true, backwards);
    }

    bool const inPosition = PlayerbotAI::IsRanged(bot) ?
        IsWithinStandardSpellRange(botAI, archimonde) :
        bot->GetExactDist2d(archimonde) <= bot->GetMeleeRange(archimonde) - MELEE_RANGE_INSET;

    if (inPosition)
        return false;

    constexpr float arrivalDist = 0.5f;
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, archimonde->GetPosition(), arrivalDist, nullptr, moveX, moveY, backwards))
    {
        return false;
    }

    if (IsPositionNearDoomfire(botAI, moveX, moveY, DOOMFIRE_DANGER_RADIUS))
        return false;

    return MoveTo(
        HYJAL_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}
