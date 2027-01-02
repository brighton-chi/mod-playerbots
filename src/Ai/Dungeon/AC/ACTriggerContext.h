/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACTRIGGERCONTEXT_H
#define PLAYERBOTS_ACTRIGGERCONTEXT_H

#include "ACTriggers.h"
#include "NamedObjectContext.h"

class TbcDungeonAuchenaiCryptsTriggerContext : public NamedObjectContext<Trigger>
{
public:
    TbcDungeonAuchenaiCryptsTriggerContext()
    {
        // Shirrak the Dead Watcher
        Register<ShirrakShouldBeTankedTrigger>("shirrak should be tanked");
        Register<ShirrakCastsFocusFireTrigger>("shirrak casts focus fire");
        Register<ShirrakRangedShouldKeepDistanceTrigger>("shirrak ranged should keep distance");
        Register<ShirrakVictimOutOfReachOfRangedTrigger>("shirrak victim out of reach of ranged");
    }
};

#endif
