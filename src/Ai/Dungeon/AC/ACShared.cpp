/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ACShared.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"
#include "ThreatHelpers.h"
#include <string_view>

using namespace EncounterHelpers;

namespace ACShared
{

// Shared

namespace
{

constexpr std::string_view BossName(ACBosses boss)
{
    switch (boss)
    {
        case ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER:
            return "shirrak the dead watcher";
        default:
            return {};
    }
}

} // end anonymous namespace (Shared)

Unit* GetACBoss(Player* bot, ACBosses boss)
{
    if (!IsBossInProgress(bot, MAP_AUCHINDOUN_AUCHENAI_CRYPTS, Id(boss)))
        return nullptr;

    return FindThreatTarget(bot, BossName(boss));
}

// Shirrak the Dead Watcher

bool IsInHealingReach(Player* healer, Unit* victim)
{
    return healer && victim && healer->IsInMap(victim) &&
        healer->GetExactDist(victim) <= SHIRRAK_HEALER_MAX_DISTANCE &&
        healer->IsWithinLOSInMap(victim);
}

// Return true if any healer, human or bot, can heal the tank, or if all healers are dead.
bool HasHealerInReach(Player* tank)
{
    Group* group = tank ? tank->GetGroup() : nullptr;
    if (!group)
        return true;

    bool hasLivingHealer = false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->IsAlive() || !member->IsInMap(tank) ||
            !PlayerbotAI::IsHeal(member))
        {
            continue;
        }

        if (IsInHealingReach(member, tank))
            return true;

        hasLivingHealer = true;
    }

    return !hasLivingHealer;
}

Creature* GetNearbyFocusFire(Player* bot)
{
    return bot->FindNearestCreature(Id(ACNpcs::NPC_FOCUS_FIRE), FOCUS_FIRE_SEARCH_RADIUS);
}

}
