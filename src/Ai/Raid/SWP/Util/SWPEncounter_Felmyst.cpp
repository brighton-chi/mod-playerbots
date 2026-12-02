/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SWPEncounter_Felmyst.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"
#include "SWPInstanceState.h"
#include "SWPShared.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>

using namespace EncounterHelpers;

namespace SwpHelpers
{

// Felmyst's combat reach is 10 yd.

namespace
{

GuidVector const& GetDemonicVapors(Player* bot)
{
    return GetInstanceCreatureList(
        SwpState(bot->GetInstanceId()).felmystDemonicVapors, DEMONIC_VAPOR_CACHE_INTERVAL_MS, bot,
        FindFelmystDemonicVaporGuids);
}

Creature* GetLivingCreature(Player* bot, ObjectGuid const& guid)
{
    Creature* creature = ObjectAccessor::GetCreature(*bot, guid);
    return creature && creature->IsAlive() ? creature : nullptr;
}

Position GetGroundStackCenter(Player* bot, Unit& felmyst, FelmystGroundStack stack)
{
    constexpr float meleeStackDistance = 12.5f;
    constexpr float sideStackDistance = 24.0f;

    float angle = GetFelmystFrontAngle(bot, &felmyst);
    float distance = sideStackDistance;
    if (stack == FelmystGroundStack::Melee)
    {
        angle += M_PI;
        distance = meleeStackDistance;
    }
    else
        angle += stack == FelmystGroundStack::Left ? M_PI_2 : -M_PI_2;

    return Position(
        felmyst.GetPositionX() + distance * std::cos(angle),
        felmyst.GetPositionY() + distance * std::sin(angle), felmyst.GetPositionZ());
}

FogLocation GetFogLocationFromLanePointIndex(uint8 laneIndex, bool useLeftPoint)
{
    switch (laneIndex)
    {
        case 0:
            return useLeftPoint ? FogLocation::LeftTop : FogLocation::RightTop;
        case 1:
            return useLeftPoint ? FogLocation::LeftMiddle : FogLocation::RightMiddle;
        case 2:
            return useLeftPoint ? FogLocation::LeftBottom : FogLocation::RightBottom;
        default:
            return FogLocation::None;
    }
}

FogLane GetFogLaneFromLocation(FogLocation location)
{
    switch (location)
    {
        case FogLocation::LeftTop:
        case FogLocation::RightTop:
            return FogLane::Top;
        case FogLocation::LeftMiddle:
        case FogLocation::RightMiddle:
            return FogLane::Middle;
        case FogLocation::LeftBottom:
        case FogLocation::RightBottom:
            return FogLane::Bottom;
        default:
            return FogLane::None;
    }
}

bool IsFogSideLocation(FogLocation location)
{
    return location == FogLocation::LeftSide || location == FogLocation::RightSide;
}

// The unit normal of a lane's threshold line, pointing to its safe side.
bool TryGetFogThresholdNormal(FogLane lane, float& normalX, float& normalY)
{
    if (lane == FogLane::None)
        return false;

    FogSafeThreshold const& threshold = FOG_SAFE_THRESHOLDS[static_cast<uint8>(lane)];
    float const alongX = threshold.b.GetPositionX() - threshold.a.GetPositionX();
    float const alongY = threshold.b.GetPositionY() - threshold.a.GetPositionY();
    float const length = std::hypot(alongX, alongY);
    normalX = (threshold.safeSideIsNorth ? -alongY : alongY) / length;
    normalY = (threshold.safeSideIsNorth ? alongX : -alongX) / length;
    return true;
}

// How far a position is past a lane's threshold line, extended past its ends; negative on the
// danger side.
float GetDistancePastFogThreshold(float positionX, float positionY, FogLane lane)
{
    float normalX = 0.0f;
    float normalY = 0.0f;
    if (!TryGetFogThresholdNormal(lane, normalX, normalY))
        return std::numeric_limits<float>::lowest();

    Position const& a = FOG_SAFE_THRESHOLDS[static_cast<uint8>(lane)].a;
    return (positionX - a.GetPositionX()) * normalX + (positionY - a.GetPositionY()) * normalY;
}

FogLocation GetFogLocationFromPosition(Position const& position)
{
    float bestDistance = FELMYST_LOCATION_MATCH_DISTANCE;
    FogLocation bestLocation = FogLocation::None;

    auto const consider = [&](Position const& point, FogLocation location)
    {
        float const distance = point.GetExactDist2d(position);
        if (distance <= bestDistance)
        {
            bestDistance = distance;
            bestLocation = location;
        }
    };

    consider(FOG_LEFT_SIDE, FogLocation::LeftSide);
    consider(FOG_RIGHT_SIDE, FogLocation::RightSide);
    for (uint8 laneIndex = 0; laneIndex < FOG_LEFT_LANES.size(); ++laneIndex)
    {
        consider(FOG_LEFT_LANES[laneIndex], GetFogLocationFromLanePointIndex(laneIndex, true));
        consider(FOG_RIGHT_LANES[laneIndex], GetFogLocationFromLanePointIndex(laneIndex, false));
    }

    return bestLocation;
}

bool TryGetFlightDestination(Unit* felmyst, Position& destination)
{
    if (!felmyst)
        return false;

    float destinationX = 0.0f;
    float destinationY = 0.0f;
    float destinationZ = 0.0f;

    if (!felmyst->GetMotionMaster()->GetDestination(destinationX, destinationY, destinationZ))
        return false;

    destination = Position{ destinationX, destinationY, destinationZ };
    return true;
}

bool IsSweeping(Unit* felmyst)
{
    return felmyst->HasAura(Id(SwpSpells::SPELL_FELMYST_SPEED_BURST));
}

FogLocation GetDestinationFogLocation(Unit* felmyst)
{
    Position destination;
    if (!TryGetFlightDestination(felmyst, destination))
        return FogLocation::None;

    return GetFogLocationFromPosition(destination);
}

bool IsNearFelmystCrate(float positionX, float positionY)
{
    return FELMYST_CRATE_POSITION.GetExactDist2d(positionX, positionY) < FELMYST_CRATE_CLEARANCE;
}

bool IsNearDemonicVaporHazard(
    float positionX, float positionY, std::vector<Creature*> const& hazards, float clearance)
{
    for (Creature* hazard : hazards)
    {
        if (hazard->GetExactDist2d(positionX, positionY) < clearance)
            return true;
    }

    return false;
}

Position ClosestPointOnSegment(Position const& p, Position const& segA, Position const& segB)
{
    float const abX = segB.GetPositionX() - segA.GetPositionX();
    float const abY = segB.GetPositionY() - segA.GetPositionY();
    float const lenSq = abX * abX + abY * abY;
    if (lenSq <= 0.0f)
        return segA;

    float const t = std::clamp(
        ((p.GetPositionX() - segA.GetPositionX()) * abX +
         (p.GetPositionY() - segA.GetPositionY()) * abY) / lenSq, 0.0f, 1.0f);

    return Position(
        segA.GetPositionX() + t * abX, segA.GetPositionY() + t * abY, segA.GetPositionZ());
}

// A pass is recognized by watching Felmyst's flight destination.
void AdvanceFelmystFogPassTracker(Unit* felmyst, FogPassState& tracker)
{
    if (IsFelmystLanding(felmyst))
    {
        tracker = FogPassState{};
        return;
    }

    const FogLocation currentLocation = GetFogLocationFromPosition(*felmyst);
    const FogLane currentLane = GetFogLaneFromLocation(currentLocation);

    const FogLocation destinationLocation = GetDestinationFogLocation(felmyst);
    const FogLane destinationLane = GetFogLaneFromLocation(destinationLocation);

    const FogLocation previousDestinationLocation = tracker.lastDestinationLocation;
    const FogLane previousDestinationLane = GetFogLaneFromLocation(previousDestinationLocation);

    if (IsSweeping(felmyst))
        tracker.armedSweepLane = destinationLane != FogLane::None ? destinationLane : currentLane;

    if (destinationLocation != FogLocation::None &&
        destinationLocation != previousDestinationLocation)
    {
        if (tracker.armedSweepLane != FogLane::None &&
            previousDestinationLane == tracker.armedSweepLane &&
            IsFogSideLocation(destinationLocation))
        {
            ++tracker.completedPassCount;
            tracker.lastCompletedLane = tracker.armedSweepLane;
            tracker.armedSweepLane = FogLane::None;

            constexpr uint32 thirdPassWindowMs = 10 * IN_MILLISECONDS;
            if (tracker.completedPassCount >= FOG_PASSES_PER_AIR_PHASE)
                tracker.thirdPassWindowExpireMs = getMSTime() + thirdPassWindowMs;
        }

        tracker.lastDestinationLocation = destinationLocation;
    }
}

void AdvanceFelmystFogTracker(Unit* felmyst, FelmystEncounterState& state)
{
    uint32 const now = getMSTime();
    constexpr uint32 fogWindupGraceMs = 7 * IN_MILLISECONDS;
    constexpr uint32 fogRecoveryGraceMs = 2500;

    FogOfCorruptionState& tracker = state.fogOfCorruption;

    const FogLocation currentLocation = GetFogLocationFromPosition(*felmyst);
    const FogLocation destinationLocation = GetDestinationFogLocation(felmyst);
    const FogLane currentLane = GetFogLaneFromLocation(currentLocation);
    const FogLane destinationLane = GetFogLaneFromLocation(destinationLocation);

    auto const readLane = [&](FogLane lane)
    {
        tracker.lane = lane;
        tracker.phase = FogPhase::Windup;
        tracker.expireMs = now + fogWindupGraceMs;
        state.laneReadThisPhase = true;
    };

    if (currentLane != FogLane::None)
    {
        readLane(currentLane);
        return;
    }

    if (IsSweeping(felmyst))
    {
        if (tracker.lane == FogLane::None)
            return;

        tracker.phase = FogPhase::Sweep;
        tracker.expireMs = now + fogRecoveryGraceMs;
        return;
    }

    // The lane is known as soon as Felmyst leaves the side point for its start. The departure
    // after the last pass is the landing.
    if (destinationLane != FogLane::None &&
        state.fogPass.completedPassCount < FOG_PASSES_PER_AIR_PHASE &&
        felmyst->GetExactDist2d(FOG_LEFT_SIDE) >= FELMYST_LANE_READ_DISTANCE &&
        felmyst->GetExactDist2d(FOG_RIGHT_SIDE) >= FELMYST_LANE_READ_DISTANCE)
    {
        readLane(destinationLane);
        return;
    }

    bool const atSide =
        IsFogSideLocation(currentLocation) || IsFogSideLocation(destinationLocation);
    if (tracker.phase != FogPhase::None && tracker.lane != FogLane::None && tracker.expireMs > now)
    {
        if (tracker.phase != FogPhase::Windup || atSide)
            tracker.phase = FogPhase::Recovery;

        return;
    }

    tracker = FogOfCorruptionState{};
}

void ClearFelmystAirPhaseState(FelmystEncounterState& state)
{
    state.takeoffMs = 0;
    state.airPhaseEnd = FelmystAirEnd::None;
    state.demonicVaporCount = 0;
    state.firstDemonicVaporTargetGuid = ObjectGuid::Empty;
    state.laneReadThisPhase = false;
    state.fogOfCorruption = FogOfCorruptionState{};
    state.fogPass = FogPassState{};
}

bool IsPostThirdPassWindowOpen(FogPassState const& tracker)
{
    return tracker.completedPassCount >= FOG_PASSES_PER_AIR_PHASE &&
        tracker.lastCompletedLane != FogLane::None &&
        tracker.thirdPassWindowExpireMs > getMSTime();
}

FelmystEncounterState const* GetFelmystAirborneState(Unit* felmyst)
{
    if (!felmyst || !felmyst->IsFlying())
        return nullptr;

    return FindFelmystState(felmyst->GetInstanceId());
}

} // end anonymous namespace

// Demonic Vapor heads and their trails.
GuidVector FindFelmystDemonicVaporGuids(Player* bot)
{
    return FindCreatureGuidsAround(
        bot, FELMYST_ROOM_CENTER, DEMONIC_VAPOR_SEARCH_RADIUS,
        { Id(SwpNpcs::NPC_DEMONIC_VAPOR), Id(SwpNpcs::NPC_DEMONIC_VAPOR_TRAIL) });
}

// Other players' heads, then every trail.
std::vector<Creature*> GetDemonicVaporHazards(Player* bot)
{
    GuidVector const& guids = GetDemonicVapors(bot);

    std::vector<Creature*> hazards;
    hazards.reserve(guids.size());

    for (ObjectGuid const& guid : guids)
    {
        if (guid.GetEntry() == Id(SwpNpcs::NPC_DEMONIC_VAPOR))
        {
            Creature* head = GetLivingCreature(bot, guid);
            if (head && head->GetSummonerGUID() != bot->GetGUID())
                hazards.push_back(head);
        }
        else if (guid.GetEntry() == Id(SwpNpcs::NPC_DEMONIC_VAPOR_TRAIL))
        {
            if (Creature* trail = GetLivingCreature(bot, guid))
                hazards.push_back(trail);
        }
    }

    return hazards;
}

// Any living head the bot summoned, which is the head chasing it.
Creature* GetFelmystOwnDemonicVapor(Player* bot)
{
    for (ObjectGuid const& guid : GetDemonicVapors(bot))
    {
        if (guid.GetEntry() != Id(SwpNpcs::NPC_DEMONIC_VAPOR))
            continue;

        Creature* head = GetLivingCreature(bot, guid);
        if (head && head->GetSummonerGUID() == bot->GetGUID())
            return head;
    }

    return nullptr;
}

bool IsNearFelmystDemonicVaporHazard(Player* bot)
{
    return IsNearDemonicVaporHazard(
        bot->GetPositionX(), bot->GetPositionY(), GetDemonicVaporHazards(bot),
        DEMONIC_VAPOR_CLEARANCE);
}

// Called by the summon hook for every vapor, before the head appears.
void RecordFelmystDemonicVaporSummon(Player* target)
{
    if (!target)
        return;

    FelmystEncounterState& state = FelmystState(target->GetInstanceId());
    ++state.demonicVaporCount;
    if (state.demonicVaporCount == 1)
        state.firstDemonicVaporTargetGuid = target->GetGUID();
}

// Nearest to her, so that whichever tank has her keeps her at the same position.
Position const& GetFelmystActiveTankGroundPosition(Unit* felmyst)
{
    Position const* bestPosition = &FELMYST_TANK_POSITIONS[0];
    float bestDistance = std::numeric_limits<float>::max();

    for (Position const& position : FELMYST_TANK_POSITIONS)
    {
        float const distance = felmyst->GetExactDist2d(position);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestPosition = &position;
        }
    }

    return *bestPosition;
}

Position GetFelmystGroundStackPosition(Player* bot, Unit& felmyst, FelmystGroundStack stack)
{
    Position const center = GetGroundStackCenter(bot, felmyst, stack);
    float destinationZ = bot->GetMapWaterOrGroundLevel(
        center.GetPositionX(), center.GetPositionY(), bot->GetPositionZ());

    if (destinationZ <= INVALID_HEIGHT)
        destinationZ = bot->GetPositionZ();

    // No raycast clamp from the bot: it froze bots behind a tree. The path step goes around.
    return Position(center.GetPositionX(), center.GetPositionY(), destinationZ);
}

FelmystGroundStack GetClosestFelmystGroundStack(Player* bot, Unit* felmyst, Player* reference)
{
    if (!felmyst || !reference)
        return FelmystGroundStack::None;

    FelmystGroundStack bestStack = FelmystGroundStack::None;
    float bestDistance = std::numeric_limits<float>::max();
    for (FelmystGroundStack stack : {
             FelmystGroundStack::Melee, FelmystGroundStack::Left, FelmystGroundStack::Right })
    {
        float const stackDistance =
            reference->GetExactDist2d(GetGroundStackCenter(bot, *felmyst, stack));
        if (stackDistance < bestDistance)
        {
            bestDistance = stackDistance;
            bestStack = stack;
        }
    }

    return bestStack;
}

float GetFelmystFrontAngle(Player* bot, Unit* felmyst)
{
    Position const* front = &GetFelmystActiveTankGroundPosition(felmyst);
    Player* mainTank = GetGroupMainTank(bot);
    if (mainTank && mainTank->IsAlive() && felmyst->IsInMap(mainTank))
        front = mainTank;
    else if (Unit* victim = felmyst->GetVictim())
        front = victim;

    return felmyst->GetAbsoluteAngle(front);
}

bool TryGetFelmystRangedPosition(Player* bot, Unit* felmyst, Position& position)
{
    if (!felmyst || bot->GetMapId() != SWP_MAP_ID || !PlayerbotAI::IsRanged(bot))
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    bool const botIsHealer = PlayerbotAI::IsHeal(bot);
    ObjectGuid const botGuid = bot->GetGUID();
    uint32 stackIndex = 0;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !bot->IsInMap(member) || !GET_PLAYERBOT_AI(member) ||
            !PlayerbotAI::IsRanged(member))
        {
            continue;
        }

        if (PlayerbotAI::IsHeal(member) == botIsHealer && member->GetGUID() < botGuid)
            ++stackIndex;
    }

    // Healers spread across all three stacks; ranged DPS alternates between the two sides
    FelmystGroundStack const stack = botIsHealer ?
        static_cast<FelmystGroundStack>(stackIndex % 3) :
        (stackIndex % 2 == 0 ? FelmystGroundStack::Left : FelmystGroundStack::Right);

    position = GetFelmystGroundStackPosition(bot, *felmyst, stack);
    return true;
}

bool ShouldPositionInFelmystGroundStack(Player* bot, Unit* felmyst)
{
    // Felmyst casts one Encapsulate per ground phase. After it, running back to a position wastes
    // time, so they are no longer tethered after Encapsulate.
    if (!felmyst || felmyst->IsFlying() || DidEncapsulateOccurThisGroundPhase(bot))
        return false;

    // Felmyst's victim needs to stay put so she does not move, and the main tank has no stack
    // position because it should either be the victim or trying to get aggro.
    if (felmyst->GetVictim() == bot || PlayerbotAI::IsMainTank(bot))
        return false;

    // On initial landing, let a tank get aggro before assuming positions.
    if (felmyst->GetHealthPct() > BOSS_ENGAGED_HEALTH_PCT)
    {
        Unit* victim = felmyst->GetVictim();
        Player* victimPlayer = victim ? victim->ToPlayer() : nullptr;
        if (!victimPlayer || !PlayerbotAI::IsTank(victimPlayer))
            return false;
    }

    return !GetFelmystEncapsulateTarget(bot);
}

bool IsFelmystLanding(Unit* felmyst)
{
    Position destination;
    if (!TryGetFlightDestination(felmyst, destination))
        return false;

    float const rightDistance = destination.GetExactDist2d(FELMYST_RIGHT_LANDING_POSITION);
    float const leftDistance = destination.GetExactDist2d(FELMYST_LEFT_LANDING_POSITION);
    return rightDistance <= FELMYST_LOCATION_MATCH_DISTANCE ||
        leftDistance <= FELMYST_LOCATION_MATCH_DISTANCE;
}

// The only function that writes Felmyst's air-phase state, apart from the summon hook's count.
void AdvanceFelmystEncounterState(Unit* felmyst)
{
    if (!felmyst)
        return;

    FelmystEncounterState& state = FelmystState(felmyst->GetInstanceId());
    bool const flying = felmyst->IsFlying();

    // Seen in the air before she was ever seen on the ground is the pull, which starts nothing.
    if (state.lastSeenFlightState == FelmystFlightState::Flying && !flying)
    {
        state.touchdownMs = getMSTime();
        ClearFelmystAirPhaseState(state);
    }
    else if (state.lastSeenFlightState == FelmystFlightState::Grounded && flying)
    {
        state.airPhaseEnd = GetNearestFelmystAirEnd(felmyst);
        state.touchdownMs = 0;
        state.takeoffMs = getMSTime();
        state.encapsulateOccurredThisGroundPhase = false;
    }

    state.lastSeenFlightState = flying ? FelmystFlightState::Flying : FelmystFlightState::Grounded;

    if (!flying)
        return;

    AdvanceFelmystFogPassTracker(felmyst, state.fogPass);
    AdvanceFelmystFogTracker(felmyst, state);
}

// The end whose G0 is nearer Felmyst.
FelmystAirEnd GetNearestFelmystAirEnd(Unit* felmyst)
{
    if (!felmyst)
        return FelmystAirEnd::None;

    return felmyst->GetExactDist2d(FELMYST_WEST_GROUP_POSITIONS[0]) <
        felmyst->GetExactDist2d(FELMYST_EAST_GROUP_POSITIONS[0]) ?
        FelmystAirEnd::West : FelmystAirEnd::East;
}

Position const& GetFelmystGroupPosition(FelmystAirEnd end, uint8 demonicVaporCount)
{
    auto const& positions = end == FelmystAirEnd::West ?
        FELMYST_WEST_GROUP_POSITIONS : FELMYST_EAST_GROUP_POSITIONS;

    return positions[std::min<size_t>(demonicVaporCount, positions.size() - 1)];
}

std::vector<Position> const& GetFelmystDemonicVaporRoute(FelmystAirEnd end, uint8 demonicVaporCount)
{
    bool const second = demonicVaporCount >= 2;
    if (end == FelmystAirEnd::West)
        return second ? FELMYST_WEST_SECOND_VAPOR_ROUTE : FELMYST_WEST_FIRST_VAPOR_ROUTE;

    return second ? FELMYST_EAST_SECOND_VAPOR_ROUTE : FELMYST_EAST_FIRST_VAPOR_ROUTE;
}

// In the air, the group position for this air phase's end and vapor count; on the ground (the
// early move), G0 of the end nearer Felmyst.
bool TryGetFelmystAirGroupPosition(Unit* felmyst, Position& position)
{
    if (!felmyst)
        return false;

    if (!felmyst->IsFlying())
    {
        position = GetFelmystGroupPosition(GetNearestFelmystAirEnd(felmyst), 0);
        return true;
    }

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    if (!state || state->airPhaseEnd == FelmystAirEnd::None)
        return false;

    position = GetFelmystGroupPosition(state->airPhaseEnd, state->demonicVaporCount);
    return true;
}

// From takeoff to the first lane read, for every bot not chased by a head.
bool IsFelmystAirGroupMoveActive(Player* bot, Unit* felmyst)
{
    if (!felmyst)
        return false;

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    return state && state->airPhaseEnd != FelmystAirEnd::None && !state->laneReadThisPhase &&
        !GetFelmystOwnDemonicVapor(bot);
}

// Takeoff is no further away than the time the bot needs to cover its distance to G0 beyond
// FELMYST_EARLY_MOVE_FREE_DISTANCE.
bool IsFelmystEarlyMoveDue(Player* bot, Unit* felmyst)
{
    if (!felmyst || felmyst->IsFlying())
        return false;

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    if (!state || !state->touchdownMs)
        return false;

    Position const& groupPosition = GetFelmystGroupPosition(GetNearestFelmystAirEnd(felmyst), 0);
    float const excessDistance =
        bot->GetExactDist2d(groupPosition) - FELMYST_EARLY_MOVE_FREE_DISTANCE;

    if (excessDistance <= 0.0f)
        return false;

    uint32 const leadMs =
        static_cast<uint32>(excessDistance / FELMYST_EARLY_MOVE_SPEED * IN_MILLISECONDS);

    return GetMSTimeDiffToNow(state->touchdownMs) + leadMs >= FELMYST_TAKEOFF_AFTER_TOUCHDOWN_MS;
}

// One step toward the destination, or at 30, 60, or 90° to either side of it. A landing point too
// close to a hazard or inside refusedLane is refused but may be crossed (PatchesOnly when that is
// all that refuses the direct step); one blocked or too close to the crate never is.
FelmystAirStep TryGetFelmystAirStep(
    Player* bot, Position const& destination, std::vector<Creature*> const& hazards,
    float hazardClearance, FogLane refusedLane, float& stepX, float& stepY)
{
    float const botX = bot->GetPositionX();
    float const botY = bot->GetPositionY();
    float const stepDistance = std::min(PATH_STEP_DISTANCE, bot->GetExactDist2d(destination));
    float const directAngle = bot->GetAbsoluteAngle(&destination);

    auto const isRefused = [&](float x, float y)
    {
        if (refusedLane != FogLane::None && !IsFelmystClearOfFogLane(x, y, refusedLane))
            return true;

        return IsNearDemonicVaporHazard(x, y, hazards, hazardClearance);
    };

    auto const canStep = [&](float x, float y)
    {
        float stepZ = 0.0f;
        return CanTakeStepTowards(bot, x, y, stepDistance, stepX, stepY, stepZ) &&
            !IsNearFelmystCrate(stepX, stepY);
    };

    constexpr float headingStep = static_cast<float>(M_PI) / 6.0f;
    constexpr std::array headingOffsets = { 0, 1, -1, 2, -2, 3, -3 };
    bool directStepRefused = false;

    for (int const offset : headingOffsets)
    {
        float const angle = directAngle + offset * headingStep;
        float const x = botX + std::cos(angle) * stepDistance;
        float const y = botY + std::sin(angle) * stepDistance;

        if (IsNearFelmystCrate(x, y))
            continue;

        if (isRefused(x, y))
        {
            directStepRefused |= offset == 0;
            continue;
        }

        if (canStep(x, y) && !isRefused(stepX, stepY))
            return FelmystAirStep::Step;
    }

    if (directStepRefused &&
        canStep(botX + std::cos(directAngle) * stepDistance,
            botY + std::sin(directAngle) * stepDistance))
    {
        return FelmystAirStep::PatchesOnly;
    }

    return FelmystAirStep::Blocked;
}

// The nearest point clear of every patch, other player's head, and the crate, in eight directions
// out to FELMYST_SIDESTEP_SEARCH_RADIUS, that the bot can reach in a straight line.
bool TryGetFelmystSidestepPosition(
    Player* bot, std::vector<Creature*> const& hazards, Position& destination)
{
    constexpr uint8 directionCount = 8;
    constexpr float directionStep = 2.0f * static_cast<float>(M_PI) / directionCount;
    constexpr float ringStep = 1.0f;
    constexpr uint8 ringCount = static_cast<uint8>(FELMYST_SIDESTEP_SEARCH_RADIUS / ringStep);

    auto const isClear = [&hazards](float x, float y)
    {
        return !IsNearFelmystCrate(x, y) &&
            !IsNearDemonicVaporHazard(x, y, hazards, DEMONIC_VAPOR_CLEARANCE);
    };

    float const botX = bot->GetPositionX();
    float const botY = bot->GetPositionY();

    for (uint8 ring = 1; ring <= ringCount; ++ring)
    {
        float const distance = ring * ringStep;
        for (uint8 direction = 0; direction < directionCount; ++direction)
        {
            float const angle = direction * directionStep;
            float const x = botX + std::cos(angle) * distance;
            float const y = botY + std::sin(angle) * distance;
            if (!isClear(x, y))
                continue;

            float stepX = 0.0f;
            float stepY = 0.0f;
            float stepZ = 0.0f;
            if (!CanTakeStepTowards(bot, x, y, distance, stepX, stepY, stepZ) ||
                !isClear(stepX, stepY))
            {
                continue;
            }

            destination = Position(stepX, stepY, bot->GetPositionZ());
            return true;
        }
    }

    return false;
}

bool IsFelmystClearOfFogLane(float positionX, float positionY, FogLane lane)
{
    return GetDistancePastFogThreshold(positionX, positionY, lane) >= FOG_CLEAR_PAST_THRESHOLD;
}

// The nearest point FOG_STOP_PAST_THRESHOLD past the lane's threshold line, extended past its ends.
Position GetFelmystFogStopPosition(Player* bot, FogLane lane)
{
    float normalX = 0.0f;
    float normalY = 0.0f;
    if (!TryGetFogThresholdNormal(lane, normalX, normalY))
        return bot->GetPosition();

    float const shortfall = FOG_STOP_PAST_THRESHOLD -
        GetDistancePastFogThreshold(bot->GetPositionX(), bot->GetPositionY(), lane);

    return Position(
        bot->GetPositionX() + normalX * shortfall, bot->GetPositionY() + normalY * shortfall,
        bot->GetPositionZ());
}

FogLane GetFelmystPostThirdPassLane(Unit* felmyst)
{
    FelmystEncounterState const* state = GetFelmystAirborneState(felmyst);
    return state && IsPostThirdPassWindowOpen(state->fogPass) ?
        state->fogPass.lastCompletedLane : FogLane::None;
}

// The lane of an active fog the player is not yet clear of, or None.
FogLane GetFelmystFogLaneForBot(Player* player, Unit* felmyst)
{
    FelmystEncounterState const* state = GetFelmystAirborneState(felmyst);
    if (!state)
        return FogLane::None;

    FogOfCorruptionState const& fog = state->fogOfCorruption;
    if (fog.phase == FogPhase::None || fog.phase == FogPhase::Recovery ||
        fog.lane == FogLane::None || fog.expireMs <= getMSTime() ||
        IsFelmystClearOfFogLane(player->GetPositionX(), player->GetPositionY(), fog.lane))
    {
        return FogLane::None;
    }

    return fog.lane;
}

bool IsFelmystFogMovementSuppressed(Unit* felmyst)
{
    FelmystEncounterState const* state = GetFelmystAirborneState(felmyst);
    if (!state)
        return false;

    return state->fogOfCorruption.phase != FogPhase::None ||
        IsPostThirdPassWindowOpen(state->fogPass);
}

bool IsFelmystAirPhaseTargetSuppressed(Unit* felmyst)
{
    if (!felmyst || !felmyst->IsFlying())
        return false;

    // HP threshold to preserve melee targeting during the initial airborne pull
    if (felmyst->GetHealthPct() > BOSS_ENGAGED_HEALTH_PCT)
        return false;

    return !IsFelmystLanding(felmyst);
}

// From takeoff until she leaves for the side point; never at the pull, which records no takeoff.
bool IsFelmystOverTakeoffPoint(Unit* felmyst)
{
    if (!felmyst || !felmyst->IsFlying())
        return false;

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    return state && state->takeoffMs &&
        GetMSTimeDiffToNow(state->takeoffMs) < FELMYST_TAKEOFF_HOVER_END_MS;
}

// In the air she can't drop below 1 HP, so damage beyond that is wasted until she lands.
bool IsFelmystTakeoffFocusActive(Unit* felmyst)
{
    return felmyst && felmyst->GetHealth() > 1 && IsFelmystOverTakeoffPoint(felmyst);
}

bool IsFelmystDpsCooldownWindowOpen(Player* bot, Unit* felmyst)
{
    if (!felmyst || felmyst->IsFlying())
        return false;

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    if (!state || !state->touchdownMs)
        return false;

    uint32 const sinceTouchdownMs = GetMSTimeDiffToNow(state->touchdownMs);
    if (sinceTouchdownMs < FELMYST_DPS_COOLDOWN_START_MS)
        return false;

    return !PlayerbotAI::IsMelee(bot) || sinceTouchdownMs < FELMYST_MELEE_DPS_COOLDOWN_END_MS;
}

bool TryGetFelmystLandingApproachDestination(
    Player* bot, FogLane lastCompletedLane, Unit* felmyst, Position& destination)
{
    float normalX = 0.0f;
    float normalY = 0.0f;
    if (!felmyst || !TryGetFogThresholdNormal(lastCompletedLane, normalX, normalY))
        return false;

    FogSafeThreshold const& threshold = FOG_SAFE_THRESHOLDS[static_cast<uint8>(lastCompletedLane)];
    float const length = threshold.a.GetExactDist2d(threshold.b);
    float const alongX = (threshold.b.GetPositionX() - threshold.a.GetPositionX()) / length;
    float const alongY = (threshold.b.GetPositionY() - threshold.a.GetPositionY()) / length;
    Position const projection = ClosestPointOnSegment(*felmyst, threshold.a, threshold.b);
    float const projectionAlong = threshold.a.GetExactDist2d(projection);
    std::vector<Creature*> const hazards = GetDemonicVaporHazards(bot);

    constexpr float minThresholdClearance = 3.0f;
    constexpr float maxClearance = 30.0f;
    constexpr float clearanceStep = 3.0f;
    constexpr float maxLateralOffset = 20.0f;
    constexpr float lateralStep = 5.0f;
    constexpr uint32 clearanceStepCount =
        static_cast<uint32>((maxClearance - minThresholdClearance) / clearanceStep);
    constexpr uint32 lateralStepCount =
        static_cast<uint32>(2.0f * maxLateralOffset / lateralStep);

    float bestDistance = std::numeric_limits<float>::max();
    float bestX = 0.0f;
    float bestY = 0.0f;

    for (uint32 clearanceIndex = 0; clearanceIndex <= clearanceStepCount; ++clearanceIndex)
    {
        float const clearance =
            minThresholdClearance + static_cast<float>(clearanceIndex) * clearanceStep;

        for (uint32 lateralIndex = 0; lateralIndex <= lateralStepCount; ++lateralIndex)
        {
            float const lateral =
                -maxLateralOffset + static_cast<float>(lateralIndex) * lateralStep;

            float const along = projectionAlong + lateral;
            if (along < 0.0f || along > length)
                continue;

            float const x = projection.GetPositionX() + normalX * clearance + alongX * lateral;
            float const y = projection.GetPositionY() + normalY * clearance + alongY * lateral;
            float const distance = felmyst->GetExactDist2d(x, y);
            if (distance >= bestDistance ||
                IsNearDemonicVaporHazard(x, y, hazards, FOG_DESTINATION_VAPOR_CLEARANCE))
            {
                continue;
            }

            bestDistance = distance;
            bestX = x;
            bestY = y;
        }
    }

    if (bestDistance == std::numeric_limits<float>::max())
        return false;

    // No raycast clamp from the bot: it held bots at obstacles. The air step goes around.
    float z = bot->GetMapWaterOrGroundLevel(bestX, bestY, bot->GetPositionZ());
    if (z <= INVALID_HEIGHT)
        z = bot->GetPositionZ();

    destination = Position(bestX, bestY, z);
    return true;
}

// From the pull or the landing approach to FELMYST_GROUNDED_DPS_WAIT_MS after touchdown, whatever
// the bot's role.
bool IsFelmystLandingHoldWindowActive(Player* bot)
{
    Unit* felmyst = GetSwpBoss(bot, SwpBosses::DATA_FELMYST);
    if (!felmyst)
        return false;

    FelmystEncounterState const* state = FindFelmystState(felmyst->GetInstanceId());
    return state && state->landingDpsWaitStartMs;
}

// The landing hold window, for everyone but the main tank.
bool IsFelmystLandingDpsHoldActive(PlayerbotAI* botAI)
{
    Player* bot = botAI->GetBot();
    return !PlayerbotAI::IsMainTank(bot) && IsFelmystLandingHoldWindowActive(bot);
}

// While Felmyst is flying and through the landing hold window, whatever the bot's role.
// TEST: pets are held in the air, so they stop starting chases after Felmyst that fail partway.
// Held pets don't fight the Unyielding Dead either.
bool IsFelmystPetHoldActive(Player* bot)
{
    Unit* felmyst = GetSwpBoss(bot, SwpBosses::DATA_FELMYST);
    if (!felmyst)
        return false;

    if (IsFelmystLandingHoldWindowActive(bot))
        return true;

    if (!felmyst->IsFlying())
        return false;

    // Imps and water elementals cast at her without a path, so they stay on her with their owners.
    Pet* pet = bot->GetPet();
    bool const isRangedPet = pet &&
        (pet->GetEntry() == Id(SwpNpcs::NPC_IMP) ||
         pet->GetEntry() == Id(SwpNpcs::NPC_WATER_ELEMENTAL) ||
         pet->GetEntry() == Id(SwpNpcs::NPC_WATER_ELEMENTAL_PERM));

    return !isRangedPet || !IsFelmystTakeoffFocusActive(felmyst);
}

void RecordFelmystIncomingEncapsulateTarget(Player* target, uint32 durationMs)
{
    if (!target)
        return;

    uint32 const now = getMSTime();
    IncomingEncapsulateState& state = FelmystState(target->GetInstanceId()).incomingEncapsulate;

    if (state.targetGuid != target->GetGUID())
        state.delayMs = now + ENCAPSULATE_DELAY_MS;

    state.targetGuid = target->GetGUID();
    state.expireMs = now + durationMs;
    state.auraObserved = false;
}

Player* GetFelmystEncapsulateTarget(Player* bot)
{
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    uint32 const now = getMSTime();
    if (FelmystEncounterState* felmystState = FindFelmystState(bot->GetInstanceId()))
    {
        auto& incomingState = felmystState->incomingEncapsulate;
        Player* incomingTarget = ObjectAccessor::GetPlayer(*bot, incomingState.targetGuid);
        if (incomingTarget && !bot->IsInSameRaidWith(incomingTarget))
            incomingTarget = nullptr;

        if (incomingTarget && incomingTarget->HasAura(Id(SwpSpells::SPELL_ENCAPSULATE)))
        {
            incomingState.auraObserved = true;
            felmystState->encapsulateOccurredThisGroundPhase = true;
            return incomingTarget;
        }

        if (!incomingTarget || incomingState.auraObserved || incomingState.expireMs <= now)
            felmystState->incomingEncapsulate = IncomingEncapsulateState{};
        else
            return incomingState.delayMs <= now ? incomingTarget : nullptr;
    }

    Player* closestTarget = nullptr;
    float closestDistance = std::numeric_limits<float>::max();

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->IsAlive() || !member->HasAura(Id(SwpSpells::SPELL_ENCAPSULATE)))
            continue;

        float const distance = bot->GetExactDist(member);
        if (distance < closestDistance)
        {
            closestTarget = member;
            closestDistance = distance;
        }
    }

    if (closestTarget)
        FelmystState(bot->GetInstanceId()).encapsulateOccurredThisGroundPhase = true;

    return closestTarget;
}

bool ShouldMoveAwayFromFelmystEncapsulateTarget(
    Player* bot, Unit* felmyst, Player* encapsulateTarget)
{
    if (!felmyst || !encapsulateTarget || encapsulateTarget == bot || felmyst->GetVictim() == bot)
        return false;

    return bot->GetExactDist2d(encapsulateTarget) < ENCAPSULATE_CLEARANCE;
}

bool DidEncapsulateOccurThisGroundPhase(Player* bot)
{
    FelmystEncounterState const* state = FindFelmystState(bot->GetInstanceId());
    return state && state->encapsulateOccurredThisGroundPhase;
}

Player* GetFelmystGasNovaDispelTarget(Player* bot)
{
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    Player* closestTarget = nullptr;
    float closestDistance = std::numeric_limits<float>::max();

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->HasAura(Id(SwpSpells::SPELL_GAS_NOVA)))
            continue;

        float const distance = bot->GetExactDist(member);
        if (distance < closestDistance)
        {
            closestTarget = member;
            closestDistance = distance;
        }
    }

    return closestTarget;
}

// CanCastSpell() skips the mana check and refuses a cast-time spell while the bot moves, so it
// can't gate a move toward the cast.
bool IsFelmystMassDispelReady(Player* bot)
{
    uint32 const spellId = Id(SwpSpells::SPELL_MASS_DISPEL);
    SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(spellId);
    return spellInfo && bot->HasSpell(spellId) && !bot->HasSpellCooldown(spellId) &&
        !bot->HasUnitFlag(UNIT_FLAG_SILENCED) &&
        static_cast<int32>(bot->GetPower(POWER_MANA)) >=
            spellInfo->CalcPowerCost(bot, spellInfo->GetSchoolMask());
}

Player* GetFelmystCharmedTarget(PlayerbotAI* botAI, Unit* felmyst)
{
    if (!felmyst)
        return nullptr;

    Player* bot = botAI->GetBot();
    Group* group = bot->GetGroup();
    if (!group)
        return nullptr;

    bool const isMelee = PlayerbotAI::IsMelee(bot);
    bool const isRanged = PlayerbotAI::IsRanged(bot);
    float const standardSpellRange = isRanged ? GetStandardSpellRange(botAI) : 0.0f;
    Player* lowestHpTarget = nullptr;
    uint32 lowestHp = std::numeric_limits<uint32>::max();

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || member == bot || !member->IsAlive() || !bot->IsInMap(member))
            continue;

        if (!member->HasAura(Id(SwpSpells::SPELL_FOG_OF_CORRUPTION_CHARM)))
            continue;

        if (isMelee && !felmyst->IsFlying() && !bot->IsWithinMeleeRange(member))
            continue;

        if (isRanged && !IsWithinStandardSpellRange(bot, member, standardSpellRange))
            continue;

        if (member->GetHealth() < lowestHp)
        {
            lowestHp = member->GetHealth();
            lowestHpTarget = member;
        }
    }

    return lowestHpTarget;
}

// Shared encounter state

FelmystEncounterState& FelmystState(uint32 instanceId)
{
    std::optional<FelmystEncounterState>& state = SwpState(instanceId).felmyst;
    if (!state)
        state.emplace();

    return *state;
}

FelmystEncounterState* FindFelmystState(uint32 instanceId)
{
    SwpInstanceState* state = FindSwpState(instanceId);
    return state && state->felmyst ? &*state->felmyst : nullptr;
}

}
