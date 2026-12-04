/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SWPENCOUNTERTWINS_H
#define PLAYERBOTS_SWPENCOUNTERTWINS_H

#include "EncounterHelpers.h"
#include "ObjectGuid.h"
#include "PlayerbotAI.h"
#include "Position.h"
#include "SharedDefines.h"
#include "SWPShared.h"
#include <array>
#include <optional>
#include <vector>

class Player;
class Unit;

namespace SwpHelpers
{

// A completed Conflagration cast whose missile hasn't landed yet.
struct EredarTwinsConflagrationImpact
{
    ObjectGuid targetGuid;
    uint32 expireMs = 0;
};

// The twins whose threat cap the bot has reached; empty for a twin it may still attack.
struct EredarTwinsThreatHolds
{
    ObjectGuid sacrolash;
    ObjectGuid alythess;
};

// Alythess's tank keeps moving out of her Blazes, so a paladin, who holds threat on the move.
inline constexpr EncounterHelpers::ClassRole ALYTHESS_PALADIN_TANK_ROLE = {
    .playerClass = CLASS_PALADIN,
    .requiredSpec = PALADIN_TAB_PROTECTION,
    .role = { "class_role_alythess_paladin_tank", "Alythess paladin tank" },
    .candidate = { "class_role_class_protection_paladin", "Protection Paladin" },
};
// 60 yd covers the twins' room and the balcony above it.
inline constexpr float EREDAR_TWINS_CLASS_ROLE_ANNOUNCE_DISTANCE = 60.0f;
// 150 yd is short of the gauntlet, whose center is 210 yd from Alythess.
inline constexpr float EREDAR_TWINS_CLASS_ROLE_REARM_DISTANCE = 150.0f;

// Used to measure if a bot is on the balcony; deliberately a little below the actual balcony Z.
inline constexpr float EREDAR_TWINS_BALCONY_Z = 50.0f;
// Tighter than SWP_ARRIVAL_DISTANCE because the balcony stack must stay at the edge to remain in
// sight, the step-aside action has little room to maneuver in, the Conflagration target must safely
// clear the group, and Sacrolash's positioning leaves the melee behind her with little room to
// spare without being in range of Blazes dropped on the Alythess tank.
inline constexpr float EREDAR_TWINS_ARRIVAL_DISTANCE = 1.0f;

// Grace period for the tanks to build threat before the rest of the raid opens fire.
inline constexpr uint32 EREDAR_TWINS_DPS_HOLD_MS = 8 * IN_MILLISECONDS;
// DPS cooldowns are held until Sacrolash is at this health. Threat matters because Confounding Blow
// turns her to her second tank and Conflagration picks its targets from her threat list.
inline constexpr float EREDAR_TWINS_MAX_DPS_HEALTH_PCT = 80.0f;
// Non-tanks stop at this share of the tank's threat. For Sacrolash, that is her second tank's
// threat (or if she has only one tank, that one's).
inline constexpr float SACROLASH_THREAT_HOLD_RATIO = 0.8f;
inline constexpr float ALYTHESS_THREAT_HOLD_RATIO = 0.9f;
inline constexpr uint32 EREDAR_TWINS_THREAT_HOLDS_CACHE_INTERVAL_MS = 100;

inline constexpr uint32 EREDAR_TWINS_BLAZE_CACHE_INTERVAL_MS = 200;
inline constexpr float BLAZE_SEARCH_RADIUS = 30.0f;
// A Blaze patch burns players and pets within 3 yd of its center.
inline constexpr float BLAZE_HAZARD_RADIUS = 3.0f;
inline constexpr float BLAZE_CLEARANCE = BLAZE_HAZARD_RADIUS + 1.5f;
// Each Blaze leaves a patch under the tank, and the positions are at least 4.67 yd apart against a
// 4.5 yd clearance, so the tank must be precise in stopping on its positions.
inline constexpr float ALYTHESS_TANK_ARRIVAL_DISTANCE = 0.2f;
// The Alythess tank's first position, which is the one nearest the balcony.
inline constexpr uint8 ALYTHESS_TANK_FIRST_INDEX = 3;

inline constexpr uint8 FLAME_TOUCHED_PROTECT_STACKS = 5;
// An immunity clears Flame Sear and every Flame Touched stack, so it is used only while Flame Sear
// (6s) has at least this long left, with most of its damage still to come.
inline constexpr int32 FLAME_SEAR_MIN_REMAINING_MS = 4 * IN_MILLISECONDS;

// Conflagration hits players within 8 yd of its target, who then burns players within 8 yd of them.
inline constexpr float CONFLAGRATION_HAZARD_RADIUS = 8.0f;
inline constexpr float CONFLAGRATION_CLEARANCE = CONFLAGRATION_HAZARD_RADIUS + 2.0f;
// Bots wait to react to Conflagration to make the action look more realistic.
inline constexpr int32 CONFLAGRATION_DELAY_MS = 300;
// The missile (speed 30) lands up to ~1.5s after the cast ends, so the target holds its position
// this long after the cast before moving again to ensure it actually gets hit.
inline constexpr uint32 CONFLAGRATION_IMPACT_WINDOW_MS = 2 * IN_MILLISECONDS;

// A Shadow Nova that hits a bot this far off the stack still reaches the farthest Alythess tank
// position to clear the tank's Flame Touched stacks (9.6 yd from the stack, of 10 yd).
inline constexpr float EREDAR_TWINS_P2_STACK_ARRIVAL_DISTANCE = 0.3f;
// A bot within this distance of a waypoint heads for the next point on the route.
inline constexpr float EREDAR_TWINS_WAYPOINT_REACHED_DISTANCE = 1.0f;
inline constexpr float EREDAR_TWINS_ROUTE_LEG_TOLERANCE = 0.5f;
// Moves to the phase 2 stack keep at least this far from every Alythess tank position.
inline constexpr float BLAZE_ROUTE_CLEARANCE = BLAZE_HAZARD_RADIUS + 1.4f;
// Burn's 3 yd radius, plus the 0.3 yd arrival and a margin.
inline constexpr float EREDAR_TWINS_P2_BLAZE_CLEARANCE = BLAZE_HAZARD_RADIUS + 0.8f;

inline Position const ALYTHESS_START_POSITION = { 1819.180f, 625.539f, 33.4038f };
// All tank positions are in Alythess's melee range (4.7-5.2 yd from her) and within Sacrolash's
// Shadow Blades radius (20 yd), which clears the tank's Flame Touched stacks. Visited in order.
inline std::array const ALYTHESS_TANK_POSITIONS = {
    Position{ 1820.310f, 630.150f, 33.404f },
    Position{ 1815.800f, 628.800f, 33.404f },
    Position{ 1814.700f, 624.200f, 33.404f },
    Position{ 1818.100f, 621.000f, 33.404f },
    Position{ 1823.040f, 622.130f, 33.404f },
};
// Alythess does not typically move, but she does have the standard creature back-off move that
// backs away from a victim that is within a distance equal to 1/2 of the combined creature and
// victim combat reaches. The move from the 5th position back to the 1st passes 2.56 yd from
// Alythess; this is fine in phase 1, but in phase 2, with Empower, her combat reach increases, and
// a tank with Bloodlust increases her back-off threshold to 2.6 yd. Alythess moving can result in
// the tank and/or melee being unable to reach her, so it must be avoided. I could not get a better
// phase 1 configuration that fulfilled all my criteria, so the 5th position is adjusted in phase 2
// to increase the closest distance from Alythess of the 5th-to-1st position move to 2.78 yd.
inline Position const ALYTHESS_EMPOWERED_LAST_TANK_POSITION =   { 1823.400f, 622.500f, 33.404f };
// Both Sacrolash tanks stand here. Her tank backs along the line from her spawn point, so she ends
// 4.5 yd short of this position, 16.7 yd from Alythess and facing away. This allows melee behind
// Sacrolash to remain out of reach of Blazes on Alythess tank positions but still close enough for
// Shadow Nova that lands on them to hit the Alythess tank (to clear Flame Touched stacks).
inline Position const SACROLASH_TANK_POSITION =                 { 1799.000f, 618.900f, 33.404f };

// On the edge of the balcony, where the ranged stack stands.
inline Position const EREDAR_TWINS_P1_RANGED_POSITION =         { 1808.076f, 603.460f, 51.684f };
// Non-tank bots that pull aggro on Alythess in phase 1 move to an aside position below (based on
// whether the bot is on the balcony or floor) so Blaze doesn't land on other stacked bots.
inline Position const EREDAR_TWINS_P1_RANGED_ASIDE_POSITION =   { 1813.000f, 602.000f, 51.610f };
inline Position const EREDAR_TWINS_FLOOR_ASIDE_POSITION =       { 1817.200f, 616.000f, 33.404f };
// Bots targeted by Conflagration run to one of these positions, based on whether they are on the
// balcony or floor, which are more than 8 yd clear of the phase 1 ranged and melee positions.
inline Position const EREDAR_TWINS_BALCONY_CONFLAG_POSITION =   { 1801.133f, 584.456f, 50.696f };
inline Position const EREDAR_TWINS_FLOOR_CONFLAG_POSITION =     { 1807.400f, 635.800f, 33.404f };

// The landing positions for bot' jumps from the balcony are about 13 yd from the ranged balcony
// position, which is about as far as a player can jump from the same place.
inline Position const EREDAR_TWINS_SACROLASH_LANDING_POSITION = { 1808.100f, 616.500f, 33.404f };
inline Position const EREDAR_TWINS_ALYTHESS_LANDING_POSITION =  { 1818.600f, 611.000f, 33.404f };

// Phase 2: everybody but the Alythess tank stacks here, in her melee range on her far side from
// Sacrolash. A Shadow Nova on the stack reaches the tank at every position (farthest 9.6 yd).
inline Position const EREDAR_TWINS_P2_STACK_POSITION =          { 1823.900f, 626.900f, 33.404f };
// Hunters' shots fail within melee range of the target, 6.08 yd from Empowered Alythess's center
// (6.53 yd with Bloodlust), so they stand just outside it, which is 1.8 yd from the stack.
inline Position const EREDAR_TWINS_P2_HUNTER_POSITION =         { 1825.430f, 627.790f, 33.404f };
// Waypoints used for bots to move to their phase 2 positions, to allow them to route around the
// Alythess tank positions where Blazes sit.
inline Position const EREDAR_TWINS_P2_POSITION_0_WAYPOINT =     { 1816.300f, 639.800f, 33.404f };
inline Position const EREDAR_TWINS_P2_STACK_WAYPOINT =          { 1828.800f, 628.400f, 33.404f };
inline Position const EREDAR_TWINS_P2_POSITION_4_WAYPOINT =     { 1827.000f, 618.500f, 33.404f };
// If a stray Blaze patch (most likely from a human tank on Alythess) lands on a bot's phase 2
// position, the bot moves to the first of these positions that is clear of every patch.
inline std::array const EREDAR_TWINS_P2_FALLBACK_POSITIONS = {
    Position{ 1827.800f, 628.000f, 33.404f },
    Position{ 1816.700f, 634.200f, 33.404f },
    Position{ 1821.700f, 616.900f, 33.404f },
    Position{ 1810.500f, 623.000f, 33.404f },
};

Unit* FindAlythess(Player* bot);
Unit* FindSacrolash(Player* bot);
Position GetAlythessTankPosition(Unit* alythess, uint8 index);
Position GetEredarTwinsStepAsidePosition(Unit* alythess, bool onBalcony);
Position GetEredarTwinsPhase2RouteTarget(PlayerbotAI* botAI, Unit* alythess);
bool UpdateEredarTwinsClassRoleAnnouncement(PlayerbotAI* botAI);
Player* GetAlythessTank(Player* player);
bool IsAlythessTank(Player* player);
bool IsHoldingAlythessAggro(Player* player, Unit* alythess);
Player* GetSacrolashFirstTank(Player* bot);
bool IsSacrolashTank(Player* player);
Player* GetSacrolashSecondTank(Player* bot, Unit* sacrolash);
bool IsAlythessPullMisdirectHunter(Player* bot);
bool IsEredarTwinsStartHoldWindowActive(Player* bot);
bool IsEredarTwinsStartHoldActive(Player* bot);
EredarTwinsThreatHolds FindEredarTwinsThreatHolds(Player* bot);
std::vector<Position> FindEredarTwinsBlazePositions(Player* bot);
bool IsAlythessTankPositionSafe(PlayerbotAI* botAI, Position const& position);
ObjectGuid GetEredarTwinsConflagrationTargetGuid(Unit* alythess, Unit* sacrolash);
bool IsEredarTwinsConflagrationTarget(Player* bot, Unit* alythess, Unit* sacrolash);
Player* FindEredarTwinsStunnedConflagrationTarget(Player* bot);
void RecordEredarTwinsConflagrationImpact(Player* target);

// Shared encounter state

struct EredarTwinsEncounterState
{
    std::optional<EredarTwinsConflagrationImpact> conflagrationImpact;
    std::optional<uint32> dpsHoldStartMs;
};

EredarTwinsEncounterState& EredarTwinsState(uint32 instanceId);
EredarTwinsEncounterState* FindEredarTwinsState(uint32 instanceId);

}

#endif
