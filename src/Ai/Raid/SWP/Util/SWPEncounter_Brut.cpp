/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SWPEncounter_Brut.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"
#include "SWPInstanceState.h"
#include "SWPShared.h"
#include <algorithm>
#include <optional>
#include <vector>

using namespace EncounterHelpers;

namespace SwpHelpers
{

// Brutallus's combat reach is 18 yd.

namespace
{

bool TryGetBurnPadIndex(
    BrutallusEncounterState& state, Player* bot, uint8 rangedIndex, uint8& padIndex)
{
    auto& assignments = state.rangedBurnPadAssignments;
    std::erase_if(assignments,
        [&state, bot](auto const& assignment)
        {
            return assignment.first != bot->GetGUID() &&
                GetBrutallusBurnState(state, assignment.first) == BrutallusRangedBurnState::None;
        });

    auto const existingItr = assignments.find(bot->GetGUID());
    if (existingItr != assignments.end() &&
        existingItr->second < BRUTALLUS_TOTAL_BURN_PADS)
    {
        padIndex = existingItr->second;
        return true;
    }

    std::array<bool, BRUTALLUS_TOTAL_BURN_PADS> usedPads = {};
    for (auto const& assignment : assignments)
    {
        if (assignment.second < BRUTALLUS_TOTAL_BURN_PADS)
            usedPads[assignment.second] = true;
    }

    // The main tank's group fills the pads from the main tank's side, the assist tank's group
    // from the other end.
    bool const isMainTankGroup = rangedIndex % 2 == 0;
    for (uint8 i = 0; i < BRUTALLUS_TOTAL_BURN_PADS; ++i)
    {
        uint8 const pad =
            isMainTankGroup ? i : static_cast<uint8>(BRUTALLUS_TOTAL_BURN_PADS - 1 - i);
        if (usedPads[pad])
            continue;

        assignments[bot->GetGUID()] = pad;
        padIndex = pad;
        return true;
    }

    return false;
}

bool ShouldRebuildAssignments(uint32& lastRebuildMs)
{
    uint32 const now = getMSTime();
    if (lastRebuildMs &&
        getMSTimeDiff(lastRebuildMs, now) < BRUTALLUS_ASSIGNMENT_REBUILD_INTERVAL_MS)
    {
        return false;
    }

    lastRebuildMs = now;
    return true;
}

void AssignOpenSlots(
    std::unordered_map<ObjectGuid, uint8>& assignments,
    std::vector<ObjectGuid> const& eligibleGuids, std::vector<Player*> const& unassigned,
    uint8 slotCount)
{
    std::erase_if(assignments,
        [&eligibleGuids](auto const& assignment)
        {
            return std::find(eligibleGuids.begin(), eligibleGuids.end(), assignment.first) ==
                eligibleGuids.end();
        });

    std::vector<bool> usedSlots(slotCount);
    for (auto const& assignment : assignments)
    {
        if (assignment.second < slotCount)
            usedSlots[assignment.second] = true;
    }

    for (Player* member : unassigned)
    {
        uint8 slotIndex = 0;
        while (slotIndex < slotCount && usedSlots[slotIndex])
            ++slotIndex;

        if (slotIndex < slotCount)
            usedSlots[slotIndex] = true;
        else
            slotIndex = static_cast<uint8>(assignments.size() % slotCount);

        assignments[member->GetGUID()] = slotIndex;
    }
}

void EnsureRangedAssignments(Player* bot, Group* group, BrutallusEncounterState& state)
{
    if (!ShouldRebuildAssignments(state.rangedAssignmentRebuildMs))
        return;

    auto& assignments = state.rangedAssignments;

    std::vector<ObjectGuid> eligibleGuids;
    std::vector<Player*> unassigned;
    std::vector<Player*> rangedDamage;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !bot->IsInMap(member) || !GET_PLAYERBOT_AI(member) ||
            !PlayerbotAI::IsRanged(member))
        {
            continue;
        }

        eligibleGuids.push_back(member->GetGUID());

        if (assignments.find(member->GetGUID()) != assignments.end())
            continue;

        if (PlayerbotAI::IsHeal(member))
            unassigned.push_back(member);
        else
            rangedDamage.push_back(member);
    }

    // Healers take slots first.
    unassigned.insert(unassigned.end(), rangedDamage.begin(), rangedDamage.end());
    AssignOpenSlots(assignments, eligibleGuids, unassigned, BRUTALLUS_TOTAL_RANGED_POSITIONS);
}

void EnsureMeleeAssignments(Player* bot, Group* group, BrutallusEncounterState& state)
{
    if (!ShouldRebuildAssignments(state.meleeAssignmentRebuildMs))
        return;

    auto& assignments = state.meleeAssignments;

    std::vector<ObjectGuid> eligibleGuids;
    std::vector<Player*> unassigned;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !bot->IsInMap(member) || !GET_PLAYERBOT_AI(member))
            continue;

        if (!PlayerbotAI::IsMelee(member) || IsBrutallusTank(member))
            continue;

        eligibleGuids.push_back(member->GetGUID());

        if (assignments.find(member->GetGUID()) == assignments.end())
            unassigned.push_back(member);
    }

    AssignOpenSlots(assignments, eligibleGuids, unassigned, BRUTALLUS_TOTAL_MELEE_POSITIONS);
}

float GetTankAngle(Unit& brutallus, Player* tank, float fallbackAngle)
{
    if (!tank)
        return Position::NormalizeOrientation(fallbackAngle);

    return brutallus.GetAbsoluteAngle(tank);
}

// The signed difference between two world angles, from -pi to pi.
float GetAngleOffset(float angle, float reference)
{
    float offset = Position::NormalizeOrientation(angle - reference);
    if (offset > static_cast<float>(M_PI))
        offset -= 2.0f * static_cast<float>(M_PI);

    return offset;
}

// Where the main tank stands once Brutallus is on the anchor: on its own bearing from him if
// that is within tolerance of BRUTALLUS_MAIN_TANK_BEARING, otherwise on the nearer limit.
Position GetMainTankStandInPosition(Player* bot, Unit& brutallus)
{
    float const offset = std::clamp(
        GetAngleOffset(brutallus.GetAbsoluteAngle(bot), BRUTALLUS_MAIN_TANK_BEARING),
        -BRUTALLUS_MAIN_TANK_BEARING_TOLERANCE, BRUTALLUS_MAIN_TANK_BEARING_TOLERANCE);

    return GetBrutallusPositionAtAngle(
        bot, brutallus, BRUTALLUS_MAIN_TANK_BEARING + offset, BRUTALLUS_TANK_POSITION_RADIUS);
}

// If the straight line from the bot to the destination passes inside the crate's clearance,
// the destination becomes a point just outside it, on the side of the crate the line passes.
void RouteAroundCrate(Player* bot, Position& destination)
{
    Position const& crate = BRUTALLUS_CRATE_POSITION;
    if (crate.GetExactDist2d(destination) < BRUTALLUS_CRATE_CLEARANCE)
        return;

    float const botX = bot->GetPositionX();
    float const botY = bot->GetPositionY();
    float const lineX = destination.GetPositionX() - botX;
    float const lineY = destination.GetPositionY() - botY;
    float const lineLength = std::hypot(lineX, lineY);
    if (lineLength < 0.1f)
        return;

    float const along = std::clamp(
        ((crate.GetPositionX() - botX) * lineX + (crate.GetPositionY() - botY) * lineY) /
        (lineLength * lineLength), 0.0f, 1.0f);

    float const nearestX = botX + lineX * along;
    float const nearestY = botY + lineY * along;
    float const nearestDist = crate.GetExactDist2d(nearestX, nearestY);
    if (nearestDist >= BRUTALLUS_CRATE_CLEARANCE)
        return;

    // A line through the crate's center has no side, so take the line's left.
    float sideX = -lineY / lineLength;
    float sideY = lineX / lineLength;
    if (nearestDist > 0.1f)
    {
        sideX = (nearestX - crate.GetPositionX()) / nearestDist;
        sideY = (nearestY - crate.GetPositionY()) / nearestDist;
    }

    constexpr float waypointMargin = 1.5f;
    float const waypointDist = BRUTALLUS_CRATE_CLEARANCE + waypointMargin;
    destination.Relocate(
        crate.GetPositionX() + sideX * waypointDist, crate.GetPositionY() + sideY * waypointDist,
        destination.GetPositionZ());
}

// Ranged slots fill outward from the tank's bearing, alternating sides.
float GetRangedSlotAngleOffset(uint8 arcIndex)
{
    static_assert(BRUTALLUS_RANGED_POSITIONS_PER_GROUP % 2 == 0);
    constexpr float angleStep =
        BRUTALLUS_RANGED_GROUP_ARC_WIDTH / (BRUTALLUS_RANGED_POSITIONS_PER_GROUP - 1);
    float const angleOffset = angleStep * (arcIndex / 2 + 0.5f);
    return arcIndex % 2 ? -angleOffset : angleOffset;
}

} // end anonymous namespace

float GetBrutallusMainTankAngle(Unit& brutallus, Player* mainTank)
{
    return GetTankAngle(brutallus, mainTank, BRUTALLUS_MAIN_TANK_BEARING);
}

float GetBrutallusAssistTankAngle(Unit& brutallus, Player* assistTank, float mainTankAngle)
{
    return GetTankAngle(brutallus, assistTank, Position::NormalizeOrientation(
        mainTankAngle + BRUTALLUS_ASSIST_TANK_ANGLE_OFFSET));
}

Position GetBrutallusPositionAtAngle(Player* bot, Unit& brutallus, float angle, float radius)
{
    float const x = brutallus.GetPositionX() + std::cos(angle) * radius;
    float const y = brutallus.GetPositionY() + std::sin(angle) * radius;
    return Position(x, y, bot->GetPositionZ());
}

// Where the main tank is heading while it places Brutallus. With him off the anchor, it first
// lines up on the far side of him from the anchor, then backs out until he follows, which draws
// him toward the anchor a few yards at a time. With him on the anchor, it stands in.
Position GetBrutallusMainTankDestination(Player* bot, Unit& brutallus)
{
    Position const& anchor = BRUTALLUS_ANCHOR_POSITION;
    Position destination;

    if (brutallus.GetExactDist2d(anchor) > BRUTALLUS_ANCHOR_TOLERANCE)
    {
        float const anchorAngle = brutallus.GetAbsoluteAngle(anchor);
        float const lineUpOffset = GetAngleOffset(brutallus.GetAbsoluteAngle(bot), anchorAngle);
        float const radius = std::fabs(lineUpOffset) > BRUTALLUS_TANK_LINE_UP_ANGLE ?
            BRUTALLUS_TANK_LINE_UP_RADIUS : BRUTALLUS_DRAG_DISTANCE;
        destination = GetBrutallusPositionAtAngle(bot, brutallus, anchorAngle, radius);
    }
    else
        destination = GetMainTankStandInPosition(bot, brutallus);

    RouteAroundCrate(bot, destination);
    return destination;
}

// One step of the main tank toward its destination that keeps Brutallus in front of it. A step
// sideways to him is replaced by a diagonal: in toward him while there is room, otherwise out.
// A step that is blocked or ends at the crate is refused, never shortened, and the headings to
// either side are tried in its place.
bool GetBrutallusMainTankStep(
    Player* bot, Unit& brutallus, Position const& destination, float& stepX, float& stepY,
    float& stepZ, bool& backwards)
{
    float const distance = bot->GetExactDist2d(destination);
    float const brutallusDist = bot->GetExactDist2d(brutallus);
    float const brutallusAngle = bot->GetAbsoluteAngle(brutallus);

    // Headings are measured from the line to Brutallus: 0 is straight at him.
    float const heading = GetAngleOffset(bot->GetAbsoluteAngle(destination), brutallusAngle);
    float const awayLimit = static_cast<float>(M_PI) - BRUTALLUS_TANK_STEER_ANGLE;
    float steer = std::fabs(heading);
    if (brutallusDist <= BRUTALLUS_TANK_MIN_RADIUS)
    {
        // Too close to go further in, so out on the diagonal, on the destination's side.
        steer = std::max(steer, awayLimit);
    }
    else if (steer > BRUTALLUS_TANK_STEER_ANGLE && steer < awayLimit)
    {
        constexpr float roomToStepIn = 3.0f;
        steer = brutallusDist > BRUTALLUS_TANK_MIN_RADIUS + roomToStepIn ?
            BRUTALLUS_TANK_STEER_ANGLE : awayLimit;
    }

    if (heading < 0.0f)
        steer = -steer;

    static constexpr std::array turns = {
        0.0f,
        20.0f * DEGREE_TO_RADIAN,
        -20.0f * DEGREE_TO_RADIAN,
        40.0f * DEGREE_TO_RADIAN,
        -40.0f * DEGREE_TO_RADIAN,
        60.0f * DEGREE_TO_RADIAN,
        -60.0f * DEGREE_TO_RADIAN,
        80.0f * DEGREE_TO_RADIAN,
        -80.0f * DEGREE_TO_RADIAN,
    };

    // Slack for float error, so a heading right on a limit is not lost.
    constexpr float angleSlack = 0.01f;

    for (float turn : turns)
    {
        float const candidate = GetAngleOffset(steer + turn, 0.0f);
        float const candidateSize = std::fabs(candidate);

        bool forward;
        if (candidateSize <= BRUTALLUS_TANK_STEER_ANGLE + angleSlack)
            forward = true;
        else if (candidateSize >= awayLimit - angleSlack)
            forward = false;
        else
            continue;

        if (forward && brutallusDist <= BRUTALLUS_TANK_MIN_RADIUS)
            continue;

        float const stepDistance = std::clamp(distance, BRUTALLUS_TANK_MIN_STEP,
            forward ? PATH_STEP_DISTANCE : PATH_BACKWARD_STEP_DISTANCE);

        float const angle = brutallusAngle + candidate;
        float const x = bot->GetPositionX() + std::cos(angle) * stepDistance;
        float const y = bot->GetPositionY() + std::sin(angle) * stepDistance;

        if (BRUTALLUS_CRATE_POSITION.GetExactDist2d(x, y) < BRUTALLUS_CRATE_CLEARANCE ||
            !CanTakeStepTowards(bot, x, y, stepDistance, stepX, stepY, stepZ))
        {
            continue;
        }

        backwards = !forward;
        return true;
    }

    return false;
}

bool IsBrutallusMainTankInPlace(Player* bot, Unit& brutallus)
{
    if (brutallus.GetExactDist2d(BRUTALLUS_ANCHOR_POSITION) > BRUTALLUS_ANCHOR_TOLERANCE)
        return false;

    return bot->GetExactDist2d(GetMainTankStandInPosition(bot, brutallus)) <=
        BRUTALLUS_ARRIVAL_DISTANCE;
}

bool TryGetBrutallusAssignedPositionIndex(Player* bot, uint8& positionIndex)
{
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    bool const isRanged = PlayerbotAI::IsRanged(bot);
    auto& state = BrutallusState(bot->GetInstanceId());

    if (isRanged)
        EnsureRangedAssignments(bot, group, state);
    else
        EnsureMeleeAssignments(bot, group, state);

    auto& assignments = isRanged ? state.rangedAssignments : state.meleeAssignments;
    auto const assignmentItr = assignments.find(bot->GetGUID());
    if (assignmentItr == assignments.end())
        return false;

    positionIndex = assignmentItr->second;
    return true;
}

bool TryGetBrutallusMeleePosition(
    Player* bot, Unit& brutallus, Player* mainTank, Player* assistTank, uint8 meleeIndex,
    Position& position)
{
    if (meleeIndex >= BRUTALLUS_TOTAL_MELEE_POSITIONS)
        return false;

    BrutallusMeleePosition const& meleePosition = BRUTALLUS_MELEE_POSITIONS[meleeIndex];

    float const mainTankAngle = GetBrutallusMainTankAngle(brutallus, mainTank);
    float const assistTankAngle =
        GetBrutallusAssistTankAngle(brutallus, assistTank, mainTankAngle);

    // Opposite the bisector of the tanks' bearings. The midpoint of their positions would turn
    // toward the farther tank and bring the arc's edge into the nearer one's front.
    float const baseAngle =
        mainTankAngle + GetAngleOffset(assistTankAngle, mainTankAngle) / 2.0f + M_PI;

    float const angle = Position::NormalizeOrientation(baseAngle + meleePosition.angleOffset);
    position = GetBrutallusPositionAtAngle(bot, brutallus, angle, meleePosition.radius);
    return true;
}

Position GetBrutallusRangedPosition(
    Player* bot, Unit& brutallus, Player* mainTank, Player* assistTank, uint8 rangedIndex,
    float radius)
{
    bool const isMainTankGroup = rangedIndex % 2 == 0;
    float const mainTankAngle = GetBrutallusMainTankAngle(brutallus, mainTank);
    float const tankAngle = isMainTankGroup ?
        mainTankAngle : GetBrutallusAssistTankAngle(brutallus, assistTank, mainTankAngle);

    float const angle = Position::NormalizeOrientation(
        tankAngle + GetRangedSlotAngleOffset(static_cast<uint8>(rangedIndex / 2)));

    return GetBrutallusPositionAtAngle(bot, brutallus, angle, radius);
}

bool TryGetBrutallusBurnPadPosition(
    Player* bot, Unit& brutallus, Player* mainTank, uint8 rangedIndex, float radius,
    Position& position)
{
    if (rangedIndex >= BRUTALLUS_TOTAL_RANGED_POSITIONS)
        return false;

    uint8 padIndex = 0;
    if (!TryGetBurnPadIndex(BrutallusState(bot->GetInstanceId()), bot, rangedIndex, padIndex))
        return false;

    static constexpr std::array burnPadAngleOffsets = {
        70.0f * DEGREE_TO_RADIAN,
        83.3f * DEGREE_TO_RADIAN,
        96.7f * DEGREE_TO_RADIAN,
        110.0f * DEGREE_TO_RADIAN,
        130.0f * DEGREE_TO_RADIAN,
        143.3f * DEGREE_TO_RADIAN,
        156.7f * DEGREE_TO_RADIAN,
        170.0f * DEGREE_TO_RADIAN
    };
    static_assert(burnPadAngleOffsets.size() == BRUTALLUS_TOTAL_BURN_PADS);

    float const mainTankAngle = GetBrutallusMainTankAngle(brutallus, mainTank);
    float const angle = Position::NormalizeOrientation(
        mainTankAngle + burnPadAngleOffsets[padIndex]);

    position = GetBrutallusPositionAtAngle(bot, brutallus, angle, radius);
    return true;
}

Position GetBrutallusLaneStep(Player* bot, Unit& brutallus, Position const& target, float radius)
{
    constexpr float stepDistance = 3.0f;
    float const stepAngle = 2.0f * std::asin(stepDistance / (2.0f * radius));
    float const currentAngle = brutallus.GetAbsoluteAngle(bot);
    float const remainingAngle = GetAngleOffset(brutallus.GetAbsoluteAngle(target), currentAngle);

    return GetBrutallusPositionAtAngle(
        bot, brutallus, currentAngle + std::clamp(remainingAngle, -stepAngle, stepAngle), radius);
}

bool ReleaseBrutallusBurnPad(Player* bot)
{
    BrutallusEncounterState* state = FindBrutallusState(bot->GetInstanceId());
    if (!state)
        return false;

    return state->rangedBurnPadAssignments.erase(bot->GetGUID()) > 0;
}

// The main tank and the first living assist tank, so a third tank replaces a dead assist tank.
bool IsBrutallusTank(Player* player)
{
    return PlayerbotAI::IsTank(player) &&
        (PlayerbotAI::IsMainTank(player) || PlayerbotAI::IsAssistTankOfIndex(player, 0, true));
}

bool HasBrutallusBurn(Player* player)
{
    return player->HasAura(Id(SwpSpells::SPELL_BURN));
}

// Shared encounter state

BrutallusEncounterState& BrutallusState(uint32 instanceId)
{
    std::optional<BrutallusEncounterState>& state = SwpState(instanceId).brutallus;
    if (!state)
        state.emplace();

    return *state;
}

BrutallusEncounterState* FindBrutallusState(uint32 instanceId)
{
    SwpInstanceState* state = FindSwpState(instanceId);
    return state && state->brutallus ? &*state->brutallus : nullptr;
}

BrutallusRangedBurnState GetBrutallusBurnState(
    BrutallusEncounterState const& state, ObjectGuid guid)
{
    auto const itr = state.rangedBurnStates.find(guid);
    return itr != state.rangedBurnStates.end() ? itr->second : BrutallusRangedBurnState::None;
}

}
