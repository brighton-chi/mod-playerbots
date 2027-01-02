/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ACStrategy.h"
#include "ACMultipliers.h"

void TbcDungeonAuchenaiCryptsStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    // Shirrak the Dead Watcher
    triggers.push_back(new TriggerNode("shirrak should be tanked",
        { NextAction("shirrak tank position boss", ACTION_RAID) }));

    triggers.push_back(new TriggerNode("shirrak casts focus fire",
        { NextAction("shirrak flee focus fire", ACTION_EMERGENCY + 10) }));

    triggers.push_back(new TriggerNode("shirrak ranged should keep distance",
        { NextAction("shirrak ranged keep distance", ACTION_RAID) }));

    triggers.push_back(new TriggerNode("shirrak victim out of reach of ranged",
        { NextAction("shirrak ranged move within reach of victim", ACTION_RAID + 1) }));
}

void TbcDungeonAuchenaiCryptsStrategy::InitMultipliers(std::vector<Multiplier*>& multipliers)
{
    // Shirrak the Dead Watcher
    multipliers.push_back(new ShirrakStayOutOfFocusFireMultiplier(botAI));
}
