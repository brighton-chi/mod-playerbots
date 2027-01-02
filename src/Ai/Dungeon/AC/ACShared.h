/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ACSHARED_H
#define PLAYERBOTS_ACSHARED_H

#include "Common.h"
#include "Position.h"
#include <type_traits>

class Creature;
class Player;
class Unit;

namespace ACShared
{

template <typename T, std::enable_if_t<std::is_enum_v<T>, int> = 0>
constexpr uint32 Id(T value)
{
    return static_cast<uint32>(value);
}

// Boss ids from auchenai_crypts.h. They match DungeonEncounter.dbc on both difficulties.
enum class ACBosses : uint32
{
    DATA_SHIRRAK_THE_DEAD_WATCHER = 0,
    // DATA_EXARCH_MALADAAR       = 1, // No strategy
};

enum class ACNpcs : uint32
{
    // Shirrak the Dead Watcher
    NPC_FOCUS_FIRE = 18374,
};

// Shared

Unit* GetACBoss(Player* bot, ACBosses boss);

// Shirrak the Dead Watcher

// The tank takes Shirrak here, well south of the stairs, so ranged have room to back away from him.
inline Position const SHIRRAK_TANK_POSITION = { -65.171f, -162.920f, 26.504f };
inline constexpr float SHIRRAK_TANK_ARRIVAL_DISTANCE = 2.0f;
// The stairs start here and lead down to the north.
inline constexpr float SHIRRAK_STAIRS_TOP_X = -20.0f;
// The middle of the hall, which has about 15 yd of floor on each side where it is narrowest.
inline constexpr float SHIRRAK_HALL_CENTER_Y = -163.0f;
// Ranged stay within this distance of the middle when they back away, since the stairs have only
// about 12 yd of room on each side.
inline constexpr float SHIRRAK_RANGED_LANE_HALF_WIDTH = 10.0f;
// Ranged back away from Shirrak only while one more step would still leave them in spell range.
// With longer steps, they would back out of range and then run in again.
inline constexpr float SHIRRAK_RANGED_STEP_DISTANCE = 2.0f;
// Center to center. Most heals reach 43 yd to a player (40 yd plus both combat reaches). At maximum
// range from Shirrak, ranged are about 37 yd from his victim.
inline constexpr float SHIRRAK_HEALER_MAX_DISTANCE = 40.0f;
// 5x the distance a bot runs in a 100ms AI tick, which allows for speed boosts and lag.
inline constexpr float SHIRRAK_PATH_STEP_DISTANCE = 3.5f;
// Focus Fire marks a random player's position. Starting 3s later, it casts Fiery Blast three times
// within 1s, which hits everybody within 12 yd, center to center.
inline constexpr float FOCUS_FIRE_HAZARD_RADIUS = 12.0f;
inline constexpr float FOCUS_FIRE_CLEARANCE = FOCUS_FIRE_HAZARD_RADIUS + 1.0f;
// A ranged bot less than this far east or west of Focus Fire can cross it on its way out. That's up
// to 17 yd, which takes about 2.5s, so it still gets clear before the first Fiery Blast.
inline constexpr float FOCUS_FIRE_CROSSING_DISTANCE = 4.0f;
// Bots this close to Focus Fire don't make any other moves until it despawns. The margin covers the
// longest step a positioning action takes (3.5 yd), which could otherwise end within the clearance.
inline constexpr float FOCUS_FIRE_HOLD_DISTANCE = FOCUS_FIRE_CLEARANCE + 3.5f;
// Must be beyond the hold distance. Bots this close to Focus Fire also don't use Blink, Disengage,
// Killing Spree, or charges, which could land them in it.
inline constexpr float FOCUS_FIRE_SEARCH_RADIUS = 20.0f;

bool IsInHealingReach(Player* healer, Unit* victim);
bool HasHealerInReach(Player* tank);
Creature* GetNearbyFocusFire(Player* bot);

}

#endif
