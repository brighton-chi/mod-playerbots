/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SWPActions.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"
#include "RtiTargetValue.h"
#include "SWPEncounter_KJ.h"
#include "SWPShared.h"
#include <cmath>
#include <limits>

using namespace SwpHelpers;
using namespace EncounterHelpers;

bool KiljaedenAnnounceDragonOrbUserAction::Execute(Event /*event*/)
{
    return UpdateKiljaedenDragonOrbUserAnnouncement(botAI);
}

bool KiljaedenAnnounceDragonOrbUserAction::isUseful()
{
    return IsMechanicTrackerBot(bot, SWP_MAP_ID);
}

bool KiljaedenMarkHandOfTheDeceiverAction::Execute(Event /*event*/)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    Unit* hand = GetKiljaedenSkullHand(botAI);
    if (!hand || group->GetTargetIcon(RtiTargetValue::skullIndex) == hand->GetGUID())
        return false;

    return MarkTargetWithSkull(bot, hand);
}

bool KiljaedenMarkHandOfTheDeceiverAction::isUseful()
{
    return IsMechanicTrackerBot(bot, SWP_MAP_ID);
}

// Hammer of Justice!
bool KiljaedenMoveHolyPaladinIntoStunRangeAction::Execute(Event /*event*/)
{
    Unit* hand = nullptr;
    if (!TryGetKiljaedenControlledHand(botAI, hand))
        hand = GetKiljaedenSkullHand(botAI);

    if (!hand)
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, hand->GetPosition(), HAND_HOLY_PALADIN_STANDOFF, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool KiljaedenMoveHolyPaladinIntoStunRangeAction::isUseful()
{
    return bot->getClass() == CLASS_PALADIN && PlayerbotAI::IsHeal(bot);
}

bool KiljaedenTankAssignedHandAction::Execute(Event /*event*/)
{
    Unit* hand = GetKiljaedenTankedHand(botAI);
    return hand && Attack(hand);
}

bool KiljaedenMisdirectHandToTankAction::Execute(Event /*event*/)
{
    Unit* hand = nullptr;
    Player* tank = nullptr;
    if (!TryGetKiljaedenMisdirect(botAI, hand, tank) || hand->GetVictim() == tank)
        return false;

    return MisdirectTargetToTank(botAI, hand, tank);
}

bool KiljaedenControlHandsOfTheDeceiverAction::Execute(Event /*event*/)
{
    std::vector<Unit*> hands;
    Unit* controlledHand = nullptr;
    if (!TryGetKiljaedenControlledHand(botAI, controlledHand))
        hands = GetKiljaedenHands(botAI);
    else if (controlledHand)
        hands.push_back(controlledHand);

    for (Unit* target : hands)
    {
        if (target->GetHealthPct() <= HAND_CC_IMMUNE_HP_PERCENT)
            continue;

        if (target->HasUnitState(UNIT_STATE_STUNNED) || target->HasSilenceAura() ||
            IsKiljaedenHandControlClaimed(target))
        {
            continue;
        }

        if ((!IsStunDiminished(target) && CastStunOnHand(target)) || CastSilenceOnHand(target))
        {
            ClaimKiljaedenHandControl(target);
            return true;
        }
    }

    return false;
}

// Stuns share one diminishing returns group on a Hand: the third lasts a quarter as long and the
// fourth not at all, until 15 s pass without one. Silences don't diminish on creatures.
bool KiljaedenControlHandsOfTheDeceiverAction::IsStunDiminished(Unit* hand)
{
    return hand->GetDiminishing(DIMINISHING_CONTROLLED_STUN) >= DIMINISHING_LEVEL_3;
}

bool KiljaedenControlHandsOfTheDeceiverAction::CastStunOnHand(Unit* hand)
{
    auto const getSpellId = [&](char const* name) { return AI_VALUE2(uint32, "spell id", name); };

    switch (bot->getClass())
    {
        case CLASS_DRUID:
        {
            return (botAI->HasStrategy("bear", BOT_STATE_COMBAT) &&
                    CastOnHand(hand, getSpellId("bash"))) ||
                (botAI->HasStrategy("cat", BOT_STATE_COMBAT) &&
                 bot->GetComboPoints() >= 4 && CastOnHand(hand, getSpellId("maim")));
        }
        case CLASS_MAGE:
            return CastOnHand(hand, Id(SwpSpells::SPELL_DEEP_FREEZE));
        case CLASS_PALADIN:
            return CastOnHand(hand, getSpellId("hammer of justice"));
        case CLASS_ROGUE:
            return bot->GetComboPoints() >= 4 && CastOnHand(hand, getSpellId("kidney shot"));
        case CLASS_WARLOCK:
            return CastOnHand(hand, getSpellId("shadowfury"));
        case CLASS_WARRIOR:
        {
            return CastOnHand(hand, Id(SwpSpells::SPELL_CONCUSSION_BLOW)) ||
                (bot->isInFront(hand, SHOCKWAVE_CONE_ARC) &&
                 CastOnHand(hand, getSpellId("shockwave")));
        }
        default:
        {
            return bot->getRace() == RACE_TAUREN &&
                CastOnHand(hand, Id(SwpSpells::SPELL_WAR_STOMP));
        }
    }
}

bool KiljaedenControlHandsOfTheDeceiverAction::CastSilenceOnHand(Unit* hand)
{
    switch (bot->getClass())
    {
        case CLASS_HUNTER:
            return CastOnHand(hand, Id(SwpSpells::SPELL_SILENCING_SHOT));
        case CLASS_PRIEST:
            return CastOnHand(hand, Id(SwpSpells::SPELL_SILENCE));
        case CLASS_DEATH_KNIGHT:
            return CastOnHand(hand, Id(SwpSpells::SPELL_STRANGULATE));
        default:
        {
            return bot->getRace() == RACE_BLOODELF &&
                CastOnHand(hand, AI_VALUE2(uint32, "spell id", "arcane torrent"));
        }
    }
}

bool KiljaedenControlHandsOfTheDeceiverAction::CastOnHand(Unit* hand, uint32 spellId)
{
    return IsInSpellReach(bot, hand, spellId) && botAI->CanCastSpell(spellId, hand) &&
        botAI->CastSpell(spellId, hand);
}

bool KiljaedenStartDpsHoldTimerAction::Execute(Event /*event*/)
{
    return EmplaceIfUnset(KiljaedenState(bot->GetInstanceId()).dpsHoldStartMs, getMSTime());
}

bool KiljaedenSelectTargetForHoldAction::isUseful()
{
    return botAI->GetState() == BOT_STATE_NON_COMBAT;
}

bool KiljaedenSelectTargetForHoldAction::Execute(Event /*event*/)
{
    if (!PlayerbotAI::IsTank(bot))
        return SelectTarget(botAI, AI_VALUE(Unit*, "dps target"));

    return SelectTarget(botAI, AI_VALUE(Unit*, "tank target"));
}

// When Reflections activate after 3s, they begin attack with SMART_ACTION_ATTACK_START, which sets
// a random victim. Thus, the first hit after activation immediately grabs aggro.
bool KiljaedenPickUpSinisterReflectionAction::Execute(Event /*event*/)
{
    // This grid search captures the 3s after spawn, during which Reflections are passive and
    // neither "find target" nor standard target acquisition through "attackers" can locate it.
    Creature* reflection = GetNearestSinisterReflection(bot);

    // Once Reflections are aggressive, tank assist can take over.
    if (!reflection || reflection->GetReactState() != REACT_PASSIVE)
        return false;

    if (AI_VALUE(Unit*, "current target") != reflection)
        return Attack(reflection);

    auto const castSpell = [&](char const* name)
    {
        uint32 const spellId = AI_VALUE2(uint32, "spell id", name);
        return IsInSpellReach(bot, reflection, spellId) &&
            botAI->CanCastSpell(spellId, reflection) && botAI->CastSpell(spellId, reflection);
    };

    // A charge goes straight to the Reflection, into KJ's Knockback if he is in the way.
    bool const canCharge = !IsLineThroughKiljaedenKnockback(*bot, *reflection);

    switch (bot->getClass())
    {
        case CLASS_DEATH_KNIGHT:
            return castSpell("death and decay") || castSpell("icy touch");
        case CLASS_DRUID:
            return (canCharge && castSpell("feral charge - bear")) || castSpell("challenging roar");
        case CLASS_PALADIN:
            return castSpell("avenger's shield") || castSpell("consecration");
        case CLASS_WARRIOR:
            return (canCharge && castSpell("charge")) || castSpell("challenging shout");
        default:
            return false;
    }
}

bool KiljaedenPickUpSinisterReflectionAction::isUseful()
{
    return !PlayerbotAI::IsMainTank(bot);
}

bool KiljaedenPositionAndMoveTanksAction::Execute(Event /*event*/)
{
    if (!PlayerbotAI::IsMainTank(bot) && GetNearestSinisterReflection(bot))
        return MoveAroundKiljaedenToReflection();

    return StepToPosition(KILJAEDEN_TANK_POSITION, SWP_ARRIVAL_DISTANCE);
}

// The standard move to a target goes straight, so an off-tank whose Reflection is across Kil'jaeden
// goes around him on the ring until the straight line clears, then the standard move takes over.
bool KiljaedenPositionAndMoveTanksAction::MoveAroundKiljaedenToReflection()
{
    Unit* target = AI_VALUE(Unit*, "current target");
    if (!target || target->GetEntry() != Id(SwpNpcs::NPC_SINISTER_REFLECTION) ||
        !IsLineThroughKiljaedenKnockback(*bot, *target))
    {
        return false;
    }

    constexpr float arrivalDist = 0.0f;
    return StepToPosition(*target, arrivalDist);
}

bool KiljaedenPositionAndMoveTanksAction::StepToPosition(
    Position const& position, float arrivalDist)
{
    float moveX;
    float moveY;
    if (!GetKiljaedenStepToPosition(bot, position, arrivalDist, moveX, moveY))
        return false;

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool KiljaedenPositionMeleeAndAvoidArmageddonsAction::Execute(Event /*event*/)
{
    PruneExpiredKiljaedenArmageddons(bot->GetInstanceId());

    Position position;
    if (!TryGetMeleePosition(position))
        return false;

    if (!TryAdjustMeleeForArmageddon(position))
        return false;

    float moveX;
    float moveY;
    if (!GetKiljaedenStepToPosition(bot, position, SWP_ARRIVAL_DISTANCE, moveX, moveY))
        return false;

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool KiljaedenPositionMeleeAndAvoidArmageddonsAction::TryGetMeleePosition(Position& position) const
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    if (bot->HasAura(Id(SwpSpells::SPELL_FIRE_BLOOM)) &&
        !CanClearKiljaedenFireBloomWithImmunity(
            bot, GetSwpBoss(bot, SwpBosses::DATA_KILJAEDEN)) &&
        IsOutsideKiljaedenArmageddons(bot->GetInstanceId(), KILJAEDEN_MELEE_BACK_POSITION))
    {
        position = KILJAEDEN_MELEE_BACK_POSITION;
        return true;
    }

    size_t meleeIndex = 0;
    bool foundAssignment = false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !bot->IsInMap(member) || !GET_PLAYERBOT_AI(member) ||
            !PlayerbotAI::IsMelee(member) || PlayerbotAI::IsTank(member))
        {
            continue;
        }

        if (member == bot)
        {
            foundAssignment = true;
            break;
        }

        ++meleeIndex;
    }

    if (!foundAssignment)
        return false;

    position = meleeIndex % 2 == 0 ? KILJAEDEN_S_MELEE_POSITION : KILJAEDEN_E_MELEE_POSITION;
    return true;
}

bool KiljaedenPositionMeleeAndAvoidArmageddonsAction::TryAdjustMeleeForArmageddon(
    Position& position)
{
    KiljaedenEncounterState const* state = FindKiljaedenState(bot->GetInstanceId());
    if (!state || state->armageddons.empty())
        return true;

    uint32 const instanceId = bot->GetInstanceId();
    if (IsOutsideKiljaedenArmageddons(instanceId, position))
        return true;

    bool const isSouthPosition = position == KILJAEDEN_S_MELEE_POSITION;
    Position const& swapPosition =
        isSouthPosition ? KILJAEDEN_E_MELEE_POSITION : KILJAEDEN_S_MELEE_POSITION;
    if (IsOutsideKiljaedenArmageddons(instanceId, swapPosition))
    {
        position = swapPosition;
        return true;
    }

    if (!IsOutsideKiljaedenArmageddons(instanceId, KILJAEDEN_MELEE_BACK_POSITION))
        return false;

    position = KILJAEDEN_MELEE_BACK_POSITION;
    return true;
}

bool KiljaedenPositionRangedAndAvoidArmageddonsAction::Execute(Event /*event*/)
{
    Position position;
    if (!TryGetRangedPosition(position))
        return false;

    if (!TryAdjustRangedForArmageddon(position))
        return false;

    float moveX;
    float moveY;
    if (!GetKiljaedenStepToPosition(bot, position, SWP_ARRIVAL_DISTANCE, moveX, moveY))
        return false;

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool KiljaedenPositionRangedAndAvoidArmageddonsAction::TryGetRangedPosition(
    Position& position) const
{
    EnsureKiljaedenRangedAssignments(bot);

    KiljaedenEncounterState const* state = FindKiljaedenState(bot->GetInstanceId());
    if (!state)
        return false;

    auto const assignmentItr = state->rangedAssignments.find(bot->GetGUID());
    if (assignmentItr == state->rangedAssignments.end())
        return false;

    position = KILJAEDEN_RANGED_POSITIONS[assignmentItr->second];
    return true;
}

bool KiljaedenPositionRangedAndAvoidArmageddonsAction::TryAdjustRangedForArmageddon(
    Position& position)
{
    EnsureKiljaedenRangedArmageddonAssignments(bot);
    KiljaedenEncounterState const* state = FindKiljaedenState(bot->GetInstanceId());
    if (!state)
        return true;

    auto const tempAssignmentItr = state->rangedArmageddonAssignments.find(bot->GetGUID());
    if (tempAssignmentItr == state->rangedArmageddonAssignments.end())
        return true;

    position = KILJAEDEN_RANGED_POSITIONS[tempAssignmentItr->second];
    return true;
}

bool KiljaedenStackForShieldOfTheBlueAction::Execute(Event /*event*/)
{
    Position destination = KILJAEDEN_TANK_POSITION;
    if (bot->HasAura(Id(SwpSpells::SPELL_FIRE_BLOOM)))
    {
        Unit* kiljaeden = GetSwpBoss(bot, SwpBosses::DATA_KILJAEDEN);
        if (!kiljaeden)
            return false;

        if (!CanClearKiljaedenFireBloomWithImmunity(bot, kiljaeden) &&
            GetKiljaedenDarknessTimeLeftMs(kiljaeden) >= SHIELD_OF_THE_BLUE_CAST_WINDOW_MS)
        {
            destination = GetKiljaedenFireBloomWaitPosition(bot);
        }
    }

    float moveX;
    float moveY;
    if (!GetKiljaedenStepToPosition(bot, destination, SWP_ARRIVAL_DISTANCE, moveX, moveY))
        return false;

    bot->CastStop();
    bool const isMoving = MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);

    // A step is refused while the last one's wait runs, and the wait is set at the speed the step
    // started with. A snare that ends mid-step (Flame Dart) leaves the bot standing for the rest of
    // the wait, so the action keeps the tick: otherwise a cast can start then and hold the bot.
    return isMoving || botAI->CanMove();
}

bool KiljaedenUseDragonOrbAction::Execute(Event /*event*/)
{
    GameObject* closestOrb = nullptr;
    GameObject* closestInUseOrb = nullptr;
    float closestDistance = std::numeric_limits<float>::max();
    float closestInUseOrbDistance = std::numeric_limits<float>::max();

    for (auto const& orbGuid : context->GetValue<GuidVector>("kiljaeden dragon orbs")->RefGet())
    {
        GameObject* orb = botAI->GetGameObject(orbGuid);
        if (!orb)
            continue;

        float const distance = bot->GetExactDist2d(orb);
        if (orb->HasGameObjectFlag(GO_FLAG_IN_USE))
        {
            if (distance < closestInUseOrbDistance)
            {
                closestInUseOrb = orb;
                closestInUseOrbDistance = distance;
            }

            continue;
        }

        if (orb->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE))
            continue;

        if (distance < closestDistance)
        {
            closestOrb = orb;
            closestDistance = distance;
        }
    }

    // Failsafe to keep the orb user from leaving early
    if (closestInUseOrb)
    {
        if (closestInUseOrbDistance <= DRAGON_ORB_IN_USE_HOLD_DISTANCE)
            return true;

        return StepToPosition(closestInUseOrb->GetPosition(), DRAGON_ORB_IN_USE_HOLD_DISTANCE);
    }

    if (!closestOrb)
        return false;

    if (closestOrb->IsAtInteractDistance(*bot, closestOrb->GetInteractionDistance()))
    {
        closestOrb->Use(bot);
        KiljaedenState(bot->GetInstanceId()).dragonOrbUsers.insert(bot->GetGUID());
        return true;
    }

    constexpr float approachMargin = 0.5f;
    float const targetDist = closestOrb->GetInteractionDistance() - approachMargin;
    float const angle = closestOrb->GetAngle(bot);
    Position const approach(
        closestOrb->GetPositionX() + std::cos(angle) * targetDist,
        closestOrb->GetPositionY() + std::sin(angle) * targetDist, bot->GetPositionZ());

    // The interaction test above is the arrival test; the step lands on the approach point.
    return StepToPosition(approach, 0.0f);
}

bool KiljaedenUseDragonOrbAction::StepToPosition(Position const& position, float arrivalDist)
{
    float moveX;
    float moveY;
    if (!GetKiljaedenStepToPosition(bot, position, arrivalDist, moveX, moveY))
        return false;

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

bool KiljaedenDragonBuffAndProtectRaidAction::Execute(Event /*event*/)
{
    Unit* kiljaeden = GetSwpBoss(bot, SwpBosses::DATA_KILJAEDEN);
    if (!kiljaeden)
        return false;

    // End remaining bot drake control after phase changes, which may not be ideal but
    // is the safer approach without knowing the player's composition or raid knowledge.
    if (kiljaeden->FindCurrentSpellBySpellId(Id(SwpSpells::SPELL_SHADOW_SPIKE)))
    {
        if (!HasKiljaedenDragonAura(bot))
            return false;

        bot->RemoveOwnedAura(
            Id(SwpSpells::SPELL_VENGEANCE_OF_THE_BLUE_FLIGHT),
            ObjectGuid::Empty, 0, AURA_REMOVE_BY_CANCEL);

        return true;
    }

    Unit* dragon = GetKiljaedenControlledDragon(bot);
    if (!dragon)
        return false;

    if (IsKiljaedenCastingDarknessOfAThousandSouls(kiljaeden))
        return ExecuteDuringDarknessOfAThousandSouls(kiljaeden, dragon);

    return ExecuteOutsideDarknessOfAThousandSouls(dragon);
}

bool KiljaedenDragonBuffAndProtectRaidAction::ExecuteDuringDarknessOfAThousandSouls(
    Unit* kiljaeden, Unit* dragon)
{
    int32 const darknessTimeLeftMs = GetKiljaedenDarknessTimeLeftMs(kiljaeden);
    if (darknessTimeLeftMs < 0)
        return false;

    constexpr float castReadyDistanceFromStack = 3.0f;
    Position const& stackPosition = KILJAEDEN_TANK_POSITION;
    float const distanceToStack = dragon->GetExactDist2d(
        stackPosition.GetPositionX(), stackPosition.GetPositionY());

    if (distanceToStack > castReadyDistanceFromStack)
    {
        if (dragon->GetMotionMaster()->GetCurrentMovementGeneratorType() == POINT_MOTION_TYPE &&
            dragon->isMoving())
        {
            return true;
        }

        float const deltaX = stackPosition.GetPositionX() - dragon->GetPositionX();
        float const deltaY = stackPosition.GetPositionY() - dragon->GetPositionY();
        constexpr float desiredDistanceFromStack = 2.0f;
        float const moveRatio = (distanceToStack - desiredDistanceFromStack) / distanceToStack;
        float const moveX = dragon->GetPositionX() + deltaX * moveRatio;
        float const moveY = dragon->GetPositionY() + deltaY * moveRatio;

        dragon->GetMotionMaster()->MovePoint(0, moveX, moveY, stackPosition.GetPositionZ());
        return true;
    }

    if (dragon->IsNonMeleeSpellCast(false))
        return false;

    if (darknessTimeLeftMs < SHIELD_OF_THE_BLUE_CAST_WINDOW_MS)
    {
        // The Shield is centered on the drake, so it is cast from the stack position itself.
        // The breaths are cast from short of it so that their cones cover the stacked raid.
        constexpr float shieldDistanceFromStack = 1.0f;
        if (distanceToStack <= shieldDistanceFromStack)
            return CastKiljaedenDragonSpell(dragon, Id(SwpSpells::SPELL_SHIELD_OF_THE_BLUE));

        if (dragon->GetMotionMaster()->GetCurrentMovementGeneratorType() != POINT_MOTION_TYPE ||
            !dragon->isMoving())
        {
            dragon->GetMotionMaster()->MovePoint(
                0, stackPosition.GetPositionX(), stackPosition.GetPositionY(),
                stackPosition.GetPositionZ());
        }

        return true;
    }

    return CastKiljaedenDragonSpell(dragon, Id(SwpSpells::SPELL_DRAGON_BREATH_HASTE)) ||
        CastKiljaedenDragonSpell(dragon, Id(SwpSpells::SPELL_DRAGON_BREATH_REVITALIZE));
}

bool KiljaedenDragonBuffAndProtectRaidAction::ExecuteOutsideDarknessOfAThousandSouls(Unit* dragon)
{
    if (dragon->IsNonMeleeSpellCast(false))
        return false;

    constexpr uint32 hasteSpellId = Id(SwpSpells::SPELL_DRAGON_BREATH_HASTE);
    constexpr uint32 revitalizeSpellId = Id(SwpSpells::SPELL_DRAGON_BREATH_REVITALIZE);

    uint32 spellId = 0;
    Player* target = nullptr;
    for (uint32 const breathSpellId : { hasteSpellId, revitalizeSpellId })
    {
        if (dragon->GetSpellHistory()->HasCooldown(breathSpellId))
            continue;

        if (!spellId)
            spellId = breathSpellId;

        target = FindBestKiljaedenDragonClusterTarget(bot, dragon, breathSpellId);
        if (!target)
            target = FindClosestKiljaedenDragonTarget(bot, dragon, breathSpellId);

        if (target)
        {
            spellId = breathSpellId;
            break;
        }
    }

    if (!spellId)
        return false;

    if (!target)
        target = FindClosestKiljaedenDragonTarget(bot, dragon);

    if (!target)
        return false;

    float const distanceToTarget = dragon->GetExactDist2d(target);
    if (distanceToTarget > KILJAEDEN_DRAGON_BREATH_STANDOFF + KILJAEDEN_DRAGON_STANDOFF_TOLERANCE ||
        (distanceToTarget > 0.0f &&
         distanceToTarget < KILJAEDEN_DRAGON_BREATH_STANDOFF - KILJAEDEN_DRAGON_STANDOFF_TOLERANCE))
    {
        float const deltaX = target->GetPositionX() - dragon->GetPositionX();
        float const deltaY = target->GetPositionY() - dragon->GetPositionY();
        float const moveRatio =
            (distanceToTarget - KILJAEDEN_DRAGON_BREATH_STANDOFF) / distanceToTarget;
        float const moveX = dragon->GetPositionX() + deltaX * moveRatio;
        float const moveY = dragon->GetPositionY() + deltaY * moveRatio;

        dragon->GetMotionMaster()->MovePoint(0, moveX, moveY, target->GetPositionZ());
        return true;
    }

    dragon->SetFacingToObject(target);
    return CastKiljaedenDragonSpell(dragon, spellId);
}

// See KiljaedenStaleRootAfterDragonTrigger for the mechanism. This covers a drake lost
// mid-encounter; the same release runs again from the Sunwell reset once the encounter is over.
bool KiljaedenReleaseStaleRootAction::Execute(Event /*event*/)
{
    return ReleaseStaleRootFlag(bot);
}
