/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Traffic/SOLLaneNetworkMath.h"
#include "Visuals/SOLThrusterMath.h"
#include "Visuals/SOLThrusterMirror.h"
#include "SOLConstants.h"

#include "Misc/AutomationTest.h"

#include <cmath>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Tests for the issue #55 thruster gas bursts (SDD 55 sections 4.2-4.9). Group A (translation, shared look, layout and
// packing: cases A1-A14, part 55a) and group R (rotation, cases R1-R8, part 55c) were written against the test
// contract Docs/Plans/55-thruster-gas-bursts-contract.md before the production code existed (test first, spec only),
// one automation test per case. The later tests are not: FastPath, NpcBurstGate, NpcHasBurstCommands and the cases
// marked "test-after" were written after the code they check (each says so above its RunTest). Tolerances follow
// the contract: 1e-6 absolute on strengths, alphas, intensities and floats, 1e-9 relative on double weights, 1e-5 relative on float vectors, exact equality on
// packed integers, unless a case states otherwise. Hull frame: X nose, Y right, Z top. Indices and sizes come from the
// constant names (SOL::ThrusterMaterialParams::CUSTOM_*, CUSTOM_DATA_FLOATS, SOL::Thruster::BURST_JET_COUNT); the
// thresholds, time constants and minimum impulses are passed as arguments, so tuning them does not touch this file.

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    constexpr double THRUSTER_BURST_TOL = 1.0e-6;                   // Strengths, alphas, intensities, floats
    constexpr double THRUSTER_BURST_WEIGHT_REL = 1.0e-9;            // Double weights, relative
    constexpr double THRUSTER_BURST_STEP_REL = 1.0e-4;              // Float accumulation over EMA steps, relative
    constexpr double THRUSTER_BURST_G0 = 9.80665;
    constexpr double THRUSTER_BURST_NAN = std::numeric_limits<double>::quiet_NaN();
    constexpr double THRUSTER_BURST_INF = std::numeric_limits<double>::infinity();
    constexpr float THRUSTER_BURST_NAN_F = std::numeric_limits<float>::quiet_NaN();
    constexpr float THRUSTER_BURST_INF_F = std::numeric_limits<float>::infinity();
    constexpr double THRUSTER_BURST_HULL_M = 30.0;                  // The A4 / A11 NPC hull
    constexpr double THRUSTER_BURST_FOCAL_PX = 960.0;

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a value lies within an absolute tolerance of the expected value (NaN fails)
    void ThrusterBurstExpectNear(FAutomationTestBase& test, const TCHAR* what, const double actual,
        const double expected, const double tolerance)
    {
        test.TestTrue(FString::Printf(TEXT("%s: %.12g, expected %.12g"), what, actual, expected),
            FMath::Abs(actual - expected) <= tolerance);
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a value lies within a relative tolerance of the expected value (NaN fails)
    void ThrusterBurstExpectRel(FAutomationTestBase& test, const TCHAR* what, const double actual,
        const double expected, const double relTolerance)
    {
        test.TestTrue(FString::Printf(TEXT("%s: %.15g, expected %.15g"), what, actual, expected),
            FMath::Abs(actual - expected) <= relTolerance * FMath::Abs(expected));
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a float equals the expected integer value exactly
    void ThrusterBurstExpectExact(FAutomationTestBase& test, const TCHAR* what, const float actual,
        const double expected)
    {
        test.TestTrue(FString::Printf(TEXT("%s: %.3f, expected %.1f exactly"), what, static_cast<double>(actual),
            expected), static_cast<double>(actual) == expected);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a burst command set from its six fields
    FSOLBurstInstance ThrusterBurstMake(const float reverse, const float lateral, const float vertical,
        const float roll = 0.0f, const float pitch = 0.0f, const float yaw = 0.0f)
    {
        FSOLBurstInstance commands;
        commands.Reverse = reverse;
        commands.Lateral = lateral;
        commands.Vertical = vertical;
        commands.Roll = roll;
        commands.Pitch = pitch;
        commands.Yaw = yaw;
        return commands;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the A4 commands, TranslationBursts((-1.5, 1.0, -0.5), 0.05, 1.5) written out as literals
    FSOLBurstInstance ThrusterBurstA4Commands()
    {
        return ThrusterBurstMake(1.0f, 0.6551724137931034f, -0.3103448275862069f);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when all six fields of two burst sets agree within a tolerance (NaN never agrees)
    bool ThrusterBurstSame(const FSOLBurstInstance& a, const FSOLBurstInstance& b, const double tolerance)
    {
        const float fieldsA[6] = { a.Reverse, a.Lateral, a.Vertical, a.Roll, a.Pitch, a.Yaw };
        const float fieldsB[6] = { b.Reverse, b.Lateral, b.Vertical, b.Roll, b.Pitch, b.Yaw };
        for (int32 field = 0; field < 6; ++field)
        {
            if (!(FMath::Abs(static_cast<double>(fieldsA[field]) - static_cast<double>(fieldsB[field])) <= tolerance))
            {
                return false;
            }
        }
        return true;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when all six fields of a burst set are exactly 0
    bool ThrusterBurstAllZero(const FSOLBurstInstance& value)
    {
        return value.Reverse == 0.0f && value.Lateral == 0.0f && value.Vertical == 0.0f && value.Roll == 0.0f
            && value.Pitch == 0.0f && value.Yaw == 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a burst set equals the expected one within THRUSTER_BURST_TOL, printing both
    void ThrusterBurstExpectSame(FAutomationTestBase& test, const TCHAR* what, const FSOLBurstInstance& actual,
        const FSOLBurstInstance& expected)
    {
        test.TestTrue(FString::Printf(TEXT("%s: (%.9g, %.9g, %.9g, %.9g, %.9g, %.9g), expected (%.9g, %.9g, %.9g, "
            "%.9g, %.9g, %.9g)"), what, actual.Reverse, actual.Lateral, actual.Vertical, actual.Roll, actual.Pitch,
            actual.Yaw, expected.Reverse, expected.Lateral, expected.Vertical, expected.Roll, expected.Pitch,
            expected.Yaw), ThrusterBurstSame(actual, expected, THRUSTER_BURST_TOL));
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a burst set is all zero, printing it
    void ThrusterBurstExpectZero(FAutomationTestBase& test, const TCHAR* what, const FSOLBurstInstance& actual)
    {
        test.TestTrue(FString::Printf(TEXT("%s: (%.9g, %.9g, %.9g, %.9g, %.9g, %.9g), expected all 0"), what,
            actual.Reverse, actual.Lateral, actual.Vertical, actual.Roll, actual.Pitch, actual.Yaw),
            ThrusterBurstAllZero(actual));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when two plume instances agree in all three fields within a tolerance
    bool ThrusterBurstPlumeSame(const FSOLPlumeInstance& a, const FSOLPlumeInstance& b, const double tolerance)
    {
        return FMath::Abs(static_cast<double>(a.Colour) - static_cast<double>(b.Colour)) <= tolerance
            && FMath::Abs(static_cast<double>(a.Brightness) - static_cast<double>(b.Brightness)) <= tolerance
            && FMath::Abs(static_cast<double>(a.LengthM) - static_cast<double>(b.LengthM)) <= tolerance;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when a plume instance is all zero
    bool ThrusterBurstPlumeZero(const FSOLPlumeInstance& plume)
    {
        return plume.Colour == 0.0f && plume.Brightness == 0.0f && plume.LengthM == 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a float 4-vector equals (x, y, z, w) within an absolute tolerance
    void ThrusterBurstExpectVec4(FAutomationTestBase& test, const TCHAR* what, const FVector4f& actual,
        const double x, const double y, const double z, const double w, const double tolerance)
    {
        const bool bNear = FMath::Abs(static_cast<double>(actual.X) - x) <= tolerance
            && FMath::Abs(static_cast<double>(actual.Y) - y) <= tolerance
            && FMath::Abs(static_cast<double>(actual.Z) - z) <= tolerance
            && FMath::Abs(static_cast<double>(actual.W) - w) <= tolerance;
        test.TestTrue(FString::Printf(TEXT("%s: (%.9g, %.9g, %.9g, %.9g), expected (%.9g, %.9g, %.9g, %.9g)"), what,
            actual.X, actual.Y, actual.Z, actual.W, x, y, z, w), bNear);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the A1 smoother after n steps of dt from a start value toward a fixed current value
    FVector3f ThrusterBurstSmoothSteps(const FVector3f& start, const FVector3f& current, const int32 steps,
        const double dtS, const double tauS)
    {
        FVector3f value = start;
        for (int32 step = 0; step < steps; ++step)
        {
            value = SOLThruster::SmoothBurstThrust(value, current, dtS, tauS);
        }
        return value;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the A12 puff life lerp(0.15, 0.4, saturate(u)) as the contract writes it (independent of PuffLifetimeS)
    double ThrusterBurstLifeS(const double strength)
    {
        return 0.15 + (0.4 - 0.15) * FMath::Clamp(strength, 0.0, 1.0);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the A12 burst vector (max opacity, pulse Hz, pulse depth, jet phase step)
    FVector4f ThrusterBurstOpacityVector()
    {
        return FVector4f(0.25f, 9.0f, 0.35f, 0.41421356237309515f);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the A12 life vector (min s, max s, minimum impulse, pulse gate)
    FVector4f ThrusterBurstLifeVector(const float gate)
    {
        return FVector4f(0.15f, 0.4f, 0.0f, gate);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns BurstOpacity with the emission time at emissionS: timeS = emissionS + t x life(u)
    double ThrusterBurstOpacityAt(const double t, const double radial, const double pixelAlpha, const double strength,
        const double noise, const double jetPhase, const double emissionS, const float gate)
    {
        const double timeS = emissionS + t * ThrusterBurstLifeS(strength);
        const FVector4f interp0(static_cast<float>(t), static_cast<float>(radial), static_cast<float>(pixelAlpha),
            static_cast<float>(strength));
        return static_cast<double>(SOLThrusterMirror::BurstOpacity(interp0, static_cast<float>(noise),
            static_cast<float>(jetPhase), static_cast<float>(timeS), ThrusterBurstOpacityVector(),
            ThrusterBurstLifeVector(gate)));
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstSmoothingTest, "SOLTest.ThrusterBurst.Smoothing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A1: the EMA weight 1 - exp(-dt / tau) at tau 0.1 and its edge cases, frame-rate independent steps toward a held
// thrust and decay from one, the dt 0 and hitch steps, and non-finite samples
bool FSOLThrusterBurstSmoothingTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double tau = 0.1;

    // The weight at tau 0.1
    ThrusterBurstExpectRel(*this, TEXT("weight dt 1/60"), BurstSmoothingWeight(1.0 / 60.0, tau),
        0.15351827510938587, THRUSTER_BURST_WEIGHT_REL);
    ThrusterBurstExpectRel(*this, TEXT("weight dt 1/30"), BurstSmoothingWeight(1.0 / 30.0, tau),
        0.28346868942621073, THRUSTER_BURST_WEIGHT_REL);
    ThrusterBurstExpectRel(*this, TEXT("weight dt 1/120"), BurstSmoothingWeight(1.0 / 120.0, tau),
        0.07995558537067671, THRUSTER_BURST_WEIGHT_REL);
    ThrusterBurstExpectRel(*this, TEXT("weight dt 0.1"), BurstSmoothingWeight(0.1, tau), 0.6321205588285577,
        THRUSTER_BURST_WEIGHT_REL);
    ThrusterBurstExpectRel(*this, TEXT("weight dt 0.25"), BurstSmoothingWeight(0.25, tau), 0.9179150013761012,
        THRUSTER_BURST_WEIGHT_REL);
    ThrusterBurstExpectRel(*this, TEXT("weight dt 1.0"), BurstSmoothingWeight(1.0, tau), 0.9999546000702375,
        THRUSTER_BURST_WEIGHT_REL);

    // Edge cases of dt (tau 0.1) and of tau (dt 1/60)
    TestTrue(TEXT("weight dt 0 is 0"), BurstSmoothingWeight(0.0, tau) == 0.0);
    TestTrue(TEXT("weight dt negative is 0"), BurstSmoothingWeight(-0.1, tau) == 0.0);
    TestTrue(TEXT("weight dt NaN is 0"), BurstSmoothingWeight(THRUSTER_BURST_NAN, tau) == 0.0);
    TestTrue(TEXT("weight dt +inf is 1"), BurstSmoothingWeight(THRUSTER_BURST_INF, tau) == 1.0);
    TestTrue(TEXT("weight tau 0 is 1 (no smoothing)"), BurstSmoothingWeight(1.0 / 60.0, 0.0) == 1.0);
    TestTrue(TEXT("weight tau negative is 1"), BurstSmoothingWeight(1.0 / 60.0, -0.1) == 1.0);
    TestTrue(TEXT("weight tau NaN is 1"), BurstSmoothingWeight(1.0 / 60.0, THRUSTER_BURST_NAN) == 1.0);
    TestTrue(TEXT("weight tau +inf is 0"), BurstSmoothingWeight(1.0 / 60.0, THRUSTER_BURST_INF) == 0.0);

    // A step from zero to (0, g0, 0): frame-rate independent at 0.1 s
    const FVector3f zero = FVector3f::ZeroVector;
    const FVector3f held(0.0f, static_cast<float>(THRUSTER_BURST_G0), 0.0f);
    const FVector3f oneStep = ThrusterBurstSmoothSteps(zero, held, 1, 1.0 / 60.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("1 step of 1/60: Y"), oneStep.Y, 1.505499992601459, THRUSTER_BURST_STEP_REL);
    const FVector3f twoSteps = ThrusterBurstSmoothSteps(zero, held, 2, 1.0 / 60.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("2 steps of 1/60: Y"), twoSteps.Y, 2.779878223161549,
        THRUSTER_BURST_STEP_REL);
    const FVector3f sixSteps = ThrusterBurstSmoothSteps(zero, held, 6, 1.0 / 60.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("6 steps of 1/60 (0.1 s): Y"), sixSteps.Y, 6.198985078236073,
        THRUSTER_BURST_STEP_REL);
    const FVector3f threeSteps30 = ThrusterBurstSmoothSteps(zero, held, 3, 1.0 / 30.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("3 steps of 1/30 (0.1 s): Y"), threeSteps30.Y, 6.198985078236074,
        THRUSTER_BURST_STEP_REL);
    const FVector3f fiveSteps30 = ThrusterBurstSmoothSteps(zero, held, 5, 1.0 / 30.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("5 steps of 1/30: Y"), fiveSteps30.Y, 7.9544130694330235,
        THRUSTER_BURST_STEP_REL);
    TestTrue(TEXT("the step leaves X and Z at 0"), oneStep.X == 0.0f && oneStep.Z == 0.0f && sixSteps.X == 0.0f
        && sixSteps.Z == 0.0f && fiveSteps30.X == 0.0f && fiveSteps30.Z == 0.0f);

    // Decay from (g0, 0, 0) toward zero
    const FVector3f decayStart(static_cast<float>(THRUSTER_BURST_G0), 0.0f, 0.0f);
    const FVector3f decayed = ThrusterBurstSmoothSteps(decayStart, zero, 6, 1.0 / 60.0, tau);
    ThrusterBurstExpectRel(*this, TEXT("decay 6 steps of 1/60: X = g0 e^-1"), decayed.X, 3.607664921763926,
        THRUSTER_BURST_STEP_REL);

    // dt 0 holds the previous value; a 2 s hitch lands on the current one
    const FVector3f previous(1.0f, 2.0f, 3.0f);
    const FVector3f current(4.0f, -5.0f, 6.0f);
    TestTrue(TEXT("dt 0 returns previous unchanged"), SmoothBurstThrust(previous, current, 0.0, tau) == previous);
    const FVector3f hitch = SmoothBurstThrust(previous, current, 2.0, tau);
    TestTrue(FString::Printf(TEXT("dt 2.0 within 1e-6 relative of current: (%.9g, %.9g, %.9g)"), hitch.X, hitch.Y,
        hitch.Z), FMath::Abs(hitch.X - current.X) <= 1.0e-6f * FMath::Abs(current.X)
        && FMath::Abs(hitch.Y - current.Y) <= 1.0e-6f * FMath::Abs(current.Y)
        && FMath::Abs(hitch.Z - current.Z) <= 1.0e-6f * FMath::Abs(current.Z));

    // Non-finite samples: a bad current is ignored, a bad previous takes the current, both bad give zero
    const FVector3f nanCurrent(THRUSTER_BURST_NAN_F, -5.0f, 6.0f);
    const FVector3f infCurrent(4.0f, THRUSTER_BURST_INF_F, 6.0f);
    const FVector3f nanPrevious(1.0f, THRUSTER_BURST_NAN_F, 3.0f);
    const FVector3f infPrevious(1.0f, 2.0f, -THRUSTER_BURST_INF_F);
    TestTrue(TEXT("NaN in current: previous unchanged"),
        SmoothBurstThrust(previous, nanCurrent, 1.0 / 60.0, tau) == previous);
    TestTrue(TEXT("inf in current: previous unchanged"),
        SmoothBurstThrust(previous, infCurrent, 1.0 / 60.0, tau) == previous);
    TestTrue(TEXT("NaN in previous, finite current: current"),
        SmoothBurstThrust(nanPrevious, current, 1.0 / 60.0, tau) == current);
    TestTrue(TEXT("-inf in previous, finite current: current"),
        SmoothBurstThrust(infPrevious, current, 1.0 / 60.0, tau) == current);
    TestTrue(TEXT("both non-finite: zero"),
        SmoothBurstThrust(nanPrevious, infCurrent, 1.0 / 60.0, tau) == FVector3f::ZeroVector);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstTranslationBurstsTest, "SOLTest.ThrusterBurst.TranslationBursts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A2: the translation strengths of a hull-frame thrust (Reverse from -X, Lateral and Vertical signed), ramped from
// minG to refG and clamped, no burst for forward thrust, a non-finite axis zeroed alone, rotation fields 0
bool FSOLThrusterBurstTranslationBurstsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const float minG = 0.05f;
    const float refG = 1.5f;

    ThrusterBurstExpectSame(*this, TEXT("(-1.5, 1.0, -0.5) G"), TranslationBursts(FVector3f(-1.5f, 1.0f, -0.5f), minG,
        refG), ThrusterBurstMake(1.0f, 0.6551724137931034f, -0.3103448275862069f));
    ThrusterBurstExpectZero(*this, TEXT("(2, 0, 0): pure forward, no burst"),
        TranslationBursts(FVector3f(2.0f, 0.0f, 0.0f), minG, refG));
    ThrusterBurstExpectZero(*this, TEXT("(0.04, -0.04, 0.05): under the ramp"),
        TranslationBursts(FVector3f(0.04f, -0.04f, 0.05f), minG, refG));
    ThrusterBurstExpectZero(*this, TEXT("(-0.05, 0.05, -0.05): exactly minG gives 0"),
        TranslationBursts(FVector3f(-0.05f, 0.05f, -0.05f), minG, refG));
    ThrusterBurstExpectSame(*this, TEXT("(-1, -2, 3): clamped"), TranslationBursts(FVector3f(-1.0f, -2.0f, 3.0f), minG,
        refG), ThrusterBurstMake(0.6551724137931034f, -1.0f, 1.0f));

    // Sign rule
    const FSOLBurstInstance right = TranslationBursts(FVector3f(0.0f, 0.5f, 0.0f), minG, refG);
    const FSOLBurstInstance left = TranslationBursts(FVector3f(0.0f, -0.5f, 0.0f), minG, refG);
    const FSOLBurstInstance up = TranslationBursts(FVector3f(0.0f, 0.0f, 0.5f), minG, refG);
    const FSOLBurstInstance down = TranslationBursts(FVector3f(0.0f, 0.0f, -0.5f), minG, refG);
    TestTrue(TEXT("+Y thrust: Lateral > 0, Reverse and Vertical 0"), right.Lateral > 0.0f && right.Reverse == 0.0f
        && right.Vertical == 0.0f);
    TestTrue(TEXT("-Y thrust: Lateral < 0, Reverse and Vertical 0"), left.Lateral < 0.0f && left.Reverse == 0.0f
        && left.Vertical == 0.0f);
    TestTrue(TEXT("+Z thrust: Vertical > 0, Reverse and Lateral 0"), up.Vertical > 0.0f && up.Reverse == 0.0f
        && up.Lateral == 0.0f);
    TestTrue(TEXT("-Z thrust: Vertical < 0, Reverse and Lateral 0"), down.Vertical < 0.0f && down.Reverse == 0.0f
        && down.Lateral == 0.0f);
    TestTrue(TEXT("translation never writes rotation"), right.Roll == 0.0f && right.Pitch == 0.0f
        && right.Yaw == 0.0f && up.Roll == 0.0f && up.Pitch == 0.0f && up.Yaw == 0.0f);

    // A non-finite component zeroes only its own axis
    ThrusterBurstExpectSame(*this, TEXT("(NaN, 1.0, 0)"), TranslationBursts(FVector3f(THRUSTER_BURST_NAN_F, 1.0f,
        0.0f), minG, refG), ThrusterBurstMake(0.0f, 0.6551724137931034f, 0.0f));
    ThrusterBurstExpectSame(*this, TEXT("(-1.0, inf, -1.0)"), TranslationBursts(FVector3f(-1.0f, THRUSTER_BURST_INF_F,
        -1.0f), minG, refG), ThrusterBurstMake(0.6551724137931034f, 0.0f, -0.6551724137931034f));
    ThrusterBurstExpectSame(*this, TEXT("(-1.5, 1.0, -inf)"), TranslationBursts(FVector3f(-1.5f, 1.0f,
        -THRUSTER_BURST_INF_F), minG, refG), ThrusterBurstMake(1.0f, 0.6551724137931034f, 0.0f));

    // The ramp is a parameter
    ThrusterBurstExpectSame(*this, TEXT("minG 0.1, refG 0.6, (0, 0.35, 0)"), TranslationBursts(FVector3f(0.0f, 0.35f,
        0.0f), 0.1f, 0.6f), ThrusterBurstMake(0.0f, 0.5f, 0.0f));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMixTranslationTest, "SOLTest.ThrusterBurst.MixTranslation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A3: the per-jet intensities of translation commands (rotation 0), the minimum impulse, clamped and NaN
// commands, JetIntensity against MixJets, out-of-range jets and short or empty output views
bool FSOLThrusterBurstMixTranslationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const FSOLBurstInstance commands = ThrusterBurstMake(0.6f, 0.4f, -0.7f);
    const float expected[jetCount] = { 0.6f, 0.6f, 0.4f, 0.0f, 0.4f, 0.0f, 0.0f, 0.7f, 0.0f, 0.7f, 0.0f, 0.0f, 0.0f,
        0.0f };
    const float expectedMinImpulse[jetCount] = { 0.6f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7f, 0.0f, 0.7f, 0.0f,
        0.0f, 0.0f, 0.0f };

    // MixJets and JetIntensity on the first commands, with minimum impulse 0 and 0.5
    TArray<float> mixed;
    mixed.Init(-7.0f, jetCount);
    MixJets(commands, 0.0f, TArrayView<float>(mixed));
    TArray<float> mixedMinImpulse;
    mixedMinImpulse.Init(-7.0f, jetCount);
    MixJets(commands, 0.5f, TArrayView<float>(mixedMinImpulse));
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("MixJets jet %d"), jet), mixed[jet], expected[jet],
            THRUSTER_BURST_TOL);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetIntensity jet %d"), jet),
            JetIntensity(jet, commands, 0.0f), expected[jet], THRUSTER_BURST_TOL);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("MixJets jet %d, minImpulse 0.5"), jet),
            mixedMinImpulse[jet], expectedMinImpulse[jet], THRUSTER_BURST_TOL);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetIntensity jet %d, minImpulse 0.5"), jet),
            JetIntensity(jet, commands, 0.5f), expectedMinImpulse[jet], THRUSTER_BURST_TOL);
        TestTrue(*FString::Printf(TEXT("JetIntensity equals MixJets element %d"), jet),
            JetIntensity(jet, commands, 0.0f) == mixed[jet]);
    }

    // Single-axis commands fire only their jet pairs; the roll jets 10-13 never fire for translation
    const struct
    {
        FSOLBurstInstance Commands;
        int32 JetA;
        int32 JetB;
        float Strength;
        const TCHAR* Label;
    } singles[] = {
        { ThrusterBurstMake(0.0f, -0.5f, 0.0f), 3, 5, 0.5f, TEXT("Lateral -0.5: jets 3 and 5") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.3f), 6, 8, 0.3f, TEXT("Vertical 0.3: jets 6 and 8") },
        { ThrusterBurstMake(0.8f, 0.0f, 0.0f), 0, 1, 0.8f, TEXT("Reverse 0.8: jets 0 and 1") },
        { ThrusterBurstMake(1.5f, 0.0f, 0.0f), 0, 1, 1.0f, TEXT("Reverse 1.5: jets 0 and 1 clamped to 1") },
    };
    for (const auto& single : singles)
    {
        TArray<float> out;
        out.Init(-7.0f, jetCount);
        MixJets(single.Commands, 0.0f, TArrayView<float>(out));
        bool bOnlyPair = true;
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            const float want = (jet == single.JetA || jet == single.JetB) ? single.Strength : 0.0f;
            bOnlyPair &= FMath::Abs(out[jet] - want) <= THRUSTER_BURST_TOL;
        }
        TestTrue(single.Label, bOnlyPair);
    }

    // The roll jets 10-13 never fire for any translation command
    const FSOLBurstInstance fullTranslation = ThrusterBurstMake(1.0f, -1.0f, 1.0f);
    const FSOLBurstInstance fullTranslationOther = ThrusterBurstMake(1.0f, 1.0f, -1.0f);
    for (int32 jet = 10; jet < jetCount; ++jet)
    {
        TestTrue(*FString::Printf(TEXT("roll jet %d stays dark for translation"), jet),
            JetIntensity(jet, fullTranslation, 0.0f) == 0.0f && JetIntensity(jet, fullTranslationOther, 0.0f) == 0.0f);
    }

    // MaxJetIntensity
    ThrusterBurstExpectNear(*this, TEXT("MaxJetIntensity of the first commands"), MaxJetIntensity(commands, 0.0f), 0.7,
        THRUSTER_BURST_TOL);
    TestTrue(TEXT("MaxJetIntensity with minImpulse 0.8 is 0"), MaxJetIntensity(commands, 0.8f) == 0.0f);

    // A NaN command reads as 0
    const FSOLBurstInstance nanReverse = ThrusterBurstMake(THRUSTER_BURST_NAN_F, 0.4f, 0.0f);
    TestTrue(TEXT("Reverse NaN: jets 0 and 1 at 0"), JetIntensity(0, nanReverse, 0.0f) == 0.0f
        && JetIntensity(1, nanReverse, 0.0f) == 0.0f);
    ThrusterBurstExpectNear(*this, TEXT("Reverse NaN: jet 2 still 0.4"), JetIntensity(2, nanReverse, 0.0f), 0.4,
        THRUSTER_BURST_TOL);

    // Out-of-range jets
    TestTrue(TEXT("JetIntensity(-1) is 0"), JetIntensity(-1, commands, 0.0f) == 0.0f);
    TestTrue(TEXT("JetIntensity(BURST_JET_COUNT) is 0"), JetIntensity(jetCount, commands, 0.0f) == 0.0f);

    // A short view writes only its own floats; an empty view writes nothing
    TArray<float> buffer;
    buffer.Init(-7.0f, jetCount);
    MixJets(commands, 0.0f, TArrayView<float>(buffer.GetData(), 3));
    ThrusterBurstExpectNear(*this, TEXT("short view: element 0"), buffer[0], 0.6, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("short view: element 1"), buffer[1], 0.6, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("short view: element 2"), buffer[2], 0.4, THRUSTER_BURST_TOL);
    TestTrue(TEXT("short view: element 3 keeps the sentinel"), buffer[3] == -7.0f);
    TArray<float> untouched;
    untouched.Init(-7.0f, jetCount);
    MixJets(commands, 0.0f, TArrayView<float>(untouched.GetData(), 0));
    TestTrue(TEXT("empty view: nothing written"), untouched[0] == -7.0f && untouched[1] == -7.0f);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstBurstFloatsTest, "SOLTest.ThrusterBurst.BurstFloats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A4: the ship-level gate keeps the commands while the largest jet puff is over the quality-scaled low edge (0.5
// px x scale, alpha 0 at the edge) and zeroes them at or under it; minimum impulse, clamping and bad inputs
bool FSOLThrusterBurstBurstFloatsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double hull = THRUSTER_BURST_HULL_M;
    const double focal = THRUSTER_BURST_FOCAL_PX;
    const FSOLBurstInstance commands = ThrusterBurstA4Commands();

    // Distance at scale 1
    ThrusterBurstExpectSame(*this, TEXT("d 1000 m (4.8 px): unchanged"), BurstFloats(commands, hull, 1000.0, focal, 1.0,
        0.0f), commands);
    ThrusterBurstExpectSame(*this, TEXT("d 5000 m (0.96 px): unchanged"), BurstFloats(commands, hull, 5000.0, focal,
        1.0, 0.0f), commands);
    ThrusterBurstExpectZero(*this, TEXT("d 10000 m (0.48 px): all 0"), BurstFloats(commands, hull, 10000.0, focal, 1.0,
        0.0f));

    // The quality scale moves the edge
    ThrusterBurstExpectZero(*this, TEXT("scale 10, d 1000 m (4.8 px under 5): all 0"), BurstFloats(commands, hull,
        1000.0, focal, 10.0, 0.0f));
    ThrusterBurstExpectSame(*this, TEXT("scale 2.2, d 2000 m (2.4 px over 1.1): unchanged"), BurstFloats(commands,
        hull, 2000.0, focal, 2.2, 0.0f), commands);

    // The boundary: alpha 0 at the low edge, as the shader
    const FSOLBurstInstance reverseOnly = ThrusterBurstMake(1.0f, 0.0f, 0.0f);
    ThrusterBurstExpectZero(*this, TEXT("Reverse 1, d 9600 m (exactly 0.5 px): all 0"), BurstFloats(reverseOnly, hull,
        9600.0, focal, 1.0, 0.0f));
    ThrusterBurstExpectSame(*this, TEXT("Reverse 1, d 9599 m: unchanged"), BurstFloats(reverseOnly, hull, 9599.0,
        focal, 1.0, 0.0f), reverseOnly);

    // Minimum impulse
    const FSOLBurstInstance weakLateral = ThrusterBurstMake(0.0f, 0.2f, 0.0f);
    ThrusterBurstExpectSame(*this, TEXT("Lateral 0.2, d 100 m, minImpulse 0 (9.6 px): unchanged"),
        BurstFloats(weakLateral, hull, 100.0, focal, 1.0, 0.0f), weakLateral);
    ThrusterBurstExpectZero(*this, TEXT("Lateral 0.2, d 100 m, minImpulse 0.25: all 0"), BurstFloats(weakLateral, hull,
        100.0, focal, 1.0, 0.25f));

    // Clamping and NaN commands
    ThrusterBurstExpectSame(*this, TEXT("(1.5, -2, NaN) at d 100 m: (1, -1, 0)"),
        BurstFloats(ThrusterBurstMake(1.5f, -2.0f, THRUSTER_BURST_NAN_F), hull, 100.0, focal, 1.0, 0.0f),
        ThrusterBurstMake(1.0f, -1.0f, 0.0f));

    // Bad hull length, distance and focal length give all 0
    const double badHulls[] = { 0.0, -30.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double badHull : badHulls)
    {
        ThrusterBurstExpectZero(*this, *FString::Printf(TEXT("hull %g: all 0"), badHull), BurstFloats(commands, badHull,
            1000.0, focal, 1.0, 0.0f));
    }
    const double badDistances[] = { 0.0, -1000.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double badDistance : badDistances)
    {
        ThrusterBurstExpectZero(*this, *FString::Printf(TEXT("distance %g: all 0"), badDistance), BurstFloats(commands,
            hull, badDistance, focal, 1.0, 0.0f));
    }
    const double badFocals[] = { 0.0, -960.0, THRUSTER_BURST_NAN };
    for (const double badFocal : badFocals)
    {
        ThrusterBurstExpectZero(*this, *FString::Printf(TEXT("focal %g: all 0"), badFocal), BurstFloats(commands, hull,
            1000.0, badFocal, 1.0, 0.0f));
    }

    // A bad quality scale reads as 1: the scale-1 edge (Reverse 1 kept at 9599 m, gone at 9601 m)
    const double badScales[] = { 0.0, -2.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double badScale : badScales)
    {
        ThrusterBurstExpectSame(*this, *FString::Printf(TEXT("scale %g as 1, d 9599 m: unchanged"), badScale),
            BurstFloats(reverseOnly, hull, 9599.0, focal, badScale, 0.0f), reverseOnly);
        ThrusterBurstExpectZero(*this, *FString::Printf(TEXT("scale %g as 1, d 9601 m: all 0"), badScale),
            BurstFloats(reverseOnly, hull, 9601.0, focal, badScale, 0.0f));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstPhaseTest, "SOLTest.ThrusterBurst.Phase",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A5: a ship's flicker phase frac(i x golden step) at sample indices, in [0, 1) and deterministic over a sweep, 0
// for INDEX_NONE and negative indices; the player's phase in [0, 1)
bool FSOLThrusterBurstPhaseTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(0)"), BurstPhase(0), 0.0, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(1)"), BurstPhase(1), 0.6180339887498949, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(2)"), BurstPhase(2), 0.2360679774997898, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(7)"), BurstPhase(7), 0.3262379212492643, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(1000)"), BurstPhase(1000), 0.033988749894888315,
        THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("BurstPhase(999999)"), BurstPhase(999999), 0.3707159061450511,
        THRUSTER_BURST_TOL);

    // In [0, 1) and deterministic over 0 .. 2,000,000 in steps of 997
    int32 outOfRange = 0;
    int32 notDeterministic = 0;
    int32 firstBad = INDEX_NONE;
    for (int32 index = 0; index <= 2000000; index += 997)
    {
        const float phase = BurstPhase(index);
        if (!(phase >= 0.0f && phase < 1.0f))
        {
            ++outOfRange;
            firstBad = firstBad == INDEX_NONE ? index : firstBad;
        }
        if (BurstPhase(index) != phase)
        {
            ++notDeterministic;
        }
    }
    TestTrue(*FString::Printf(TEXT("every sampled phase in [0, 1) (%d out, first index %d)"), outOfRange, firstBad),
        outOfRange == 0);
    TestTrue(*FString::Printf(TEXT("every sampled phase deterministic (%d differ)"), notDeterministic),
        notDeterministic == 0);

    TestTrue(TEXT("BurstPhase(INDEX_NONE) is 0"), BurstPhase(INDEX_NONE) == 0.0f);
    TestTrue(TEXT("BurstPhase(-5) is 0"), BurstPhase(-5) == 0.0f);
    TestTrue(TEXT("BurstPhase(INT32_MIN) is 0"), BurstPhase(std::numeric_limits<int32>::min()) == 0.0f);
    TestTrue(TEXT("PLAYER_BURST_PHASE in [0, 1)"), SOL::Thruster::PLAYER_BURST_PHASE >= 0.0
        && SOL::Thruster::PLAYER_BURST_PHASE < 1.0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstPlayerTranslationTest, "SOLTest.ThrusterBurst.PlayerTranslation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A6: the player's burst values with no angular acceleration are BurstFloats of TranslationBursts with the player
// constants, main thrust does not leak into a burst, and nothing is smoothed between calls
bool FSOLThrusterBurstPlayerTranslationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    namespace T = SOL::Thruster;
    const FVector3f noAccel = FVector3f::ZeroVector;
    const double distance = 60.0;
    const double focal = THRUSTER_BURST_FOCAL_PX;

    // Equal to the composition, field for field
    const FVector3f thrusts[] = { FVector3f(-1.5f, 0.0f, 0.0f), FVector3f(0.0f, 2.0f, 0.0f),
        FVector3f(0.0f, -2.0f, 0.0f), FVector3f(0.0f, 0.0f, 2.0f), FVector3f(0.0f, 0.0f, -2.0f),
        FVector3f(-1.0f, -2.0f, 3.0f) };
    const double scales[] = { 1.0, 10.0 };
    for (const FVector3f& thrust : thrusts)
    {
        for (const double scale : scales)
        {
            const FSOLBurstInstance expected = BurstFloats(TranslationBursts(thrust, static_cast<float>(T::BURST_MIN_G),
                static_cast<float>(T::BURST_REF_G)), T::PLAYER_HULL_LENGTH_M, distance, focal, scale,
                static_cast<float>(T::BURST_MIN_IMPULSE));
            ThrusterBurstExpectSame(*this, *FString::Printf(TEXT("thrust (%g, %g, %g), scale %g"), thrust.X, thrust.Y,
                thrust.Z, scale), PlayerBursts(thrust, noAccel, distance, focal, scale), expected);
        }
    }

    // Literal values: 53.3 px, far above the 5 px edge at scale 10
    ThrusterBurstExpectSame(*this, TEXT("(-1.5, 0, 0) at d 60 m, scale 10: Reverse 1"),
        PlayerBursts(FVector3f(-1.5f, 0.0f, 0.0f), noAccel, distance, focal, 10.0),
        ThrusterBurstMake(1.0f, 0.0f, 0.0f));
    ThrusterBurstExpectSame(*this, TEXT("(0, 2, 0) at d 60 m, scale 1: Lateral 1"),
        PlayerBursts(FVector3f(0.0f, 2.0f, 0.0f), noAccel, distance, focal, 1.0), ThrusterBurstMake(0.0f, 1.0f, 0.0f));
    ThrusterBurstExpectSame(*this, TEXT("(0, 0, -2) at d 60 m, scale 1: Vertical -1"),
        PlayerBursts(FVector3f(0.0f, 0.0f, -2.0f), noAccel, distance, focal, 1.0),
        ThrusterBurstMake(0.0f, 0.0f, -1.0f));

    // Main thrust does not leak
    ThrusterBurstExpectZero(*this, TEXT("(3, 0, 0): all 0"), PlayerBursts(FVector3f(3.0f, 0.0f, 0.0f), noAccel,
        distance, focal, 1.0));

    // No smoothing: the same inputs give the same result whatever came before
    const FSOLBurstInstance first = PlayerBursts(FVector3f(0.0f, 2.0f, 0.0f), noAccel, distance, focal, 1.0);
    PlayerBursts(FVector3f(-1.5f, 0.0f, 0.0f), noAccel, distance, focal, 1.0);
    PlayerBursts(FVector3f(0.0f, 0.0f, 2.0f), noAccel, distance, focal, 1.0);
    const FSOLBurstInstance again = PlayerBursts(FVector3f(0.0f, 2.0f, 0.0f), noAccel, distance, focal, 1.0);
    TestTrue(TEXT("no smoothing between calls"), ThrusterBurstSame(first, again, 0.0));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstShapeVectorsTest, "SOLTest.ThrusterBurst.ShapeVectors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A7: the burst shape and glow fade vectors scale their pixel edges by the quality factor (bad factors as 1),
// match MaterialVectors at 1 and follow the ribbon vanish ratio of every QualityPreset
bool FSOLThrusterBurstShapeVectorsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    namespace T = SOL::Thruster;
    const double tol = THRUSTER_BURST_TOL;
    const FSOLThrusterMaterialVectors materialVectors = SOLThrusterMirror::MaterialVectors();

    // BurstShapeVector
    ThrusterBurstExpectVec4(*this, TEXT("BurstShapeVector(1)"), BurstShapeVector(1.0), 0.12, 0.4, 0.5, 1.0, tol);
    TestTrue(TEXT("BurstShapeVector(1) equals MaterialVectors().BurstShape"),
        BurstShapeVector(1.0) == materialVectors.BurstShape);
    ThrusterBurstExpectVec4(*this, TEXT("BurstShapeVector(10)"), BurstShapeVector(10.0), 0.12, 0.4, 5.0, 10.0, tol);
    ThrusterBurstExpectVec4(*this, TEXT("BurstShapeVector(2.2)"), BurstShapeVector(2.2), 0.12, 0.4, 1.1, 2.2, tol);
    ThrusterBurstExpectVec4(*this, TEXT("BurstShapeVector(4.6)"), BurstShapeVector(4.6), 0.12, 0.4, 2.3, 4.6, tol);
    const double badScales[] = { 0.0, -2.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double badScale : badScales)
    {
        ThrusterBurstExpectVec4(*this, *FString::Printf(TEXT("BurstShapeVector(%g) as 1"), badScale),
            BurstShapeVector(badScale), 0.12, 0.4, 0.5, 1.0, tol);
    }

    // Every QualityPreset: the edges follow the ribbon vanish ratio to the reference preset
    const double referenceVanish = T::RIBBON_VANISH_PX_BY_QUALITY[SOL::NPC_TUNNEL_QUALITY_REFERENCE_PRESET];
    const double expectedLow[] = { 5.0, 2.3, 1.1, 0.5, 0.5 };
    const double expectedHigh[] = { 10.0, 4.6, 2.2, 1.0, 1.0 };
    for (int32 preset = 0; preset < 5; ++preset)
    {
        const FVector4f shape = BurstShapeVector(SOLLaneNetwork::LaneTunnelQualityScale(preset));
        const double ratio = T::RIBBON_VANISH_PX_BY_QUALITY[preset] / referenceVanish;
        ThrusterBurstExpectVec4(*this, *FString::Printf(TEXT("preset %d: the vanish ratio"), preset), shape, 0.12, 0.4,
            0.5 * ratio, 1.0 * ratio, tol);
        ThrusterBurstExpectVec4(*this, *FString::Printf(TEXT("preset %d: the listed edges"), preset), shape, 0.12, 0.4,
            expectedLow[preset], expectedHigh[preset], tol);
    }

    // GlowFadeVector
    ThrusterBurstExpectVec4(*this, TEXT("GlowFadeVector(1)"), GlowFadeVector(1.0), 0.5, 1.0, 0.0, 0.0, tol);
    TestTrue(TEXT("GlowFadeVector(1) equals MaterialVectors().GlowFade"),
        GlowFadeVector(1.0) == materialVectors.GlowFade);
    ThrusterBurstExpectVec4(*this, TEXT("GlowFadeVector(10)"), GlowFadeVector(10.0), 5.0, 10.0, 0.0, 0.0, tol);
    ThrusterBurstExpectVec4(*this, TEXT("GlowFadeVector(2.2)"), GlowFadeVector(2.2), 1.1, 2.2, 0.0, 0.0, tol);
    for (const double badScale : badScales)
    {
        ThrusterBurstExpectVec4(*this, *FString::Printf(TEXT("GlowFadeVector(%g) as 1"), badScale),
            GlowFadeVector(badScale), 0.5, 1.0, 0.0, 0.0, tol);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstGlowScaledTest, "SOLTest.ThrusterBurst.GlowScaled",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A8: PlumeInstance with a quality factor equals the 6-argument PlumeInstance at 1 and moves the glow's 0.5 px
// edge (7200 m for r_n 1.5 at f 960) to 0.5 x scale px; bad factors as 1
bool FSOLThrusterBurstGlowScaledTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double g = 1.65;
    const bool bWarPower = false;
    const double hull = THRUSTER_BURST_HULL_M;
    const double nozzle = 1.5;
    const double focal = THRUSTER_BURST_FOCAL_PX;

    // Scale 1 equals the existing PlumeInstance
    const double distances[] = { 1000.0, 7000.0, 7300.0 };
    for (const double distance : distances)
    {
        const FSOLPlumeInstance scaled = PlumeInstance(g, bWarPower, hull, nozzle, distance, focal, 1.0);
        const FSOLPlumeInstance plain = PlumeInstance(g, bWarPower, hull, nozzle, distance, focal);
        TestTrue(*FString::Printf(TEXT("scale 1 at d %g m equals the 6-argument PlumeInstance (b %g vs %g)"), distance,
            scaled.Brightness, plain.Brightness), ThrusterBurstPlumeSame(scaled, plain, THRUSTER_BURST_TOL));
    }
    TestTrue(TEXT("the 6-argument PlumeInstance shows the glow at d 1000 m (precondition)"),
        PlumeInstance(g, bWarPower, hull, nozzle, 1000.0, focal).Brightness > 0.0f);

    // Scale 10: the 5 px edge at 720 m
    TestTrue(TEXT("scale 10, d 700 m: glow shown"),
        PlumeInstance(g, bWarPower, hull, nozzle, 700.0, focal, 10.0).Brightness > 0.0f);
    TestTrue(TEXT("scale 10, d 720 m: zero"),
        ThrusterBurstPlumeZero(PlumeInstance(g, bWarPower, hull, nozzle, 720.0, focal, 10.0)));
    TestTrue(TEXT("scale 10, d 1000 m: zero"),
        ThrusterBurstPlumeZero(PlumeInstance(g, bWarPower, hull, nozzle, 1000.0, focal, 10.0)));

    // Scale 2.2: the edge at 3272.7 m
    TestTrue(TEXT("scale 2.2, d 3272 m: glow shown"),
        PlumeInstance(g, bWarPower, hull, nozzle, 3272.0, focal, 2.2).Brightness > 0.0f);
    TestTrue(TEXT("scale 2.2, d 3274 m: zero"),
        ThrusterBurstPlumeZero(PlumeInstance(g, bWarPower, hull, nozzle, 3274.0, focal, 2.2)));

    // A bad scale reads as 1: shown at 7000 m, gone at 7300 m
    const double badScales[] = { 0.0, -2.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double badScale : badScales)
    {
        const FSOLPlumeInstance nearPlume = PlumeInstance(g, bWarPower, hull, nozzle, 7000.0, focal, badScale);
        TestTrue(*FString::Printf(TEXT("scale %g as 1, d 7000 m: equals scale 1"), badScale),
            ThrusterBurstPlumeSame(nearPlume, PlumeInstance(g, bWarPower, hull, nozzle, 7000.0, focal),
                THRUSTER_BURST_TOL) && nearPlume.Brightness > 0.0f);
        TestTrue(*FString::Printf(TEXT("scale %g as 1, d 7300 m: zero"), badScale),
            ThrusterBurstPlumeZero(PlumeInstance(g, bWarPower, hull, nozzle, 7300.0, focal, badScale)));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstPackingTest, "SOLTest.ThrusterBurst.Packing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A9: the 12-bit sign-magnitude pair packing (translation x 4096 + rotation), its field limits, unpacking and bad
// inputs, the round trip within half a level, exact integers in a float and the mirror's identical unpack
bool FSOLThrusterBurstPackingTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;

    // Packed values
    ThrusterBurstExpectExact(*this, TEXT("pack(0, 0)"), PackJetPair(0.0f, 0.0f), 0.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(1, -1)"), PackJetPair(1.0f, -1.0f), 8388607.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(0.6, 0.3)"), PackJetPair(0.6f, 0.3f), 5030502.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(-0.7, -0.5)"), PackJetPair(-0.7f, -0.5f), 14261248.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(0.4, -0.5)"), PackJetPair(0.4f, -0.5f), 3357696.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(-0.7, 0.2)"), PackJetPair(-0.7f, 0.2f), 14258585.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(-1e-5, 0.2): magnitude 0 carries no sign"), PackJetPair(-1.0e-5f, 0.2f),
        409.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(1.5, -2): clamped"), PackJetPair(1.5f, -2.0f), 8388607.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(NaN, 0.2)"), PackJetPair(THRUSTER_BURST_NAN_F, 0.2f), 409.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(1, 1)"), PackJetPair(1.0f, 1.0f), 8386559.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(-1, 0)"), PackJetPair(-1.0f, 0.0f), 16773120.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(0, -1)"), PackJetPair(0.0f, -1.0f), 4095.0);
    ThrusterBurstExpectExact(*this, TEXT("pack(-1, -1): 2^24 - 1"), PackJetPair(-1.0f, -1.0f), 16777215.0);

    // Unpacked values and bad inputs
    const FVector2f unpackA = UnpackJetPair(5030502.0f);
    ThrusterBurstExpectNear(*this, TEXT("unpack(5030502).X"), unpackA.X, 0.5999022960429897, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("unpack(5030502).Y"), unpackA.Y, 0.29995114802149486, THRUSTER_BURST_TOL);
    const FVector2f unpackB = UnpackJetPair(14261248.0f);
    ThrusterBurstExpectNear(*this, TEXT("unpack(14261248).X"), unpackB.X, -0.7000488519785051, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("unpack(14261248).Y"), unpackB.Y, -0.5002442598925256, THRUSTER_BURST_TOL);
    TestTrue(TEXT("unpack(0) is (0, 0)"), UnpackJetPair(0.0f) == FVector2f::ZeroVector);
    const float badPacked[] = { -1.0f, -4096.0f, THRUSTER_BURST_NAN_F, THRUSTER_BURST_INF_F, -THRUSTER_BURST_INF_F,
        16777216.0f, 2.0e7f };
    for (const float bad : badPacked)
    {
        TestTrue(*FString::Printf(TEXT("unpack(%g) is (0, 0)"), bad), UnpackJetPair(bad) == FVector2f::ZeroVector);
        TestTrue(*FString::Printf(TEXT("mirror unpack(%g) is (0, 0)"), bad),
            SOLThrusterMirror::UnpackJetPair(bad) == FVector2f::ZeroVector);
    }

    // Round trip in both slots, exact integers, no spill between the fields, the mirror equal to the C++ unpack
    const double roundTripTol = 0.5 / 2047.0 + 1.0e-7;
    const double base = static_cast<double>(SOL::Thruster::BURST_PACK_BASE);
    int32 roundTripBad = 0;
    int32 integerBad = 0;
    int32 spillBad = 0;
    int32 mirrorBad = 0;
    double firstRoundTripBad = THRUSTER_BURST_NAN;
    for (int32 k = 0; k <= 2000; ++k)
    {
        const float v = static_cast<float>(-1.0 + 0.001 * static_cast<double>(k));
        const float w = static_cast<float>(-1.0 + 0.001 * static_cast<double>((k * 7) % 2001));
        const float packedT = PackJetPair(v, 0.0f);
        const float packedW = PackJetPair(0.0f, v);
        const float packedPair = PackJetPair(v, w);
        if (!(FMath::Abs(static_cast<double>(UnpackJetPair(packedT).X) - v) <= roundTripTol)
            || !(FMath::Abs(static_cast<double>(UnpackJetPair(packedW).Y) - v) <= roundTripTol))
        {
            ++roundTripBad;
            firstRoundTripBad = FMath::IsNaN(firstRoundTripBad) ? v : firstRoundTripBad;
        }
        for (const float packed : { packedT, packedW, packedPair })
        {
            const double asDouble = static_cast<double>(packed);
            if (!(asDouble >= 0.0 && asDouble <= 16777215.0) || asDouble != std::floor(asDouble)
                || asDouble != static_cast<double>(static_cast<int64>(asDouble)))
            {
                ++integerBad;
            }
            const FVector2f math = UnpackJetPair(packed);
            const FVector2f mirror = SOLThrusterMirror::UnpackJetPair(packed);
            if (!(FMath::Abs(math.X - mirror.X) <= THRUSTER_BURST_TOL)
                || !(FMath::Abs(math.Y - mirror.Y) <= THRUSTER_BURST_TOL))
            {
                ++mirrorBad;
            }
        }
        const double pairValue = static_cast<double>(packedPair);
        const double translationField = static_cast<double>(PackJetPair(v, 0.0f)) / base;
        const double rotationField = static_cast<double>(PackJetPair(0.0f, w));
        if (std::floor(pairValue / base) != translationField || std::fmod(pairValue, base) != rotationField)
        {
            ++spillBad;
        }
    }
    TestTrue(*FString::Printf(TEXT("round trip within 0.5 / 2047 in both slots (%d bad, first v %g)"), roundTripBad,
        firstRoundTripBad), roundTripBad == 0);
    TestTrue(*FString::Printf(TEXT("every packed value an exact integer in [0, 2^24 - 1] (%d bad)"), integerBad),
        integerBad == 0);
    TestTrue(*FString::Printf(TEXT("the translation field never spills into the rotation field (%d bad)"), spillBad),
        spillBad == 0);
    TestTrue(*FString::Printf(TEXT("the mirror's unpack equals the C++ one on the sweep (%d bad)"), mirrorBad),
        mirrorBad == 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstCustomDataTest, "SOLTest.ThrusterBurst.CustomData",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A10: whether a ship's floats are idle, and the per-ship float layout: c, b, the phase and the three packed jet
// pairs at their named indices, no plume length, short and empty views
bool FSOLThrusterBurstCustomDataTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    namespace P = SOL::ThrusterMaterialParams;

    // HasThrusterFloats
    FSOLPlumeInstance idlePlume;
    TestFalse(TEXT("b 0 and no bursts: false"), HasThrusterFloats(idlePlume, FSOLBurstInstance()));
    FSOLPlumeInstance lit;
    lit.Brightness = 0.38f;
    TestTrue(TEXT("b 0.38 and no bursts: true"), HasThrusterFloats(lit, FSOLBurstInstance()));
    const FSOLBurstInstance oneField[] = { ThrusterBurstMake(0.5f, 0.0f, 0.0f), ThrusterBurstMake(0.0f, -0.2f, 0.0f),
        ThrusterBurstMake(0.0f, 0.0f, 0.1f), ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.1f),
        ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, -0.1f), ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f) };
    const TCHAR* fieldNames[] = { TEXT("Reverse 0.5"), TEXT("Lateral -0.2"), TEXT("Vertical 0.1"), TEXT("Roll 0.1"),
        TEXT("Pitch -0.1"), TEXT("Yaw 0.1") };
    for (int32 field = 0; field < 6; ++field)
    {
        TestTrue(*FString::Printf(TEXT("b 0 with %s: true"), fieldNames[field]),
            HasThrusterFloats(idlePlume, oneField[field]));
    }
    FSOLPlumeInstance colourOnly;
    colourOnly.Colour = 0.35f;
    TestFalse(TEXT("c 0.35 but b 0 and no bursts: false"), HasThrusterFloats(colourOnly, FSOLBurstInstance()));

    // The layout
    FSOLPlumeInstance plume;
    plume.Colour = 0.35f;
    plume.Brightness = 0.6641f;
    plume.LengthM = 15.583f;
    const FSOLBurstInstance bursts = ThrusterBurstMake(0.6f, 0.4f, -0.7f, 0.3f, -0.5f, 0.2f);
    TArray<float> out;
    out.Init(-7.0f, P::CUSTOM_DATA_FLOATS);
    ThrusterCustomData(plume, bursts, 0.618f, TArrayView<float>(out));
    ThrusterBurstExpectNear(*this, TEXT("CUSTOM_COLOUR"), out[P::CUSTOM_COLOUR], 0.35, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("CUSTOM_BRIGHTNESS"), out[P::CUSTOM_BRIGHTNESS], 0.6641, THRUSTER_BURST_TOL);
    ThrusterBurstExpectNear(*this, TEXT("CUSTOM_BURST_PHASE"), out[P::CUSTOM_BURST_PHASE], 0.618, THRUSTER_BURST_TOL);
    ThrusterBurstExpectExact(*this, TEXT("CUSTOM_JETS_X = pack(Reverse, Roll)"), out[P::CUSTOM_JETS_X], 5030502.0);
    ThrusterBurstExpectExact(*this, TEXT("CUSTOM_JETS_Y = pack(Lateral, Pitch)"), out[P::CUSTOM_JETS_Y], 3357696.0);
    ThrusterBurstExpectExact(*this, TEXT("CUSTOM_JETS_Z = pack(Vertical, Yaw)"), out[P::CUSTOM_JETS_Z], 14258585.0);
    bool bNoLength = true;
    for (int32 index = 0; index < P::CUSTOM_DATA_FLOATS; ++index)
    {
        bNoLength &= FMath::Abs(out[index] - 15.583f) > 1.0e-3f;
    }
    TestTrue(TEXT("the plume length is written nowhere"), bNoLength);

    // A short view writes only its first floats; an empty view writes nothing
    TArray<float> shortBuffer;
    shortBuffer.Init(-7.0f, P::CUSTOM_DATA_FLOATS);
    ThrusterCustomData(plume, bursts, 0.618f, TArrayView<float>(shortBuffer.GetData(), 1));
    ThrusterBurstExpectNear(*this, TEXT("view of 1: the colour"), shortBuffer[0], 0.35, THRUSTER_BURST_TOL);
    bool bRestUntouched = true;
    for (int32 index = 1; index < P::CUSTOM_DATA_FLOATS; ++index)
    {
        bRestUntouched &= shortBuffer[index] == -7.0f;
    }
    TestTrue(TEXT("view of 1: the floats past the view keep the sentinel"), bRestUntouched);
    TArray<float> emptyBuffer;
    emptyBuffer.Init(-7.0f, P::CUSTOM_DATA_FLOATS);
    ThrusterCustomData(plume, bursts, 0.618f, TArrayView<float>(emptyBuffer.GetData(), 0));
    TestTrue(TEXT("empty view: nothing written"), emptyBuffer[0] == -7.0f && emptyBuffer[1] == -7.0f);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMirrorAlphaTest, "SOLTest.ThrusterBurst.MirrorAlpha",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A11: the burst vertex pixel alpha of the float mirror, its bad inputs, and its agreement with the ship-level
// gate BurstFloats over distances and quality factors (the gate zeroes exactly where every jet's alpha is 0)
bool FSOLThrusterBurstMirrorAlphaTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const FVector4f shape(0.12f, 0.4f, 0.5f, 1.0f);
    const float focal = static_cast<float>(THRUSTER_BURST_FOCAL_PX);
    const double tol = THRUSTER_BURST_TOL;

    ThrusterBurstExpectNear(*this, TEXT("size 5, strength 1, 600000 cm"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 1.0f, 600000.0f, focal, shape), 0.6, tol);
    ThrusterBurstExpectNear(*this, TEXT("size 5, strength 1, 480000 cm"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 1.0f, 480000.0f, focal, shape), 1.0, tol);
    ThrusterBurstExpectNear(*this, TEXT("size 5, strength 1, 960000 cm"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 1.0f, 960000.0f, focal, shape), 0.0, tol);
    ThrusterBurstExpectNear(*this, TEXT("size 5, strength 0.5, 300000 cm"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 0.5f, 300000.0f, focal, shape), 0.6, tol);
    ThrusterBurstExpectNear(*this, TEXT("shape (0.12, 0.4, 5, 10), size 5, strength 1, 60000 cm"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 1.0f, 60000.0f, focal, FVector4f(0.12f, 0.4f, 5.0f, 10.0f)), 0.6,
        tol);

    // Bad inputs
    TestTrue(TEXT("strength 0: 0"), SOLThrusterMirror::BurstVertexAlpha(5.0f, 0.0f, 100000.0f, focal, shape) == 0.0f);
    TestTrue(TEXT("strength negative: 0"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, -0.5f, 100000.0f, focal, shape) == 0.0f);
    TestTrue(TEXT("NaN strength: 0"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, THRUSTER_BURST_NAN_F, 100000.0f, focal, shape) == 0.0f);
    ThrusterBurstExpectNear(*this, TEXT("distance 0: 1 (very close)"),
        SOLThrusterMirror::BurstVertexAlpha(5.0f, 1.0f, 0.0f, focal, shape), 1.0, tol);

    // CPU / GPU agreement over 50 m .. 20 km in 1 % steps; the low edge of the largest jet (Reverse 1) is at
    // f (L / 6) / (CONE_FADE_LOW_PX x scale) and is skipped within 1e-4 relative (float rounding)
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const FSOLBurstInstance commands = ThrusterBurstA4Commands();
    const double hull = THRUSTER_BURST_HULL_M;
    const float puffLength = static_cast<float>(hull / SOL::Thruster::BURST_LENGTH_HULL_DIVISOR);
    const double scales[] = { 1.0, 2.2, 4.6, 10.0 };
    for (const double scale : scales)
    {
        const double edgeM = THRUSTER_BURST_FOCAL_PX * (hull / SOL::Thruster::BURST_LENGTH_HULL_DIVISOR)
            / (SOL::Thruster::CONE_FADE_LOW_PX * scale);
        const FVector4f scaledShape = BurstShapeVector(scale);
        int32 zeroedButVisible = 0;
        int32 keptButInvisible = 0;
        int32 neither = 0;
        int32 zeroedSeen = 0;
        int32 keptSeen = 0;
        double firstBadM = THRUSTER_BURST_NAN;
        for (double distance = 50.0; distance <= 20000.0; distance *= 1.01)
        {
            const FSOLBurstInstance gated = BurstFloats(commands, hull, distance, THRUSTER_BURST_FOCAL_PX, scale, 0.0f);
            const bool bZeroed = ThrusterBurstAllZero(gated);
            const bool bKept = ThrusterBurstSame(gated, commands, THRUSTER_BURST_TOL);
            float maxAlpha = 0.0f;
            for (int32 jet = 0; jet < jetCount; ++jet)
            {
                maxAlpha = FMath::Max(maxAlpha, SOLThrusterMirror::BurstVertexAlpha(puffLength,
                    JetIntensity(jet, commands, 0.0f), static_cast<float>(distance * 100.0), focal, scaledShape));
            }
            const bool bNearEdge = FMath::Abs(distance - edgeM) <= 1.0e-4 * edgeM;
            zeroedSeen += bZeroed ? 1 : 0;
            keptSeen += bKept ? 1 : 0;
            if (!bZeroed && !bKept)
            {
                ++neither;
            }
            else if (bZeroed && maxAlpha > 0.0f && !bNearEdge)
            {
                ++zeroedButVisible;
                firstBadM = FMath::IsNaN(firstBadM) ? distance : firstBadM;
            }
            else if (bKept && !(maxAlpha > 0.0f) && !bNearEdge)
            {
                ++keptButInvisible;
                firstBadM = FMath::IsNaN(firstBadM) ? distance : firstBadM;
            }
        }
        TestTrue(*FString::Printf(TEXT("scale %g: BurstFloats writes the commands or all zero (%d neither)"), scale,
            neither), neither == 0);
        TestTrue(*FString::Printf(TEXT("scale %g: zeroed while a jet shows %d, kept while none shows %d (first %g m)"),
            scale, zeroedButVisible, keptButInvisible, firstBadM), zeroedButVisible == 0 && keptButInvisible == 0);
        TestTrue(*FString::Printf(TEXT("scale %g: the sweep sees both branches (zeroed %d, kept %d)"), scale,
            zeroedSeen, keptSeen), zeroedSeen > 0 && keptSeen > 0);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMirrorOpacityTest, "SOLTest.ThrusterBurst.MirrorOpacity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A12: the puff life from its intensity, the float mirror's burst opacity (peak, pulse, noise, strength, radial,
// pixel alpha, along the puff, the emission time, travel outward, the optional pulse gate, the upper bound) and the
// per-jet phase
bool FSOLThrusterBurstMirrorOpacityTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double tol = THRUSTER_BURST_TOL;
    const double timeTol = 1.0e-5;
    const double refT = 0.2;                                // along = 0.8 exactly
    const double peakT = 0.19143201794182471;               // along's peak, (975 - sqrt(350625)) / 2000

    // PuffLifetimeS
    ThrusterBurstExpectNear(*this, TEXT("life u 0"), PuffLifetimeS(0.0f, 0.15f, 0.4f), 0.15, tol);
    ThrusterBurstExpectNear(*this, TEXT("life u 0.5"), PuffLifetimeS(0.5f, 0.15f, 0.4f), 0.275, tol);
    ThrusterBurstExpectNear(*this, TEXT("life u 1"), PuffLifetimeS(1.0f, 0.15f, 0.4f), 0.4, tol);
    ThrusterBurstExpectNear(*this, TEXT("life u 1.5"), PuffLifetimeS(1.5f, 0.15f, 0.4f), 0.4, tol);
    ThrusterBurstExpectNear(*this, TEXT("life u -1"), PuffLifetimeS(-1.0f, 0.15f, 0.4f), 0.15, tol);
    ThrusterBurstExpectNear(*this, TEXT("life u NaN"), PuffLifetimeS(THRUSTER_BURST_NAN_F, 0.15f, 0.4f), 0.15, tol);
    const float anyU[] = { 0.0f, 0.3f, 1.0f, 2.0f, -1.0f };
    for (const float u : anyU)
    {
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("fixed life 0.25 at u %g"), u),
            PuffLifetimeS(u, 0.25f, 0.25f), 0.25, tol);
    }

    // BurstOpacity with the emission time at 0: interp0 (t, radial, pixel alpha, strength), noise, jet phase. The
    // look-check fix of 2026-11-29 (user decision: a softer facing falloff and a softened port rim) re-pinned these
    // test-after, literals worked out in double outside the code: facing 1 - r^2 (was sqrt(1 - r^2), so radial 0.6
    // gives 0.64, was 0.8), along (1 - t) x smoothstep(t / 0.2) (was (1 - t) x saturate(6 t + 0.2): 0 at the port,
    // was 0.2; peak 0.8042 at t 0.19143, was 0.8667 at 2/15). The reference point moves from the old peak to t 0.2,
    // where the new along is exactly 0.8 (and the old one was 0.8 too)
    ThrusterBurstExpectNear(*this, TEXT("reference: (0.2, 0, 1, 1), noise 1, phase 0.75"),
        ThrusterBurstOpacityAt(refT, 0.0, 1.0, 1.0, 1.0, 0.75, 0.0, 0.0f), 0.2, tol);
    ThrusterBurstExpectNear(*this, TEXT("phase 0.25"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 1.0, 1.0, 0.25, 0.0,
        0.0f), 0.13, tol);
    ThrusterBurstExpectNear(*this, TEXT("noise 0"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 1.0, 0.0, 0.75, 0.0, 0.0f),
        0.07, tol);
    ThrusterBurstExpectNear(*this, TEXT("strength 0.5"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 0.5, 1.0, 0.75, 0.0,
        0.0f), 0.1, tol);
    ThrusterBurstExpectNear(*this, TEXT("radial 0.6"), ThrusterBurstOpacityAt(refT, 0.6, 1.0, 1.0, 1.0, 0.75, 0.0,
        0.0f), 0.128, tol);
    ThrusterBurstExpectNear(*this, TEXT("radial 1 (silhouette)"), ThrusterBurstOpacityAt(refT, 1.0, 1.0, 1.0, 1.0,
        0.75, 0.0, 0.0f), 0.0, tol);
    ThrusterBurstExpectNear(*this, TEXT("pixel alpha 0.6"), ThrusterBurstOpacityAt(refT, 0.0, 0.6, 1.0, 1.0, 0.75,
        0.0, 0.0f), 0.12, tol);
    ThrusterBurstExpectNear(*this, TEXT("along: t 0 (no port rim)"), ThrusterBurstOpacityAt(0.0, 0.0, 1.0, 1.0, 1.0,
        0.75, 0.0, 0.0f), 0.0, tol);
    ThrusterBurstExpectNear(*this, TEXT("along: t 0.1"), ThrusterBurstOpacityAt(0.1, 0.0, 1.0, 1.0, 1.0, 0.75, 0.0,
        0.0f), 0.1125, tol);
    ThrusterBurstExpectNear(*this, TEXT("along: peak t 0.19143"), ThrusterBurstOpacityAt(peakT, 0.0, 1.0, 1.0, 1.0,
        0.75, 0.0, 0.0f), 0.20106083315456283, tol);
    ThrusterBurstExpectNear(*this, TEXT("along: t 0.5"), ThrusterBurstOpacityAt(0.5, 0.0, 1.0, 1.0, 1.0, 0.75, 0.0,
        0.0f), 0.125, tol);
    ThrusterBurstExpectNear(*this, TEXT("along: t 1"), ThrusterBurstOpacityAt(1.0, 0.0, 1.0, 1.0, 1.0, 0.75, 0.0, 0.0f),
        0.0, tol);

    // Time enters only through the emission time
    ThrusterBurstExpectNear(*this, TEXT("phase 0, emission 0"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 1.0, 1.0, 0.0,
        0.0, 0.0f), 0.165, timeTol);
    ThrusterBurstExpectNear(*this, TEXT("phase 0, emission 0.75 / 9"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 1.0,
        1.0, 0.0, 0.75 / 9.0, 0.0f), 0.2, timeTol);

    // Travel: a pulse band born at the port is carried outward over the puff's life
    const double emission = 0.123;
    const double atNear = ThrusterBurstOpacityAt(0.2, 0.0, 1.0, 1.0, 1.0, 0.1, emission, 0.0f) / 0.8;
    const double atFar = ThrusterBurstOpacityAt(0.5, 0.0, 1.0, 1.0, 1.0, 0.1, emission, 0.0f) / 0.5;
    ThrusterBurstExpectNear(*this, TEXT("travel: t 0.2 over along 0.8"), atNear, 0.16408708909216607, timeTol);
    ThrusterBurstExpectNear(*this, TEXT("travel: t 0.5 over along 0.5"), atFar, 0.16408708909216607, timeTol);

    // The pulse gate (life.w 1)
    ThrusterBurstExpectNear(*this, TEXT("gate on: u 0.5, phase 0.25"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 0.5,
        1.0, 0.25, 0.0, 1.0f), 0.065, tol);
    ThrusterBurstExpectNear(*this, TEXT("gate on: u 0.5, phase 0.75"), ThrusterBurstOpacityAt(refT, 0.0, 1.0, 0.5,
        1.0, 0.75, 0.0, 1.0f), 0.0, tol);

    // Never above 0.25 x strength (phase and time 0)
    int32 aboveBound = 0;
    for (int32 si = 0; si <= 10; ++si)
    {
        for (int32 ti = 0; ti <= 10; ++ti)
        {
            for (int32 ri = 0; ri <= 10; ++ri)
            {
                for (int32 ni = 0; ni <= 10; ++ni)
                {
                    const float strength = 0.1f * static_cast<float>(si);
                    const FVector4f interp0(0.1f * static_cast<float>(ti), 0.1f * static_cast<float>(ri), 1.0f,
                        strength);
                    const float opacity = SOLThrusterMirror::BurstOpacity(interp0, 0.1f * static_cast<float>(ni),
                        0.0f, 0.0f, ThrusterBurstOpacityVector(), ThrusterBurstLifeVector(0.0f));
                    aboveBound += opacity > 0.25f * strength + 1.0e-6f ? 1 : 0;
                }
            }
        }
    }
    TestTrue(*FString::Printf(TEXT("never above 0.25 x strength (%d above)"), aboveBound), aboveBound == 0);

    // JetPhase (1e-5 absolute: an all-float implementation, contract ruling 10)
    const float step = 0.41421356237309515f;
    const double phaseTol = 1.0e-5;
    ThrusterBurstExpectNear(*this, TEXT("JetPhase(0, 0)"), SOLThrusterMirror::JetPhase(0.0f, 0.0f, step), 0.0,
        phaseTol);
    ThrusterBurstExpectNear(*this, TEXT("JetPhase(0, 1)"), SOLThrusterMirror::JetPhase(0.0f, 1.0f, step),
        0.41421356237309515, phaseTol);
    ThrusterBurstExpectNear(*this, TEXT("JetPhase(0, 2)"), SOLThrusterMirror::JetPhase(0.0f, 2.0f, step),
        0.8284271247461903, phaseTol);
    ThrusterBurstExpectNear(*this, TEXT("JetPhase(0.618..., 13)"),
        SOLThrusterMirror::JetPhase(0.6180339887498949f, 13.0f, step), 0.0028102996001315717, phaseTol);
    int32 phaseOutOfRange = 0;
    for (int32 shipStep = 0; shipStep < 100; ++shipStep)
    {
        const float shipPhase = 0.01f * static_cast<float>(shipStep);
        for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
        {
            const float phase = SOLThrusterMirror::JetPhase(shipPhase, static_cast<float>(jet), step);
            phaseOutOfRange += (phase >= 0.0f && phase < 1.0f) ? 0 : 1;
        }
    }
    TestTrue(*FString::Printf(TEXT("JetPhase always in [0, 1) (%d out)"), phaseOutOfRange), phaseOutOfRange == 0);
    ThrusterBurstExpectNear(*this, TEXT("JetPhase(0.3, -1) is the ship phase"),
        SOLThrusterMirror::JetPhase(0.3f, -1.0f, step), 0.3, phaseTol);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMirrorJetsTranslationTest,
    "SOLTest.ThrusterBurst.MirrorJetsTranslation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A13: the float mirror's jet strength from a jet code and the three packed floats (rotation 0) equals the A3
// intensities within the quantisation, with the minimum impulse; empty, negative and NaN codes, rounding of codes
bool FSOLThrusterBurstMirrorJetsTranslationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const double quantTol = 1.0e-3;
    const FVector3f packed(PackJetPair(0.6f, 0.0f), PackJetPair(0.4f, 0.0f), PackJetPair(-0.7f, 0.0f));
    const float expected[jetCount] = { 0.6f, 0.6f, 0.4f, 0.0f, 0.4f, 0.0f, 0.0f, 0.7f, 0.0f, 0.7f, 0.0f, 0.0f, 0.0f,
        0.0f };
    const float expectedMinImpulse[jetCount] = { 0.6f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.7f, 0.0f, 0.7f, 0.0f,
        0.0f, 0.0f, 0.0f };
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        const float code = static_cast<float>(JetCode(jet));
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetStrength jet %d"), jet),
            SOLThrusterMirror::JetStrength(code, packed, 0.0f), expected[jet], quantTol);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetStrength jet %d, minImpulse 0.5"), jet),
            SOLThrusterMirror::JetStrength(code, packed, 0.5f), expectedMinImpulse[jet], quantTol);
    }

    // Codes without a translation or rotation, negative and NaN codes give 0
    const FVector3f full(PackJetPair(1.0f, 1.0f), PackJetPair(-1.0f, -1.0f), PackJetPair(1.0f, -1.0f));
    TestTrue(TEXT("code 0 (no translation, no rotation): 0"), SOLThrusterMirror::JetStrength(0.0f, full, 0.0f) == 0.0f);
    TestTrue(TEXT("code 3 x 64 (no translation, no rotation): 0"),
        SOLThrusterMirror::JetStrength(192.0f, full, 0.0f) == 0.0f);
    TestTrue(TEXT("negative code: 0"), SOLThrusterMirror::JetStrength(-1.0f, full, 0.0f) == 0.0f);
    TestTrue(TEXT("NaN code: 0"), SOLThrusterMirror::JetStrength(THRUSTER_BURST_NAN_F, full, 0.0f) == 0.0f);

    // Codes as floats round to the nearest integer
    ThrusterBurstExpectNear(*this, TEXT("JetCode(2) + 0.4 reads as jet 2"),
        SOLThrusterMirror::JetStrength(static_cast<float>(JetCode(2)) + 0.4f, packed, 0.0f), 0.4, quantTol);
    ThrusterBurstExpectNear(*this, TEXT("JetCode(7) - 0.4 reads as jet 7"),
        SOLThrusterMirror::JetStrength(static_cast<float>(JetCode(7)) - 0.4f, packed, 0.0f), 0.7, quantTol);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstConstantsTest, "SOLTest.ThrusterBurst.Constants",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case A14: the group A constants: the smoothing time constant, the phase step and its spread, the float layout
// indices, the jet tables, the packing sizes, the puff life, minimum impulse and ambient floor
bool FSOLThrusterBurstConstantsTest::RunTest(const FString& /*parameters*/)
{
    namespace T = SOL::Thruster;
    namespace P = SOL::ThrusterMaterialParams;

    TestTrue(TEXT("BURST_SMOOTHING_TAU_S is 0.1"), T::BURST_SMOOTHING_TAU_S == 0.1);
    TestTrue(TEXT("BURST_SMOOTHING_TAU_S > 0"), T::BURST_SMOOTHING_TAU_S > 0.0);
    TestTrue(TEXT("BURST_PHASE_STEP in (0, 1)"), T::BURST_PHASE_STEP > 0.0 && T::BURST_PHASE_STEP < 1.0);

    // BurstPhase(0..63) pairwise more than 0.005 apart
    float phases[64];
    for (int32 index = 0; index < 64; ++index)
    {
        phases[index] = SOLThruster::BurstPhase(index);
    }
    int32 tooClose = 0;
    for (int32 a = 0; a < 64; ++a)
    {
        for (int32 b = a + 1; b < 64; ++b)
        {
            tooClose += FMath::Abs(phases[a] - phases[b]) > 0.005f ? 0 : 1;
        }
    }
    TestTrue(*FString::Printf(TEXT("BurstPhase(0..63) pairwise more than 0.005 apart (%d pairs too close)"),
        tooClose), tooClose == 0);

    // The float layout: distinct indices inside CUSTOM_DATA_FLOATS
    const int32 indices[] = { P::CUSTOM_COLOUR, P::CUSTOM_BRIGHTNESS, P::CUSTOM_BURST_PHASE, P::CUSTOM_JETS_X,
        P::CUSTOM_JETS_Y, P::CUSTOM_JETS_Z };
    bool bDistinct = true;
    bool bInside = true;
    for (int32 a = 0; a < static_cast<int32>(UE_ARRAY_COUNT(indices)); ++a)
    {
        bInside &= indices[a] >= 0 && indices[a] < P::CUSTOM_DATA_FLOATS;
        for (int32 b = a + 1; b < static_cast<int32>(UE_ARRAY_COUNT(indices)); ++b)
        {
            bDistinct &= indices[a] != indices[b];
        }
    }
    TestTrue(TEXT("the layout indices differ from each other"), bDistinct);
    TestTrue(TEXT("every layout index in [0, CUSTOM_DATA_FLOATS)"), bInside);

    // The jet tables
    TestTrue(TEXT("BURST_JET_COUNT is 14"), T::BURST_JET_COUNT == 14);
    TestTrue(TEXT("BURST_JET_TRANSLATION has BURST_JET_COUNT entries"),
        static_cast<int32>(UE_ARRAY_COUNT(T::BURST_JET_TRANSLATION)) == T::BURST_JET_COUNT);
    TestTrue(TEXT("BURST_JET_ROTATION has BURST_JET_COUNT entries"),
        static_cast<int32>(UE_ARRAY_COUNT(T::BURST_JET_ROTATION)) == T::BURST_JET_COUNT);
    bool bCodesInRange = true;
    for (int32 jet = 0; jet < T::BURST_JET_COUNT; ++jet)
    {
        bCodesInRange &= T::BURST_JET_TRANSLATION[jet] >= 0 && T::BURST_JET_TRANSLATION[jet] <= 5;
        bCodesInRange &= T::BURST_JET_ROTATION[jet] >= 0 && T::BURST_JET_ROTATION[jet] <= 6;
    }
    TestTrue(TEXT("translation codes in [0, 5], rotation codes in [0, 6]"), bCodesInRange);

    // Packing sizes
    TestTrue(TEXT("BURST_PACK_LEVELS is 2^11 - 1"), T::BURST_PACK_LEVELS == (1 << 11) - 1);
    TestTrue(TEXT("BURST_PACK_BASE > 2 x BURST_PACK_LEVELS + 1"), T::BURST_PACK_BASE > 2 * T::BURST_PACK_LEVELS + 1);
    TestTrue(TEXT("BURST_PACK_BASE squared <= 2^24"),
        static_cast<int64>(T::BURST_PACK_BASE) * static_cast<int64>(T::BURST_PACK_BASE) <= (int64(1) << 24));

    // Life, minimum impulse and ambient floor
    TestTrue(TEXT("BURST_LIFE_MIN_S <= BURST_LIFE_MAX_S"), T::BURST_LIFE_MIN_S <= T::BURST_LIFE_MAX_S);
    TestTrue(TEXT("BURST_LIFE_MIN_S and BURST_LIFE_MAX_S in [0.15, 0.4]"), T::BURST_LIFE_MIN_S >= 0.15
        && T::BURST_LIFE_MIN_S <= 0.4 && T::BURST_LIFE_MAX_S >= 0.15 && T::BURST_LIFE_MAX_S <= 0.4);
    TestTrue(TEXT("BURST_MIN_IMPULSE in [0, 1)"), T::BURST_MIN_IMPULSE >= 0.0 && T::BURST_MIN_IMPULSE < 1.0);
    TestTrue(TEXT("BURST_AMBIENT_FLOOR in (0, 0.5]"), T::BURST_AMBIENT_FLOOR > 0.0 && T::BURST_AMBIENT_FLOOR <= 0.5);
    return true;
}

// Group R (rotation, cases R1-R8): written by part 55c's test author, a different author from group A's, from the test
// contract Docs/Plans/55-thruster-gas-bursts-contract.md only, before the rotation terms were implemented (spec only,
// no implementation read). Rotation axes are hull X roll, Y pitch, Z yaw with the SDD 2 signs; a jet's sense is
// (p.Z f.Y - p.Y f.Z, p.X f.Z - p.Z f.X, p.X f.Y - p.Y f.X) for its port p and force f = -gas.
namespace
{
    constexpr double THRUSTER_BURST_ROT_VEC_REL = 1.0e-5;           // Float vectors, relative
    constexpr double THRUSTER_BURST_ROT_ZERO = 1.0e-9;              // Net force and sense zeros, absolute
    constexpr double THRUSTER_BURST_ROT_QUANT = 1.0e-3;             // Packed (quantised) mirror against the C++ mix

    //////////////////////////////////////////////////////////////////////////
    // Fills a per-jet array with a sentinel so a value the function under test never wrote shows as a failure
    void ThrusterBurstRotFill(float (&values)[SOL::Thruster::BURST_JET_COUNT], const float sentinel)
    {
        for (float& value : values)
        {
            value = sentinel;
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when every component of a float vector is finite
    bool ThrusterBurstRotFinite(const FVector3f& value)
    {
        return FMath::IsFinite(value.X) && FMath::IsFinite(value.Y) && FMath::IsFinite(value.Z);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the rotation smoother's last step after n steps of dt toward a held rate, summing Accel x dt on the way
    FSOLAngularAccelStep ThrusterBurstRotHold(const FVector3f& start, const FVector3f& rate, const int32 steps,
        const double dtS, const double tauS, FVector3d& outAccelSum)
    {
        FVector3f ema = start;
        FSOLAngularAccelStep last;
        outAccelSum = FVector3d::ZeroVector;
        for (int32 step = 0; step < steps; ++step)
        {
            last = SOLThruster::SmoothAngularAccel(ema, rate, dtS, tauS);
            outAccelSum += FVector3d(last.AccelRadPerS2.X, last.AccelRadPerS2.Y, last.AccelRadPerS2.Z) * dtS;
            ema = last.RateEmaRadPerS;
        }
        return last;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the rotation smoother's last step on a 3 rad/s^2 pitch ramp from zero (rate Y = 3 n dt at step n = 1..)
    FSOLAngularAccelStep ThrusterBurstRotRamp(const int32 steps, const double dtS, const double tauS)
    {
        FVector3f ema = FVector3f::ZeroVector;
        FSOLAngularAccelStep last;
        for (int32 n = 1; n <= steps; ++n)
        {
            const FVector3f rate(0.0f, static_cast<float>(3.0 * static_cast<double>(n) * dtS), 0.0f);
            last = SOLThruster::SmoothAngularAccel(ema, rate, dtS, tauS);
            ema = last.RateEmaRadPerS;
        }
        return last;
    }

    //////////////////////////////////////////////////////////////////////////
    // Reports whether a float vector equals (x, y, z) within an absolute tolerance
    void ThrusterBurstRotExpectVec(FAutomationTestBase& test, const TCHAR* what, const FVector3f& actual,
        const double x, const double y, const double z, const double tolerance)
    {
        const bool bNear = FMath::Abs(static_cast<double>(actual.X) - x) <= tolerance
            && FMath::Abs(static_cast<double>(actual.Y) - y) <= tolerance
            && FMath::Abs(static_cast<double>(actual.Z) - z) <= tolerance;
        test.TestTrue(FString::Printf(TEXT("%s: (%.9g, %.9g, %.9g), expected (%.9g, %.9g, %.9g)"), what, actual.X,
            actual.Y, actual.Z, x, y, z), bNear);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the SDD 2 rotation sense (roll, pitch, yaw) a force f at port p drives
    FVector3d ThrusterBurstRotSense(const FVector3d& p, const FVector3d& f)
    {
        return FVector3d(p.Z * f.Y - p.Y * f.Z, p.X * f.Z - p.Z * f.X, p.X * f.Y - p.Y * f.X);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a jet's force on the ship, -BurstJetGasDir, in double
    FVector3d ThrusterBurstRotForce(const int32 jet)
    {
        const FVector3f gas = SOLThruster::BurstJetGasDir(jet);
        return FVector3d(-static_cast<double>(gas.X), -static_cast<double>(gas.Y), -static_cast<double>(gas.Z));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the unit force axis a translation code serves (1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z; zero otherwise)
    FVector3d ThrusterBurstRotCodeForce(const int32 code)
    {
        switch (code)
        {
        case 1: return FVector3d(-1.0, 0.0, 0.0);
        case 2: return FVector3d(0.0, 1.0, 0.0);
        case 3: return FVector3d(0.0, -1.0, 0.0);
        case 4: return FVector3d(0.0, 0.0, 1.0);
        case 5: return FVector3d(0.0, 0.0, -1.0);
        default: return FVector3d::ZeroVector;
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a unit rotation command on one axis (0 roll, 1 pitch, 2 yaw) with a sign, translation 0
    FSOLBurstInstance ThrusterBurstRotCommand(const int32 axis, const float sign)
    {
        return ThrusterBurstMake(0.0f, 0.0f, 0.0f, axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f,
            axis == 2 ? sign : 0.0f);
    }

    //////////////////////////////////////////////////////////////////////////
    // Sums the net force sum(u f) and net sense sum(u sense) of the jets MixJets fires for a command set on a hull
    void ThrusterBurstRotNet(const ESOLBurstHull hull, const FSOLBurstInstance& commands, FVector3d& outForce,
        FVector3d& outSense, int32& outFired)
    {
        float u[SOL::Thruster::BURST_JET_COUNT];
        for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
        {
            u[jet] = 0.0f;
        }
        SOLThruster::MixJets(commands, 0.0f, MakeArrayView(u, SOL::Thruster::BURST_JET_COUNT));
        outForce = FVector3d::ZeroVector;
        outSense = FVector3d::ZeroVector;
        outFired = 0;
        for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
        {
            if (u[jet] > 0.0f)
            {
                const FVector3d force = ThrusterBurstRotForce(jet);
                const double weight = static_cast<double>(u[jet]);
                outForce += force * weight;
                outSense += ThrusterBurstRotSense(SOLThruster::BurstJetPortM(hull, jet), force) * weight;
                ++outFired;
            }
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the three packed jet floats (CUSTOM_JETS_X / _Y / _Z order) of a command set
    FVector3f ThrusterBurstRotPacked(const FSOLBurstInstance& commands)
    {
        return FVector3f(SOLThruster::PackJetPair(commands.Reverse, commands.Roll),
            SOLThruster::PackJetPair(commands.Lateral, commands.Pitch),
            SOLThruster::PackJetPair(commands.Vertical, commands.Yaw));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a hull's display name for messages
    const TCHAR* ThrusterBurstRotHullName(const ESOLBurstHull hull)
    {
        switch (hull)
        {
        case ESOLBurstHull::NpcCone: return TEXT("NpcCone");
        case ESOLBurstHull::NpcBox: return TEXT("NpcBox");
        default: return TEXT("Player");
        }
    }

    const ESOLBurstHull THRUSTER_BURST_ROT_HULLS[] = { ESOLBurstHull::NpcCone, ESOLBurstHull::NpcBox,
        ESOLBurstHull::Player };
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstAngularSmoothingTest, "SOLTest.ThrusterBurst.AngularSmoothing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R1: the smoothed angular acceleration read from an EMA of the angular rate: a rate step, a steady turn going
// quiet, a frame-rate independent unbiased ramp, signs, the dt 0 hold, the NaN seed and degenerate time constants
bool FSOLThrusterBurstAngularSmoothingTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double tau = 0.1;
    const double dt60 = 1.0 / 60.0;
    const FVector3f zero = FVector3f::ZeroVector;

    // A rate step 0 to 1 rad/s on yaw: the first two frames
    const FSOLAngularAccelStep first = SmoothAngularAccel(zero, FVector3f(0.0f, 0.0f, 1.0f), dt60, tau);
    ThrusterBurstExpectRel(*this, TEXT("step 1: RateEma.Z"), first.RateEmaRadPerS.Z, 0.15351827510938587,
        THRUSTER_BURST_ROT_VEC_REL);
    ThrusterBurstExpectRel(*this, TEXT("step 1: Accel.Z"), first.AccelRadPerS2.Z, 9.211096506563152,
        THRUSTER_BURST_ROT_VEC_REL);
    const FSOLAngularAccelStep second = SmoothAngularAccel(first.RateEmaRadPerS, FVector3f(0.0f, 0.0f, 1.0f), dt60,
        tau);
    ThrusterBurstExpectRel(*this, TEXT("step 2: RateEma.Z"), second.RateEmaRadPerS.Z, 0.2834686894262106,
        THRUSTER_BURST_ROT_VEC_REL);
    ThrusterBurstExpectRel(*this, TEXT("step 2: Accel.Z"), second.AccelRadPerS2.Z, 7.797024859009485,
        THRUSTER_BURST_ROT_VEC_REL);

    // After 60 steps the steady turn is quiet, and the accelerations integrate to the smoothed rate
    FVector3d accelSum;
    const FSOLAngularAccelStep held = ThrusterBurstRotHold(zero, FVector3f(0.0f, 0.0f, 1.0f), 60, dt60, tau, accelSum);
    ThrusterBurstExpectNear(*this, TEXT("60 steps: RateEma.Z"), held.RateEmaRadPerS.Z, 0.9999546000702375, 1.0e-5);
    ThrusterBurstExpectNear(*this, TEXT("60 steps: Accel.Z"), held.AccelRadPerS2.Z, 0.0004940250003482305, 1.0e-5);
    ThrusterBurstExpectNear(*this, TEXT("60 steps: sum of Accel.Z x dt equals RateEma.Z"), accelSum.Z,
        held.RateEmaRadPerS.Z, 1.0e-5);
    TestTrue(TEXT("the yaw step leaves X and Y at 0"), first.RateEmaRadPerS.X == 0.0f && first.RateEmaRadPerS.Y == 0.0f
        && first.AccelRadPerS2.X == 0.0f && first.AccelRadPerS2.Y == 0.0f && held.RateEmaRadPerS.X == 0.0f
        && held.RateEmaRadPerS.Y == 0.0f && held.AccelRadPerS2.X == 0.0f && held.AccelRadPerS2.Y == 0.0f
        && accelSum.X == 0.0 && accelSum.Y == 0.0);

    // A 3 rad/s^2 pitch ramp for 0.5 s reads 3 (1 - e^-5) at 60, 30 and 120 fps alike
    const FSOLAngularAccelStep ramp60 = ThrusterBurstRotRamp(30, dt60, tau);
    ThrusterBurstExpectRel(*this, TEXT("ramp 0.5 s at 1/60: Accel.Y"), ramp60.AccelRadPerS2.Y, 2.9797861590027486,
        THRUSTER_BURST_STEP_REL);
    ThrusterBurstExpectRel(*this, TEXT("ramp 0.5 s at 1/60: RateEma.Y"), ramp60.RateEmaRadPerS.Y, 1.226163489234904,
        THRUSTER_BURST_STEP_REL);
    ThrusterBurstExpectRel(*this, TEXT("ramp 0.5 s at 1/30: Accel.Y"), ThrusterBurstRotRamp(15, 1.0 / 30.0, tau)
        .AccelRadPerS2.Y, 2.979786159002742, THRUSTER_BURST_STEP_REL);
    ThrusterBurstExpectRel(*this, TEXT("ramp 0.5 s at 1/120: Accel.Y"), ThrusterBurstRotRamp(60, 1.0 / 120.0, tau)
        .AccelRadPerS2.Y, 2.9797861590027352, THRUSTER_BURST_STEP_REL);

    // Unbiased: after 2 s of the ramp the acceleration is 3
    ThrusterBurstExpectNear(*this, TEXT("ramp 2 s at 1/60: Accel.Y within 1e-6 of 3"),
        ThrusterBurstRotRamp(120, dt60, tau).AccelRadPerS2.Y, 3.0, 1.0e-6);

    // Signs: a rising rate on an axis gives a positive acceleration there, a falling one a negative
    const FVector3f base(0.5f, -0.25f, 0.75f);
    for (int32 axis = 0; axis < 3; ++axis)
    {
        FVector3f rising = base;
        rising[axis] += 1.0f;
        FVector3f falling = base;
        falling[axis] -= 1.0f;
        const FSOLAngularAccelStep up = SmoothAngularAccel(base, rising, dt60, tau);
        const FSOLAngularAccelStep down = SmoothAngularAccel(base, falling, dt60, tau);
        TestTrue(*FString::Printf(TEXT("axis %d: a rising rate gives a positive acceleration (%.6g)"), axis,
            up.AccelRadPerS2[axis]), up.AccelRadPerS2[axis] > 0.0f);
        TestTrue(*FString::Printf(TEXT("axis %d: a falling rate gives a negative acceleration (%.6g)"), axis,
            down.AccelRadPerS2[axis]), down.AccelRadPerS2[axis] < 0.0f);
    }

    // dt 0 holds the EMA and reads the filter's instantaneous slope (rate - previous) / tau
    const FSOLAngularAccelStep paused = SmoothAngularAccel(FVector3f(0.2f, 0.0f, 0.0f), FVector3f(1.0f, 0.0f, 0.0f),
        0.0, tau);
    TestTrue(FString::Printf(TEXT("dt 0: RateEma held at (0.2, 0, 0): (%.9g, %.9g, %.9g)"), paused.RateEmaRadPerS.X,
        paused.RateEmaRadPerS.Y, paused.RateEmaRadPerS.Z), paused.RateEmaRadPerS == FVector3f(0.2f, 0.0f, 0.0f));
    ThrusterBurstRotExpectVec(*this, TEXT("dt 0: Accel (8, 0, 0)"), paused.AccelRadPerS2, 8.0, 0.0, 0.0,
        8.0 * THRUSTER_BURST_ROT_VEC_REL);

    // The seed: a non-finite previous EMA (unset) takes the rate with no acceleration
    const FVector3f rate(0.3f, -0.2f, 1.0f);
    const FVector3f previous(0.1f, 0.2f, 0.3f);
    const FVector3f unset(THRUSTER_BURST_NAN_F, THRUSTER_BURST_NAN_F, THRUSTER_BURST_NAN_F);
    const FSOLAngularAccelStep seeded = SmoothAngularAccel(unset, rate, dt60, tau);
    TestTrue(TEXT("unset previous: RateEma = rate"), seeded.RateEmaRadPerS == rate);
    TestTrue(TEXT("unset previous: Accel = 0"), seeded.AccelRadPerS2 == zero);
    const FSOLAngularAccelStep partNan = SmoothAngularAccel(FVector3f(0.1f, THRUSTER_BURST_NAN_F, 0.3f), rate, dt60,
        tau);
    TestTrue(TEXT("one NaN previous component: RateEma = rate, Accel = 0"), partNan.RateEmaRadPerS == rate
        && partNan.AccelRadPerS2 == zero);
    const FSOLAngularAccelStep partInf = SmoothAngularAccel(FVector3f(0.1f, 0.2f, -THRUSTER_BURST_INF_F), rate, dt60,
        tau);
    TestTrue(TEXT("one -inf previous component: RateEma = rate, Accel = 0"), partInf.RateEmaRadPerS == rate
        && partInf.AccelRadPerS2 == zero);

    // A non-finite rate is ignored; both non-finite stay unset
    const FSOLAngularAccelStep badRate = SmoothAngularAccel(previous, FVector3f(THRUSTER_BURST_NAN_F, 1.0f, 1.0f),
        dt60, tau);
    TestTrue(TEXT("NaN rate component: RateEma = previous, Accel = 0"), badRate.RateEmaRadPerS == previous
        && badRate.AccelRadPerS2 == zero);
    const FSOLAngularAccelStep infRate = SmoothAngularAccel(previous, FVector3f(1.0f, THRUSTER_BURST_INF_F, 1.0f),
        dt60, tau);
    TestTrue(TEXT("inf rate component: RateEma = previous, Accel = 0"), infRate.RateEmaRadPerS == previous
        && infRate.AccelRadPerS2 == zero);
    const FSOLAngularAccelStep bothBad = SmoothAngularAccel(unset, FVector3f(THRUSTER_BURST_INF_F, 0.0f, 0.0f), dt60,
        tau);
    TestTrue(TEXT("both non-finite: Accel = 0"), bothBad.AccelRadPerS2 == zero);
    TestTrue(TEXT("both non-finite: RateEma still unset (not finite)"),
        !ThrusterBurstRotFinite(bothBad.RateEmaRadPerS));

    // Degenerate time constants: tau 0, negative or NaN takes the rate; tau +inf holds the previous
    const FVector3f target(1.0f, -1.0f, 0.5f);
    const double badTaus[] = { 0.0, -0.1, THRUSTER_BURST_NAN };
    for (const double badTau : badTaus)
    {
        const FSOLAngularAccelStep step = SmoothAngularAccel(previous, target, dt60, badTau);
        TestTrue(*FString::Printf(TEXT("tau %g: RateEma = rate, Accel = 0"), badTau), step.RateEmaRadPerS == target
            && step.AccelRadPerS2 == zero);
    }
    const FSOLAngularAccelStep frozen = SmoothAngularAccel(previous, target, dt60, THRUSTER_BURST_INF);
    TestTrue(TEXT("tau +inf: RateEma = previous, Accel = 0"), frozen.RateEmaRadPerS == previous
        && frozen.AccelRadPerS2 == zero);

    // dt 0 with tau 0 (both degenerate, the 55c reading of contract ruling 5): previous held, no acceleration
    const FSOLAngularAccelStep bothDegenerate = SmoothAngularAccel(previous, target, 0.0, 0.0);
    TestTrue(TEXT("dt 0 and tau 0: RateEma = previous, Accel = 0"), bothDegenerate.RateEmaRadPerS == previous
        && bothDegenerate.AccelRadPerS2 == zero);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstRotationBurstsTest, "SOLTest.ThrusterBurst.RotationBursts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R2: the rotation strengths of an angular acceleration against the per-axis reference, ramped from minFraction to
// refFraction and clamped, signed, with a non-finite axis or a bad reference axis zeroed alone
bool FSOLThrusterBurstRotationBurstsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double tol = THRUSTER_BURST_TOL;
    const FVector3f reference(4.0f, 3.0f, 3.0f);
    const float minFraction = 0.05f;
    const float refFraction = 1.0f;

    ThrusterBurstRotExpectVec(*this, TEXT("(2.0, -1.5, 3.0)"), RotationBursts(FVector3f(2.0f, -1.5f, 3.0f), reference,
        minFraction, refFraction), 0.4736842105263158, -0.4736842105263158, 1.0, tol);
    ThrusterBurstRotExpectVec(*this, TEXT("(0.15, 0.6, 4.5): roll under the ramp, yaw clamped"),
        RotationBursts(FVector3f(0.15f, 0.6f, 4.5f), reference, minFraction, refFraction), 0.0, 0.15789473684210523,
        1.0, tol);

    // Exactly minFraction of the reference gives 0 (0.2 / 4 is 0.05 bit-exact in float)
    ThrusterBurstRotExpectVec(*this, TEXT("roll 0.2 against 4 (exactly 0.05 of reference): 0"),
        RotationBursts(FVector3f(0.2f, 0.0f, 0.0f), reference, minFraction, refFraction), 0.0, 0.0, 0.0, 0.0);
    ThrusterBurstRotExpectVec(*this, TEXT("roll -0.2 against 4: 0"),
        RotationBursts(FVector3f(-0.2f, 0.0f, 0.0f), reference, minFraction, refFraction), 0.0, 0.0, 0.0, 0.0);

    // The ramp as parameters
    ThrusterBurstRotExpectVec(*this, TEXT("minFraction 0.1, refFraction 0.5, pitch 1.2"),
        RotationBursts(FVector3f(0.0f, 1.2f, 0.0f), reference, 0.1f, 0.5f), 0.0, 0.75, 0.0, tol);

    // A non-finite axis gives 0 on that axis only
    ThrusterBurstRotExpectVec(*this, TEXT("(NaN, 1.5, 0): roll 0"), RotationBursts(FVector3f(THRUSTER_BURST_NAN_F,
        1.5f, 0.0f), reference, minFraction, refFraction), 0.0, 0.4736842105263158, 0.0, tol);
    ThrusterBurstRotExpectVec(*this, TEXT("(2.0, inf, -3.0): pitch 0"), RotationBursts(FVector3f(2.0f,
        THRUSTER_BURST_INF_F, -3.0f), reference, minFraction, refFraction), 0.4736842105263158, 0.0, -1.0, tol);
    ThrusterBurstRotExpectVec(*this, TEXT("(2.0, -1.5, -inf): yaw 0"), RotationBursts(FVector3f(2.0f, -1.5f,
        -THRUSTER_BURST_INF_F), reference, minFraction, refFraction), 0.4736842105263158, -0.4736842105263158, 0.0,
        tol);

    // A reference axis 0, negative or NaN gives 0 on that axis only
    const FVector3f accel(2.0f, -1.5f, 3.0f);
    ThrusterBurstRotExpectVec(*this, TEXT("reference roll 0"), RotationBursts(accel, FVector3f(0.0f, 3.0f, 3.0f),
        minFraction, refFraction), 0.0, -0.4736842105263158, 1.0, tol);
    ThrusterBurstRotExpectVec(*this, TEXT("reference pitch negative"), RotationBursts(accel, FVector3f(4.0f, -3.0f,
        3.0f), minFraction, refFraction), 0.4736842105263158, 0.0, 1.0, tol);
    ThrusterBurstRotExpectVec(*this, TEXT("reference yaw NaN"), RotationBursts(accel, FVector3f(4.0f, 3.0f,
        THRUSTER_BURST_NAN_F), minFraction, refFraction), 0.4736842105263158, -0.4736842105263158, 0.0, tol);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstJetTableTest, "SOLTest.ThrusterBurst.JetTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R3: the jet codes and UV jet codes, the gas directions, every coded rotation sign against the SDD 2 formula on
// every hull, rotation couples with no net force, translation with no net sense, and the symmetric port stations
bool FSOLThrusterBurstJetTableTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const int32 expectedCodes[jetCount] = { 1, 65, 170, 243, 306, 363, 412, 485, 548, 605, 648, 712, 784, 848 };
    const FVector3f px(1.0f, 0.0f, 0.0f);
    const FVector3f py(0.0f, 1.0f, 0.0f);
    const FVector3f pz(0.0f, 0.0f, 1.0f);
    const FVector3f expectedGas[jetCount] = { px, px, -py, py, -py, py, -pz, pz, -pz, pz, -py, py, -pz, pz };

    // Codes by index equal the constant tables; the jet codes are exact half-float integers
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        TestEqual(*FString::Printf(TEXT("jet %d translation code"), jet), BurstJetTranslation(jet),
            SOL::Thruster::BURST_JET_TRANSLATION[jet]);
        TestEqual(*FString::Printf(TEXT("jet %d rotation code"), jet), BurstJetRotation(jet),
            SOL::Thruster::BURST_JET_ROTATION[jet]);
        TestEqual(*FString::Printf(TEXT("JetCode(%d)"), jet), JetCode(jet), expectedCodes[jet]);
        TestTrue(*FString::Printf(TEXT("JetCode(%d) < 2048"), jet), JetCode(jet) < 2048);
    }
    TestEqual(TEXT("JetCode(-1)"), JetCode(-1), -1);
    TestEqual(TEXT("JetCode(BURST_JET_COUNT)"), JetCode(jetCount), -1);
    TestEqual(TEXT("BurstJetTranslation(-1)"), BurstJetTranslation(-1), -1);
    TestEqual(TEXT("BurstJetRotation(BURST_JET_COUNT)"), BurstJetRotation(jetCount), -1);

    // Gas directions, and the force -gas of every translation jet is its coded axis
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        const FVector3f gas = BurstJetGasDir(jet);
        ThrusterBurstRotExpectVec(*this, *FString::Printf(TEXT("jet %d gas direction"), jet), gas, expectedGas[jet].X,
            expectedGas[jet].Y, expectedGas[jet].Z, THRUSTER_BURST_ROT_VEC_REL);
        const int32 code = SOL::Thruster::BURST_JET_TRANSLATION[jet];
        if (code != 0)
        {
            const FVector3d force = ThrusterBurstRotForce(jet);
            TestTrue(*FString::Printf(TEXT("jet %d force -gas is its coded axis"), jet),
                force.Equals(ThrusterBurstRotCodeForce(code), THRUSTER_BURST_ROT_VEC_REL));
        }
    }
    TestTrue(TEXT("BurstJetGasDir(-1) is zero"), BurstJetGasDir(-1) == FVector3f::ZeroVector);
    TestTrue(TEXT("BurstJetGasDir(BURST_JET_COUNT) is zero"), BurstJetGasDir(jetCount) == FVector3f::ZeroVector);

    for (const ESOLBurstHull hull : THRUSTER_BURST_ROT_HULLS)
    {
        const TCHAR* hullName = ThrusterBurstRotHullName(hull);

        // SDD 2 signs: each rotation jet's sense has the coded axis component non-zero with the coded sign
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            const int32 code = SOL::Thruster::BURST_JET_ROTATION[jet];
            if (code == 0)
            {
                continue;
            }
            const int32 axis = (code - 1) / 2;
            const double sign = (code % 2 == 1) ? 1.0 : -1.0;
            const FVector3d sense = ThrusterBurstRotSense(BurstJetPortM(hull, jet), ThrusterBurstRotForce(jet));
            TestTrue(*FString::Printf(TEXT("%s jet %d: sense (%.6g, %.6g, %.6g) has code %d's sign on axis %d"),
                hullName, jet, sense.X, sense.Y, sense.Z, code, axis), sense[axis] * sign > 0.0);
        }

        // Couples: a unit rotation command has no net force, no sense on the other axes, the commanded sign on its own
        for (int32 axis = 0; axis < 3; ++axis)
        {
            for (const float sign : { 1.0f, -1.0f })
            {
                FVector3d force;
                FVector3d sense;
                int32 fired = 0;
                ThrusterBurstRotNet(hull, ThrusterBurstRotCommand(axis, sign), force, sense, fired);
                const bool bNoForce = force.GetAbsMax() <= THRUSTER_BURST_ROT_ZERO;
                bool bOthersZero = true;
                for (int32 other = 0; other < 3; ++other)
                {
                    bOthersZero &= other == axis || FMath::Abs(sense[other]) <= THRUSTER_BURST_ROT_ZERO;
                }
                TestTrue(*FString::Printf(TEXT("%s rotation axis %d sign %+.0f: net force (%.3g, %.3g, %.3g) zero, "
                    "sense (%.6g, %.6g, %.6g) on the commanded axis only with its sign (%d jets)"), hullName, axis,
                    sign, force.X, force.Y, force.Z, sense.X, sense.Y, sense.Z, fired), bNoForce && bOthersZero
                    && sense[axis] * static_cast<double>(sign) > 0.0);
            }
        }

        // Translation: a unit command has no net sense and a net force along the command
        const FSOLBurstInstance translations[] = { ThrusterBurstMake(1.0f, 0.0f, 0.0f),
            ThrusterBurstMake(0.0f, 1.0f, 0.0f), ThrusterBurstMake(0.0f, -1.0f, 0.0f),
            ThrusterBurstMake(0.0f, 0.0f, 1.0f), ThrusterBurstMake(0.0f, 0.0f, -1.0f) };
        const FVector3d directions[] = { FVector3d(-1.0, 0.0, 0.0), FVector3d(0.0, 1.0, 0.0),
            FVector3d(0.0, -1.0, 0.0), FVector3d(0.0, 0.0, 1.0), FVector3d(0.0, 0.0, -1.0) };
        for (int32 command = 0; command < static_cast<int32>(UE_ARRAY_COUNT(translations)); ++command)
        {
            FVector3d force;
            FVector3d sense;
            int32 fired = 0;
            ThrusterBurstRotNet(hull, translations[command], force, sense, fired);
            const double along = force.Dot(directions[command]);
            const FVector3d across = force - directions[command] * along;
            TestTrue(*FString::Printf(TEXT("%s translation %d: net sense (%.6g, %.6g, %.6g) zero, force (%.6g, %.6g, "
                "%.6g) along the command (%d jets)"), hullName, command, sense.X, sense.Y, sense.Z, force.X, force.Y,
                force.Z, fired), sense.GetAbsMax() <= THRUSTER_BURST_ROT_ZERO && along > 0.0
                && across.GetAbsMax() <= THRUSTER_BURST_ROT_ZERO);
        }

        // Stations: bow 0-1, fore 2 3 6 7, aft 4 5 8 9, roll 10-13; bow > fore > 0 > aft, fore = -aft
        const auto portX = [hull](const int32 jet) { return BurstJetPortM(hull, jet).X; };
        const double bowX = portX(0);
        const double foreX = portX(2);
        const double aftX = portX(4);
        const double rollX = portX(10);
        bool bShared = portX(1) == bowX;
        for (const int32 jet : { 3, 6, 7 })
        {
            bShared &= portX(jet) == foreX;
        }
        for (const int32 jet : { 5, 8, 9 })
        {
            bShared &= portX(jet) == aftX;
        }
        for (const int32 jet : { 11, 12, 13 })
        {
            bShared &= portX(jet) == rollX;
        }
        TestTrue(*FString::Printf(TEXT("%s: the bow, fore, aft and roll jets share their station x"), hullName),
            bShared);
        TestTrue(*FString::Printf(TEXT("%s: bow x %.6g > fore x %.6g > 0 > aft x %.6g"), hullName, bowX, foreX, aftX),
            bowX > foreX && foreX > 0.0 && 0.0 > aftX);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("%s: fore x = -aft x"), hullName), foreX, -aftX,
            THRUSTER_BURST_ROT_ZERO);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMixRotationTest, "SOLTest.ThrusterBurst.MixRotation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R4: the per-jet intensities with rotation commands mixed into translation, clamped, the minimum impulse (equal
// fires), JetIntensity against MixJets, and the jet pair each pure rotation sense fires
bool FSOLThrusterBurstMixRotationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const double tol = THRUSTER_BURST_TOL;
    const FSOLBurstInstance commands = ThrusterBurstMake(0.6f, 0.4f, -0.7f, 0.3f, -0.5f, 0.2f);
    const float expected[jetCount] = { 0.6f, 0.6f, 0.6f, 0.0f, 0.4f, 0.2f, 0.0f, 1.0f, 0.5f, 0.7f, 0.3f, 0.3f, 0.0f,
        0.0f };
    const float expectedMinImpulse[jetCount] = { 0.6f, 0.6f, 0.6f, 0.0f, 0.4f, 0.0f, 0.0f, 1.0f, 0.5f, 0.7f, 0.3f,
        0.3f, 0.0f, 0.0f };

    // The mixed commands, through MixJets and JetIntensity, at minImpulse 0 and 0.25
    float mixed[jetCount];
    float mixedMinImpulse[jetCount];
    ThrusterBurstRotFill(mixed, -7.0f);
    ThrusterBurstRotFill(mixedMinImpulse, -7.0f);
    MixJets(commands, 0.0f, MakeArrayView(mixed, jetCount));
    MixJets(commands, 0.25f, MakeArrayView(mixedMinImpulse, jetCount));
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("MixJets jet %d"), jet), mixed[jet], expected[jet], tol);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetIntensity jet %d"), jet),
            JetIntensity(jet, commands, 0.0f), expected[jet], tol);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("MixJets jet %d, minImpulse 0.25"), jet),
            mixedMinImpulse[jet], expectedMinImpulse[jet], tol);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetIntensity jet %d, minImpulse 0.25"), jet),
            JetIntensity(jet, commands, 0.25f), expectedMinImpulse[jet], tol);
    }
    ThrusterBurstExpectNear(*this, TEXT("MaxJetIntensity of the mixed commands"), MaxJetIntensity(commands, 0.0f), 1.0,
        tol);

    // Pure rotation 0.5 fires one jet pair per sense, never the bow jets
    struct FRotationPair
    {
        FSOLBurstInstance Commands;
        int32 JetA;
        int32 JetB;
        const TCHAR* Name;
    };
    const FRotationPair pairs[] = {
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f), 2, 5, TEXT("+yaw") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -0.5f), 3, 4, TEXT("-yaw") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f), 6, 9, TEXT("+pitch") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, -0.5f, 0.0f), 7, 8, TEXT("-pitch") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f), 10, 11, TEXT("+roll") },
        { ThrusterBurstMake(0.0f, 0.0f, 0.0f, -0.5f, 0.0f, 0.0f), 12, 13, TEXT("-roll") } };
    for (const FRotationPair& pair : pairs)
    {
        float u[jetCount];
        ThrusterBurstRotFill(u, -7.0f);
        MixJets(pair.Commands, 0.0f, MakeArrayView(u, jetCount));
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            const double want = (jet == pair.JetA || jet == pair.JetB) ? 0.5 : 0.0;
            ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("%s 0.5: jet %d"), pair.Name, jet), u[jet], want,
                tol);
        }
    }

    // Equality fires (contract ruling 6): a single-term jet at exactly the minimum impulse
    const FSOLBurstInstance roll = ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.3f);
    ThrusterBurstExpectNear(*this, TEXT("Roll 0.3, minImpulse 0.3: jet 10 fires"), JetIntensity(10, roll, 0.3f), 0.3,
        tol);
    ThrusterBurstExpectNear(*this, TEXT("Roll 0.3, minImpulse 0.3: jet 11 fires"), JetIntensity(11, roll, 0.3f), 0.3,
        tol);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstBurstFloatsMixedTest, "SOLTest.ThrusterBurst.BurstFloatsMixed",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R5: the ship-level gate with rotation: a rotation term lifts the largest jet over the 0.5 px edge, the exact
// edge for a rotation-only ship, and clamped and NaN rotation values
bool FSOLThrusterBurstBurstFloatsMixedTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double hull = THRUSTER_BURST_HULL_M;
    const double focal = THRUSTER_BURST_FOCAL_PX;

    // Lateral 0.3 plus Yaw 0.3 puts jet 2 at u 0.6 (0.576 px at 5 km); the translation alone is 0.288 px
    const FSOLBurstInstance mixed = ThrusterBurstMake(0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.3f);
    ThrusterBurstExpectSame(*this, TEXT("mixed at d 5000 m: unchanged"), BurstFloats(mixed, hull, 5000.0, focal, 1.0,
        0.0f), mixed);
    ThrusterBurstExpectZero(*this, TEXT("translation alone at d 5000 m: all 0"),
        BurstFloats(ThrusterBurstMake(0.0f, 0.3f, 0.0f), hull, 5000.0, focal, 1.0, 0.0f));
    ThrusterBurstExpectZero(*this, TEXT("mixed at d 6000 m: all 0"), BurstFloats(mixed, hull, 6000.0, focal, 1.0,
        0.0f));

    // Rotation only, Yaw 0.5: 0.5 px exactly at 4800 m
    const FSOLBurstInstance yaw = ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f);
    ThrusterBurstExpectSame(*this, TEXT("Yaw 0.5 at d 4799 m: unchanged"), BurstFloats(yaw, hull, 4799.0, focal, 1.0,
        0.0f), yaw);
    ThrusterBurstExpectZero(*this, TEXT("Yaw 0.5 at d 4800 m (exactly 0.5 px): all 0"), BurstFloats(yaw, hull, 4800.0,
        focal, 1.0, 0.0f));

    // Out-of-range rotation values clamp and NaN reads as 0
    ThrusterBurstExpectSame(*this, TEXT("(0, 0, 0, NaN, 2, -3) at d 100 m: (0, 0, 0, 0, 1, -1)"),
        BurstFloats(ThrusterBurstMake(0.0f, 0.0f, 0.0f, THRUSTER_BURST_NAN_F, 2.0f, -3.0f), hull, 100.0, focal, 1.0,
        0.0f), ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, -1.0f));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstPlayerRotationTest, "SOLTest.ThrusterBurst.PlayerRotation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R6: the player's burst values with an angular acceleration are BurstFloats of the translation and rotation
// strengths with the player constants, checked against that composition and against literal fields
bool FSOLThrusterBurstPlayerRotationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    namespace T = SOL::Thruster;
    const double distance = 60.0;
    const double focal = THRUSTER_BURST_FOCAL_PX;
    const FVector3f accels[] = { FVector3f(0.0f, 3.0f, 0.0f), FVector3f(4.0f, 0.0f, 0.0f),
        FVector3f(0.0f, -1.5f, 0.0f), FVector3f(0.0f, 0.0f, 2.0f), FVector3f(2.0f, -1.5f, 3.0f) };
    const FVector3f expectedRotation[] = { FVector3f(0.0f, 1.0f, 0.0f), FVector3f(1.0f, 0.0f, 0.0f),
        FVector3f(0.0f, -0.4736842105263158f, 0.0f), FVector3f(0.0f, 0.0f, 0.6491228070175438f),
        FVector3f(0.4736842105263158f, -0.4736842105263158f, 1.0f) };
    const FVector3f thrusts[] = { FVector3f::ZeroVector, FVector3f(-1.0f, 2.0f, 0.0f) };
    const FSOLBurstInstance expectedTranslation[] = { ThrusterBurstMake(0.0f, 0.0f, 0.0f),
        ThrusterBurstMake(0.6551724137931034f, 1.0f, 0.0f) };
    const FVector3f reference(static_cast<float>(T::BURST_ROT_REF_ROLL_RADPS2),
        static_cast<float>(T::BURST_ROT_REF_PITCH_RADPS2), static_cast<float>(T::BURST_ROT_REF_YAW_RADPS2));
    const double scales[] = { 1.0, 10.0 };

    for (int32 accelIndex = 0; accelIndex < static_cast<int32>(UE_ARRAY_COUNT(accels)); ++accelIndex)
    {
        for (int32 thrustIndex = 0; thrustIndex < static_cast<int32>(UE_ARRAY_COUNT(thrusts)); ++thrustIndex)
        {
            for (const double scale : scales)
            {
                // The composition the contract names, with the constant names
                FSOLBurstInstance composed = TranslationBursts(thrusts[thrustIndex], static_cast<float>(T::BURST_MIN_G),
                    static_cast<float>(T::BURST_REF_G));
                const FVector3f rotation = RotationBursts(accels[accelIndex], reference,
                    static_cast<float>(T::BURST_ROT_MIN_FRACTION), static_cast<float>(T::BURST_ROT_REF_FRACTION));
                composed.Roll = rotation.X;
                composed.Pitch = rotation.Y;
                composed.Yaw = rotation.Z;
                const FSOLBurstInstance composedFloats = BurstFloats(composed, T::PLAYER_HULL_LENGTH_M, distance,
                    focal, scale, static_cast<float>(T::BURST_MIN_IMPULSE));
                const FSOLBurstInstance actual = PlayerBursts(thrusts[thrustIndex], accels[accelIndex], distance,
                    focal, scale);
                ThrusterBurstExpectSame(*this, *FString::Printf(TEXT("accel %d, thrust %d, scale %g: equals the "
                    "composition"), accelIndex, thrustIndex, scale), actual, composedFloats);

                // The literal fields (every case is far above the 5 px edge at d 60 m on the 20 m hull)
                FSOLBurstInstance literal = expectedTranslation[thrustIndex];
                literal.Roll = expectedRotation[accelIndex].X;
                literal.Pitch = expectedRotation[accelIndex].Y;
                literal.Yaw = expectedRotation[accelIndex].Z;
                ThrusterBurstExpectSame(*this, *FString::Printf(TEXT("accel %d, thrust %d, scale %g: literal fields"),
                    accelIndex, thrustIndex, scale), actual, literal);
            }
        }
    }

    // With the recommended constants: pitch 3.0 rad/s^2 and no thrust gives Pitch 1 alone
    ThrusterBurstExpectSame(*this, TEXT("accel (0, 3, 0), thrust 0: Pitch 1.0 only"),
        PlayerBursts(FVector3f::ZeroVector, FVector3f(0.0f, 3.0f, 0.0f), distance, focal, 1.0),
        ThrusterBurstMake(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstMirrorJetsRotationTest, "SOLTest.ThrusterBurst.MirrorJetsRotation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R7: the float mirror's jet strength from a jet code and the three packed floats with rotation equals the R4
// intensities within the quantisation, and agrees with JetIntensity over 200 random commands
bool FSOLThrusterBurstMirrorJetsRotationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const FVector3f packed(PackJetPair(0.6f, 0.3f), PackJetPair(0.4f, -0.5f), PackJetPair(-0.7f, 0.2f));
    const float expected[jetCount] = { 0.6f, 0.6f, 0.6f, 0.0f, 0.4f, 0.2f, 0.0f, 1.0f, 0.5f, 0.7f, 0.3f, 0.3f, 0.0f,
        0.0f };
    const float expectedMinImpulse[jetCount] = { 0.6f, 0.6f, 0.6f, 0.0f, 0.4f, 0.0f, 0.0f, 1.0f, 0.5f, 0.7f, 0.3f,
        0.3f, 0.0f, 0.0f };
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        const float code = static_cast<float>(JetCode(jet));
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetStrength jet %d"), jet),
            SOLThrusterMirror::JetStrength(code, packed, 0.0f), expected[jet], THRUSTER_BURST_ROT_QUANT);
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("JetStrength jet %d, minImpulse 0.25"), jet),
            SOLThrusterMirror::JetStrength(code, packed, 0.25f), expectedMinImpulse[jet], THRUSTER_BURST_ROT_QUANT);
    }

    // 200 random commands (fixed seed), each field uniform in its range, minImpulse 0 on both sides
    FRandomStream stream(55);
    int32 disagreements = 0;
    double worst = 0.0;
    for (int32 sample = 0; sample < 200; ++sample)
    {
        const FSOLBurstInstance commands = ThrusterBurstMake(stream.FRand(), stream.FRandRange(-1.0f, 1.0f),
            stream.FRandRange(-1.0f, 1.0f), stream.FRandRange(-1.0f, 1.0f), stream.FRandRange(-1.0f, 1.0f),
            stream.FRandRange(-1.0f, 1.0f));
        const FVector3f samplePacked = ThrusterBurstRotPacked(commands);
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            const double gap = FMath::Abs(static_cast<double>(SOLThrusterMirror::JetStrength(
                static_cast<float>(JetCode(jet)), samplePacked, 0.0f)) - static_cast<double>(JetIntensity(jet,
                commands, 0.0f)));
            worst = FMath::Max(worst, gap);
            disagreements += gap <= THRUSTER_BURST_ROT_QUANT ? 0 : 1;
        }
    }
    TestTrue(*FString::Printf(TEXT("JetStrength agrees with JetIntensity within 1e-3 on 200 random commands (%d "
        "disagree, worst %.3g)"), disagreements, worst), disagreements == 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstConstantsRotationTest, "SOLTest.ThrusterBurst.ConstantsRotation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Case R8: the rotation constants, the per-jet phase spread, two jets per rotation sense and translation code, and no
// jet port behind the main nozzles on any hull
bool FSOLThrusterBurstConstantsRotationTest::RunTest(const FString& /*parameters*/)
{
    namespace T = SOL::Thruster;
    constexpr int32 jetCount = T::BURST_JET_COUNT;

    TestTrue(TEXT("BURST_ROT_MIN_FRACTION < BURST_ROT_REF_FRACTION"),
        T::BURST_ROT_MIN_FRACTION < T::BURST_ROT_REF_FRACTION);
    TestTrue(TEXT("BURST_ROT_REF_*_RADPS2 > 0"), T::BURST_ROT_REF_ROLL_RADPS2 > 0.0
        && T::BURST_ROT_REF_PITCH_RADPS2 > 0.0 && T::BURST_ROT_REF_YAW_RADPS2 > 0.0);
    TestTrue(TEXT("BURST_JET_PHASE_STEP in (0, 1)"), T::BURST_JET_PHASE_STEP > 0.0 && T::BURST_JET_PHASE_STEP < 1.0);

    // JetPhase(0, j, step) for j = 0..13 pairwise more than 0.005 apart (plain distance, contract ruling 9)
    float phases[jetCount];
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        phases[jet] = SOLThrusterMirror::JetPhase(0.0f, static_cast<float>(jet),
            static_cast<float>(T::BURST_JET_PHASE_STEP));
    }
    int32 tooClose = 0;
    for (int32 a = 0; a < jetCount; ++a)
    {
        for (int32 b = a + 1; b < jetCount; ++b)
        {
            tooClose += FMath::Abs(phases[a] - phases[b]) > 0.005f ? 0 : 1;
        }
    }
    TestTrue(*FString::Printf(TEXT("JetPhase(0, 0..13) pairwise more than 0.005 apart (%d pairs too close)"),
        tooClose), tooClose == 0);

    // Two jets per rotation sense and per lateral / vertical code; reverse by the bow pair
    for (int32 code = 1; code <= 6; ++code)
    {
        int32 count = 0;
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            count += T::BURST_JET_ROTATION[jet] == code ? 1 : 0;
        }
        TestEqual(*FString::Printf(TEXT("rotation code %d served by two jets"), code), count, 2);
    }
    for (int32 code = 2; code <= 5; ++code)
    {
        int32 count = 0;
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            count += T::BURST_JET_TRANSLATION[jet] == code ? 1 : 0;
        }
        TestEqual(*FString::Printf(TEXT("translation code %d served by two jets"), code), count, 2);
    }
    int32 reverseCount = 0;
    for (int32 jet = 0; jet < jetCount; ++jet)
    {
        reverseCount += T::BURST_JET_TRANSLATION[jet] == 1 ? 1 : 0;
    }
    TestTrue(TEXT("reverse (code 1) served by the bow pair, jets 0 and 1 only"), reverseCount == 2
        && T::BURST_JET_TRANSLATION[0] == 1 && T::BURST_JET_TRANSLATION[1] == 1);

    // No stern jets: every port ahead of the hull's main nozzles
    for (const ESOLBurstHull hull : THRUSTER_BURST_ROT_HULLS)
    {
        const double nozzleX = hull == ESOLBurstHull::Player ? T::PLAYER_NOZZLE_X_M : T::NPC_NOZZLE_X_M;
        for (int32 jet = 0; jet < jetCount; ++jet)
        {
            const double portX = SOLThruster::BurstJetPortM(hull, jet).X;
            TestTrue(*FString::Printf(TEXT("%s jet %d: port x %.6g ahead of the nozzles at %.6g"),
                ThrusterBurstRotHullName(hull), jet, portX, nozzleX), portX > nozzleX);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstFastPathTest, "SOLTest.ThrusterBurst.FastPath",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The hot-path forms stay exact: MaxJetIntensity equals the largest MixJets element bit for bit over a command grid
// (out-of-range and NaN fields included) and several minimum impulses, and BurstFloats equals the reference rule
// (commands kept while PixelLength(BurstLengthM(L, largest MixJets)) is over 0.5 px x k, else zero) across the
// full-intensity pre-gate's edge at three quality factors. Written test-after by the implementing agent (55k), after
// the lookup and the early exit, not against a separate spec; the references are the spec'd MixJets / PixelLength rules
bool FSOLThrusterBurstFastPathTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    constexpr int32 jetCount = SOL::Thruster::BURST_JET_COUNT;
    const float nan = std::numeric_limits<float>::quiet_NaN();

    // Returns the largest MixJets element of a command set (the per-jet reference)
    const auto referenceMax = [](const FSOLBurstInstance& commands, const float minImpulse)
    {
        float u[jetCount];
        MixJets(commands, minImpulse, MakeArrayView(u, jetCount));
        float largest = 0.0f;
        for (const float value : u)
        {
            largest = FMath::Max(largest, value);
        }
        return largest;
    };

    // MaxJetIntensity against the reference over a 7^6 grid per minimum impulse
    const float values[] = { -1.5f, -0.6f, -0.04f, 0.0f, 0.03f, 0.45f, 1.0f };
    const float minImpulses[] = { 0.0f, 0.05f, 0.5f, 0.8f, 1.2f, -0.1f };
    int32 maxMismatches = 0;
    int32 maxChecks = 0;
    for (const float minImpulse : minImpulses)
    {
        for (const float reverse : values)
        for (const float lateral : values)
        for (const float vertical : values)
        for (const float roll : values)
        for (const float pitch : values)
        for (const float yaw : values)
        {
            FSOLBurstInstance commands;
            commands.Reverse = reverse;
            commands.Lateral = lateral;
            commands.Vertical = vertical;
            commands.Roll = roll;
            commands.Pitch = pitch;
            commands.Yaw = yaw;
            maxMismatches += MaxJetIntensity(commands, minImpulse) == referenceMax(commands, minImpulse) ? 0 : 1;
            ++maxChecks;
        }
    }
    TestEqual(*FString::Printf(TEXT("MaxJetIntensity equals the largest MixJets element (%d checks)"), maxChecks),
        maxMismatches, 0);

    // NaN fields (read as 0 by both)
    FSOLBurstInstance nanCommands;
    nanCommands.Reverse = nan;
    nanCommands.Lateral = 0.7f;
    nanCommands.Roll = nan;
    nanCommands.Yaw = -0.3f;
    TestTrue(TEXT("MaxJetIntensity with NaN fields equals the reference"),
        MaxJetIntensity(nanCommands, 0.0f) == referenceMax(nanCommands, 0.0f));

    // BurstFloats against the reference rule, across the pre-gate's edge (full puff 0.25 to 4 x the edge)
    const double hull = SOL::Thruster::NPC_HULL_LENGTH_M;
    const double focal = 1300.0;
    const float minImpulse = static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE);
    const float gateValues[] = { -1.0f, -0.2f, 0.0f, 0.02f, 0.3f, 1.0f };
    const double qualityScales[] = { 0.5, 1.0, 2.0 };
    int32 floatsMismatches = 0;
    int32 floatsChecks = 0;
    for (const double k : qualityScales)
    {
        const double lowPx = SOL::Thruster::CONE_FADE_LOW_PX * k;
        const double edgeM = PixelLength(BurstLengthM(hull, 1.0f), 1.0, focal) / lowPx;
        for (int32 step = 0; step <= 16; ++step)
        {
            const double distanceM = edgeM * FMath::Pow(2.0, (static_cast<double>(step) - 8.0) / 4.0);
            for (const float reverse : gateValues)
            for (const float lateral : gateValues)
            for (const float vertical : gateValues)
            for (const float roll : gateValues)
            for (const float pitch : gateValues)
            for (const float yaw : gateValues)
            {
                FSOLBurstInstance commands;
                commands.Reverse = FMath::Max(reverse, 0.0f);
                commands.Lateral = lateral;
                commands.Vertical = vertical;
                commands.Roll = roll;
                commands.Pitch = pitch;
                commands.Yaw = yaw;
                const bool bKept = PixelLength(BurstLengthM(hull, referenceMax(commands, minImpulse)), distanceM,
                    focal) > lowPx;
                const FSOLBurstInstance expected = bKept ? commands : FSOLBurstInstance();
                const FSOLBurstInstance actual = BurstFloats(commands, hull, distanceM, focal, k, minImpulse);
                floatsMismatches += actual.Reverse == expected.Reverse && actual.Lateral == expected.Lateral
                    && actual.Vertical == expected.Vertical && actual.Roll == expected.Roll
                    && actual.Pitch == expected.Pitch && actual.Yaw == expected.Yaw ? 0 : 1;
                ++floatsChecks;
            }
        }
    }
    TestEqual(*FString::Printf(TEXT("BurstFloats equals the reference rule (%d checks)"), floatsChecks),
        floatsMismatches, 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstNpcBurstGateTest, "SOLTest.ThrusterBurst.NpcBurstGate",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The Collect pass's NPC burst gate (SDD 55 4.6, 7; added with the 55k redraw optimisation, written by the same agent
// as the code, test-after, not against a separate spec): f BurstLengthM(L, 1) / (1 px x k) with literal distances on
// the 30 m hull at f 960 (a full puff is 5 m), bad k read as 1, bad lengths and focals 0, and the gate inside
// BurstFloats' own reach, so no puff the gate keeps is zeroed later
bool FSOLThrusterBurstNpcBurstGateTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLThruster;
    const double hull = THRUSTER_BURST_HULL_M;
    const double focal = THRUSTER_BURST_FOCAL_PX;
    TestEqual(TEXT("BURST_CPU_GATE_PX is 1 ref px"), SOL::Thruster::BURST_CPU_GATE_PX, 1.0);

    // Literal gate distances per quality factor (Epic 1, High 2.2, Medium 4.6, Low 10)
    ThrusterBurstExpectNear(*this, TEXT("gate (30, 960, 1) = 4800 m"), NpcBurstGateM(hull, focal, 1.0), 4800.0, 1.0e-6);
    ThrusterBurstExpectNear(*this, TEXT("gate (30, 960, 2.2) = 2181.818 m"), NpcBurstGateM(hull, focal, 2.2),
        2181.8181818181818, 1.0e-6);
    ThrusterBurstExpectNear(*this, TEXT("gate (30, 960, 4.6) = 1043.478 m"), NpcBurstGateM(hull, focal, 4.6),
        1043.4782608695652, 1.0e-6);
    ThrusterBurstExpectNear(*this, TEXT("gate (30, 960, 10) = 480 m"), NpcBurstGateM(hull, focal, 10.0), 480.0, 1.0e-6);
    ThrusterBurstExpectNear(*this, TEXT("gate (6, 960, 1) = 960 m"), NpcBurstGateM(6.0, focal, 1.0), 960.0, 1.0e-6);

    // A k that is not positive or finite reads as 1; a bad hull length or focal gives 0
    const double badScales[] = { 0.0, -2.0, THRUSTER_BURST_NAN, THRUSTER_BURST_INF };
    for (const double k : badScales)
    {
        ThrusterBurstExpectNear(*this, *FString::Printf(TEXT("gate at k %g = 4800 m"), k),
            NpcBurstGateM(hull, focal, k), 4800.0, 1.0e-6);
    }
    const double badValues[] = { 0.0, -30.0, THRUSTER_BURST_NAN };
    for (const double bad : badValues)
    {
        TestEqual(*FString::Printf(TEXT("gate with hull %g = 0"), bad), NpcBurstGateM(bad, focal, 1.0), 0.0);
        TestEqual(*FString::Printf(TEXT("gate with focal %g = 0"), bad), NpcBurstGateM(hull, bad, 1.0), 0.0);
    }

    // At the gate the full puff is exactly 1 px; inside it BurstFloats keeps full commands (the gate never cuts a puff
    // that the ship-level gate would draw dimmer than at the fade's top), and the gate is half BurstFloats' reach
    ThrusterBurstExpectNear(*this, TEXT("full puff at the gate = 1 px"), PixelLength(BurstLengthM(hull, 1.0f), 4800.0,
        focal), 1.0, 1.0e-9);
    const FSOLBurstInstance full = ThrusterBurstMake(1.0f, 0.0f, 0.0f);
    ThrusterBurstExpectSame(*this, TEXT("Reverse 1 at d 4799 m (inside the gate): unchanged"),
        BurstFloats(full, hull, 4799.0, focal, 1.0, 0.0f), full);
    ThrusterBurstExpectSame(*this, TEXT("Reverse 1 at d 479 m, k 10 (inside the gate): unchanged"),
        BurstFloats(full, hull, 479.0, focal, 10.0, 0.0f), full);
    ThrusterBurstExpectNear(*this, TEXT("gate / BurstFloats reach at k 1 = 0.5"), NpcBurstGateM(hull, focal, 1.0)
        / PlumeMaxDistanceM(BurstLengthM(hull, 1.0f), focal, SOL::Thruster::CONE_FADE_LOW_PX), 0.5, 1.0e-12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLThrusterBurstNpcHasBurstCommandsTest,
    "SOLTest.ThrusterBurst.NpcHasBurstCommands",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The Collect burst gate predicate (SDD 55 4.6, 7; written test-after with the predicate's move out of Collect): a
// hull-drawn ship strictly inside the gate (squared distance below the squared gate) gets burst commands, a dot never,
// and a gate that is not positive or any NaN input gives none
bool FSOLThrusterBurstNpcHasBurstCommandsTest::RunTest(const FString& /*parameters*/)
{
    using SOLThruster::NpcHasBurstCommands;
    TestTrue(TEXT("hull at 4799 m inside a 4800 m gate"), NpcHasBurstCommands(true, 4799.0 * 4799.0, 4800.0));
    TestTrue(TEXT("hull at 0 m"), NpcHasBurstCommands(true, 0.0, 4800.0));
    TestFalse(TEXT("hull exactly at the gate (strict): 23040000 m2 vs 4800 m"),
        NpcHasBurstCommands(true, 23040000.0, 4800.0));
    TestFalse(TEXT("hull at 4801 m"), NpcHasBurstCommands(true, 4801.0 * 4801.0, 4800.0));
    TestFalse(TEXT("dot (Point tier) at 100 m inside the gate"), NpcHasBurstCommands(false, 10000.0, 4800.0));
    TestFalse(TEXT("dot at 0 m"), NpcHasBurstCommands(false, 0.0, 4800.0));
    TestTrue(TEXT("hull at 479 m inside the Low gate of 480 m"), NpcHasBurstCommands(true, 479.0 * 479.0, 480.0));
    TestFalse(TEXT("hull at 481 m past the Low gate of 480 m"), NpcHasBurstCommands(true, 481.0 * 481.0, 480.0));
    TestFalse(TEXT("gate 0 (bad length or focal)"), NpcHasBurstCommands(true, 0.0, 0.0));
    TestFalse(TEXT("negative gate (no squaring past the sign)"), NpcHasBurstCommands(true, 100.0, -4800.0));
    TestFalse(TEXT("NaN gate"), NpcHasBurstCommands(true, 100.0, THRUSTER_BURST_NAN));
    TestFalse(TEXT("NaN distance"), NpcHasBurstCommands(true, THRUSTER_BURST_NAN, 4800.0));
    TestTrue(TEXT("infinite gate, finite distance"), NpcHasBurstCommands(true, 1.0e18, THRUSTER_BURST_INF));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
