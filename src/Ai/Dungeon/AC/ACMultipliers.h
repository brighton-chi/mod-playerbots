/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACMULTIPLIERS_H
#define PLAYERBOTS_ACMULTIPLIERS_H

#include "ACShared.h"
#include "EncounterHelpers.h"
#include "Multiplier.h"
#include <string>

// Shared

class AuchenaiCryptsEncounterMultiplier : public Multiplier
{
public:
    AuchenaiCryptsEncounterMultiplier(
        PlayerbotAI* botAI, std::string const& name, ACShared::ACBosses boss)
        : Multiplier(botAI, name), _boss(boss) {}

    float GetValue(Action* action) final
    {
        bool const inProgress = EncounterHelpers::IsBossInProgress(
            bot, MAP_AUCHINDOUN_AUCHENAI_CRYPTS, ACShared::Id(_boss));
        return inProgress ? GetValueInEncounter(action) : 1.0f;
    }

protected:
    virtual float GetValueInEncounter(Action* action) = 0;

private:
    ACShared::ACBosses const _boss;
};

// Shirrak the Dead Watcher

class ShirrakStayOutOfFocusFireMultiplier : public AuchenaiCryptsEncounterMultiplier
{
public:
    ShirrakStayOutOfFocusFireMultiplier(PlayerbotAI* botAI)
        : AuchenaiCryptsEncounterMultiplier(
            botAI, "shirrak stay out of focus fire",
            ACShared::ACBosses::DATA_SHIRRAK_THE_DEAD_WATCHER) {}

protected:
    float GetValueInEncounter(Action* action) override;
};

#endif
