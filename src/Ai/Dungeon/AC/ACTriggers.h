/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACTRIGGERS_H
#define PLAYERBOTS_ACTRIGGERS_H

#include "ACShared.h"
#include "EncounterHelpers.h"
#include "Trigger.h"
#include <string>

// Shared

class AuchenaiCryptsEncounterTrigger : public Trigger
{
public:
    AuchenaiCryptsEncounterTrigger(
        PlayerbotAI* botAI, std::string const& name, ACShared::ACBosses boss)
        : Trigger(botAI, name), _boss(boss) {}

    bool IsActive() final
    {
        return EncounterHelpers::IsBossInProgress(
            bot, MAP_AUCHINDOUN_AUCHENAI_CRYPTS, ACShared::Id(_boss)) && IsActiveInEncounter();
    }

protected:
    virtual bool IsActiveInEncounter() = 0;
    Unit* GetEncounterBoss() { return ACShared::GetACBoss(bot, _boss); }

private:
    ACShared::ACBosses const _boss;
};

// Shirrak the Dead Watcher

class ShirrakShouldBeTankedTrigger : public AuchenaiCryptsEncounterTrigger
{
public:
    ShirrakShouldBeTankedTrigger(PlayerbotAI* botAI)
        : AuchenaiCryptsEncounterTrigger(
            botAI, "shirrak should be tanked",
            ACShared::ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER) {}

protected:
    bool IsActiveInEncounter() override;
};

class ShirrakCastsFocusFireTrigger : public AuchenaiCryptsEncounterTrigger
{
public:
    ShirrakCastsFocusFireTrigger(PlayerbotAI* botAI)
        : AuchenaiCryptsEncounterTrigger(
            botAI, "shirrak casts focus fire",
            ACShared::ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER) {}

protected:
    bool IsActiveInEncounter() override;
};

class ShirrakRangedShouldKeepDistanceTrigger : public AuchenaiCryptsEncounterTrigger
{
public:
    ShirrakRangedShouldKeepDistanceTrigger(PlayerbotAI* botAI)
        : AuchenaiCryptsEncounterTrigger(
            botAI, "shirrak ranged should keep distance",
            ACShared::ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER) {}

protected:
    bool IsActiveInEncounter() override;
};

class ShirrakVictimOutOfReachOfRangedTrigger : public AuchenaiCryptsEncounterTrigger
{
public:
    ShirrakVictimOutOfReachOfRangedTrigger(PlayerbotAI* botAI)
        : AuchenaiCryptsEncounterTrigger(
            botAI, "shirrak victim out of reach of ranged",
            ACShared::ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER) {}

protected:
    bool IsActiveInEncounter() override;
};

#endif
