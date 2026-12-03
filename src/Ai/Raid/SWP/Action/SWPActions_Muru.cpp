/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SWPActions.h"
#include "EncounterHelpers.h"
#include "PetDefines.h"
#include "Playerbots.h"
#include "SWPEncounter_Muru.h"
#include "SWPShared.h"
#include "ThreatHelpers.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

using namespace SwpHelpers;
using namespace EncounterHelpers;

bool MuruMisdirectEnemyToTankAction::Execute(Event /*event*/)
{
    Unit* enemy = nullptr;
    Player* tank = nullptr;

    if (Unit* voidSentinel = FindThreatTarget(bot, "void sentinel");
        voidSentinel && voidSentinel->GetHealthPct() > MURU_MISDIRECT_MIN_TARGET_HP_PERCENT)
    {
        enemy = voidSentinel;
        tank = GetGroupAssistTank(bot, 0);
    }
    else if (Unit* entropius = FindThreatTarget(bot, "entropius");
        entropius && entropius->GetHealthPct() > MURU_MISDIRECT_MIN_TARGET_HP_PERCENT)
    {
        enemy = entropius;
        tank = GetGroupMainTank(bot);
    }

    if (!enemy || !tank || !tank->IsAlive())
        return false;

    return MisdirectTargetToTank(botAI, enemy, tank);
}

bool MuruMainTankPickUpEntropiusAction::Execute(Event /*event*/)
{
    Unit* entropius = FindThreatTarget(bot, "entropius");
    if (!entropius)
        return false;

    return AI_VALUE(Unit*, "current target") != entropius && Attack(entropius);
}

// Exclusions keep tanks from picking up a held M'uru, but not from attacking it when it is already
// their target.
bool MuruTankStopAttackingMuruAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    return muru && StopAttackingTarget(bot, muru);
}

bool MuruTankSelectMuruAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    return muru && SelectTarget(botAI, muru);
}

bool MuruPositionRangedByPhaseAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    if (IsMuruPhaseActive(muru))
    {
        _entropiusRangedPositionReached = false;

        float moveX;
        float moveY;
        bool backwards;
        if (!GetStepToPosition(
                bot, MURU_STACK_POSITION, SWP_ARRIVAL_DISTANCE, nullptr, moveX, moveY, backwards))
        {
            return false;
        }

        return MoveTo(
            SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
            MovementPriority::MOVEMENT_COMBAT, true, false);
    }

    if (IsMuruDarknessActive(muru))
        return false;

    MuruEncounterTargets targets;
    GatherMuruEncounterTargets(botAI, targets);

    bool const hasActiveAdds =
        !targets.voidSentinels.empty() || !targets.furyMages.empty() || !targets.berserkers.empty();

    if (!hasActiveAdds && !_entropiusRangedPositionReached)
    {
        Position position;
        if (!TryGetEntropiusInitialRangedPosition(position))
            return false;

        if (bot->GetExactDist2d(position) <= SWP_ARRIVAL_DISTANCE)
        {
            _entropiusRangedPositionReached = true;
            return false;
        }

        float moveX;
        float moveY;
        bool backwards;
        if (!GetStepToPosition(
                bot, position, SWP_ARRIVAL_DISTANCE, nullptr, moveX, moveY, backwards))
        {
            return false;
        }

        return MoveTo(
            SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
            MovementPriority::MOVEMENT_COMBAT, true, false);
    }

    constexpr float safeDistFromPlayer = 4.0f;
    Player* nearestPlayer = GetNearestPlayerInRadius(bot, safeDistFromPlayer);
    return nearestPlayer && FleePosition(nearestPlayer->GetPosition(), safeDistFromPlayer);
}

bool MuruPositionRangedByPhaseAction::TryGetEntropiusInitialRangedPosition(
    Position& position) const
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    std::vector<Player*> rangedMembers;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !bot->IsInMap(member))
            continue;

        if (GET_PLAYERBOT_AI(member) && PlayerbotAI::IsRanged(member))
            rangedMembers.push_back(member);
    }

    if (rangedMembers.empty())
        return false;

    auto const it = std::find(rangedMembers.begin(), rangedMembers.end(), bot);
    if (it == rangedMembers.end())
        return false;

    size_t const slotIndex = std::distance(rangedMembers.begin(), it);

    constexpr float spreadRadius = 25.0f;
    float const anchorAngle = std::atan2(
        MURU_STACK_POSITION.GetPositionY() - MURU_CENTER_POSITION.GetPositionY(),
        MURU_STACK_POSITION.GetPositionX() - MURU_CENTER_POSITION.GetPositionX());
    float const angleStep =
        2.0f * static_cast<float>(M_PI) / static_cast<float>(rangedMembers.size());
    float const angle = Position::NormalizeOrientation(anchorAngle + angleStep * slotIndex);

    float const destinationX = MURU_CENTER_POSITION.GetPositionX() + std::cos(angle) * spreadRadius;
    float const destinationY = MURU_CENTER_POSITION.GetPositionY() + std::sin(angle) * spreadRadius;

    position = Position{ destinationX, destinationY, MURU_CENTER_POSITION.GetPositionZ() };
    return true;
}

namespace
{

// Anyone may finish off a Void Sentinel. Above that, only once a tank has it.
bool IsMuruVoidSentinelAttackable(Unit* voidSentinel)
{
    constexpr float anyoneAttackHealthPct = 10.0f;
    if (voidSentinel->GetHealthPct() < anyoneAttackHealthPct)
        return true;

    Unit* victim = voidSentinel->GetVictim();
    Player* player = victim ? victim->ToPlayer() : nullptr;
    return player && PlayerbotAI::IsTank(player);
}

bool IsMuruTargetAllowed(Player* bot, MuruTargetFacts const& facts, Unit* unit)
{
    if (!unit || !unit->IsAlive())
        return false;

    bool const isMuru = unit->GetEntry() == Id(SwpNpcs::NPC_MURU);
    if (!isMuru && facts.holdsStack &&
        !IsWithinStandardSpellRange(bot, unit, facts.standardSpellRange))
        return false;

    // Melee don't attack any adds within Darkness (M'uru is handled below).
    if (!isMuru && facts.isMelee && facts.darknessActive &&
        IsMeleeTargetInMuruDarkness(facts.targets.muru, unit))
    {
        return false;
    }

    switch (unit->GetEntry())
    {
        // Shadow Priests stay on M'uru, and Melee will as long as Darkness is not active.
        case Id(SwpNpcs::NPC_MURU):
        {
            if (!facts.isMuruPhase || facts.isMuruHeld)
                return false;
            return facts.isOtherRanged || facts.isShadowPriest || !facts.darknessActive;
        }
        case Id(SwpNpcs::NPC_ENTROPIUS):
            return true;
        case Id(SwpNpcs::NPC_VOID_SENTINEL):
        {
            if (!IsMuruVoidSentinelAttackable(unit))
                return false;
            if (facts.isShadowPriest)
                return !facts.isMuruPhase;
            return facts.isOtherRanged;
        }
        case Id(SwpNpcs::NPC_VOID_SPAWN):
            return facts.isOtherRanged;
        case Id(SwpNpcs::NPC_SHADOWSWORD_FURY_MAGE):
        case Id(SwpNpcs::NPC_SHADOWSWORD_BERSERKER):
        {
            if (facts.isMelee && IsMuruAddInVoidSentinelPulse(unit, facts.targets.voidSentinels))
                return false;
            if (facts.isShadowPriest)
                return !facts.isMuruPhase;
            if (facts.isOtherRanged)
                return true;
            return facts.darknessActive || facts.isMuruHeld || !facts.isMuruPhase;
        }
        default:
            return false;
    }
}

Unit* GetBestMuruTarget(Player* bot, MuruTargetFacts const& facts, SwpNpcs npc)
{
    MuruEncounterTargets const& targets = facts.targets;
    std::vector<Unit*> const* adds = nullptr;
    switch (npc)
    {
        case SwpNpcs::NPC_MURU:
            return IsMuruTargetAllowed(bot, facts, targets.muru) ? targets.muru : nullptr;
        case SwpNpcs::NPC_ENTROPIUS:
            return IsMuruTargetAllowed(bot, facts, targets.entropius) ? targets.entropius : nullptr;
        case SwpNpcs::NPC_VOID_SENTINEL:
            adds = &targets.voidSentinels;
            break;
        case SwpNpcs::NPC_VOID_SPAWN:
            adds = &targets.voidSpawns;
            break;
        case SwpNpcs::NPC_SHADOWSWORD_FURY_MAGE:
            adds = &targets.furyMages;
            break;
        case SwpNpcs::NPC_SHADOWSWORD_BERSERKER:
            adds = &targets.berserkers;
            break;
        default:
            return nullptr;
    }

    // Measured from the stack position, not the bot, so every bot picks the same add.
    Unit* best = nullptr;
    for (Unit* add : *adds)
    {
        bool const isNearer = !best ||
            add->GetExactDist2d(MURU_STACK_POSITION) < best->GetExactDist2d(MURU_STACK_POSITION);
        if (isNearer && IsMuruTargetAllowed(bot, facts, add))
            best = add;
    }

    return best;
}

} // end anonymous namespace (M'uru targeting)

bool MuruAssignDpsPriorityAction::Execute(Event /*event*/)
{
    Unit* currentTarget = AI_VALUE(Unit*, "current target");
    Unit* target = ResolveMuruDpsTarget(currentTarget);
    if (!target)
        return false;

    if (target->GetEntry() == Id(SwpNpcs::NPC_SHADOWSWORD_BERSERKER))
    {
        constexpr uint32 dismantle = Id(SwpSpells::SPELL_DISMANTLE);
        if (bot->getClass() == CLASS_ROGUE && IsInSpellReach(bot, target, dismantle) &&
            botAI->CanCastSpell(dismantle, target) && botAI->CastSpell(dismantle, target))
        {
            return true;
        }

        constexpr uint32 disarm = Id(SwpSpells::SPELL_DISARM);
        if (bot->getClass() == CLASS_WARRIOR && IsInSpellReach(bot, target, disarm) &&
            botAI->CanCastSpell(disarm, target) && botAI->CastSpell(disarm, target))
        {
            return true;
        }
    }

    bool const isHeld =
        (target->GetEntry() == Id(SwpNpcs::NPC_ENTROPIUS) && IsEntropiusDpsHoldActive(bot)) ||
        (target->GetEntry() == Id(SwpNpcs::NPC_MURU) && IsMuruSentinelHoldActive(botAI, target));
    if (isHeld)
    {
        return IsAttackingTarget(bot, target) ? StopAttackingTarget(bot, target) :
            SelectTarget(botAI, target);
    }

    return currentTarget != target && Attack(target);
}

Unit* MuruAssignDpsPriorityAction::ResolveMuruDpsTarget(Unit* currentTarget)
{
    MuruTargetFacts facts;
    GatherMuruEncounterTargets(botAI, facts.targets);
    Unit* muru = facts.targets.muru;
    Unit* entropius = facts.targets.entropius;

    if (!muru && !entropius)
        return nullptr;

    // Start the Entropius phase's DPS hold clock.
    if (entropius)
        EmplaceIfUnset(MuruState(bot->GetInstanceId()).entropiusFirstSeenMs, getMSTime());

    if (muru && currentTarget == muru)
        context->GetValue<bool>("neglect threat")->Set(true);

    facts.isMuruPhase = IsMuruPhaseActive(muru);
    facts.darknessActive = IsMuruDarknessActive(muru);
    facts.isMelee = PlayerbotAI::IsMelee(bot);
    facts.isMuruHeld = IsMuruSentinelHoldActive(botAI, muru);
    // Shadow Priests take the ranged priority while M'uru is held.
    facts.isShadowPriest = !facts.isMuruHeld && bot->getClass() == CLASS_PRIEST &&
        botAI->HasStrategy("shadow", BOT_STATE_COMBAT);
    facts.isOtherRanged = !facts.isMelee && !facts.isShadowPriest;
    facts.holdsStack = !facts.isMelee && facts.isMuruPhase;
    facts.standardSpellRange = GetStandardSpellRange(botAI);

    std::vector<SwpNpcs> const& priority = GetMuruTargetPriority(facts);

    size_t currentTier = priority.size();
    for (size_t i = 0; currentTarget && i < priority.size(); ++i)
    {
        if (currentTarget->GetEntry() != Id(priority[i]))
            continue;

        if (IsMuruTargetAllowed(bot, facts, currentTarget))
            currentTier = i;
        break;
    }

    for (size_t i = 0; i < currentTier; ++i)
    {
        if (Unit* candidate = GetBestMuruTarget(bot, facts, priority[i]))
            return candidate;
    }

    if (currentTier < priority.size())
        return currentTarget;

    if (facts.isMuruPhase)
        return muru;

    return facts.isMelee ? nullptr : AI_VALUE(Unit*, "dps target");
}

bool MuruKillDarkFiendsWithDispelAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    Unit* entropius = FindThreatTarget(bot, "entropius");
    if (!muru && !entropius)
        return false;

    std::vector<Creature*> darkFiends = GetMuruDarkFiends(botAI);

    // Mass Dispel on M'uru reaches 15 yd around it, whatever the bot's distance to the fiends.
    constexpr float massDispelRadius = 15.0f;
    bool const isFiendNearMuru = IsMuruPhaseActive(muru) &&
        std::ranges::any_of(darkFiends, [&](Creature* darkFiend)
            { return darkFiend &&
                darkFiend->GetExactDist(muru) < massDispelRadius + darkFiend->GetCombatReach(); });

    std::erase_if(darkFiends, [](Creature* darkFiend)
        { return !darkFiend || !darkFiend->IsAlive(); });
    std::ranges::sort(darkFiends, {}, [this](Creature* darkFiend)
        { return bot->GetExactDist(darkFiend); });

    // CanCastSpell passes fiends out of range, where the cast would fail, so only fiends in reach
    // are tried, nearest first.
    auto const castOnFiend = [&](uint32 spellId)
    {
        SpellReach const reach = GetSpellReach(bot, spellId);
        return std::ranges::any_of(darkFiends, [&](Creature* darkFiend)
            { return IsInSpellReach(bot, darkFiend, reach) &&
                botAI->CanCastSpell(spellId, darkFiend) && botAI->CastSpell(spellId, darkFiend); });
    };

    if (bot->getClass() != CLASS_PRIEST)
        return castOnFiend(Id(SwpSpells::SPELL_PURGE_RANK_1));

    if (IsMuruPhaseActive(muru))
    {
        uint32 const massDispel = Id(SwpSpells::SPELL_MASS_DISPEL);
        if (isFiendNearMuru && IsInSpellReach(bot, muru, massDispel) &&
            botAI->CanCastSpell(massDispel, muru) && botAI->CastSpell(massDispel, muru))
        {
            return true;
        }

        if (castOnFiend(massDispel))
            return true;
    }

    return castOnFiend(Id(SwpSpells::SPELL_DISPEL_MAGIC_RANK_1));
}

bool MuruTanksMoveSentinelToSafePositionAction::Execute(Event /*event*/)
{
    Unit* voidSentinel = FindThreatTarget(bot, "void sentinel");
    if (!voidSentinel)
        return false;

    if (PlayerbotAI::IsAssistTankOfIndex(bot, 0, true) &&
        AI_VALUE(Unit*, "current target") != voidSentinel)
    {
        return Attack(voidSentinel);
    }

    if (voidSentinel->GetVictim() != bot || !bot->IsWithinMeleeRange(voidSentinel))
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, GetAssignedVoidSentinelTankPosition(voidSentinel), SWP_ARRIVAL_DISTANCE,
            voidSentinel, moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, backwards);
}

bool MuruSecondAssistTankGuardRangedAction::Execute(Event /*event*/)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, MURU_ENTRANCE_POSITION, SWP_ARRIVAL_DISTANCE, nullptr, moveX, moveY, backwards))
    {
        return false;
    }

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool MuruMeleeFleeTheDarknessAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    if (!muru)
        return false;

    Position const& entrancePosition = MURU_ENTRANCE_POSITION;
    Position const& stackPosition = MURU_STACK_POSITION;

    Unit* currentTarget = AI_VALUE(Unit*, "current target");
    if (currentTarget && !IsMeleeTargetInMuruDarkness(muru, currentTarget))
    {
        Position const& refPosition = PlayerbotAI::IsAssistTankOfIndex(bot, 1, true) ?
            entrancePosition : stackPosition;
        if (currentTarget->GetExactDist2d(refPosition) <= MURU_HOLDING_POSITION_RADIUS)
            return false;
    }

    if (PlayerbotAI::IsTank(bot))
    {
        if (IsTankingMuruVoidSentinel(botAI))
            return false;

        if (!PlayerbotAI::IsAssistTankOfIndex(bot, 0, true) && IsMuruDarknessEarly(muru))
        {
            Position const& holdingPosition =
                PlayerbotAI::IsAssistTankOfIndex(bot, 1, true) ? entrancePosition : stackPosition;
            return StepToPosition(holdingPosition);
        }

        constexpr uint32 minInterval = 0;
        if (bot->GetExactDist2d(muru) > MURU_DARKNESS_CLEARANCE)
            return false;

        return FleePosition(muru->GetPosition(), MURU_DARKNESS_CLEARANCE, minInterval);
    }

    return StepToPosition(stackPosition);
}

bool MuruMeleeFleeTheDarknessAction::StepToPosition(Position const& position)
{
    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(bot, position, SWP_ARRIVAL_DISTANCE, nullptr, moveX, moveY, backwards))
        return false;

    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false,
        MovementPriority::MOVEMENT_FORCED, true, false);
}

bool MuruCastStunOnBerserkerAction::Execute(Event /*event*/)
{
    Unit* berserker = FindMuruBerserkerToStun(botAI);
    if (!berserker)
        return false;

    auto const getSpellId = [&](char const* name) { return AI_VALUE2(uint32, "spell id", name); };
    auto const castStun = [&](uint32 spellId)
    {
        return IsInSpellReach(bot, berserker, spellId) && botAI->CanCastSpell(spellId, berserker) &&
            botAI->CastSpell(spellId, berserker);
    };

    switch (bot->getClass())
    {
        case CLASS_DRUID:
            return castStun(getSpellId("bash")) || castStun(getSpellId("maim"));
        case CLASS_PALADIN:
            return castStun(getSpellId("hammer of justice"));
        case CLASS_ROGUE:
            return castStun(getSpellId("kidney shot"));
        case CLASS_WARLOCK:
            return castStun(getSpellId("shadowfury"));
        case CLASS_WARRIOR:
        {
            return castStun(Id(SwpSpells::SPELL_CONCUSSION_BLOW)) ||
                castStun(getSpellId("shockwave"));
        }
        default:
            return bot->getRace() == RACE_TAUREN && castStun(Id(SwpSpells::SPELL_WAR_STOMP));
    }
}

bool MuruInterruptFelFireballAction::Execute(Event /*event*/)
{
    Unit* furyMage = FindMuruFuryMageToInterrupt(botAI);
    if (!furyMage)
        return false;

    auto const castInterrupt = [&](uint32 spellId)
    {
        return IsInSpellReach(bot, furyMage, spellId) && botAI->CanCastSpell(spellId, furyMage) &&
            botAI->CastSpell(spellId, furyMage);
    };

    switch (bot->getClass())
    {
        case CLASS_DEATH_KNIGHT:
        {
            return castInterrupt(Id(SwpSpells::SPELL_MIND_FREEZE)) ||
                castInterrupt(Id(SwpSpells::SPELL_STRANGULATE));
        }
        case CLASS_HUNTER:
            return castInterrupt(Id(SwpSpells::SPELL_SILENCING_SHOT));
        case CLASS_MAGE:
            return castInterrupt(Id(SwpSpells::SPELL_COUNTERSPELL));
        case CLASS_PRIEST:
            return castInterrupt(Id(SwpSpells::SPELL_SILENCE));
        case CLASS_ROGUE:
            return castInterrupt(Id(SwpSpells::SPELL_KICK));
        case CLASS_SHAMAN:
            return castInterrupt(Id(SwpSpells::SPELL_WIND_SHEAR));
        case CLASS_WARLOCK:
        {
            Pet* pet = bot->GetPet();
            uint32 const spellLock = GetReadySpellLock(pet, furyMage);
            return spellLock && pet->CastSpell(furyMage, spellLock, false) == SPELL_CAST_OK;
        }
        case CLASS_WARRIOR:
            return CastWarriorInterrupt(furyMage);
        default:
            return false;
    }
}

// The Spell Lock rank a living Felhunter can cast at the target now, checked because CanCastSpell
// passes any spell the pet knows without checking range or cooldown.
uint32 MuruInterruptFelFireballAction::GetReadySpellLock(Creature* pet, Unit* furyMage)
{
    if (!pet || !furyMage || !pet->IsAlive() || pet->GetEntry() != NPC_FELHUNTER)
        return 0;

    static constexpr std::array spellLockRanks = {
        Id(SwpSpells::SPELL_SPELL_LOCK_RANK_2),
        Id(SwpSpells::SPELL_SPELL_LOCK_RANK_1),
    };

    for (uint32 spellLock : spellLockRanks)
    {
        if (!pet->HasSpell(spellLock))
            continue;

        if (pet->GetSpellHistory()->HasCooldown(spellLock) ||
            !IsInSpellReach(pet, furyMage, spellLock) ||
            !pet->IsWithinLOSInMap(furyMage))
        {
            return 0;
        }

        return spellLock;
    }

    return 0;
}

// Pummel requires Berserker Stance. This function makes Arms Warriors stance change, which keeps
// 10 rage from Stance Mastery, Pummel's cost, allowing Pummel to be cast on the next tick.
bool MuruInterruptFelFireballAction::CastWarriorInterrupt(Unit* furyMage)
{
    uint32 const shieldBash = Id(SwpSpells::SPELL_SHIELD_BASH);
    if (IsInSpellReach(bot, furyMage, shieldBash) && botAI->CanCastSpell(shieldBash, furyMage) &&
        botAI->CastSpell(shieldBash, furyMage))
    {
        return true;
    }

    if (PlayerbotAI::IsTank(bot))
        return false;

    uint32 const pummel = Id(SwpSpells::SPELL_PUMMEL);
    if (!IsInSpellReach(bot, furyMage, pummel))
        return false;

    if (bot->GetShapeshiftForm() == FORM_BERSERKERSTANCE)
        return botAI->CanCastSpell(pummel, furyMage) && botAI->CastSpell(pummel, furyMage);

    constexpr uint32 pummelRageCost = 100; // 10 rage
    if (!bot->HasSpell(pummel) || bot->GetSpellHistory()->HasCooldown(pummel) ||
        bot->GetPower(POWER_RAGE) < pummelRageCost)
    {
        return false;
    }

    return botAI->CanCastSpell(Id(SwpSpells::SPELL_BERSERKER_STANCE), bot) &&
        botAI->CastSpell(Id(SwpSpells::SPELL_BERSERKER_STANCE), bot);
}

bool MuruCastSpellStealOnSpellFuryAction::Execute(Event /*event*/)
{
    Unit* furyMage = FindMuruFuryMageToSpellsteal(botAI);
    return furyMage &&
        botAI->CanCastSpell(Id(SwpSpells::SPELL_SPELLSTEAL), furyMage) &&
        botAI->CastSpell(Id(SwpSpells::SPELL_SPELLSTEAL), furyMage);
}

bool MuruWarlockEnslaveVoidSpawnAction::Execute(Event /*event*/)
{
    uint32 const enslaveDemon = AI_VALUE2(uint32, "spell id", "enslave demon");
    Creature* voidSpawn = FindAvailableVoidSpawnForEnslave(botAI, enslaveDemon);
    return voidSpawn && botAI->CanCastSpell(enslaveDemon, voidSpawn) &&
        botAI->CastSpell(enslaveDemon, voidSpawn);
}

bool MuruVoidSpawnCastShadowBoltVolleyAction::Execute(Event /*event*/)
{
    Unit* voidSpawn = GetControlledVoidSpawn();
    if (!voidSpawn)
        return false;

    Unit* target = GetVoidSpawnVolleyPriorityTarget(voidSpawn);
    if (!target)
        return false;

    bool const commandedAttack = CommandPetAttack(voidSpawn->ToCreature(), target);

    float const volleyReach = MURU_SHADOW_BOLT_VOLLEY_RADIUS + target->GetCombatReach();
    if (voidSpawn->GetExactDist(target) > volleyReach)
        return commandedAttack;

    // Volley damage can make a fiend target the Void Spawn, which may be close enough to set it off
    // at once.
    bool const isDarkFiendInVolley = std::ranges::any_of(
        GetMuruDarkFiends(botAI), [voidSpawn](Creature* darkFiend)
        { return voidSpawn->GetExactDist(darkFiend) <=
            MURU_SHADOW_BOLT_VOLLEY_RADIUS + darkFiend->GetCombatReach(); });
    if (isDarkFiendInVolley)
        return commandedAttack;

    constexpr uint32 volleySpellId = Id(SwpSpells::SPELL_SHADOW_BOLT_VOLLEY);
    if (voidSpawn->GetSpellHistory()->HasCooldown(volleySpellId))
        return commandedAttack;

    voidSpawn->CastSpell(target, volleySpellId, true);
    voidSpawn->GetSpellHistory()->AddCooldown(
        volleySpellId, 0, Milliseconds(GetManualCastCooldown(volleySpellId)));
    return true;
}

Unit* MuruVoidSpawnCastShadowBoltVolleyAction::GetControlledVoidSpawn()
{
    Unit* voidSpawn = bot->GetCharm();
    if (!voidSpawn || !voidSpawn->IsAlive() || voidSpawn->GetEntry() != Id(SwpNpcs::NPC_VOID_SPAWN))
        return nullptr;

    return voidSpawn;
}

Unit* MuruVoidSpawnCastShadowBoltVolleyAction::GetVoidSpawnVolleyPriorityTarget(Unit* voidSpawn)
{
    MuruEncounterTargets targets;
    GatherMuruEncounterTargets(botAI, targets);

    Position const& origin = voidSpawn->GetPosition();
    Unit* currentTarget = AI_VALUE(Unit*, "current target");

    Unit* furyMage = SelectNearestMuruTargetByEntry(
        currentTarget, Id(SwpNpcs::NPC_SHADOWSWORD_FURY_MAGE), targets.furyMages, origin);
    Unit* berserker = SelectNearestMuruTargetByEntry(
        currentTarget, Id(SwpNpcs::NPC_SHADOWSWORD_BERSERKER), targets.berserkers, origin);
    Unit* voidSentinel = SelectNearestMuruTargetByEntry(
        currentTarget, Id(SwpNpcs::NPC_VOID_SENTINEL), targets.voidSentinels, origin);

    Unit* validMuru = targets.muru;
    if (!IsMuruPhaseActive(validMuru) || IsMuruDarknessActive(validMuru) ||
        IsMuruSentinelHoldActive(botAI, validMuru))
    {
        validMuru = nullptr;
    }

    std::array priorities = {
        furyMage, berserker, voidSentinel, validMuru, targets.entropius };

    for (Unit* target : priorities)
    {
        if (target)
            return target;
    }

    return nullptr;
}

bool MuruMoveClearOfVoidZonesAndFiendsAction::Execute(Event /*event*/)
{
    constexpr MovementPriority priority = MovementPriority::MOVEMENT_FORCED;
    if (IsWaitingForLastMove(priority))
        return false;

    Position destination;
    if (!TryGetMuruClearPosition(botAI, destination))
        return false;

    float moveX;
    float moveY;
    bool backwards;
    if (!GetStepToPosition(
            bot, destination, MURU_CLEAR_POSITION_ARRIVAL_DISTANCE, nullptr, moveX, moveY,
            backwards))
    {
        return false;
    }

    bot->CastStop();
    return MoveTo(
        SWP_MAP_ID, moveX, moveY, bot->GetPositionZ(), false, false, false, false, priority,
        true, false);
}

bool MuruEscapeTheSingularityAction::Execute(Event /*event*/)
{
    Unit* entropius = FindThreatTarget(bot, "entropius");
    if (!entropius)
        return false;

    Creature* singularity = GetNearestMuruSingularity(bot);
    if (!singularity)
        return false;

    float const clearance = GetSingularityClearance(bot, entropius);
    if (bot->GetExactDist(singularity) >= clearance)
        return false;

    constexpr uint32 minInterval = 0;
    return FleePosition(singularity->GetPosition(), clearance, minInterval);
}

// Pets are held while M'uru is held for their owner, so that they leave him alone. A held pet
// attacks only the targets it is commanded onto, and M'uru is never one of them.
bool MuruSetPetStanceAction::Execute(Event /*event*/)
{
    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    return SetMinionStancesForHold(bot, IsMuruHeldForBot(botAI, muru), _previousReactStates);
}

bool MuruSetPetStanceAction::ResetPetStance()
{
    bool const restored = SetMinionStancesForHold(bot, false, _previousReactStates);
    _previousReactStates.clear();
    return restored;
}

bool MuruCommandPetTargetAction::Execute(Event /*event*/)
{
    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsAlive())
        return false;

    Unit* muru = GetSwpBoss(bot, SwpBosses::DATA_MURU);
    if (Unit* target = GetMuruPetTarget(botAI, pet, muru))
        return CommandPetAttack(pet, target);

    // A held pet can still be on M'uru from before the hold.
    if (!muru || pet->GetVictim() != muru || !IsMuruHeldForBot(botAI, muru))
        return false;

    CallBackPets(bot);
    return true;
}
