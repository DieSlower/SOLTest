/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Flight/SOLNewtonianFlight.h"
#include "Flight/SOLShipState.h"
#include "Npc/SOLNpcAiMath.h"
#include "Npc/SOLNpcFragments.h"
#include "SOLConstants.h"
#include "Traffic/SOLLaneTrafficMath.h"
#include "Universe/SOLRenderPlacement.h"
#include "Visuals/SOLThrusterMath.h"

#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Tests for the issue #51 part 51c NPC thrust glue (SDD 51 sections 4.2, 4.5 and 4.10), written as contracts before the
// production code: the hull-frame projection of a world thrust (SOLThruster::HullThrustLocalG), a Full ship's achieved
// acceleration (SOLNpcAi::AchievedAccelMps2), the per-ship plume floats a hull-drawn NPC writes
// (SOLThruster::PlumeInstance; their layout through ThrusterCustomData since part 55h). The lane rail's thrust
// (SOLNpcRail::LaneThrustMps2) is tested with the rail helpers in Tests/NpcRailTest.cpp (SOLTest.NpcRail.LaneThrust).
// Hull frame: X nose, Y right = top x forward, Z top, in the axes the caller passes (Unreal axes in the game).

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    constexpr double NPCTHRUST_TOL = 1.0e-5;
    constexpr double NPCTHRUST_LEN_TOL = 1.0e-3;
    constexpr double NPCTHRUST_NAN = std::numeric_limits<double>::quiet_NaN();
    constexpr double NPCTHRUST_INF = std::numeric_limits<double>::infinity();

    //////////////////////////////////////////////////////////////////////////
    // Returns true when a float vector agrees with (x, y, z) component-wise within a tolerance
    bool NpcThrustVecNear(const FVector3f& value, const double x, const double y, const double z,
        const double tolerance = NPCTHRUST_TOL)
    {
        return FMath::Abs(static_cast<double>(value.X) - x) <= tolerance
            && FMath::Abs(static_cast<double>(value.Y) - y) <= tolerance
            && FMath::Abs(static_cast<double>(value.Z) - z) <= tolerance;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when a double vector agrees with (x, y, z) component-wise within a tolerance
    bool NpcThrustVecNearD(const FVector3d& value, const double x, const double y, const double z,
        const double tolerance = NPCTHRUST_TOL)
    {
        return FMath::Abs(value.X - x) <= tolerance && FMath::Abs(value.Y - y) <= tolerance
            && FMath::Abs(value.Z - z) <= tolerance;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when every field of a plume instance is exactly zero
    bool NpcThrustPlumeOff(const FSOLPlumeInstance& plume)
    {
        return plume.Colour == 0.0f && plume.Brightness == 0.0f && plume.LengthM == 0.0f;
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustHullFrameTest, "SOLTest.NpcThrust.HullFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// HullThrustLocalG(thrustMps2, hullForward, hullTop): the thrust in G on (forward, right = top x forward, top), the
// forward normalised and the top made orthogonal to it and normalised first; zero for a non-finite input, a zero
// forward, or a top that is zero or parallel to the forward
bool FSOLNpcThrustHullFrameTest::RunTest(const FString& /*parameters*/)
{
    const double g0 = SOL::STANDARD_GRAVITY_MPS2;
    const FVector3d forward(1.0, 0.0, 0.0);
    const FVector3d top(0.0, 0.0, 1.0);

    // The identity basis: forward is X, right = Z x X = Y, top Z
    TestTrue(TEXT("(g0, 0, 0) -> (1, 0, 0)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(g0, 0.0, 0.0), forward, top), 1.0, 0.0, 0.0));
    TestTrue(TEXT("(0, 2 g0, 0) -> (0, 2, 0)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(0.0, 2.0 * g0, 0.0), forward, top), 0.0, 2.0, 0.0));
    TestTrue(TEXT("(0, 0, -g0) -> (0, 0, -1)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(0.0, 0.0, -g0), forward, top), 0.0, 0.0, -1.0));
    TestTrue(TEXT("(-1.65 g0, 0, 0) -> (-1.65, 0, 0) (reverse thrust stays signed)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(-1.65 * g0, 0.0, 0.0), forward, top), -1.65, 0.0,
            0.0));

    // A non-unit forward and a top not orthogonal to it give the same frame as the orthonormal basis
    TestTrue(TEXT("forward (2, 0, 0), top (0.5, 0, 2): (g0, g0, g0) -> (1, 1, 1)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(g0, g0, g0), FVector3d(2.0, 0.0, 0.0),
            FVector3d(0.5, 0.0, 2.0)), 1.0, 1.0, 1.0));

    // A turned basis: forward +Y, top +Z, so right = Z x Y = -X
    const FVector3d forwardY(0.0, 1.0, 0.0);
    TestTrue(TEXT("forward +Y: (g0, 0, 0) -> (0, -1, 0)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(g0, 0.0, 0.0), forwardY, top), 0.0, -1.0, 0.0));
    TestTrue(TEXT("forward +Y: (0, 3 g0, 0) -> (3, 0, 0)"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d(0.0, 3.0 * g0, 0.0), forwardY, top), 3.0, 0.0, 0.0));

    // An oblique basis: the length of the thrust is kept (the basis is orthonormal)
    const FVector3d oblique = FVector3d(1.0, 2.0, -0.5).GetSafeNormal();
    const FVector3d obliqueTop = FVector3d::CrossProduct(oblique, FVector3d(0.3, -0.2, 0.9)).GetSafeNormal();
    const FVector3d thrust(2.0 * g0, -0.7 * g0, 1.1 * g0);
    const FVector3f local = SOLThruster::HullThrustLocalG(thrust, oblique, obliqueTop);
    TestTrue(TEXT("oblique basis: |local| = |thrust| / g0"),
        FMath::Abs(static_cast<double>(local.Size()) - thrust.Size() / g0) <= 1.0e-4);
    TestTrue(TEXT("oblique basis: X = thrust . forward / g0"),
        FMath::Abs(static_cast<double>(local.X) - FVector3d::DotProduct(thrust, oblique) / g0) <= 1.0e-5);

    // The lane form agrees: an accelerating lane ship's state through LaneThrustLocalG on an orthonormal basis
    FSOLLaneThrustState state;
    state.Thrust = ESOLLaneThrust::Turn;
    state.AccelMps2 = 1.2 * g0;
    state.Direction = FVector3d(0.6, 0.0, 0.8);
    state.HullForward = forward;
    const FVector3f fromLane = SOLThruster::LaneThrustLocalG(state, forward, top);
    const FVector3f fromWorld = SOLThruster::HullThrustLocalG(state.Direction * state.AccelMps2, forward, top);
    TestTrue(TEXT("agrees with LaneThrustLocalG on an orthonormal basis"),
        NpcThrustVecNear(fromWorld, fromLane.X, fromLane.Y, fromLane.Z));

    // Zero cases
    TestTrue(TEXT("zero thrust -> 0"),
        NpcThrustVecNear(SOLThruster::HullThrustLocalG(FVector3d::ZeroVector, forward, top), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("NaN thrust -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(NPCTHRUST_NAN, 0.0, 0.0), forward, top), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("infinite thrust -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(0.0, NPCTHRUST_INF, 0.0), forward, top), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("zero forward -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(g0, 0.0, 0.0), FVector3d::ZeroVector, top), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("NaN forward -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(g0, 0.0, 0.0), FVector3d(NPCTHRUST_NAN, 0.0, 0.0), top), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("zero top -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(g0, 0.0, 0.0), forward, FVector3d::ZeroVector), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("top parallel to forward -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(g0, 0.0, 0.0), forward, FVector3d(-3.0, 0.0, 0.0)), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("infinite top -> 0"), NpcThrustVecNear(SOLThruster::HullThrustLocalG(
        FVector3d(g0, 0.0, 0.0), forward, FVector3d(0.0, 0.0, NPCTHRUST_INF)), 0.0, 0.0, 0.0, 0.0));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustAchievedAccelTest, "SOLTest.NpcThrust.AchievedAccel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// AchievedAccelMps2(velocityBefore, velocityAfter, dt): (after - before) / dt, the Full AI step's achieved acceleration
// in the rail frame; zero for dt <= 0, a non-finite dt or a non-finite velocity
bool FSOLNpcThrustAchievedAccelTest::RunTest(const FString& /*parameters*/)
{
    TestTrue(TEXT("(0, 0, 0) -> (1, 2, 3) over 0.5 s = (2, 4, 6)"), NpcThrustVecNearD(
        SOLNpcAi::AchievedAccelMps2(FVector3d::ZeroVector, FVector3d(1.0, 2.0, 3.0), 0.5), 2.0, 4.0, 6.0));
    TestTrue(TEXT("(10, -4, 0) -> (9, -4, 0.25) over 1/60 s = (-60, 0, 15)"), NpcThrustVecNearD(
        SOLNpcAi::AchievedAccelMps2(FVector3d(10.0, -4.0, 0.0), FVector3d(9.0, -4.0, 0.25), 1.0 / 60.0), -60.0, 0.0,
        15.0, 1.0e-9));
    TestTrue(TEXT("no change -> 0"), NpcThrustVecNearD(
        SOLNpcAi::AchievedAccelMps2(FVector3d(5.0, 5.0, 5.0), FVector3d(5.0, 5.0, 5.0), 0.016), 0.0, 0.0, 0.0, 0.0));
    for (const double badDt : { 0.0, -0.016, NPCTHRUST_NAN, NPCTHRUST_INF })
    {
        TestTrue(FString::Printf(TEXT("dt %f -> 0"), badDt), NpcThrustVecNearD(
            SOLNpcAi::AchievedAccelMps2(FVector3d::ZeroVector, FVector3d(1.0, 0.0, 0.0), badDt), 0.0, 0.0, 0.0, 0.0));
    }
    TestTrue(TEXT("NaN velocity before -> 0"), NpcThrustVecNearD(SOLNpcAi::AchievedAccelMps2(
        FVector3d(NPCTHRUST_NAN, 0.0, 0.0), FVector3d(1.0, 0.0, 0.0), 0.016), 0.0, 0.0, 0.0, 0.0));
    TestTrue(TEXT("infinite velocity after -> 0"), NpcThrustVecNearD(SOLNpcAi::AchievedAccelMps2(
        FVector3d::ZeroVector, FVector3d(0.0, 0.0, NPCTHRUST_INF), 0.016), 0.0, 0.0, 0.0, 0.0));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustPlumeInstanceTest, "SOLTest.NpcThrust.PlumeInstance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// PlumeInstance(gMain, bWarPower, hullLengthM, nozzleRadiusM, distanceM, focalRefPx): the plume floats of one hull-
// drawn ship, colour PlumeColourScalar, brightness PlumeBrightness, true length PlumeLengthM (the true hull length,
// never the drawn size, Q14); all zero when the plume is off, when the nozzle glow's true diameter
// (GLOW_DIAMETER_NOZZLE_RADII x the nozzle radius) is under GLOW_FADE_LOW_PX on screen (R10: the zero gate is the
// glow's own fade, not the flame's length), and for a non-finite or non-positive distance, focal length or nozzle
// radius. The layout block was changed test-after in part 55h (by the implementer, not against a separate spec): the
// legacy PlumeCustomData (float 2 the plume length) is gone, ThrusterCustomData with idle bursts writes c and b, the
// flicker phase in float 2 and the three packed jet pairs 0 (the full layout is SOLTest.ThrusterBurst.*)
bool FSOLNpcThrustPlumeInstanceTest::RunTest(const FString& /*parameters*/)
{
    const double hullM = SOL::Thruster::NPC_HULL_LENGTH_M;
    const double radiusM = SOL::Thruster::NPC_NOZZLE_RADIUS_M;
    const double focal = 960.0;

    // A 1.65 G lane burn at 1 km (SDD 51 section 4.3 row 1.65 G)
    const FSOLPlumeInstance burn = SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, 1000.0, focal);
    TestTrue(TEXT("1.65 G: c 0"), FMath::Abs(burn.Colour) <= NPCTHRUST_TOL);
    TestTrue(TEXT("1.65 G: b 0.4925"), FMath::Abs(burn.Brightness - 0.4925f) <= 1.0e-4f);
    TestTrue(TEXT("1.65 G: L_p 9.659 m"), FMath::Abs(burn.LengthM - 9.659f) <= NPCTHRUST_LEN_TOL);
    TestTrue(TEXT("1.65 G: equals the SOLThruster scalars"),
        FMath::IsNearlyEqual(burn.Brightness, static_cast<float>(SOLThruster::PlumeBrightness(1.65)), 1.0e-6f)
        && FMath::IsNearlyEqual(burn.LengthM, static_cast<float>(SOLThruster::PlumeLengthM(hullM, 1.65)), 1.0e-5f));

    // The colour ramp and the War power override (b and the length follow the real G)
    const FSOLPlumeInstance hot = SOLThruster::PlumeInstance(3.0, false, hullM, radiusM, 1000.0, focal);
    TestTrue(TEXT("3 G: c 0.35"), FMath::Abs(hot.Colour - 0.35f) <= 1.0e-4f);
    const FSOLPlumeInstance war = SOLThruster::PlumeInstance(1.5, true, hullM, radiusM, 1000.0, focal);
    TestTrue(TEXT("War power 1.5 G: c 1"), FMath::Abs(war.Colour - 1.0f) <= NPCTHRUST_TOL);
    TestTrue(TEXT("War power 1.5 G: b and L follow 1.5 G"),
        FMath::IsNearlyEqual(war.Brightness, static_cast<float>(SOLThruster::PlumeBrightness(1.5)), 1.0e-6f)
        && FMath::IsNearlyEqual(war.LengthM, static_cast<float>(SOLThruster::PlumeLengthM(hullM, 1.5)), 1.0e-5f));

    // Clamped above G_REF: the hull length, full brightness and colour
    const FSOLPlumeInstance boost = SOLThruster::PlumeInstance(9.0, false, hullM, radiusM, 1000.0, focal);
    TestTrue(TEXT("9 G: L = hull length, b 1, c 1"), FMath::Abs(boost.LengthM - 30.0f) <= NPCTHRUST_LEN_TOL
        && FMath::Abs(boost.Brightness - 1.0f) <= NPCTHRUST_TOL && FMath::Abs(boost.Colour - 1.0f) <= NPCTHRUST_TOL);

    // The true hull length sets the length: half the hull, the length scales by 0.5
    const FSOLPlumeInstance halfHull = SOLThruster::PlumeInstance(1.65, false, 0.5 * hullM, radiusM, 1000.0, focal);
    TestTrue(TEXT("proportional to the true hull length"),
        FMath::Abs(halfHull.LengthM - 0.5f * burn.LengthM) <= NPCTHRUST_LEN_TOL);

    // The pixel rule: the glow's true diameter (3.75 m for the NPC) is GLOW_FADE_LOW_PX (0.5 px) at f D / 0.5 = 7200 m,
    // whatever the G (the flame's length no longer matters)
    const double edgeM = focal * SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII * radiusM / SOL::Thruster::GLOW_FADE_LOW_PX;
    TestFalse(TEXT("just inside the glow's low pixel edge: shown"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, 0.99 * edgeM, focal)));
    TestTrue(TEXT("just past the glow's low pixel edge: off"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, 1.01 * edgeM, focal)));
    TestTrue(TEXT("a narrower view (larger f) shows it farther"),
        !NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, 1.01 * edgeM, 2.0 * focal)));
    TestFalse(TEXT("the same edge at 9 G: shown just inside"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(9.0, false, hullM, radiusM, 0.99 * edgeM, focal)));
    TestTrue(TEXT("the same edge at 9 G: off just past it"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(9.0, false, hullM, radiusM, 1.01 * edgeM, focal)));

    // A narrower nozzle moves the edge in: half the radius, half the distance
    TestTrue(TEXT("half the nozzle radius: off past half the edge"), NpcThrustPlumeOff(
        SOLThruster::PlumeInstance(1.65, false, hullM, 0.5 * radiusM, 1.01 * 0.5 * edgeM, focal)));
    TestFalse(TEXT("half the nozzle radius: shown inside half the edge"), NpcThrustPlumeOff(
        SOLThruster::PlumeInstance(1.65, false, hullM, 0.5 * radiusM, 0.99 * 0.5 * edgeM, focal)));

    // Off: under the cut-off, no thrust, reverse, bad G, bad distance, focal or nozzle radius
    for (const double g : { 0.0, 0.5 * SOL::Thruster::PLUME_MIN_G, -1.65, NPCTHRUST_NAN, NPCTHRUST_INF })
    {
        TestTrue(FString::Printf(TEXT("G %f: off"), g),
            NpcThrustPlumeOff(SOLThruster::PlumeInstance(g, false, hullM, radiusM, 1000.0, focal)));
    }
    TestTrue(TEXT("War power at 0 G: off (no colour without a plume)"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(0.0, true, hullM, radiusM, 1000.0, focal)));
    for (const double distance : { 0.0, -5.0, NPCTHRUST_NAN, NPCTHRUST_INF })
    {
        TestTrue(FString::Printf(TEXT("distance %f: off"), distance),
            NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, distance, focal)));
    }
    for (const double badFocal : { 0.0, -960.0, NPCTHRUST_NAN })
    {
        TestTrue(FString::Printf(TEXT("focal %f: off"), badFocal),
            NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, radiusM, 1000.0, badFocal)));
    }
    for (const double badRadius : { 0.0, -1.5, NPCTHRUST_NAN, NPCTHRUST_INF })
    {
        TestTrue(FString::Printf(TEXT("nozzle radius %f: off"), badRadius),
            NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, hullM, badRadius, 1000.0, focal)));
    }
    TestTrue(TEXT("zero hull length: off"),
        NpcThrustPlumeOff(SOLThruster::PlumeInstance(1.65, false, 0.0, radiusM, 1000.0, focal)));

    // The custom-data layout: c, b and the phase at their indices (the plume length is not sent), the three packed jet
    // pairs zero with idle bursts, nothing written past the view
    namespace P = SOL::ThrusterMaterialParams;
    float data[P::CUSTOM_DATA_FLOATS + 1];
    for (float& value : data)
    {
        value = -7.0f;
    }
    const float phase = static_cast<float>(SOL::Thruster::PLAYER_BURST_PHASE);
    SOLThruster::ThrusterCustomData(burn, FSOLBurstInstance(), phase, MakeArrayView(data, P::CUSTOM_DATA_FLOATS));
    TestEqual(TEXT("custom data: colour"), data[P::CUSTOM_COLOUR], burn.Colour);
    TestEqual(TEXT("custom data: brightness"), data[P::CUSTOM_BRIGHTNESS], burn.Brightness);
    TestEqual(TEXT("custom data: float 2 is the flicker phase, not the plume length"), data[P::CUSTOM_BURST_PHASE],
        phase);
    float phased[P::CUSTOM_DATA_FLOATS];
    SOLThruster::ThrusterCustomData(burn, FSOLBurstInstance(), 0.618f, MakeArrayView(phased));
    TestEqual(TEXT("custom data: a ship phase goes to float 2"), phased[P::CUSTOM_BURST_PHASE], 0.618f);
    TestEqual(TEXT("custom data: jets X idle (packed 0)"), data[P::CUSTOM_JETS_X], 0.0f);
    TestEqual(TEXT("custom data: jets Y idle (packed 0)"), data[P::CUSTOM_JETS_Y], 0.0f);
    TestEqual(TEXT("custom data: jets Z idle (packed 0)"), data[P::CUSTOM_JETS_Z], 0.0f);
    TestEqual(TEXT("custom data: nothing written past the view"), data[P::CUSTOM_DATA_FLOATS], -7.0f);
    float shortView[2] = { -7.0f, -7.0f };
    SOLThruster::ThrusterCustomData(burn, FSOLBurstInstance(), phase, MakeArrayView(shortView, 1));
    TestTrue(TEXT("a short view: only its own floats"), shortView[0] == burn.Colour && shortView[1] == -7.0f);
    return true;
}

// Test-after (part 55f, written by the implementer with the production code, not against a separate spec; the
// literal values were added in the review fixes, computed by hand from SDD 55 4.3's EMA formula, replacing a
// self-comparison): the Collect pass's gas-burst smoother uses one precomputed weight per frame (SDD 55 section 4.3,
// Q2): previous + (current - previous) (1 - exp(-dt / tau)), the same finite-value rules, and the SDD's 63.2 % step
// response after 0.1 s at 60 fps
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustBurstSmootherTest, "SOLTest.NpcThrust.BurstSmoother",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The precomputed-weight EMA step against hand-computed literals, its guards and its step response
bool FSOLNpcThrustBurstSmootherTest::RunTest(const FString& /*parameters*/)
{
    const double tauS = SOL::Thruster::BURST_SMOOTHING_TAU_S;
    const FVector3f previous(0.2f, -0.4f, 0.1f);
    const FVector3f current(1.65f, 0.3f, -0.7f);
    constexpr double LITERAL_TOL = 1.0e-5;

    // Literal EMA steps at tau 0.1 s: weight 1 - exp(-1/6) = 0.153518275 at 60 fps, 1 - exp(-1/3) = 0.283468689 at
    // 30 fps; the dt / tau form agrees with the precomputed weight
    struct FLiteral
    {
        double DtS;
        double Weight;
        FVector3d Expected;
    };
    const FLiteral literals[] = {
        { 1.0 / 60.0, 0.15351827510938587, FVector3d(0.42260149890860954, -0.2925372074234299,
            -0.022814620087508675) },
        { 1.0 / 30.0, 0.28346868942621073, FVector3d(0.6110295996680055, -0.20157191740165253,
            -0.12677495154096857) },
    };
    for (const FLiteral& literal : literals)
    {
        TestNearlyEqual(FString::Printf(TEXT("dt %f: the weight"), literal.DtS),
            SOLThruster::BurstSmoothingWeight(literal.DtS, tauS), literal.Weight, 1.0e-12);
        const FVector3f byWeight = SOLThruster::SmoothBurstThrustByWeight(previous, current, literal.Weight);
        const FVector3f byStep = SOLThruster::SmoothBurstThrust(previous, current, literal.DtS, tauS);
        for (int32 axis = 0; axis < 3; ++axis)
        {
            TestNearlyEqual(FString::Printf(TEXT("dt %f axis %d: the weighted step's literal"), literal.DtS, axis),
                static_cast<double>(byWeight[axis]), literal.Expected[axis], LITERAL_TOL);
            TestNearlyEqual(FString::Printf(TEXT("dt %f axis %d: the dt / tau step's literal"), literal.DtS, axis),
                static_cast<double>(byStep[axis]), literal.Expected[axis], LITERAL_TOL);
        }
    }

    // dt 0 holds the state, a long step (20 tau) or an infinite one lands on the sample
    TestTrue(TEXT("dt 0: keeps the previous value"), SOLThruster::SmoothBurstThrust(previous, current, 0.0, tauS)
        == previous);
    TestTrue(TEXT("dt 2 s: within 1e-5 of the sample"), SOLThruster::SmoothBurstThrust(previous, current, 2.0, tauS)
        .Equals(current, 1.0e-5f));
    TestTrue(TEXT("dt inf: the sample"), SOLThruster::SmoothBurstThrust(previous, current, NPCTHRUST_INF, tauS)
        == current);

    // A weight that is not positive keeps the previous value, one at or above 1 takes the sample
    for (const double weight : { 0.0, -0.5, NPCTHRUST_NAN })
    {
        TestTrue(FString::Printf(TEXT("weight %f: keeps the previous value"), weight),
            SOLThruster::SmoothBurstThrustByWeight(previous, current, weight) == previous);
    }
    for (const double weight : { 1.0, 2.0, NPCTHRUST_INF })
    {
        TestTrue(FString::Printf(TEXT("weight %f: takes the sample"), weight),
            SOLThruster::SmoothBurstThrustByWeight(previous, current, weight) == current);
    }

    // Non-finite inputs: a bad sample is ignored, a bad state is replaced by the sample, both bad give zero
    const float nanF = std::numeric_limits<float>::quiet_NaN();
    const FVector3f badSample(nanF, 0.0f, 0.0f);
    TestTrue(TEXT("a NaN sample keeps the state"),
        SOLThruster::SmoothBurstThrustByWeight(previous, badSample, 0.5) == previous);
    TestTrue(TEXT("a NaN state takes the sample"),
        SOLThruster::SmoothBurstThrustByWeight(badSample, current, 0.5) == current);
    TestTrue(TEXT("both NaN give zero"),
        SOLThruster::SmoothBurstThrustByWeight(badSample, badSample, 0.5) == FVector3f::ZeroVector);

    // Step response at 60 fps from rest: 1 - exp(-1) = 63.2 % after 0.1 s (6 frames), the weight computed once
    const double weight = SOLThruster::BurstSmoothingWeight(1.0 / 60.0, tauS);
    FVector3f state = FVector3f::ZeroVector;
    for (int32 frame = 0; frame < 6; ++frame)
    {
        state = SOLThruster::SmoothBurstThrustByWeight(state, FVector3f(0.0f, 1.0f, 0.0f), weight);
    }
    TestTrue(FString::Printf(TEXT("63.2 %% after 0.1 s at 60 fps: %.6f"), state.Y),
        FMath::Abs(static_cast<double>(state.Y) - (1.0 - FMath::Exp(-1.0))) <= 1.0e-5);
    TestTrue(TEXT("the other axes stay at rest"), state.X == 0.0f && state.Z == 0.0f);
    return true;
}

// Test-after (part 55g, written by the implementer with the production code, not against a separate spec; the
// literal values were added in the review fixes, computed by hand from SDD 55 4.4's formulas, replacing a
// self-comparison): the Collect pass's rotation smoother with the precomputed weight gives the EMA
// previous + (rate - previous) w and the acceleration (newEma - previous) / dt, (rate - previous) / tau at dt 0, no
// acceleration on the NaN seed; the attitude fragment's two smoothers start unset (NaN, M6)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustAngularSmootherTest, "SOLTest.NpcThrust.AngularSmoother",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The precomputed-weight angular step against hand-computed literals, and the fragment's unset defaults
bool FSOLNpcThrustAngularSmootherTest::RunTest(const FString& /*parameters*/)
{
    const float nanF = std::numeric_limits<float>::quiet_NaN();
    const FVector3f unset(nanF);
    const FVector3f previous(0.2f, -0.4f, 0.1f);
    const FVector3f rate(0.65f, 0.3f, -0.7f);
    const double tauS = SOL::Thruster::BURST_SMOOTHING_TAU_S;
    const double dt60 = 1.0 / 60.0;
    constexpr double LITERAL_TOL = 1.0e-4;

    // 60 fps, tau 0.1 s (w = 0.153518275): EMA and acceleration literals
    const FVector3d expectedEma(0.26908322379922367, -0.2925372074234299, -0.022814620087508675);
    const FVector3d expectedAccel(4.14499342795342, 6.447767554594206, -7.368877205250521);
    const FSOLAngularAccelStep step = SOLThruster::SmoothAngularAccelByWeight(previous, rate, dt60, tauS,
        SOLThruster::BurstSmoothingWeight(dt60, tauS));
    for (int32 axis = 0; axis < 3; ++axis)
    {
        TestNearlyEqual(FString::Printf(TEXT("60 fps axis %d: the EMA literal"), axis),
            static_cast<double>(step.RateEmaRadPerS[axis]), expectedEma[axis], 1.0e-6);
        TestNearlyEqual(FString::Printf(TEXT("60 fps axis %d: the acceleration literal"), axis),
            static_cast<double>(step.AccelRadPerS2[axis]), expectedAccel[axis], LITERAL_TOL);
    }

    // dt 0: the state held, the acceleration (rate - previous) / tau = (4.5, 7, -8)
    const FSOLAngularAccelStep held = SOLThruster::SmoothAngularAccelByWeight(previous, rate, 0.0, tauS, 0.0);
    TestTrue(TEXT("dt 0: the EMA is held"), held.RateEmaRadPerS == previous);
    TestTrue(FString::Printf(TEXT("dt 0: acceleration (4.5, 7, -8), got %s"), *held.AccelRadPerS2.ToString()),
        held.AccelRadPerS2.Equals(FVector3f(4.5f, 7.0f, -8.0f), 1.0e-4f));

    // The NaN seed (promotion, respawn, time jump, back at 1x warp): the EMA takes the rate, no acceleration
    const FSOLAngularAccelStep seeded = SOLThruster::SmoothAngularAccelByWeight(unset, rate, dt60, tauS,
        SOLThruster::BurstSmoothingWeight(dt60, tauS));
    TestTrue(TEXT("seed: the EMA takes the rate"), seeded.RateEmaRadPerS == rate);
    TestTrue(TEXT("seed: no acceleration"), seeded.AccelRadPerS2 == FVector3f::ZeroVector);

    // The NPC attitude fragment's smoothers start unset, so a promoted ship seeds both from its first sample: no
    // rotation puff and no translation grow-in from zero (Mass runs the fragment's constructor on the archetype move)
    const FSOLNpcAttitudeFragment attitude;
    TestTrue(TEXT("the fragment's BurstRateEmaRadPerS starts NaN"), !FMath::IsFinite(attitude.BurstRateEmaRadPerS.X)
        && !FMath::IsFinite(attitude.BurstRateEmaRadPerS.Y) && !FMath::IsFinite(attitude.BurstRateEmaRadPerS.Z));
    TestTrue(TEXT("the fragment's BurstThrustLocalG starts NaN"), !FMath::IsFinite(attitude.BurstThrustLocalG.X)
        && !FMath::IsFinite(attitude.BurstThrustLocalG.Y) && !FMath::IsFinite(attitude.BurstThrustLocalG.Z));
    TestTrue(TEXT("an unset translation smoother seeds from the raw thrust"),
        SOLThruster::SmoothBurstThrustByWeight(attitude.BurstThrustLocalG, FVector3f(0.0f, 0.4f, -0.2f),
            SOLThruster::BurstSmoothingWeight(dt60, tauS)) == FVector3f(0.0f, 0.4f, -0.2f));
    return true;
}

// Test-after (part 55g): a Full ship's rotation commands as the Collect pass composes them (SDD 55 section 4.4, Q16):
// SmoothAngularAccelByWeight on the AI's rate at 60 fps, then SetShipRotationBursts; a yaw turn's start fires +yaw,
// a steady turn is quiet, its stop fires -yaw (the paired couple), the other axes stay 0, the translation fields are
// kept; an already-turning ship (promotion, respawn, time jump: the state unset) shows no puff on its first sample
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustRotationCommandsTest, "SOLTest.NpcThrust.RotationCommands",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A yaw turn's start, steady middle and stop through the Collect composition
bool FSOLNpcThrustRotationCommandsTest::RunTest(const FString& /*parameters*/)
{
    const double dtS = 1.0 / 60.0;
    const double tauS = SOL::Thruster::BURST_SMOOTHING_TAU_S;
    const double weight = SOLThruster::BurstSmoothingWeight(dtS, tauS);
    const double accel = SOL::Thruster::BURST_ROT_REF_YAW_RADPS2;   // A full-authority yaw turn
    const FVector3f unset(std::numeric_limits<float>::quiet_NaN());

    // Composes one frame as Collect does: step the smoother, then the rotation fields beside the translation ones
    const auto frame = [dtS, tauS, weight](FVector3f& ema, const FVector3f& rate)
    {
        const FSOLAngularAccelStep step = SOLThruster::SmoothAngularAccelByWeight(ema, rate, dtS, tauS, weight);
        ema = step.RateEmaRadPerS;
        FSOLBurstInstance commands;
        commands.Reverse = 0.5f;
        commands.Lateral = -0.25f;
        SOLThruster::SetShipRotationBursts(commands, step.AccelRadPerS2);
        return commands;
    };

    // Seed: a ship already turning at 0.5 rad/s shows no puff on its first sample
    FVector3f ema = unset;
    const FSOLBurstInstance seeded = frame(ema, FVector3f(0.0f, 0.0f, 0.5f));
    TestTrue(TEXT("seed: no rotation puff on the first sample"), seeded.Roll == 0.0f && seeded.Pitch == 0.0f
        && seeded.Yaw == 0.0f);
    TestTrue(TEXT("seed: the state takes the rate"), ema == FVector3f(0.0f, 0.0f, 0.5f));
    TestTrue(TEXT("translation fields kept"), seeded.Reverse == 0.5f && seeded.Lateral == -0.25f
        && seeded.Vertical == 0.0f);

    // A turn from rest: 0.3 s ramp up at the reference, 1.0 s steady, 0.3 s ramp down
    ema = FVector3f::ZeroVector;
    double yawRate = 0.0;
    float startMax = 0.0f;
    float steadyMaxAbs = 1.0f;
    float stopMin = 0.0f;
    bool bOtherAxesQuiet = true;
    constexpr int32 RAMP_FRAMES = 18;
    constexpr int32 STEADY_FRAMES = 60;
    for (int32 index = 0; index < RAMP_FRAMES + STEADY_FRAMES + RAMP_FRAMES; ++index)
    {
        const bool bStart = index < RAMP_FRAMES;
        const bool bStop = index >= RAMP_FRAMES + STEADY_FRAMES;
        yawRate += bStart ? accel * dtS : bStop ? -accel * dtS : 0.0;
        const FSOLBurstInstance commands = frame(ema, FVector3f(0.0f, 0.0f, static_cast<float>(yawRate)));
        bOtherAxesQuiet &= commands.Roll == 0.0f && commands.Pitch == 0.0f;
        startMax = bStart ? FMath::Max(startMax, commands.Yaw) : startMax;
        stopMin = bStop ? FMath::Min(stopMin, commands.Yaw) : stopMin;
        if (index == RAMP_FRAMES + STEADY_FRAMES - 1)
        {
            steadyMaxAbs = FMath::Abs(commands.Yaw);           // After 1.0 s steady
        }
    }
    TestTrue(FString::Printf(TEXT("turn start fires +yaw (max %.4f)"), startMax), startMax > 0.9f);
    TestTrue(FString::Printf(TEXT("steady turn quiet (%.6f)"), steadyMaxAbs), steadyMaxAbs == 0.0f);
    TestTrue(FString::Printf(TEXT("turn stop fires -yaw (min %.4f)"), stopMin), stopMin < -0.9f);
    TestTrue(TEXT("roll and pitch stay quiet"), bOtherAxesQuiet);

    // A re-seed in the middle of the turn's start (a time jump unsets the state): no puff on that sample
    ema = FVector3f(0.0f, 0.0f, 0.2f);
    FVector3f reseeded = unset;
    const FSOLBurstInstance stepped = frame(ema, FVector3f(0.0f, 0.0f, 0.25f));
    const FSOLBurstInstance afterReseed = frame(reseeded, FVector3f(0.0f, 0.0f, 0.25f));
    TestTrue(TEXT("a stepped turn start puffs"), stepped.Yaw > 0.0f);
    TestTrue(TEXT("the re-seeded sample does not"), afterReseed.Yaw == 0.0f);
    return true;
}

// Test-after (review fix H1, written by the implementer with the fix; its oracle is physical, not the production
// formula): a Full NPC's AI attitude and rate are right-handed ecliptic axes, its hull is drawn mirrored into Unreal
// axes (SOLNpcAi::HullDrawRotation of the EclipticToUnreal heading and top). For every AI axis and sense, the AI's own
// integrator (SOLNewtonian::StepNewtonian, no torque) turns the attitude; the drawn hull's actual turn is read from the
// two drawn bases as a rotation vector; the rate converted for the bursts (SOLThruster::NpcDrawnHullRate) spun up from
// rest fires jets whose torque, port x (-gas) from the jet table, must turn the drawn hull the way it actually turns
// (torque and turn both numeric pseudo-vectors in the same Unreal coordinates, so no sign convention enters).
// Plus the literal mapping (-roll, pitch, -yaw) and an AI yaw that visibly swings the drawn nose to the hull's left
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustDrawnRotationSenseTest, "SOLTest.NpcThrust.DrawnRotationSense",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The AI rate's conversion against the drawn hull's turn and the fired couples' torque
bool FSOLNpcThrustDrawnRotationSenseTest::RunTest(const FString& /*parameters*/)
{
    // The literal mapping
    TestTrue(TEXT("literal: (0.3, 0.5, 0.7) -> (-0.3, 0.5, -0.7)"),
        SOLThruster::NpcDrawnHullRate(FVector3d(0.3, 0.5, 0.7)) == FVector3f(-0.3f, 0.5f, -0.7f));

    // Returns the drawn hull rotation (Unreal axes) of an AI attitude, as the renderer builds it (faction 1: no mesh
    // axis fix)
    const auto drawn = [](const FQuat4d& attitude)
    {
        return FQuat4d(SOLNpcAi::HullDrawRotation(SOLRender::EclipticToUnreal(attitude.GetForwardVector()),
            SOLRender::EclipticToUnreal(attitude.GetUpVector()), 1));
    };
    const FQuat4d start = FQuat4d(FVector3d(0.3, -0.5, 0.8).GetSafeNormal(), 0.7);
    const double dtS = 0.01;
    const double rateRadPerS = 0.2;                         // Under every rate limit of the default envelope
    const float minImpulse = static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE);
    int32 checkedJets = 0;
    for (int32 axis = 0; axis < 3; ++axis)
    {
        for (const double sense : { 1.0, -1.0 })
        {
            // The AI's own step turns its attitude by its rate (zero torque, zero thrust)
            FSOLShipState state;
            state.Orientation = start;
            state.AngularVelocityRadPerS = FVector3d::ZeroVector;
            state.AngularVelocityRadPerS[axis] = sense * rateRadPerS;
            const FSOLShipState next = SOLNewtonian::StepNewtonian(state, FSOLNewtonianCommand(),
                FSOLThrustEnvelope(), FVector3d::ZeroVector, dtS);

            // The drawn hull's actual turn, a rotation vector in its own local axes (numeric, Unreal coordinates)
            FQuat4d delta = drawn(start).Inverse() * drawn(next.Orientation);
            if (delta.W < 0.0)
            {
                delta = FQuat4d(-delta.X, -delta.Y, -delta.Z, -delta.W);
            }
            const FVector3d turn = delta.ToRotationVector() / dtS;
            const FString label = FString::Printf(TEXT("AI axis %d sense %+.0f"), axis, sense);
            TestTrue(label + TEXT(": the drawn hull turns about one local axis"),
                FMath::Abs(turn[axis]) > 0.99 * rateRadPerS && FMath::Abs(turn[(axis + 1) % 3]) < 1.0e-3
                && FMath::Abs(turn[(axis + 2) % 3]) < 1.0e-3);

            // The converted rate spun up from rest over 0.1 s: the fired jets' torque must spin the drawn hull the
            // way it turns (the couple pushes the hull into the turn)
            const FVector3f converted = SOLThruster::NpcDrawnHullRate(state.AngularVelocityRadPerS);
            FSOLBurstInstance commands;
            SOLThruster::SetShipRotationBursts(commands, converted / 0.1f);
            for (const ESOLBurstHull hull : { ESOLBurstHull::NpcCone, ESOLBurstHull::NpcBox })
            {
                int32 fired = 0;
                for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
                {
                    if (!(SOLThruster::JetIntensity(jet, commands, minImpulse) > 0.0f))
                    {
                        continue;
                    }
                    const FVector3d torque = FVector3d::CrossProduct(SOLThruster::BurstJetPortM(hull, jet),
                        -FVector3d(SOLThruster::BurstJetGasDir(jet)));
                    TestTrue(FString::Printf(TEXT("%s hull %d jet %d: its torque %s turns the drawn hull's way %s"),
                        *label, static_cast<int32>(hull), jet, *torque.ToString(), *turn.ToString()),
                        FVector3d::DotProduct(torque, turn) > 0.0);
                    ++fired;
                    ++checkedJets;
                }
                TestTrue(FString::Printf(TEXT("%s hull %d: a couple fires (%d jets)"), *label,
                    static_cast<int32>(hull), fired), fired >= 2);
            }
        }
    }
    TestTrue(FString::Printf(TEXT("jets checked: %d"), checkedJets), checkedJets >= 2 * 2 * 3 * 2);

    // A visible case: an AI yaw of +0.2 rad/s swings the nose toward ecliptic +Y (the AI's left); the drawn nose moves
    // toward the drawn hull's local -Y (its left, Y being right), so the converted yaw is negative
    FSOLShipState yawing;
    yawing.Orientation = FQuat4d::Identity;
    yawing.AngularVelocityRadPerS = FVector3d(0.0, 0.0, rateRadPerS);
    const FSOLShipState yawed = SOLNewtonian::StepNewtonian(yawing, FSOLNewtonianCommand(), FSOLThrustEnvelope(),
        FVector3d::ZeroVector, dtS);
    TestTrue(TEXT("AI yaw +: the ecliptic nose gains +Y"), yawed.Orientation.GetForwardVector().Y > 0.0);
    const FQuat4d drawnStart = drawn(yawing.Orientation);
    const FVector3d noseMove = SOLRender::EclipticToUnreal(yawed.Orientation.GetForwardVector())
        - SOLRender::EclipticToUnreal(yawing.Orientation.GetForwardVector());
    TestTrue(TEXT("AI yaw +: the drawn nose moves to the drawn hull's left (local -Y)"),
        FVector3d::DotProduct(noseMove, drawnStart.GetRightVector()) < 0.0);
    TestTrue(TEXT("AI yaw +: the converted yaw is negative"),
        SOLThruster::NpcDrawnHullRate(yawing.AngularVelocityRadPerS).Z < 0.0f);
    return true;
}

// Test-after (review fix M5, user decision 2026-11-28: puffs hidden above 1x warp, like the space dust): the gate is
// shown at 1x and below, hidden at 2x, 10x and any non-finite factor
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLNpcThrustBurstsAtWarpTest, "SOLTest.NpcThrust.BurstsAtWarp",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The time-warp gate of the gas bursts at literal factors
bool FSOLNpcThrustBurstsAtWarpTest::RunTest(const FString& /*parameters*/)
{
    TestTrue(TEXT("1x: shown"), SOLThruster::BurstsShownAtWarp(1.0));
    TestTrue(TEXT("0.5x: shown"), SOLThruster::BurstsShownAtWarp(0.5));
    TestFalse(TEXT("2x: hidden"), SOLThruster::BurstsShownAtWarp(2.0));
    TestFalse(TEXT("10x: hidden"), SOLThruster::BurstsShownAtWarp(10.0));
    TestFalse(TEXT("NaN: hidden"), SOLThruster::BurstsShownAtWarp(NPCTHRUST_NAN));
    TestFalse(TEXT("inf: hidden"), SOLThruster::BurstsShownAtWarp(NPCTHRUST_INF));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
