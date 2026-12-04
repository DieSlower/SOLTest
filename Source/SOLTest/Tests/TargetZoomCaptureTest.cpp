/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomCapture.h"

#include "SOLConstants.h"
#include "TargetZoom/SOLTargetZoomMath.h"

#include "Components/SceneComponent.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Spec-first (issue #56 part 56e, written before the helpers' bodies, from SDD 56 4.4 finding, 4.5.4, 4.9 and Q10):
// the capture actor's pure helpers - exact placement past USceneComponent's rotation tolerance, the pixel-first and
// capped occluder set, the occluder frames (ecliptic in, Unreal-handed camera), the near pass rule and the forced
// capture rule. Helpers here carry a ZoomCapture / ZOOM_CAPTURE prefix so unity builds do not collide
namespace
{
    constexpr double ZOOM_CAPTURE_ANGLE_EPS = 1.0e-12;      // Applied minus requested rotation (rad): double rounding
    constexpr double ZOOM_CAPTURE_STEP_DEG = 1.0e-6;        // A change well under the 1e-4 degree rotator tolerance

    //////////////////////////////////////////////////////////////////////////
    // Creates a transient, unregistered scene component with absolute transforms
    USceneComponent* ZoomCaptureMakeComponent()
    {
        USceneComponent* component = NewObject<USceneComponent>(GetTransientPackage());
        component->SetUsingAbsoluteLocation(true);
        component->SetUsingAbsoluteRotation(true);
        component->SetUsingAbsoluteScale(true);
        return component;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns an occluding disc with an edge distance (px)
    FSOLZoomOccluder ZoomCaptureDisc(const double edgePx)
    {
        FSOLZoomOccluder disc;
        disc.bOccludes = true;
        disc.DirectionPx = FVector2D(1.0, 0.0);
        disc.EdgeDistancePx = edgePx;
        disc.RadiusPx = 50.0;
        disc.CentreDistancePx = edgePx + 50.0;
        return disc;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCapturePlaceExactTest, "SOLTest.TargetZoomCapture.PlaceExact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A rotation change under the rotator tolerance, a line of sight near the pole and a tiny location step all apply
bool FSOLZoomCapturePlaceExactTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    const FVector3d locationCm(1.23456789e9, -2.5e8, 3.0e7);
    const FQuat4d q0 = SOLTargetZoom::ZoomCameraRotation(FVector3d(0.6, 0.3, 0.2).GetSafeNormal(),
        FVector3d::UpVector, FVector3d::RightVector);
    const FQuat4d q1 = FQuat4d(q0.GetAxisZ(), FMath::DegreesToRadians(ZOOM_CAPTURE_STEP_DEG)) * q0;

    // The angle metric resolves the step (FQuat::AngularDistance's acos floor is about 2e-8 rad)
    TestTrue(TEXT("angle metric: identical rotations"), RotationAngleRad(q0, q0) < 1.0e-15);
    TestTrue(TEXT("angle metric: the 1e-6 degree step"),
        FMath::Abs(RotationAngleRad(q0, q1) - FMath::DegreesToRadians(ZOOM_CAPTURE_STEP_DEG)) < 1.0e-15);

    // Engine behaviour this guards against (SDD 56 4.4 finding): the plain setter keeps the old rotation
    USceneComponent* plain = ZoomCaptureMakeComponent();
    plain->SetWorldLocationAndRotation(locationCm, FQuat(q0));
    plain->SetWorldLocationAndRotation(locationCm, FQuat(q1));
    AddInfo(FString::Printf(TEXT("plain setter lag %.3e rad"), RotationAngleRad(plain->GetComponentQuat(), q1)));
    TestTrue(TEXT("the plain setter drops a 1e-6 degree change (engine tolerance; if this fails the workaround may be "
        "unnecessary, review SDD 56 4.4)"), RotationAngleRad(plain->GetComponentQuat(), q1) > 1.0e-9);

    // The exact placement applies it
    USceneComponent* exact = ZoomCaptureMakeComponent();
    PlaceExact(*exact, locationCm, q0);
    TestTrue(TEXT("first placement exact"), RotationAngleRad(exact->GetComponentQuat(), q0) < ZOOM_CAPTURE_ANGLE_EPS);
    PlaceExact(*exact, locationCm, q1);
    TestTrue(TEXT("1e-6 degree step applied"), RotationAngleRad(exact->GetComponentQuat(), q1) < ZOOM_CAPTURE_ANGLE_EPS);
    TestTrue(TEXT("location kept"), exact->GetComponentLocation().Equals(locationCm, 0.0));

    // A tiny location step (1e-5 cm, under FVector::Equals' default tolerance) applies
    const FVector3d stepped = locationCm + FVector3d(1.0e-5, 0.0, 0.0);
    PlaceExact(*exact, stepped, q1);
    TestTrue(TEXT("1e-5 cm step applied"), exact->GetComponentLocation().Equals(stepped, 0.0));

    // A line of sight within 0.05 degrees of +Z (the rotator's pitch singularity), and a 1e-6 degree step there
    const double nearPole = FMath::DegreesToRadians(0.05);
    const FVector3d losPole(FMath::Sin(nearPole), 0.0, FMath::Cos(nearPole));
    const FQuat4d p0 = SOLTargetZoom::ZoomCameraRotation(losPole, FVector3d::ForwardVector, FVector3d::RightVector);
    const FQuat4d p1 = FQuat4d(p0.GetAxisZ(), FMath::DegreesToRadians(ZOOM_CAPTURE_STEP_DEG)) * p0;
    PlaceExact(*exact, locationCm, p0);
    TestTrue(TEXT("near-pole placement exact"), RotationAngleRad(exact->GetComponentQuat(), p0) < ZOOM_CAPTURE_ANGLE_EPS);
    PlaceExact(*exact, locationCm, p1);
    TestTrue(TEXT("near-pole step applied"), RotationAngleRad(exact->GetComponentQuat(), p1) < ZOOM_CAPTURE_ANGLE_EPS);
    TestTrue(TEXT("forward is the line of sight"), exact->GetForwardVector().Equals(p1.GetAxisX(), 1.0e-12));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureOccluderSetTest, "SOLTest.TargetZoomCapture.OccluderSet",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Pixel-first selection (discs that reach the panel), nearest first, capped at MAX_OCCLUDERS with the rest counted
bool FSOLZoomCaptureOccluderSetTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    constexpr double SIDE = 315.0;
    const double halfDiagonal = 0.5 * SIDE * UE_DOUBLE_SQRT_2;
    FSOLZoomOccluderSet set;

    FSOLZoomOccluder none;
    TestFalse(TEXT("a disc that does not occlude is not offered"), OfferOccluder(set, none, 10.0, 0, SIDE));
    TestFalse(TEXT("an edge beyond the half diagonal does not reach"),
        OfferOccluder(set, ZoomCaptureDisc(halfDiagonal + 0.5), 10.0, 1, SIDE));
    TestEqual(TEXT("nothing kept"), set.Num, 0);
    TestEqual(TEXT("nothing reaching"), set.NumReaching, 0);
    TestTrue(TEXT("an edge just inside the half diagonal reaches"),
        OfferOccluder(set, ZoomCaptureDisc(halfDiagonal - 0.5), 70.0, 2, SIDE));
    TestTrue(TEXT("a centre inside the disc reaches"), OfferOccluder(set, ZoomCaptureDisc(-30.0), 50.0, 3, SIDE));

    // Four more at mixed distances: six reach, the four nearest stay, ascending
    OfferOccluder(set, ZoomCaptureDisc(10.0), 20.0, 4, SIDE);
    OfferOccluder(set, ZoomCaptureDisc(10.0), 90.0, 5, SIDE);
    OfferOccluder(set, ZoomCaptureDisc(10.0), 30.0, 6, SIDE);
    OfferOccluder(set, ZoomCaptureDisc(10.0), 60.0, 7, SIDE);
    TestEqual(TEXT("cap holds MAX_OCCLUDERS"), set.Num, SOL::TargetZoom::MAX_OCCLUDERS);
    TestEqual(TEXT("six reach the panel"), set.NumReaching, 6);
    const int32 expectedBodies[] = { 4, 6, 3, 7 };
    const double expectedDistances[] = { 20.0, 30.0, 50.0, 60.0 };
    for (int32 i = 0; i < SOL::TargetZoom::MAX_OCCLUDERS; ++i)
    {
        TestEqual(FString::Printf(TEXT("body %d"), i), set.Bodies[i], expectedBodies[i]);
        TestEqual(FString::Printf(TEXT("distance %d"), i), set.DistancesM[i], expectedDistances[i]);
    }
    TestEqual(TEXT("the inside disc kept its edge"), set.Discs[2].EdgeDistancePx, -30.0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureOccluderFramesTest, "SOLTest.TargetZoomCapture.OccluderFrames",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Ecliptic body positions against the Unreal-handed camera: +Y ecliptic shows left, +Z up; skip, behind and beyond
bool FSOLZoomCaptureOccluderFramesTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    constexpr double SIDE = 315.0;
    const double half = FMath::DegreesToRadians(0.5);
    const FVector3d observer(1.0e11, 2.0e10, -3.0e9);              // Ecliptic, far from the origin
    const double targetDistance = 1.0e9;                           // Along +X (Unreal), the camera's forward
    const FQuat4d camera = FQuat4d::Identity;                      // Forward +X, right +Y, up +Z (Unreal)

    // Body 0: in front, 1e6 m toward ecliptic +Y (Unreal -Y, camera left), radius 2e6 m: covers the centre
    // Body 1: in front, 1e6 m toward ecliptic +Z (up), radius 2e6 m
    // Body 2: behind the eye; body 3: beyond the target
    const FVector3d positions[] = {
        observer + FVector3d(5.0e8, 1.0e6, 0.0),
        observer + FVector3d(5.0e8, 0.0, 1.0e6),
        observer + FVector3d(-5.0e8, 0.0, 0.0),
        observer + FVector3d(3.0e9, 0.0, 0.0),
    };
    const double radii[] = { 2.0e6, 2.0e6, 2.0e6, 2.0e6 };
    FSOLZoomOccluderSet set;
    CollectOccluders(positions, radii, observer, INDEX_NONE, targetDistance, camera, half, SIDE, set);
    TestEqual(TEXT("two discs in front of the target"), set.Num, 2);
    if (set.Num == 2)
    {
        const int32 left = set.Bodies[0] == 0 ? 0 : 1;
        const int32 up = 1 - left;
        TestEqual(TEXT("the bodies are 0 and 1"), set.Bodies[left] + set.Bodies[up], 1);
        TestTrue(TEXT("ecliptic +Y shows left (x < 0)"), set.Discs[left].DirectionPx.X < -0.99);
        TestTrue(TEXT("ecliptic +Z shows up (y < 0, y down)"), set.Discs[up].DirectionPx.Y < -0.99);
        TestTrue(TEXT("the centre is inside body 0's disc"), set.Discs[left].EdgeDistancePx < 0.0);
    }

    // The target body itself is skipped; a reset set before collecting
    CollectOccluders(positions, radii, observer, 0, targetDistance, camera, half, SIDE, set);
    TestEqual(TEXT("skip leaves one"), set.Num, 1);
    TestEqual(TEXT("skip leaves body 1"), set.Bodies[0], 1);

    // Mismatched arrays collect nothing
    CollectOccluders(positions, TConstArrayView<double>(radii, 2), observer, INDEX_NONE, targetDistance, camera, half,
        SIDE, set);
    TestEqual(TEXT("mismatched arrays: none"), set.Num, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureNearPassTest, "SOLTest.TargetZoomCapture.NearPassRule",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The near pass draws while split with a visual and the target at least 1 panel px across (Q10)
bool FSOLZoomCaptureNearPassTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    FSOLZoomPassPlan plan;
    plan.bValid = true;
    plan.bSplit = true;
    FSOLZoomView view;
    view.bValid = true;
    view.TargetFraction = 1.0;
    TestTrue(TEXT("split, visual, filled"), IsNearPassDrawn(plan, view, true, 315.0));
    TestFalse(TEXT("no visual"), IsNearPassDrawn(plan, view, false, 315.0));
    view.TargetFraction = 1.0 / 315.0;
    TestTrue(TEXT("exactly 1 px"), IsNearPassDrawn(plan, view, true, 315.0));
    view.TargetFraction = 0.5 / 315.0;
    TestFalse(TEXT("half a px: nothing"), IsNearPassDrawn(plan, view, true, 315.0));
    view.TargetFraction = 1.0;
    plan.bSplit = false;
    TestFalse(TEXT("not split"), IsNearPassDrawn(plan, view, true, 315.0));
    plan.bSplit = true;
    plan.bValid = false;
    TestFalse(TEXT("invalid plan"), IsNearPassDrawn(plan, view, true, 315.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureForcedTest, "SOLTest.TargetZoomCapture.ForcedCapture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Appearing, a new target, a plan switch and a new size force a capture; nothing else does
bool FSOLZoomCaptureForcedTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    FSOLZoomCaptureKey base;
    base.bShown = true;
    base.Object = FSOLObjectRef{ ESOLObjectKind::Body, 3 };
    base.CandidateIndex = 3;
    base.SidePx = 315;
    TestFalse(TEXT("unchanged"), IsCaptureForced(base, base));

    FSOLZoomCaptureKey hidden = base;
    hidden.bShown = false;
    TestTrue(TEXT("appears"), IsCaptureForced(hidden, base));
    TestFalse(TEXT("disappears (nothing to capture)"), IsCaptureForced(base, hidden));

    FSOLZoomCaptureKey other = base;
    other.Object = FSOLObjectRef{ ESOLObjectKind::Body, 4 };
    other.CandidateIndex = 4;
    TestTrue(TEXT("new target"), IsCaptureForced(base, other));
    other = base;
    other.CandidateIndex = 9;
    TestTrue(TEXT("new candidate"), IsCaptureForced(base, other));
    other = base;
    other.bSplit = true;
    TestTrue(TEXT("plan switch"), IsCaptureForced(base, other));
    other = base;
    other.SidePx = 236;
    TestTrue(TEXT("new size"), IsCaptureForced(base, other));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureExposureTest, "SOLTest.TargetZoomCapture.ManualExposureScale",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The near layer's multiplier (SDD 56 4.5.6, written after the 56e smoke found the near scene colour unexposed):
// 2^bias, the bias lerped through the unbound volumes in ascending priority by their blend weights
bool FSOLZoomCaptureExposureTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    constexpr double TOLERANCE = 1.0e-12;
    TestEqual(TEXT("no volume: 1"), ManualExposureScale(0.0, {}), 1.0, TOLERANCE);
    FSOLZoomExposureLayer bodies;
    bodies.Bias = -1.5;
    bodies.bOverride = true;
    TestEqual(TEXT("one volume: 2^bias"), ManualExposureScale(0.0, MakeArrayView(&bodies, 1)), FMath::Pow(2.0, -1.5),
        TOLERANCE);
    FSOLZoomExposureLayer unset;
    unset.Bias = 3.0;
    TestEqual(TEXT("bias not overridden: ignored"), ManualExposureScale(0.0, MakeArrayView(&unset, 1)), 1.0, TOLERANCE);
    FSOLZoomExposureLayer layers[2] = { bodies, bodies };
    layers[1].Bias = -0.5;
    TestEqual(TEXT("higher priority (later) at weight 1 wins"), ManualExposureScale(0.0, layers), FMath::Pow(2.0, -0.5),
        TOLERANCE);
    layers[1].Weight = 0.5;
    TestEqual(TEXT("weight 0.5: halfway in EV"), ManualExposureScale(0.0, layers), FMath::Pow(2.0, -1.0), TOLERANCE);
    layers[1].Weight = 4.0;
    TestEqual(TEXT("weight clamped to 1"), ManualExposureScale(0.0, layers), FMath::Pow(2.0, -0.5), TOLERANCE);
    layers[1].Bias = std::numeric_limits<double>::quiet_NaN();
    TestEqual(TEXT("non-finite layer ignored"), ManualExposureScale(0.0, layers), FMath::Pow(2.0, -1.5), TOLERANCE);

    // The engine default bias (r.DefaultFeature.AutoExposure.Bias, 1 in UE 5.8) is the base the layers lerp from
    // (56e review fix, test-after)
    TestEqual(TEXT("no volume: 2^base"), ManualExposureScale(1.0, {}), 2.0, TOLERANCE);
    TestEqual(TEXT("bias not overridden: the base"), ManualExposureBias(1.0, MakeArrayView(&unset, 1)), 1.0, TOLERANCE);
    FSOLZoomExposureLayer half = bodies;
    half.Weight = 0.5;
    TestEqual(TEXT("weight 0.5 over the base: halfway from it"), ManualExposureBias(1.0, MakeArrayView(&half, 1)),
        -0.25, TOLERANCE);
    TestEqual(TEXT("weight 1 replaces the base"), ManualExposureBias(1.0, MakeArrayView(&bodies, 1)), -1.5, TOLERANCE);
    TestEqual(TEXT("non-finite base reads as 0"),
        ManualExposureBias(std::numeric_limits<double>::infinity(), {}), 0.0, TOLERANCE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureVisionGradeTest, "SOLTest.TargetZoomCapture.VisionGrade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The panel's G vision grade (SDD 56 4.5.6, 56e review fix, test-after): the pawn's volume blended in by its weight
// from the neutral values, the identity at 0 and the full blackout look (SOL::G_VISION_*) at 1, the weight clamped
bool FSOLZoomCaptureVisionGradeTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    constexpr double TOLERANCE = 1.0e-6;
    const FSOLZoomVisionGrade clear = VisionGrade(0.0);
    TestEqual(TEXT("clear: saturation 1"), clear.Saturation, 1.0, TOLERANCE);
    TestTrue(TEXT("clear: tint white"), clear.Tint.Equals(FLinearColor::White, 1.0e-6f));
    TestEqual(TEXT("clear: no vignette"), clear.VignetteIntensity, 0.0, TOLERANCE);
    const FSOLZoomVisionGrade full = VisionGrade(1.0);
    TestEqual(TEXT("full: the volume's saturation"), full.Saturation, SOL::G_VISION_SATURATION, TOLERANCE);
    TestTrue(TEXT("full: the volume's tint"), full.Tint.Equals(SOL::G_VISION_SCENE_TINT, 1.0e-6f));
    TestEqual(TEXT("full: the volume's vignette"), full.VignetteIntensity,
        static_cast<double>(SOL::G_VISION_VIGNETTE_INTENSITY), TOLERANCE);
    const FSOLZoomVisionGrade half = VisionGrade(0.5);
    TestEqual(TEXT("half: saturation halfway"), half.Saturation, 0.5 * (1.0 + SOL::G_VISION_SATURATION), TOLERANCE);
    TestEqual(TEXT("half: tint halfway"), static_cast<double>(half.Tint.G),
        0.5 * (1.0 + SOL::G_VISION_SCENE_TINT.G), TOLERANCE);
    TestEqual(TEXT("over 1 clamps"), VisionGrade(3.0).Saturation, full.Saturation, TOLERANCE);
    TestEqual(TEXT("under 0 clamps"), VisionGrade(-2.0).VignetteIntensity, 0.0, TOLERANCE);
    TestEqual(TEXT("NaN reads as clear"), VisionGrade(std::numeric_limits<double>::quiet_NaN()).Saturation, 1.0,
        TOLERANCE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomCaptureDropsRuleTest, "SOLTest.TargetZoomCapture.DropsRule",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Which drops the eye pass hides (SDD 56 4.5.6, test-after): nothing unless split on a dropped target, then per rule;
// the shipped default is never (user decision 2026-12-03, sharp companions in issue #59)
bool FSOLZoomCaptureDropsRuleTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomCapture;
    constexpr double LIMIT = SOL::TargetZoom::STAR_MAX_MAGNIFICATION;
    for (const ESOLZoomDropsRule rule : { ESOLZoomDropsRule::HideWhileSplit,
        ESOLZoomDropsRule::HideAboveStarMagnification, ESOLZoomDropsRule::NeverHide })
    {
        TestFalse(TEXT("not split: shown"), HidesDropsInEyePass(rule, false, true, 150.0));
        TestFalse(TEXT("not a drop: shown"), HidesDropsInEyePass(rule, true, false, 150.0));
    }
    TestTrue(TEXT("always: hidden at 1.5"), HidesDropsInEyePass(ESOLZoomDropsRule::HideWhileSplit, true, true, 1.5));
    TestFalse(TEXT("above 2: shown at 1.5"),
        HidesDropsInEyePass(ESOLZoomDropsRule::HideAboveStarMagnification, true, true, 1.5));
    TestFalse(TEXT("above 2: shown at the limit"),
        HidesDropsInEyePass(ESOLZoomDropsRule::HideAboveStarMagnification, true, true, LIMIT));
    TestTrue(TEXT("above 2: hidden above the limit"),
        HidesDropsInEyePass(ESOLZoomDropsRule::HideAboveStarMagnification, true, true, LIMIT * 1.0001));
    TestFalse(TEXT("never: shown at 150"), HidesDropsInEyePass(ESOLZoomDropsRule::NeverHide, true, true, 150.0));

    // The shipped default (no smoke override) is never
    TestEqual(TEXT("default rule: never"), static_cast<int32>(GetDefault<ASOLTargetZoomCapture>()->GetDropsRule()),
        static_cast<int32>(ESOLZoomDropsRule::NeverHide));
    return true;
}

#endif
