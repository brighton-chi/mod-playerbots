/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SWPENCOUNTERKJ_H
#define PLAYERBOTS_SWPENCOUNTERKJ_H

#include "ObjectGuid.h"
#include "Position.h"
#include "SWPShared.h"
#include <array>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Player;
class PlayerbotAI;
class Unit;

namespace SwpHelpers
{

struct KiljaedenArmageddon
{
    Position destination;
    uint32 expireMs = 0;
};

// The Hands of the Deceiver, in kill order.
enum class KiljaedenHand : uint8
{
    Center,
    West,
    East,
};

inline constexpr uint8 KILJAEDEN_HAND_COUNT = 3;

// Who controls which Hand, and with three tanks, who tanks each one. Built once when the Hands
// engage. The main tank takes the last Hand to die, and the assist tanks take the two before it.
struct KiljaedenHandsPlan
{
    bool isBuilt = false;
    // By KiljaedenHand. Empty unless three tanks were present when the Hands engaged.
    std::array<ObjectGuid, KILJAEDEN_HAND_COUNT> tanks = {};
    std::unordered_map<ObjectGuid, KiljaedenHand> handControllers;
    std::unordered_set<ObjectGuid> skullControllers;
    // By hunter, in group order: the first Hand in kill order, then the second, then the third.
    std::unordered_map<ObjectGuid, KiljaedenHand> misdirectControllers;
};

// The orb user is announced out of combat within this 2D distance of the controller's spawn.
inline constexpr float KILJAEDEN_ORB_USER_ANNOUNCE_DISTANCE = 100.0f;
// M'uru's room is above Kil'jaeden's (Z 70 against 28), so the orb user is announced only
// below this Z.
inline constexpr float KILJAEDEN_ORB_USER_ANNOUNCE_Z = 40.0f;
// Beyond this 2D distance the announcement is forgotten, so a raid that returns hears it again.
inline constexpr float KILJAEDEN_ORB_USER_REARM_DISTANCE = 150.0f;

// Measured from the center of the Sunwell. The Hands are summoned within 20 yd of it, and every
// raid position is within 42 yd.
inline constexpr float KILJAEDEN_ADD_SEARCH_RADIUS = 80.0f;
inline constexpr uint32 KILJAEDEN_ADD_CACHE_INTERVAL_MS = 200;

// A Hand is told apart by its home position, which is its spawn point, within this distance.
inline constexpr float HAND_SPAWN_TOLERANCE = 1.0f;
// Timing between stuns and silences for bots to coordinate them. A gate based purely on the stun or
// silence state still results in spam casts due to the delay between a spell casting and resolving.
inline constexpr uint32 HAND_CONTROL_CLAIM_MS = 1500;
inline constexpr uint8 HAND_STUN_MIN_COMBO_POINTS = 4;
// Hands cast Shadow Infusion (45772) at or below 20% HP, which makes them permanently immune
// to both stun and silence.
inline constexpr float HAND_CC_IMMUNE_HEALTH_PCT = 20.0f;
// Hammer of Justice is a single-target spell that counts both combat reaches so its actual range is
// its tooltip range of 10 yd + a player's 1.5 yd (1.95 yd with Bloodlust) + 2.5 yd (Hand) = 14 yd
// (14.45 yd with Bloodlust). Holding a little inside that threshold leaves room for the Hand to
// shift between the range check and the cast landing.
inline constexpr float HAND_HOLY_PALADIN_STANDOFF = 12.0f;

// After Kil'jaeden becomes attackable, every bot but the main tank holds DPS on him this long.
inline constexpr uint32 KILJAEDEN_DPS_HOLD_MS = 5 * IN_MILLISECONDS;
inline constexpr float KILJAEDEN_PHASE3_HEALTH_PCT = 85.0f;
inline constexpr float KILJAEDEN_PHASE4_HEALTH_PCT = 55.0f;

// Knockback (47115) hits everyone within 9 yd of his center (3D, no combat reach) every second.
inline constexpr float KILJAEDEN_KNOCKBACK_RADIUS = 9.0f;
// Bots go around him on this ring when a straight line would pass through the Knockback.
inline constexpr float KILJAEDEN_KNOCKBACK_CLEARANCE = KILJAEDEN_KNOCKBACK_RADIUS + 1.5f;
// A straight line that keeps at least this far from his center is taken as is.
inline constexpr float KILJAEDEN_ROUTE_LINE_CLEARANCE = KILJAEDEN_KNOCKBACK_RADIUS + 1.0f;
// How far past its tangent a bot going around him aims along the ring, in radians.
inline constexpr float KILJAEDEN_ROUTE_LEAD_ANGLE = 0.3f;

// Throttle assigned ranged position rebuilds since they should be stable during the encounter.
inline constexpr uint32 KILJAEDEN_RANGED_ASSIGNMENT_REBUILD_INTERVAL_MS = 1000;

inline std::array const KILJAEDEN_DRAGON_ORB_ENTRIES = {
    Id(SwpObjects::GO_DRAGON_ORB_1),
    Id(SwpObjects::GO_DRAGON_ORB_2),
    Id(SwpObjects::GO_DRAGON_ORB_3),
    Id(SwpObjects::GO_DRAGON_ORB_4),
};
inline constexpr float DRAGON_ORB_SEARCH_RADIUS = 200.0f;
inline constexpr uint32 DRAGON_ORB_CACHE_INTERVAL_MS = 200;
// While an orb is in use, the orb user holds within this distance of it. Without the hold, orb
// users dropped their dragons in testing; the cause isn't known.
inline constexpr float DRAGON_ORB_IN_USE_HOLD_DISTANCE = 15.0f;

inline std::array const KILJAEDEN_DRAGON_SPELLS = {
    Id(SwpSpells::SPELL_SHIELD_OF_THE_BLUE),
    Id(SwpSpells::SPELL_DRAGON_BREATH_HASTE),
    Id(SwpSpells::SPELL_DRAGON_BREATH_REVITALIZE),
};
// Breath: Haste and Breath: Revitalize are 13 yd cones on allies, so the dragon stops a little
// under half that from its target and looks for a cluster of roughly the same to cover at once.
inline constexpr float KILJAEDEN_DRAGON_BREATH_STANDOFF = 6.0f;
inline constexpr float KILJAEDEN_DRAGON_STANDOFF_TOLERANCE = 1.0f;
inline constexpr float KILJAEDEN_DRAGON_CLUSTER_RADIUS = 6.0f;
inline constexpr uint8 KILJAEDEN_DRAGON_MIN_CLUSTER_SIZE = 3;
inline constexpr float KILJAEDEN_DRAGON_STACK_READY_DISTANCE = 3.0f;
// The Shield is centered on the drake, so it is cast from the stack position itself.
// The breaths are cast from short of it so that their cones cover the stacked raid.
inline constexpr float KILJAEDEN_DRAGON_SHIELD_DISTANCE = 1.0f;
inline constexpr float KILJAEDEN_DRAGON_STACK_BREATH_DISTANCE = 2.0f;

// Shield of the Blue (45848) lasts 5s, so the dragon casts it once Darkness of a Thousand Souls
// (46605) lands in under 4.5s.
inline constexpr int32 SHIELD_OF_THE_BLUE_CAST_WINDOW_MS = 4500;
// How far bots with Fire Bloom stay away from the Darkness stack until the Shield cast window.
inline constexpr float FIRE_BLOOM_STANDOFF = 15.0f;

// An Armageddon Target lands 8.5s after it appears, unless it despawns first (8-10s).
inline constexpr uint32 ARMAGEDDON_HAZARD_DURATION_MS = 10 * IN_MILLISECONDS;
inline constexpr float ARMAGEDDON_HAZARD_RADIUS = 9.0f; // no combat reaches added
inline constexpr float ARMAGEDDON_CLEARANCE = ARMAGEDDON_HAZARD_RADIUS + 2.0f;
inline constexpr uint32 ARMAGEDDON_ASSIGNMENT_REBUILD_INTERVAL_MS = 250;
// At most this many ranged bots share a slot when an Armageddon forces a reshuffle.
inline constexpr uint8 KILJAEDEN_MAX_BOTS_PER_RANGED_SLOT = 2;

// The controller's spawn. Kil'jaeden is summoned above it and never moves, so it is his center too.
inline Position const SUNWELL_CENTER_POSITION = { 1698.450f, 628.030f, 28.199f };

// By KiljaedenHand. The raid enters from the south, so the center Hand is the nearest.
inline std::array const KILJAEDEN_HAND_SPAWN_POSITIONS = {
    Position{ 1684.099f, 618.848f, 27.670f },
    Position{ 1688.380f, 641.100f, 27.500f },
    Position{ 1702.620f, 611.190f, 27.660f },
};

// Also where the raid stacks for Shield of the Blue during Darkness of a Thousand Souls.
inline Position const KILJAEDEN_TANK_POSITION =       { 1705.876f, 636.145f, 27.836f };
inline Position const KILJAEDEN_S_MELEE_POSITION =    { 1684.160f, 630.488f, 27.215f };
inline Position const KILJAEDEN_E_MELEE_POSITION =    { 1702.162f, 614.013f, 27.516f };
// Melee with Fire Bloom wait here so that their group isn't splashed, and melee also go here when
// Armageddons target both melee positions.
inline Position const KILJAEDEN_MELEE_BACK_POSITION = { 1687.648f, 616.227f, 27.447f };

// Assigned in order, healers first: 0-6 healers, 7-8 an 8th and 9th healer, else ranged DPS.
// 11.5 yd apart: Fire Bloom on one bot, or an Armageddon or Shadow Spike at one, spares the rest.
inline std::array const KILJAEDEN_RANGED_POSITIONS = {
    Position{ 1714.670f, 628.720f, 27.326f },
    Position{ 1697.702f, 644.247f, 27.402f },
    Position{ 1717.152f, 639.949f, 28.405f },
    Position{ 1708.668f, 647.713f, 28.458f },
    Position{ 1700.184f, 655.477f, 28.050f },
    Position{ 1719.633f, 651.178f, 28.050f },
    Position{ 1711.149f, 658.942f, 28.050f },
    Position{ 1689.218f, 652.011f, 28.050f },
    Position{ 1725.635f, 632.186f, 28.050f },
    Position{ 1678.253f, 648.546f, 28.050f },
    Position{ 1723.154f, 620.957f, 28.050f },
    Position{ 1691.700f, 663.240f, 28.050f },
    Position{ 1736.601f, 635.651f, 28.050f },
    Position{ 1728.117f, 643.415f, 28.050f },
    Position{ 1702.665f, 666.706f, 28.050f },
    Position{ 1730.598f, 654.644f, 28.357f },
    Position{ 1722.115f, 662.408f, 28.246f },
    Position{ 1734.119f, 624.422f, 28.050f },
    Position{ 1720.672f, 609.728f, 28.050f },
};
inline constexpr uint8 KILJAEDEN_TOTAL_RANGED_SLOT_COUNT =
    std::tuple_size_v<decltype(KILJAEDEN_RANGED_POSITIONS)>;

GuidVector FindKiljaedenAddGuids(Player* bot);
std::vector<Unit*> GetKiljaedenHands(PlayerbotAI* botAI);
bool AreKiljaedenHandsDefeated(Player* bot);
Creature* GetNearestSinisterReflection(Player* bot);
bool IsKiljaedenHandControlClaimed(Unit* hand);
void ClaimKiljaedenHandControl(Unit* hand);
std::optional<KiljaedenHand> GetKiljaedenHandIdentity(Unit* hand);
Unit* GetKiljaedenSkullHand(PlayerbotAI* botAI);
bool AreKiljaedenHandTanksAssigned(PlayerbotAI* botAI);
Player* GetKiljaedenHandTank(PlayerbotAI* botAI, KiljaedenHand which);
bool TryGetKiljaedenMisdirect(PlayerbotAI* botAI, Unit*& hand, Player*& tank);
Unit* GetKiljaedenTankedHand(PlayerbotAI* botAI);
bool TryGetKiljaedenControlledHand(PlayerbotAI* botAI, Unit*& hand);
void AddKiljaedenArmageddon(uint32 instanceId, Position const& destination);
bool IsOutsideKiljaedenArmageddons(uint32 instanceId, Position const& position);
void PruneExpiredKiljaedenArmageddons(uint32 instanceId);
void EnsureKiljaedenRangedAssignments(Player* bot);
void EnsureKiljaedenRangedArmageddonAssignments(Player* bot);
bool IsKiljaedenCastingDarknessOfAThousandSouls(Unit* kiljaeden);
int32 GetKiljaedenDarknessTimeLeftMs(Unit* kiljaeden);
bool IsKiljaedenStartDpsHoldActive(PlayerbotAI* botAI);
bool AreKiljaedenPositionsActive(Player* bot);
bool IsLineThroughKiljaedenKnockback(Position const& from, Position const& to);
bool IsMeleeBlockedByKiljaedenKnockback(Position const& from, Position const& target);
bool GetKiljaedenStepToPosition(
    Player* bot, Position const& destination, float arrivalDist, float& stepX, float& stepY);
Position GetKiljaedenFireBloomWaitPosition(Player* bot);
bool CanClearKiljaedenFireBloomWithImmunity(Player* bot, Unit* kiljaeden);
GuidVector FindKiljaedenDragonOrbGuids(Player* bot);
bool UpdateKiljaedenDragonOrbUser(PlayerbotAI* botAI);
bool UpdateKiljaedenDragonOrbUserAnnouncement(PlayerbotAI* botAI);
Player* GetKiljaedenDragonOrbUser(Player* bot);
bool HasUsedKiljaedenDragonOrb(Player* bot);
bool HasKiljaedenDragonAura(Player* bot);
Unit* GetKiljaedenControlledDragon(Player* bot);
bool CastKiljaedenDragonSpell(Unit* dragon, uint32 spellId);
Player* FindBestKiljaedenDragonClusterTarget(Player* bot, Unit* dragon, uint32 spellId);
Player* FindClosestKiljaedenDragonTarget(Player* bot, Unit* dragon, uint32 spellId = 0);
bool HasStaleRootFlag(Player* bot);
bool ReleaseStaleRootFlag(Player* bot);

// Shared encounter state

struct KiljaedenEncounterState
{
    std::vector<KiljaedenArmageddon> armageddons;
    std::unordered_map<ObjectGuid, uint8> rangedAssignments;
    std::unordered_map<ObjectGuid, uint8> rangedArmageddonAssignments;
    std::unordered_map<ObjectGuid, uint32> handControlClaims;
    KiljaedenHandsPlan handsPlan;
    std::unordered_set<ObjectGuid> dragonOrbUsers;
    std::unordered_set<ObjectGuid> trackedArmageddonTargets;
    uint32 rangedAssignmentRebuildMs = 0;
    uint32 rangedArmageddonRebuildMs = 0;
    std::optional<uint32> dpsHoldStartMs;
};

KiljaedenEncounterState& KiljaedenState(uint32 instanceId);
KiljaedenEncounterState* FindKiljaedenState(uint32 instanceId);

}

#endif
