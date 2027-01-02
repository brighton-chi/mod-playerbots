/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACACTIONS_H
#define PLAYERBOTS_ACACTIONS_H

#include "AttackAction.h"
#include "MovementActions.h"

// Shirrak the Dead Watcher

class ShirrakTankPositionBossAction : public AttackAction
{
public:
    ShirrakTankPositionBossAction(PlayerbotAI* botAI)
        : AttackAction(botAI, "shirrak tank position boss") {}
    bool Execute(Event event) override;
};

class ShirrakFleeFocusFireAction : public MovementAction
{
public:
    ShirrakFleeFocusFireAction(PlayerbotAI* botAI)
        : MovementAction(botAI, "shirrak flee focus fire") {}
    bool Execute(Event event) override;

private:
    bool RunSideways(Creature* focusFire);
};

class ShirrakRangedKeepDistanceAction : public MovementAction
{
public:
    ShirrakRangedKeepDistanceAction(PlayerbotAI* botAI)
        : MovementAction(botAI, "shirrak ranged keep distance") {}
    bool Execute(Event event) override;
};

class ShirrakRangedMoveWithinReachOfVictimAction : public MovementAction
{
public:
    ShirrakRangedMoveWithinReachOfVictimAction(PlayerbotAI* botAI)
        : MovementAction(botAI, "shirrak ranged move within reach of victim") {}
    bool Execute(Event event) override;
};

#endif
