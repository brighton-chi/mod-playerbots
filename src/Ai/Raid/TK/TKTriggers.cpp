/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "TKTriggers.h"
#include "EncounterHelpers.h"
#include "MoveSpline.h"
#include "Playerbots.h"
#include "Spell.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "TKHelpers.h"
#include "ThreatHelpers.h"
#include <array>

using namespace TkHelpers;
using namespace EncounterHelpers;

// Shared

bool TempestKeepNoEncounterInProgressTrigger::IsActive()
{
    return !IsEncounterInProgress(bot, MAP_TEMPEST_KEEP);
}

bool TempestKeepStuckFallingTrigger::IsActive()
{
    if (!bot->HasUnitMovementFlag(MOVEMENTFLAG_FALLING) || !bot->movespline->Finalized())
        return false;

    if (bot->GetMapId() != MAP_TEMPEST_KEEP)
        return false;

    return !IsEncounterInProgress(bot, MAP_TEMPEST_KEEP);
}

bool TempestKeepClassRolesShouldBeAssignedTrigger::IsActive()
{
    return IsMechanicTrackerBot(bot, MAP_TEMPEST_KEEP);
}

bool TempestKeepShamanShouldProtectAgainstFearTrigger::IsActive()
{
    if (bot->getClass() != CLASS_SHAMAN)
        return false;

    return IsEncounterInProgress(bot, MAP_TEMPEST_KEEP) && IsTkFearCasterActive(bot);
}

// Trash

bool CrimsonHandCenturionCastingArcaneFlurryTrigger::IsActive()
{
    return bot->getClass() == CLASS_MAGE && GetCenturionCastingArcaneFlurry(botAI);
}

bool BloodwarderMarshalCastingWhirlwindTrigger::IsActive()
{
    if (PlayerbotAI::IsTank(bot))
        return false;

    Unit* marshal = GetMarshalCastingWhirlwind(botAI);
    return marshal && bot->GetExactDist2d(marshal) < MARSHAL_WHIRLWIND_CLEARANCE;
}

// Al'ar <Phoenix God>

bool AlarHunterShouldMisdirectTrigger::IsActiveInEncounter()
{
    if (bot->getClass() != CLASS_HUNTER || !CanUseMisdirection(bot))
        return false;

    Unit* alar = GetEncounterBoss();
    return alar && alar->GetHealthPct() > BOSS_ENGAGED_HEALTH_PCT;
}

bool AlarFliesBetweenPlatformsTrigger::IsActiveInEncounter()
{
    Unit* alar = GetEncounterBoss();
    return alar && !IsAlarInPhase2(alar->GetInstanceId()) &&
        GetAlarPlatformIndex(alar) != LOCATION_NONE;
}

bool AlarEmbersShouldBeTankedTrigger::IsActiveInEncounter()
{
    return PlayerbotAI::IsTank(bot) && !GetTkAdds(botAI, TkNpcs::NPC_EMBER_OF_ALAR).empty();
}

bool AlarShouldAssignNonTankTargetTrigger::IsActiveInEncounter()
{
    return !PlayerbotAI::IsTank(bot);
}

bool AlarIncomingFlameQuillsTrigger::IsActiveInEncounter()
{
    Unit* alar = GetEncounterBoss();
    if (!alar || IsAlarInPhase2(alar->GetInstanceId()))
        return false;

    if (!IsAlarAtOrFlyingTo(alar, POINT_QUILL_OR_DIVE_IDX))
        return false;

    // While an Ember is alive, the ember tank stays free to hold it north of the middle.
    return !IsPrimaryEmberTank(bot) || bot->GetPositionZ() > ALAR_PLATFORM_MIN_Z ||
        GetTkAdds(botAI, TkNpcs::NPC_EMBER_OF_ALAR).empty();
}

bool AlarRisingFromTheAshesTrigger::IsActiveInEncounter()
{
    Unit* alar = GetEncounterBoss();
    if (!alar || alar->GetHealthPct() > ALAR_MELEE_JUMP_DOWN_HEALTH_PCT)
        return false;

    return !IsAlarInPhase2(alar->GetInstanceId()) &&
        !IsAlarAtOrFlyingTo(alar, POINT_QUILL_OR_DIVE_IDX);
}

bool AlarInPhase2Trigger::IsActiveInEncounter()
{
    Unit* alar = GetEncounterBoss();
    return alar && IsAlarInPhase2(alar->GetInstanceId());
}

bool AlarShouldManagePhaseTrackerTrigger::IsActiveInEncounter()
{
    return IsMechanicTrackerBot(bot, MAP_TEMPEST_KEEP) && !IsAlarInPhase2(bot->GetInstanceId());
}

// Void Reaver

// Knock Away (25778) knocks Void Reaver's target back and cuts its threat by 25%. Accordingly,
// multiple tanks are needed.
bool VoidReaverShouldBeTankedTrigger::IsActiveInEncounter()
{
    return PlayerbotAI::IsTank(bot);
}

// If the fight goes on long enough, even with multiple tanks, a DPS or healer bot can pull aggro.
// If that happens, the bot should use an aggro dump ability. This trigger and the action will not
// be needed if/when class strategies are modified such that aggro dump abilities are naturally used
// by non-tanks when they pull aggro on a boss.
bool VoidReaverKnockAwayPullsAggroToNonTanksTrigger::IsActiveInEncounter()
{
    uint8 const botClass = bot->getClass();
    // These classes do not have aggro dump abilities.
    if (botClass == CLASS_DEATH_KNIGHT || botClass == CLASS_DRUID || botClass == CLASS_SHAMAN ||
        botClass == CLASS_WARRIOR)
    {
        return false;
    }

    if (botClass == CLASS_PALADIN && PlayerbotAI::IsTank(bot))
        return false;

    Unit* voidReaver = GetEncounterBoss();
    return voidReaver && voidReaver->GetVictim() == bot;
}

bool VoidReaverRangedShouldStandBackTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsRanged(bot))
        return false;

    Unit* voidReaver = GetEncounterBoss();
    if (!voidReaver || voidReaver->GetVictim() == bot)
        return false;

    return !IsNearActiveArcaneOrb(bot, ARCANE_ORB_HOLD_DISTANCE) &&
        !MustHealInsideVoidReaverRangedDistance(botAI, voidReaver);
}

bool VoidReaverArcaneOrbIsIncomingTrigger::IsActiveInEncounter()
{
    if (PlayerbotAI::IsTank(bot))
        return false;

    Unit* voidReaver = GetEncounterBoss();
    if (!voidReaver || voidReaver->GetVictim() == bot)
        return false;

    return IsNearActiveArcaneOrb(bot, ARCANE_ORB_CLEARANCE);
}

// High Astromancer Solarian

bool HighAstromancerSolarianShouldBeTankedTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsMainTank(bot))
        return false;

    Unit* astromancer = GetEncounterBoss();
    return astromancer && !IsSolarianVanished(astromancer);
}

bool HighAstromancerSolarianBotHasWrathOfTheAstromancerTrigger::IsActiveInEncounter()
{
    return HasWrathOfTheAstromancer(bot);
}

bool HighAstromancerSolarianSolariumPriestsSpawnedTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsMelee(bot) || PlayerbotAI::IsMainTank(bot))
        return false;

    return !GetTkAdds(botAI, TkNpcs::NPC_SOLARIUM_PRIEST).empty();
}

// Kael'thas Sunstrider <Lord of the Blood Elves>

bool KaelthasSunstriderShouldWaitForThaladredToApproachTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || !ShouldWaitForThaladredToApproach(kaelthas))
        return false;

    Position const position = GetScatteredWaitingPosition(
        bot, THALADRED_APPROACH_WAIT_POSITION, THALADRED_APPROACH_WAIT_RADIUS);
    return bot->GetExactDist2d(position) > WAITING_POSITION_ARRIVAL_DISTANCE;
}

bool KaelthasSunstriderShouldWaitForNextEnemyTrigger::IsActiveInEncounter()
{
    std::optional<NextEnemyWaitingPosition> const waitingPosition =
        GetNextEnemyWaitingPosition(botAI, GetEncounterBoss());
    return waitingPosition &&
        bot->GetExactDist2d(waitingPosition->position) > waitingPosition->arrivalDistance;
}

// Druids have nothing in their non-combat engines that puts them in bear form, and in combat, they
// would cast Nature's Grasp first. KaelthasSunstriderKeepBearTanksInFormMultiplier then keeps them
// in form between enemies.
bool KaelthasSunstriderBearTankShouldShiftTrigger::IsActiveInEncounter()
{
    return IsBearTank(botAI) &&
        !botAI->HasAnyAuraOf(bot, "bear form", "dire bear form", nullptr);
}

bool KaelthasSunstriderShouldWaitForThaladredToReviveTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || !ShouldWaitForThaladredToRevive(botAI, kaelthas))
        return false;

    std::optional<Position> const position =
        GetThaladredRevivalWaitPosition(bot, FindThreatTarget(bot, "thaladred the darkener"));
    return position && bot->GetExactDist2d(*position) > WAITING_POSITION_ARRIVAL_DISTANCE;
}

bool KaelthasSunstriderChasedByThaladredTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    return kaelthas && ShouldKiteThaladred(bot, kaelthas);
}

bool KaelthasSunstriderRangedShouldStandClearOfThaladredTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsRanged(bot))
        return false;

    // During the phase 2-to-3 transition, Thaladred does nothing for the first 6s after Kael
    // resurrects him, and ranged may have to run past him then to reach their waiting position.
    Unit* thaladred = FindThreatTarget(bot, "thaladred the darkener");
    if (!IsAdvisorActive(thaladred) || thaladred->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE) ||
        thaladred->GetVictim() == bot ||
        bot->GetExactDist2d(thaladred) >= THALADRED_BYSTANDER_CLEARANCE)
    {
        return false;
    }

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    // In phase 3, Capernian's tank and the tank healers no longer step out of Thaladred's path,
    // though they will still run if they get gazed (KaelthasSunstriderChasedByThaladredTrigger).
    return GetKaelthasTkPhase(kaelthas) == PHASE_SINGLE_ADVISOR ||
        (!IsCapernianTank(bot) && !GetHealerAssignedTank(bot));
}

bool KaelthasSunstriderSanguinarOrTelonicusShouldBeTankedTrigger::IsActiveInEncounter()
{
    if (IsSanguinarTank(bot))
    {
        if (!IsAdvisorActive(GetKaelthasAdvisor(bot, TkNpcs::NPC_LORD_SANGUINAR)))
            return false;

        // Once Kael joins the fight, the main tank is needed on him.
        Unit* kaelthas = GetEncounterBoss();
        return kaelthas && GetKaelthasTkPhase(kaelthas) != PHASE_FINAL;
    }

    return IsTelonicusTank(bot) &&
        IsAdvisorActive(GetKaelthasAdvisor(bot, TkNpcs::NPC_MASTER_ENGINEER_TELONICUS));
}

bool KaelthasSunstriderCapernianShouldBeTankedByWarlockTrigger::IsActiveInEncounter()
{
    return IsCapernianTank(bot) &&
        IsAdvisorActive(GetKaelthasAdvisor(bot, TkNpcs::NPC_GRAND_ASTROMANCER_CAPERNIAN));
}

bool KaelthasSunstriderShouldStandBackFromCapernianTrigger::IsActiveInEncounter()
{
    if (IsCapernianTank(bot))
        return false;

    if (!IsAdvisorActive(GetKaelthasAdvisor(bot, TkNpcs::NPC_GRAND_ASTROMANCER_CAPERNIAN)))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    if (GetKaelthasTkPhase(kaelthas) == PHASE_SINGLE_ADVISOR)
        return true;

    // In phase 3, let melee pass by Capernian to reach Sanguinar and Telonicus. The danger is not
    // significant enough to warrant calculating and following a route around her.
    if (PlayerbotAI::IsMelee(bot))
        return false;

    // In phase 3, the staff's Mental Protection Field makes players within 30 yd of its holder
    // immune to Conflagration's disorient, and the mace's Infernal Protection halves the fire
    // damage taken by players its wielder heals. Kiting Thaladred matters more, so ranged don't
    // spread out for Conflagration until he is dead.
    return !GetKaelthasAdvisor(bot, TkNpcs::NPC_THALADRED_THE_DARKENER);
}

bool KaelthasSunstriderShouldHoldPhase3PositionsTrigger::IsActiveInEncounter()
{
    return ShouldHoldPhase3Position(bot, GetEncounterBoss());
}

// The "party member to heal" value can pick a badly hurt party member out of a healer's reach, and
// in phase 3 the tank healers don't move to reach healing range. That can cause a tank healer not
// to heal anyone because healers do not pick another target if the chosen target cannot be reached.
// In such a situation, make the healer heal its assigned tank (provided that it could use a heal).
bool KaelthasSunstriderAssignedTankShouldBeHealedTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsHeal(bot))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || GetKaelthasTkPhase(kaelthas) != PHASE_ALL_ADVISORS)
        return false;

    Player* tank = GetHealerAssignedTank(bot);
    return tank && tank->GetHealthPct() < ADVISOR_TANK_HEAL_PCT;
}

bool KaelthasSunstriderShouldAssignAdvisorDpsPriorityTrigger::IsActiveInEncounter()
{
    if (IsSanguinarTank(bot) || IsTelonicusTank(bot))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    uint32 const phase = GetKaelthasTkPhase(kaelthas);
    return phase == PHASE_SINGLE_ADVISOR || phase == PHASE_ALL_ADVISORS ||
        (phase == PHASE_FINAL && IsAnyAdvisorAlive(bot));
}

bool KaelthasSunstriderShouldManageAdvisorDpsTimerTrigger::IsActiveInEncounter()
{
    if (!IsMechanicTrackerBot(bot, MAP_TEMPEST_KEEP))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    return GetKaelthasTkPhase(kaelthas) == PHASE_SINGLE_ADVISOR;
}

bool KaelthasSunstriderLegendaryWeaponsAreAliveTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || GetKaelthasTkPhase(kaelthas) != PHASE_WEAPONS)
        return false;

    return !PlayerbotAI::IsMainTank(bot);
}

bool KaelthasSunstriderDevastationShouldBeTankedTrigger::IsActiveInEncounter()
{
    if (!PlayerbotAI::IsMainTank(bot))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    uint32 const phase = GetKaelthasTkPhase(kaelthas);
    if (phase < PHASE_WEAPONS || phase > PHASE_ALL_ADVISORS)
        return false;

    return GetLegendaryWeapon(botAI, Id(TkNpcs::NPC_DEVASTATION));
}

// Nobody loots until every weapon is dead or the phase 3 transition starts, whichever is first.
// Otherwise, melee would be pulled back and forth between the loot and their targets. Looting ends
// when the advisors can be attacked, or for bots with advisor jobs, when the transition ends, so
// that they have time to get to their positions.
bool KaelthasSunstriderLegendaryWeaponsShouldBeLootedTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    uint32 const phase = GetKaelthasTkPhase(kaelthas);
    if (phase < PHASE_WEAPONS || phase > PHASE_ALL_ADVISORS)
        return false;

    if (phase == PHASE_WEAPONS && HasLivingLegendaryWeapon(botAI))
        return false;

    if (phase == PHASE_ALL_ADVISORS)
    {
        // All four advisors revive together, so any of them would do here.
        Unit* thaladred = FindThreatTarget(bot, "thaladred the darkener");
        if (!thaladred || !thaladred->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
            return false;

        if (HasPhase3AdvisorJob(bot))
            return false;
    }

    Unit* axe = GetLegendaryWeapon(botAI, Id(TkNpcs::NPC_DEVASTATION));
    if (axe && axe->GetVictim() == bot)
        return false;

    return HasDeadLegendaryWeapon(botAI);
}

// Caster DPS and feral druids keep up the staff's Mental Protection Field, and Kael's tank uses the
// bulwark's Arcane Barrier just before his Pyroblast lands.
bool KaelthasSunstriderLegendaryWeaponShouldBeUsedTrigger::IsActiveInEncounter()
{
    if (PlayerbotAI::IsHeal(bot))
        return false;

    if (GetEquippedItemInSlot(
            bot, EQUIPMENT_SLOT_MAINHAND, Id(TkItems::ITEM_STAFF_OF_DISINTEGRATION)))
    {
        return !bot->HasAura(Id(TkSpells::SPELL_MENTAL_PROTECTION_FIELD));
    }

    if (PlayerbotAI::IsMelee(bot) && PlayerbotAI::IsDps(bot))
        return false;

    if (!GetEquippedItemInSlot(bot, EQUIPMENT_SLOT_OFFHAND, Id(TkItems::ITEM_PHASESHIFT_BULWARK)))
        return false;

    if (bot->GetSpellHistory()->HasCooldown(Id(TkSpells::SPELL_ARCANE_BARRIER)))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || kaelthas->GetVictim() != bot)
        return false;

    // Kael also casts Fireball at his target, so check that the spell is Pyroblast.
    Spell* spell = kaelthas->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    return spell && spell->m_spellInfo->Id == Id(TkSpells::SPELL_PYROBLAST) &&
        spell->GetCastTimeRemaining() <= PYROBLAST_TIME_LEFT_FOR_ARCANE_BARRIER_MS;
}

bool KaelthasSunstriderHunterShouldMakeNetherSpikesTrigger::IsActiveInEncounter()
{
    if (bot->getClass() != CLASS_HUNTER)
        return false;

    if (!GetEquippedItemInSlot(bot, EQUIPMENT_SLOT_RANGED, Id(TkItems::ITEM_NETHERSTRAND_LONGBOW)))
        return false;

    return !bot->HasItemCount(Id(TkItems::ITEM_NETHER_SPIKES), NETHER_SPIKES_REFILL_COUNT, false);
}

bool KaelthasSunstriderLegendaryWeaponsWereLostTrigger::IsActive()
{
    if (bot->GetMapId() != MAP_TEMPEST_KEEP)
        return false;

    if (IsEncounterInProgress(bot, MAP_TEMPEST_KEEP))
        return false;

    if (AI_VALUE2(bool, "combat", "self target"))
        return false;

    if (bot->GetExactDist2d(KAELTHAS_SPAWN_POSITION) > KAELTHAS_ROOM_SEARCH_RADIUS)
        return false;

    static constexpr std::array weaponSlots = {
        EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_OFFHAND, EQUIPMENT_SLOT_RANGED, };

    for (uint8 slot : weaponSlots)
    {
        if (slot == EQUIPMENT_SLOT_OFFHAND && bot->IsTwoHandUsed())
            continue;

        if (!bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot) && HasEquippableItemForSlot(bot, slot))
            return true;
    }

    return false;
}

bool KaelthasSunstriderHasEnteredTheFightTrigger::IsActiveInEncounter()
{
    Unit* kaelthas = GetEncounterBoss();
    return kaelthas && GetKaelthasTkPhase(kaelthas) == PHASE_FINAL;
}

bool KaelthasSunstriderShouldRecordPullTrigger::IsActiveInEncounter()
{
    if (!IsMechanicTrackerBot(bot, MAP_TEMPEST_KEEP))
        return false;

    TkInstanceState const* state = FindTkState(bot->GetInstanceId());
    if (state && state->kaelthasPullMs)
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas || GetKaelthasTkPhase(kaelthas) != PHASE_FINAL)
        return false;

    Unit* victim = kaelthas->GetVictim();
    return victim && victim->IsPlayer();
}

bool KaelthasSunstriderAssistTankPullHoldIsActiveTrigger::IsActiveInEncounter()
{
    return IsKaelthasAssistTankPullHoldActive(bot, GetEncounterBoss());
}

bool KaelthasSunstriderRaidMemberIsMindControlledTrigger::IsActiveInEncounter()
{
    if (PlayerbotAI::IsCaster(bot))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    if (!kaelthas)
        return false;

    if (PlayerbotAI::IsTank(bot) && kaelthas->GetVictim() == bot)
        return false;

    // Infinity Blade's Magic Disruption (36478) removes Kael's Mind Control. It procs on hits with
    // the blade, so the blade has to be equipped, in either hand.
    if (!GetEquippedItemInSlot(bot, EQUIPMENT_SLOT_MAINHAND, Id(TkItems::ITEM_INFINITY_BLADE)) &&
        !GetEquippedItemInSlot(bot, EQUIPMENT_SLOT_OFFHAND, Id(TkItems::ITEM_INFINITY_BLADE)))
    {
        return false;
    }

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (member && member != bot &&
            member->HasAura(Id(TkSpells::SPELL_KAELTHAS_MIND_CONTROL)))
        {
            return true;
        }
    }

    return false;
}

// Gravity Lapse (34480) throws a bot straight up, and it comes back down by itself unless the
// midair action holds it up, which first gives it flight flags. So the action has work to do only
// while the bot has the Gravity Lapse aura, those flags, or the fall that brings it down.
bool KaelthasSunstriderInGravityLapsePhaseTrigger::IsActiveInEncounter()
{
    if (!bot->HasAura(Id(TkSpells::SPELL_GRAVITY_LAPSE_AURA)) && !bot->IsFlying() &&
        !bot->CanFly() && !bot->HasUnitMovementFlag(MOVEMENTFLAG_FALLING))
    {
        return false;
    }

    Unit* kaelthas = GetEncounterBoss();
    return kaelthas && kaelthas->GetHealthPct() <= KAELTHAS_GRAVITY_LAPSE_PHASE_HEALTH_PCT;
}

bool KaelthasSunstriderShouldManagePetAggressionTrigger::IsActiveInEncounter()
{
    if (!HasControllableMinion(bot))
        return false;

    Unit* kaelthas = GetEncounterBoss();
    return kaelthas &&
        IsMinionStanceWrongForHold(bot, IsKaelthasAdvisorPetHoldActive(botAI, kaelthas));
}

bool KaelthasSunstriderPetShouldSwitchTargetTrigger::IsActiveInEncounter()
{
    Guardian* pet = bot->GetGuardianPet();
    if (!pet || !pet->IsAlive() || pet->HasReactState(REACT_PASSIVE))
        return false;

    Unit* target = GetKaelthasWeaponPetTarget(botAI, pet);
    return target && pet->GetVictim() != target;
}
