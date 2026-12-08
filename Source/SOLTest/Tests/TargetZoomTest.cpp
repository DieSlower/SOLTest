/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Menu/SOLMenuText.h"
#include "Menu/SOLSettingsRules.h"
#include "SOLConstants.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "UI/SOLHoloMenuMath.h"
#include "UI/SOLHudFormat.h"
#include "UI/SOLRadarLayout.h"

#include "Misc/AutomationTest.h"

#include <iterator>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Tests for the issue #56 target zoom overlay math (SOLTargetZoom, SDD 56 sections 4.2-4.9), written against the test
// contract Docs/Plans/56-target-zoom-overlay-contract.md before the production code existed (part 56a, test first).
// One automation test per contract case Z1-Z15; blocks marked "test-after" were added after the 56b review, written
// after the code. Tolerances follow the contract: 1e-12 relative on angles and zooms
// computed in one step, 1e-9 relative on zooms, distances and fractions, 1e-6 absolute on pixel values, exact on
// strings, integers and flags, unless a case states otherwise. Panel px: origin at the panel centre, +x right, +y
// down. Camera axes as Unreal: X forward, Y right, Z up.

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    constexpr double TZOOM_NAN = std::numeric_limits<double>::quiet_NaN();
    constexpr double TZOOM_INF = std::numeric_limits<double>::infinity();
    constexpr double TZOOM_ANGLE_REL = 1.0e-12;                         // Angles and one-step zooms, relative
    constexpr double TZOOM_REL = 1.0e-9;                                // Zooms, distances and fractions, relative
    constexpr double TZOOM_PX_TOL = 1.0e-6;                             // Pixel values, absolute
    constexpr double TZOOM_AXIS_TOL = 1.0e-12;                          // Directions and rotated axes, absolute
    constexpr double TZOOM_HULL_R = 17.2335;                            // Half of NPC_HULL_BOUNDING_DIAMETER_M
    constexpr double TZOOM_MIN_HALF = 8.726646259971648e-8;             // 0.5 x MIN_FOV_DEG in rad
    constexpr double TZOOM_MAX_ZOOM = 11459155.902616434;               // 1 / tan(minHalf)
    constexpr double TZOOM_NEAR_HALF = 0.008726646259971648;            // 0.5 deg in rad (half of the 1 deg near field)
    constexpr double TZOOM_SPLIT_ZOOM = 114.58865012930961;             // 1 / tan(0.5 deg)
    constexpr double TZOOM_FILL_D = 197481363.24774107;                 // r sqrt(Zmax^2 + 1), fill at the minimum FOV
    constexpr double TZOOM_FILL_D_15 = 171887338.53924718;              // The same for a 15 m radius
    constexpr double TZOOM_REF_D = 24.371849427156736;                  // r sqrt 2, fill at the 90 degree reference
    constexpr double TZOOM_PX_PER_RAD = 18047.712395366263;             // 157.5 / tan(0.5 deg)
    constexpr double TZOOM_NEAR_FOV_DEG = 1.0;                          // Z3 near pass field (argument)
    constexpr double TZOOM_CLIP_RADII = 1.5;                            // Z3 near clip in hull radii (argument)
    constexpr double TZOOM_CLIP_MIN_M = 0.1;                            // Z3 near clip floor (argument)

    // One row of the Z2 zoom view table
    struct FSOLTZoomViewRow
    {
        double DistanceM;
        double HalfFovRad;
        double Zoom;
        double TargetFraction;
        bool bAtMax;
        bool bAtReference;
    };

    // One row of the Z3 pass plan table
    struct FSOLTZoomPlanRow
    {
        double DistanceM;
        double HalfFovRad;
        bool bSplit;
        double EyeHalfFovRad;
        double Magnification;
        double NearStandOffM;
        double NearClipM;
    };

    //////////////////////////////////////////////////////////////////////////
    // Converts degrees to radians in double precision
    double TZoomDegToRad(const double deg)
    {
        return deg * (UE_DOUBLE_PI / 180.0);
    }

    //////////////////////////////////////////////////////////////////////////
    // Converts radians to degrees in double precision
    double TZoomRadToDeg(const double rad)
    {
        return rad * (180.0 / UE_DOUBLE_PI);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks a value against the expected one within a relative tolerance (NaN fails), reporting both on failure
    void TZoomExpectRel(FAutomationTestBase& test, const FString& what, const double actual, const double expected,
        const double relTol)
    {
        const bool bNear = FMath::IsFinite(actual) && FMath::Abs(actual - expected) <= relTol * FMath::Abs(expected);
        test.TestTrue(FString::Printf(TEXT("%s (got %.17g, expected %.17g)"), *what, actual, expected), bNear);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks a value against the expected one within an absolute tolerance (NaN fails), reporting both on failure
    void TZoomExpectAbs(FAutomationTestBase& test, const FString& what, const double actual, const double expected,
        const double absTol)
    {
        const bool bNear = FMath::IsFinite(actual) && FMath::Abs(actual - expected) <= absTol;
        test.TestTrue(FString::Printf(TEXT("%s (got %.17g, expected %.17g)"), *what, actual, expected), bNear);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a value equals the expected one exactly, reporting both on failure
    void TZoomExpectExact(FAutomationTestBase& test, const FString& what, const double actual, const double expected)
    {
        test.TestTrue(FString::Printf(TEXT("%s (got %.17g, expected exactly %.17g)"), *what, actual, expected),
            actual == expected);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks a 3D vector against (x, y, z) component-wise within an absolute tolerance
    void TZoomExpectVec(FAutomationTestBase& test, const FString& what, const FVector3d& actual, const double x,
        const double y, const double z, const double absTol)
    {
        TZoomExpectAbs(test, what + TEXT(" x"), actual.X, x, absTol);
        TZoomExpectAbs(test, what + TEXT(" y"), actual.Y, y, absTol);
        TZoomExpectAbs(test, what + TEXT(" z"), actual.Z, z, absTol);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks a 2D panel vector against (x, y) component-wise within an absolute tolerance
    void TZoomExpectVec2(FAutomationTestBase& test, const FString& what, const FVector2D& actual, const double x,
        const double y, const double absTol)
    {
        TZoomExpectAbs(test, what + TEXT(" x"), actual.X, x, absTol);
        TZoomExpectAbs(test, what + TEXT(" y"), actual.Y, y, absTol);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a zoom view is the invalid default: the 90 degree reference, no fraction, no flags
    void TZoomExpectInvalidView(FAutomationTestBase& test, const FString& what, const FSOLZoomView& view)
    {
        test.TestFalse(what + TEXT(": bValid false"), view.bValid);
        TZoomExpectRel(test, what + TEXT(": HalfFovRad pi / 4"), view.HalfFovRad, UE_DOUBLE_PI / 4.0,
            TZOOM_ANGLE_REL);
        TZoomExpectExact(test, what + TEXT(": Zoom 1"), view.Zoom, 1.0);
        TZoomExpectExact(test, what + TEXT(": TargetFraction 0"), view.TargetFraction, 0.0);
        test.TestFalse(what + TEXT(": bAtMax false"), view.bAtMax);
        test.TestFalse(what + TEXT(": bAtReference false"), view.bAtReference);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a pass plan is invalid: no split, magnification 1, every other field 0
    void TZoomExpectInvalidPlan(FAutomationTestBase& test, const FString& what, const FSOLZoomPassPlan& plan)
    {
        test.TestFalse(what + TEXT(": bValid false"), plan.bValid);
        test.TestFalse(what + TEXT(": bSplit false"), plan.bSplit);
        TZoomExpectExact(test, what + TEXT(": EyeHalfFovRad 0"), plan.EyeHalfFovRad, 0.0);
        TZoomExpectExact(test, what + TEXT(": Magnification 1"), plan.Magnification, 1.0);
        TZoomExpectExact(test, what + TEXT(": NearStandOffM 0"), plan.NearStandOffM, 0.0);
        TZoomExpectExact(test, what + TEXT(": NearHalfFovRad 0"), plan.NearHalfFovRad, 0.0);
        TZoomExpectExact(test, what + TEXT(": NearClipM 0"), plan.NearClipM, 0.0);
    }

    //////////////////////////////////////////////////////////////////////////
    // Calls PlanZoomPasses with the Z3 near field, clip radii and clip floor and a drawn extent (56d)
    FSOLZoomPassPlan TZoomPlanDrawn(const double distanceM, const double halfFovRad, const double boundingRadiusM,
        const double drawnRadiusM)
    {
        return SOLTargetZoom::PlanZoomPasses(distanceM, halfFovRad, boundingRadiusM, drawnRadiusM, TZOOM_NEAR_FOV_DEG,
            TZOOM_CLIP_RADII, TZOOM_CLIP_MIN_M);
    }

    //////////////////////////////////////////////////////////////////////////
    // Calls PlanZoomPasses as above with the drawn extent equal to the bounding radius (a hull)
    FSOLZoomPassPlan TZoomPlan(const double distanceM, const double halfFovRad, const double boundingRadiusM)
    {
        return TZoomPlanDrawn(distanceM, halfFovRad, boundingRadiusM, boundingRadiusM);
    }

    //////////////////////////////////////////////////////////////////////////
    // Calls OccluderDisc with the Z4 camera basis (forward +X, right +Y, up +Z)
    FSOLZoomOccluder TZoomOccluder(const FVector3d& eyeToBodyM, const double bodyRadiusM, const double targetDistanceM,
        const double pxPerRad = TZOOM_PX_PER_RAD)
    {
        return SOLTargetZoom::OccluderDisc(eyeToBodyM, bodyRadiusM, targetDistanceM, FVector3d(1.0, 0.0, 0.0),
            FVector3d(0.0, 1.0, 0.0), FVector3d(0.0, 0.0, 1.0), pxPerRad);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks an occluding disc's direction, edge distance, centre distance and radius
    void TZoomExpectDisc(FAutomationTestBase& test, const FString& what, const FSOLZoomOccluder& disc,
        const double dirX, const double dirY, const double edgePx, const double centrePx, const double radiusPx)
    {
        test.TestTrue(what + TEXT(": occludes"), disc.bOccludes);
        TZoomExpectVec2(test, what + TEXT(": DirectionPx"), disc.DirectionPx, dirX, dirY, TZOOM_AXIS_TOL);
        TZoomExpectAbs(test, what + TEXT(": EdgeDistancePx"), disc.EdgeDistancePx, edgePx, TZOOM_PX_TOL);
        TZoomExpectAbs(test, what + TEXT(": CentreDistancePx"), disc.CentreDistancePx, centrePx, TZOOM_PX_TOL);
        TZoomExpectAbs(test, what + TEXT(": RadiusPx"), disc.RadiusPx, radiusPx, TZOOM_PX_TOL);
    }

    //////////////////////////////////////////////////////////////////////////
    // Test-after (56b review): the exact occlusion test of a panel pixel, the angle between its ray (perspective
    // panel, focal f px) and the body centre minus the cone's half angle (negative inside the cone)
    double TZoomExactConeMargin(const FVector2D& panelPx, const double focalPx, const FVector3d& forward,
        const FVector3d& right, const FVector3d& up, const FVector3d& bodyUnit, const double coneRad)
    {
        const FVector3d ray = forward + (panelPx.X / focalPx) * right - (panelPx.Y / focalPx) * up;
        const double angle = FMath::Atan2(FVector3d::CrossProduct(ray, bodyUnit).Size(),
            FVector3d::DotProduct(ray, bodyUnit));
        return angle - coneRad;
    }

    //////////////////////////////////////////////////////////////////////////
    // Test-after (56b review): a body gammaDeg off the line of sight (toward panel direction dirPx) whose limb crosses
    // the panel vertexPx from the centre; checks the disc against the exact cone on 41 rows of an 840 px panel at the
    // widest masked field (half field 0.5 deg): the exact edge per row, found by bisection, is within 0.01 px of the
    // disc's circle (an angle-space circle misses by 0.8-1.1 px here)
    void TZoomExpectOffAxisDisc(FAutomationTestBase& test, const double gammaDeg, const double vertexPx,
        const FVector2D& dirPx)
    {
        constexpr double halfPx = 420.0;
        constexpr double bodyRadiusM = 1.0e6;
        constexpr int32 rowCount = 41;
        constexpr int32 bisectSteps = 100;
        const double focalPx = halfPx / FMath::Tan(TZoomDegToRad(0.5));
        const FVector3d forward(1.0, 0.0, 0.0);
        const FVector3d right(0.0, 1.0, 0.0);
        const FVector3d up(0.0, 0.0, 1.0);
        const double gamma = TZoomDegToRad(gammaDeg);
        const double cone = gamma - FMath::Atan(vertexPx / focalPx);
        const double centreM = bodyRadiusM / FMath::Sin(cone);
        const FVector3d sideways = dirPx.X * right - dirPx.Y * up;
        const FVector3d bodyUnit = FMath::Cos(gamma) * forward + FMath::Sin(gamma) * sideways;
        const FSOLZoomOccluder disc = SOLTargetZoom::OccluderDisc(centreM * bodyUnit, bodyRadiusM, 10.0 * centreM,
            forward, right, up, focalPx);
        const FString what = FString::Printf(TEXT("gamma %g deg, limb at %g px"), gammaDeg, vertexPx);
        test.TestTrue(what + TEXT(": occludes"), disc.bOccludes);
        TZoomExpectVec2(test, what + TEXT(": DirectionPx"), disc.DirectionPx, dirPx.X, dirPx.Y, TZOOM_AXIS_TOL);
        TZoomExpectAbs(test, what + TEXT(": EdgeDistancePx"), disc.EdgeDistancePx, vertexPx, TZOOM_PX_TOL);

        // Each row across the panel: bisect the exact edge along the direction, then measure the circle's miss there
        const FVector2D acrossPx(-dirPx.Y, dirPx.X);
        double worstPx = 0.0;
        for (int32 row = 0; row < rowCount; ++row)
        {
            const double offsetPx = -halfPx + 2.0 * halfPx * row / (rowCount - 1);
            const auto margin = [&](const double alongPx)
            {
                return TZoomExactConeMargin(alongPx * dirPx + offsetPx * acrossPx, focalPx, forward, right, up,
                    bodyUnit, cone);
            };
            double outsidePx = -halfPx;
            double insidePx = halfPx;
            if (!test.TestTrue(what + FString::Printf(TEXT(": row %d crosses the edge"), row),
                margin(outsidePx) > 0.0 && margin(insidePx) < 0.0))
            {
                continue;
            }
            for (int32 step = 0; step < bisectSteps; ++step)
            {
                const double midPx = 0.5 * (outsidePx + insidePx);
                if (margin(midPx) > 0.0)
                {
                    outsidePx = midPx;
                }
                else
                {
                    insidePx = midPx;
                }
            }
            const FVector2D edgePx = 0.5 * (outsidePx + insidePx) * dirPx + offsetPx * acrossPx;
            worstPx = FMath::Max(worstPx, FMath::Abs(SOLTargetZoom::OccluderSignedDistancePx(disc, edgePx)));
        }
        test.TestTrue(what + FString::Printf(TEXT(": exact edge within 0.01 px of the disc (worst %.3g px)"),
            worstPx), worstPx <= 0.01);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks a closing state's flag, closing speed and time (speeds and times 1e-9 relative, zeros exact)
    void TZoomExpectClosing(FAutomationTestBase& test, const FString& what, const FSOLZoomClosing& closing,
        const bool bClosing, const double speedMps, const double timeS)
    {
        test.TestTrue(what + (bClosing ? TEXT(": closing") : TEXT(": not closing")), closing.bClosing == bClosing);
        if (speedMps == 0.0)
        {
            TZoomExpectExact(test, what + TEXT(": ClosingSpeedMps"), closing.ClosingSpeedMps, 0.0);
        }
        else
        {
            TZoomExpectRel(test, what + TEXT(": ClosingSpeedMps"), closing.ClosingSpeedMps, speedMps, TZOOM_REL);
        }
        if (timeS == 0.0)
        {
            TZoomExpectExact(test, what + TEXT(": TimeS"), closing.TimeS, 0.0);
        }
        else
        {
            TZoomExpectRel(test, what + TEXT(": TimeS"), closing.TimeS, timeS, TZOOM_REL);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns AppendZoomFactor's text for an empty buffer
    FString TZoomZoomText(const double zoom, const bool bAtMax)
    {
        FString text;
        SOLTargetZoom::AppendZoomFactor(text, zoom, bAtMax);
        return text;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns AppendFieldOfView's text for an empty buffer
    FString TZoomFovText(const double fovDeg)
    {
        FString text;
        SOLTargetZoom::AppendFieldOfView(text, fovDeg);
        return text;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the significant digits of a printed decimal ("0.0360" and "90.0" have 3), or -1 for a non-number
    int32 TZoomSignificantDigits(const FString& number)
    {
        int32 count = 0;
        bool bLeading = true;
        bool bAnyDigit = false;
        for (const TCHAR character : number)
        {
            if (character == TEXT('.'))
            {
                continue;
            }
            if (!FChar::IsDigit(character))
            {
                return -1;
            }
            bAnyDigit = true;
            if (bLeading && character == TEXT('0'))
            {
                continue;
            }
            bLeading = false;
            ++count;
        }
        return bAnyDigit ? count : -1;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a box's corners as "(minX, minY)-(maxX, maxY)" for failure messages
    FString TZoomBoxText(const FBox2D& box)
    {
        return FString::Printf(TEXT("(%.9g, %.9g)-(%.9g, %.9g)"), box.Min.X, box.Min.Y, box.Max.X, box.Max.Y);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a quaternion is of unit length within 1e-12
    void TZoomExpectUnit(FAutomationTestBase& test, const FString& what, const FQuat4d& rotation)
    {
        TZoomExpectAbs(test, what + TEXT(": unit quaternion"), rotation.SizeSquared(), 1.0, 1.0e-12);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a rotation leaves the three unit axes in place (q and -q both pass)
    void TZoomExpectIdentity(FAutomationTestBase& test, const FString& what, const FQuat4d& rotation)
    {
        TZoomExpectVec(test, what + TEXT(": X kept"), rotation.RotateVector(FVector3d(1.0, 0.0, 0.0)), 1.0, 0.0, 0.0,
            TZOOM_AXIS_TOL);
        TZoomExpectVec(test, what + TEXT(": Y kept"), rotation.RotateVector(FVector3d(0.0, 1.0, 0.0)), 0.0, 1.0, 0.0,
            TZOOM_AXIS_TOL);
        TZoomExpectVec(test, what + TEXT(": Z kept"), rotation.RotateVector(FVector3d(0.0, 0.0, 1.0)), 0.0, 0.0, 1.0,
            TZOOM_AXIS_TOL);
        TZoomExpectUnit(test, what, rotation);
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomFovZoomConversionsTest, "SOLTest.TargetZoom.FovZoomConversions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z1: zoom = 1 / tan(half) and half = atan(1 / zoom) at the reference, the split and the maximum, round trips, and 0
// for bad input
bool FSOLTargetZoomFovZoomConversionsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // Zoom from the half field
    TZoomExpectRel(*this, TEXT("ZoomFromHalfFov(pi / 4)"), ZoomFromHalfFov(UE_DOUBLE_PI / 4.0), 1.0, TZOOM_REL);
    TZoomExpectRel(*this, TEXT("ZoomFromHalfFov(0.5 deg)"), ZoomFromHalfFov(TZOOM_NEAR_HALF), TZOOM_SPLIT_ZOOM,
        TZOOM_REL);
    TZoomExpectRel(*this, TEXT("ZoomFromHalfFov(minHalf)"), ZoomFromHalfFov(TZOOM_MIN_HALF), TZOOM_MAX_ZOOM,
        TZOOM_REL);

    // Half field from the zoom
    TZoomExpectRel(*this, TEXT("HalfFovFromZoom(1)"), HalfFovFromZoom(1.0), UE_DOUBLE_PI / 4.0, TZOOM_REL);
    TZoomExpectRel(*this, TEXT("HalfFovFromZoom(split)"), HalfFovFromZoom(TZOOM_SPLIT_ZOOM), TZOOM_NEAR_HALF,
        TZOOM_REL);
    TZoomExpectRel(*this, TEXT("HalfFovFromZoom(max)"), HalfFovFromZoom(TZOOM_MAX_ZOOM), TZOOM_MIN_HALF, TZOOM_REL);

    // Round trips
    const double roundTripZooms[] = {1.0, 37.0, 1000.0, 6.0e6};
    for (const double zoom : roundTripZooms)
    {
        TZoomExpectRel(*this, FString::Printf(TEXT("round trip of %g"), zoom), ZoomFromHalfFov(HalfFovFromZoom(zoom)),
            zoom, TZOOM_REL);
    }

    // Invalid half fields give 0
    const double badHalves[] = {0.0, -0.1, UE_DOUBLE_PI / 2.0, 2.0, TZOOM_NAN, TZOOM_INF};
    for (const double half : badHalves)
    {
        TZoomExpectExact(*this, FString::Printf(TEXT("ZoomFromHalfFov(%g) invalid"), half), ZoomFromHalfFov(half),
            0.0);
    }

    // Invalid zooms give 0
    const double badZooms[] = {0.5, 0.0, -3.0, TZOOM_NAN, TZOOM_INF};
    for (const double zoom : badZooms)
    {
        TZoomExpectExact(*this, FString::Printf(TEXT("HalfFovFromZoom(%g) invalid"), zoom), HalfFovFromZoom(zoom),
            0.0);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomZoomViewTest, "SOLTest.TargetZoom.ZoomView",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z2: the fill-and-clamp view of the 17.2335 m hull across distances, the clamp boundaries at the minimum FOV and at
// the 90 degree reference, the minimum FOV as a parameter, and the invalid default
bool FSOLTargetZoomZoomViewTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const double minFov = static_cast<double>(SOL::TargetZoom::MIN_FOV_DEG);
    // The inside-target fraction changed after the code (56b review L7): MAX_TARGET_FRACTION, was the double maximum
    const double maxFraction = static_cast<double>(SOL::TargetZoom::MAX_TARGET_FRACTION);
    const double quarterPi = UE_DOUBLE_PI / 4.0;

    // The distance table
    const FSOLTZoomViewRow rows[] = {
        {10.0, quarterPi, 1.0, maxFraction, false, true},
        {17.2335, quarterPi, 1.0, maxFraction, false, true},
        {30.0, 0.61193206116168, 1.4249102162909155, 1.0, false, false},
        {100.0, 0.1731996459776335, 5.715834851523561, 1.0, false, false},
        {1000.0, 0.017234353153670702, 58.01790072890552, 1.0, false, false},
        {1723.43616534592, 0.00999966668666524, 100.0, 1.0, false, false},
        {17233.5, 0.0010000001666667416, 999.9994999998751, 1.0, false, false},
        {172000.0, 0.00010019476760950285, 9980.561066332826, 1.0, false, false},
        {1.034e8, 1.6666827852998142e-07, 5999941.973481799, 1.0, false, false},
        {4.0e8, 8.726646259971648e-08, 11459155.902616434, 0.4937034081193512, true, false},
        {6.2e10, 8.726646259971648e-08, 11459155.902616434, 0.0031851832781893603, true, false},
    };
    for (const FSOLTZoomViewRow& row : rows)
    {
        const FSOLZoomView view = ComputeZoomView(TZOOM_HULL_R, row.DistanceM, minFov);
        const FString label = FString::Printf(TEXT("D %.15g"), row.DistanceM);
        TestTrue(label + TEXT(": valid"), view.bValid);
        TZoomExpectRel(*this, label + TEXT(": HalfFovRad"), view.HalfFovRad, row.HalfFovRad, TZOOM_ANGLE_REL);
        TZoomExpectRel(*this, label + TEXT(": Zoom"), view.Zoom, row.Zoom, TZOOM_REL);
        if (row.TargetFraction == maxFraction)
        {
            TZoomExpectExact(*this, label + TEXT(": TargetFraction max"), view.TargetFraction, maxFraction);
        }
        else
        {
            TZoomExpectRel(*this, label + TEXT(": TargetFraction"), view.TargetFraction, row.TargetFraction,
                TZOOM_REL);
        }
        TestTrue(label + TEXT(": bAtMax"), view.bAtMax == row.bAtMax);
        TestTrue(label + TEXT(": bAtReference"), view.bAtReference == row.bAtReference);

        // Every valid result: Zoom matches its half field and stays in [1, Zmax] (one ulp of slack on the literal)
        TZoomExpectRel(*this, label + TEXT(": Zoom = ZoomFromHalfFov(HalfFovRad)"), view.Zoom,
            ZoomFromHalfFov(view.HalfFovRad), TZOOM_ANGLE_REL);
        TestTrue(label + TEXT(": Zoom at least 1"), view.Zoom >= 1.0 - TZOOM_ANGLE_REL);
        TestTrue(label + TEXT(": Zoom at most Zmax"), view.Zoom <= TZOOM_MAX_ZOOM * (1.0 + TZOOM_REL));
        if (view.bAtMax)
        {
            TZoomExpectRel(*this, label + TEXT(": panel FOV is MIN_FOV_DEG"), TZoomRadToDeg(2.0 * view.HalfFovRad),
                minFov, TZOOM_ANGLE_REL);
        }
    }

    // Panel FOV in degrees
    const double fov30 = TZoomRadToDeg(2.0 * ComputeZoomView(TZOOM_HULL_R, 30.0, minFov).HalfFovRad);
    const double fov1000 = TZoomRadToDeg(2.0 * ComputeZoomView(TZOOM_HULL_R, 1000.0, minFov).HalfFovRad);
    const double fovFar = TZoomRadToDeg(2.0 * ComputeZoomView(TZOOM_HULL_R, 1.034e8, minFov).HalfFovRad);
    TZoomExpectRel(*this, TEXT("FOV at 30 m"), fov30, 70.12224890661125, TZOOM_ANGLE_REL);
    TZoomExpectRel(*this, TEXT("FOV at 1000 m"), fov1000, 1.974911396686623, TZOOM_ANGLE_REL);
    TZoomExpectRel(*this, TEXT("FOV at 1.034e8 m"), fovFar, 1.9098777876957616e-05, TZOOM_ANGLE_REL);

    // Clamp boundary at the minimum FOV (at Dfill itself either flag is accepted, so it is not checked)
    const FSOLZoomView justInside = ComputeZoomView(TZOOM_HULL_R, TZOOM_FILL_D * (1.0 - 1.0e-9), minFov);
    TestFalse(TEXT("Dfill x (1 - 1e-9): not at max"), justInside.bAtMax);
    TZoomExpectRel(*this, TEXT("Dfill x (1 - 1e-9): Zoom near Zmax"), justInside.Zoom, TZOOM_MAX_ZOOM, 1.0e-8);
    TZoomExpectRel(*this, TEXT("Dfill x (1 - 1e-9): fills"), justInside.TargetFraction, 1.0, TZOOM_REL);
    const FSOLZoomView justOutside = ComputeZoomView(TZOOM_HULL_R, TZOOM_FILL_D * (1.0 + 1.0e-9), minFov);
    TestTrue(TEXT("Dfill x (1 + 1e-9): at max"), justOutside.bAtMax);
    TestTrue(TEXT("Dfill x (1 + 1e-9): fraction under 1"), justOutside.TargetFraction < 1.0);
    TestTrue(TEXT("Dfill x (1 + 1e-9): fraction within 1e-8 of 1"), justOutside.TargetFraction > 1.0 - 1.0e-8);

    // Reference boundary at r sqrt 2
    const FSOLZoomView pastReference = ComputeZoomView(TZOOM_HULL_R, TZOOM_REF_D * (1.0 + 1.0e-9), minFov);
    TestFalse(TEXT("r sqrt 2 x (1 + 1e-9): not at reference"), pastReference.bAtReference);
    TZoomExpectAbs(*this, TEXT("r sqrt 2 x (1 + 1e-9): Zoom near 1"), pastReference.Zoom, 1.0, 1.0e-8);
    const FSOLZoomView atReference = ComputeZoomView(TZOOM_HULL_R, TZOOM_REF_D * (1.0 - 1.0e-9), minFov);
    TestTrue(TEXT("r sqrt 2 x (1 - 1e-9): at reference"), atReference.bAtReference);
    TZoomExpectRel(*this, TEXT("r sqrt 2 x (1 - 1e-9): Zoom 1"), atReference.Zoom, 1.0, TZOOM_ANGLE_REL);

    // The 30 m hull length alone (r 15)
    TestTrue(TEXT("r 15, fill x (1 + 1e-9): at max"),
        ComputeZoomView(15.0, TZOOM_FILL_D_15 * (1.0 + 1.0e-9), minFov).bAtMax);
    TestFalse(TEXT("r 15, fill x (1 - 1e-9): not at max"),
        ComputeZoomView(15.0, TZOOM_FILL_D_15 * (1.0 - 1.0e-9), minFov).bAtMax);

    // The minimum FOV as a parameter
    const FSOLZoomView oneDegree = ComputeZoomView(TZOOM_HULL_R, 172000.0, 1.0);
    TestTrue(TEXT("min FOV 1 deg, D 172000: valid"), oneDegree.bValid);
    TZoomExpectRel(*this, TEXT("min FOV 1 deg, D 172000: half 0.5 deg"), oneDegree.HalfFovRad, TZOOM_NEAR_HALF,
        TZOOM_ANGLE_REL);
    TestTrue(TEXT("min FOV 1 deg, D 172000: at max"), oneDegree.bAtMax);
    const FSOLZoomView wideMin = ComputeZoomView(TZOOM_HULL_R, 1000.0, 120.0);
    TestTrue(TEXT("min FOV 120 deg (read as 90), D 1000: valid"), wideMin.bValid);
    TZoomExpectRel(*this, TEXT("min FOV 120 deg, D 1000: half pi / 4"), wideMin.HalfFovRad, quarterPi,
        TZOOM_ANGLE_REL);
    TZoomExpectRel(*this, TEXT("min FOV 120 deg, D 1000: Zoom 1"), wideMin.Zoom, 1.0, TZOOM_REL);
    TestTrue(TEXT("min FOV 120 deg, D 1000: at max"), wideMin.bAtMax);
    TestFalse(TEXT("min FOV 120 deg, D 1000: not at reference"), wideMin.bAtReference);

    // Invalid radius, distance or minimum FOV give the invalid default
    const double badRadii[] = {0.0, -1.0, TZOOM_NAN, TZOOM_INF};
    for (const double radius : badRadii)
    {
        TZoomExpectInvalidView(*this, FString::Printf(TEXT("r %g"), radius),
            ComputeZoomView(radius, 1000.0, minFov));
    }
    const double badDistances[] = {0.0, -5.0, TZOOM_NAN, TZOOM_INF};
    for (const double distance : badDistances)
    {
        TZoomExpectInvalidView(*this, FString::Printf(TEXT("D %g"), distance),
            ComputeZoomView(TZOOM_HULL_R, distance, minFov));
    }
    const double badMinFovs[] = {0.0, -1.0, TZOOM_NAN};
    for (const double badMin : badMinFovs)
    {
        TZoomExpectInvalidView(*this, FString::Printf(TEXT("minFovDeg %g"), badMin),
            ComputeZoomView(TZOOM_HULL_R, 1000.0, badMin));
    }

    // Test-after (56b review, written after the code): a positive minimum field under MIN_FOV_DEG is floored at it
    const FSOLZoomView underMin = ComputeZoomView(TZOOM_HULL_R, 4.0e8, 1.0e-9);
    TestTrue(TEXT("min FOV 1e-9 deg (floored), D 4e8: valid"), underMin.bValid);
    TZoomExpectRel(*this, TEXT("min FOV 1e-9 deg, D 4e8: half is minHalf"), underMin.HalfFovRad, TZOOM_MIN_HALF,
        TZOOM_ANGLE_REL);
    TZoomExpectRel(*this, TEXT("min FOV 1e-9 deg, D 4e8: Zoom Zmax"), underMin.Zoom, TZOOM_MAX_ZOOM, TZOOM_REL);
    TestTrue(TEXT("min FOV 1e-9 deg, D 4e8: at max"), underMin.bAtMax);

    // Test-after: the target fraction stays finite (at most MAX_TARGET_FRACTION) with the eye inside, on or just
    // above the surface, so fraction x panel side never overflows
    const double surfaceDistances[] = {1.0, TZOOM_HULL_R, TZOOM_HULL_R * (1.0 + 1.0e-15), TZOOM_HULL_R * 1.0001};
    for (const double distance : surfaceDistances)
    {
        const FSOLZoomView view = ComputeZoomView(TZOOM_HULL_R, distance, minFov);
        const FString label = FString::Printf(TEXT("D %.17g"), distance);
        TestTrue(label + TEXT(": at reference"), view.bAtReference);
        TestTrue(label + TEXT(": fraction at most MAX_TARGET_FRACTION"), view.TargetFraction <= maxFraction);
        TestTrue(label + TEXT(": fraction covers the panel"), view.TargetFraction >= 1.0);
        TestTrue(label + TEXT(": fraction x 840 px finite"), FMath::IsFinite(view.TargetFraction * 840.0));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomPassPlanTest, "SOLTest.TargetZoom.PassPlan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z3: one eye pass while the field is at least the 1 degree near field, else an eye pass at 1 degree magnified plus a
// near pass at a stand-off with a radius-based clip and a 0.1 m floor; continuity, the split boundary and bad input
bool FSOLTargetZoomPassPlanTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // The plan table (half fields from Z2, passed as literals so a Z2 failure does not cascade)
    const FSOLTZoomPlanRow rows[] = {
        {1000.0, 0.017234353153670702, false, 0.017234353153670702, 1.0, 1000.0, 0.0},
        {1723.43616534592, 0.00999966668666524, false, 0.00999966668666524, 1.0, 1723.43616534592, 0.0},
        {172000.0, 0.00010019476760950285, true, TZOOM_NEAR_HALF, 87.09903690348114, 1974.7635119157737,
            1948.9132619157738},
        {1.034e8, 1.6666827852998142e-07, true, TZOOM_NEAR_HALF, 52360.700354800036, 1974.7635020034843,
            1948.9132520034843},
        {1.97483e8, TZOOM_MIN_HALF, true, TZOOM_NEAR_HALF, 100002.53855582682, 1974.7798691105656,
            1948.9296191105657},
        {4.0e8, TZOOM_MIN_HALF, true, TZOOM_NEAR_HALF, 100002.53855582682, 3999.8984603445683, 3974.0482103445684},
    };
    for (const FSOLTZoomPlanRow& row : rows)
    {
        const FSOLZoomPassPlan plan = TZoomPlan(row.DistanceM, row.HalfFovRad, TZOOM_HULL_R);
        const FString label = FString::Printf(TEXT("D %.15g"), row.DistanceM);
        TestTrue(label + TEXT(": valid"), plan.bValid);
        TestTrue(label + TEXT(": bSplit"), plan.bSplit == row.bSplit);
        TZoomExpectRel(*this, label + TEXT(": EyeHalfFovRad"), plan.EyeHalfFovRad, row.EyeHalfFovRad,
            TZOOM_ANGLE_REL);
        TZoomExpectRel(*this, label + TEXT(": Magnification"), plan.Magnification, row.Magnification, TZOOM_REL);
        TZoomExpectRel(*this, label + TEXT(": NearStandOffM"), plan.NearStandOffM, row.NearStandOffM, TZOOM_REL);
        TZoomExpectRel(*this, label + TEXT(": NearHalfFovRad"), plan.NearHalfFovRad, TZOOM_NEAR_HALF,
            TZOOM_ANGLE_REL);
        if (row.NearClipM == 0.0)
        {
            TZoomExpectExact(*this, label + TEXT(": NearClipM 0"), plan.NearClipM, 0.0);
        }
        else
        {
            TZoomExpectRel(*this, label + TEXT(": NearClipM"), plan.NearClipM, row.NearClipM, TZOOM_REL);
        }

        // Continuity of a split plan: the near pass frames what the eye pass frames
        if (row.bSplit)
        {
            TZoomExpectRel(*this, label + TEXT(": stand-off x tan(near half) = D x tan(half)"),
                plan.NearStandOffM * FMath::Tan(plan.NearHalfFovRad), row.DistanceM * FMath::Tan(row.HalfFovRad),
                TZOOM_REL);
            TZoomExpectRel(*this, label + TEXT(": Magnification = tan(eye half) / tan(half)"), plan.Magnification,
                FMath::Tan(plan.EyeHalfFovRad) / FMath::Tan(row.HalfFovRad), TZOOM_REL);
        }
    }

    // Split only strictly under the near half field
    const FSOLZoomPassPlan atNear = TZoomPlan(1974.0, TZOOM_NEAR_HALF, TZOOM_HULL_R);
    TestTrue(TEXT("half = near half: valid"), atNear.bValid);
    TestFalse(TEXT("half = near half: no split"), atNear.bSplit);
    TZoomExpectExact(*this, TEXT("half = near half: Magnification 1"), atNear.Magnification, 1.0);
    TZoomExpectRel(*this, TEXT("half = near half: NearStandOffM = D"), atNear.NearStandOffM, 1974.0, TZOOM_REL);

    // The clip floor
    const FSOLZoomPassPlan floored = TZoomPlan(1000.0, TZOOM_NEAR_HALF / 100.0, TZOOM_HULL_R);
    TestTrue(TEXT("clip floor: split"), floored.bSplit);
    TZoomExpectRel(*this, TEXT("clip floor: NearStandOffM"), floored.NearStandOffM, 9.999746176245534, TZOOM_REL);
    TZoomExpectExact(*this, TEXT("clip floor: NearClipM 0.1"), floored.NearClipM, 0.1);

    // A zero radius is valid (the clip is distance-based only)
    TestTrue(TEXT("r 0: valid"), TZoomPlan(172000.0, 0.00010019476760950285, 0.0).bValid);

    // Invalid distance, half field, near field or radius
    const double badDistances[] = {0.0, -1.0, TZOOM_NAN, TZOOM_INF};
    for (const double distance : badDistances)
    {
        TZoomExpectInvalidPlan(*this, FString::Printf(TEXT("D %g"), distance),
            TZoomPlan(distance, 0.00010019476760950285, TZOOM_HULL_R));
    }
    const double badHalves[] = {0.0, -0.1, TZOOM_NAN, UE_DOUBLE_PI / 4.0 + 0.01, 1.0};
    for (const double half : badHalves)
    {
        TZoomExpectInvalidPlan(*this, FString::Printf(TEXT("half %g"), half), TZoomPlan(172000.0, half,
            TZOOM_HULL_R));
    }
    const double badNearFields[] = {0.0, -1.0, TZOOM_NAN};
    for (const double nearField : badNearFields)
    {
        TZoomExpectInvalidPlan(*this, FString::Printf(TEXT("near field %g"), nearField), PlanZoomPasses(172000.0,
            0.00010019476760950285, TZOOM_HULL_R, TZOOM_HULL_R, nearField, TZOOM_CLIP_RADII, TZOOM_CLIP_MIN_M));
    }
    const double badRadii[] = {-1.0, TZOOM_NAN};
    for (const double radius : badRadii)
    {
        TZoomExpectInvalidPlan(*this, FString::Printf(TEXT("r %g"), radius),
            TZoomPlan(172000.0, 0.00010019476760950285, radius));
    }

    // Test-after (56d, written after the code; SDD 56 4.6, 56b review M1): the clip radius is the larger of the
    // bounding and the drawn-extent radius, so rings and shells are never clipped while framing stays at r. Values by
    // script
    const double halfAt172 = 0.00010019476760950285;
    const FSOLZoomPassPlan ringed = TZoomPlanDrawn(172000.0, halfAt172, TZOOM_HULL_R, 2.35 * TZOOM_HULL_R);
    TestTrue(TEXT("drawn 2.35 r: split"), ringed.bSplit);
    TZoomExpectRel(*this, TEXT("drawn 2.35 r: NearStandOffM unchanged"), ringed.NearStandOffM, 1974.7635119157737,
        TZOOM_REL);
    TZoomExpectRel(*this, TEXT("drawn 2.35 r: NearClipM"), ringed.NearClipM, 1914.0154244157739, TZOOM_REL);
    TZoomExpectRel(*this, TEXT("drawn 2.35 r: Magnification unchanged"), ringed.Magnification, 87.09903690348114,
        TZOOM_REL);
    const FSOLZoomPassPlan smaller = TZoomPlanDrawn(172000.0, halfAt172, TZOOM_HULL_R, 5.0);
    TZoomExpectRel(*this, TEXT("drawn under r: the bounding radius clips"), smaller.NearClipM, 1948.9132619157738,
        TZOOM_REL);
    const FSOLZoomPassPlan zeroBoth = TZoomPlanDrawn(172000.0, halfAt172, 0.0, 0.0);
    TestTrue(TEXT("r 0, drawn 0: valid"), zeroBoth.bValid);
    TZoomExpectRel(*this, TEXT("r 0, drawn 0: NearClipM = stand-off"), zeroBoth.NearClipM, 1974.7635119157737,
        TZOOM_REL);
    const FSOLZoomPassPlan drawnOnly = TZoomPlanDrawn(172000.0, halfAt172, 0.0, 2.35 * TZOOM_HULL_R);
    TZoomExpectRel(*this, TEXT("r 0, drawn 2.35 r: NearClipM"), drawnOnly.NearClipM, 1914.0154244157739, TZOOM_REL);

    // Saturn (r 58232 km, outer ring 2.35 r) at 1e10 m: the whole ring stays in front of the clip
    const double saturnR = 58232.0e3;
    const double saturnHalf = 0.005823232910955846;
    const FSOLZoomPassPlan saturn = TZoomPlanDrawn(1.0e10, saturnHalf, saturnR, 2.35 * saturnR);
    TestTrue(TEXT("Saturn: split"), saturn.bSplit);
    TZoomExpectRel(*this, TEXT("Saturn: NearStandOffM"), saturn.NearStandOffM, 6672839412.14106, TZOOM_REL);
    TZoomExpectRel(*this, TEXT("Saturn: NearClipM"), saturn.NearClipM, 6467571612.14106, TZOOM_REL);
    TestTrue(TEXT("Saturn: clip at least 1.5 x the ring radius before the centre"),
        saturn.NearStandOffM - saturn.NearClipM >= TZOOM_CLIP_RADII * 2.35 * saturnR * (1.0 - 1.0e-12));

    // A bad drawn extent is invalid input
    const double badDrawn[] = {-1.0, TZOOM_NAN, TZOOM_INF};
    for (const double drawn : badDrawn)
    {
        TZoomExpectInvalidPlan(*this, FString::Printf(TEXT("drawn %g"), drawn),
            TZoomPlanDrawn(172000.0, halfAt172, TZOOM_HULL_R, drawn));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomOccluderTest, "SOLTest.TargetZoom.Occluder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z4: an occluding body's disc in panel px (whole, inner part in front of the target, off-centre limbs), bodies that do
// not occlude, the signed distance of panel pixels to the disc edge, and bad input
bool FSOLTargetZoomOccluderTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const double bodyR = 1.0e6;
    const double maxDistance = TNumericLimits<double>::Max();
    // A, C, D and F values regenerated after the 56b review (M2) by script from the osculating-circle form the code
    // uses; the independent check of that form is the exact-cone test at the end of this case
    const double wholeRadiusPx = 1813.863343626551;
    const double g = FMath::Asin(0.1) + FMath::Atan(50.0 / TZOOM_PX_PER_RAD);
    const double g2 = FMath::Asin(0.1) + FMath::Atan(30.0 / TZOOM_PX_PER_RAD);

    // A: the whole disc in front of the target
    const FSOLZoomOccluder discA = TZoomOccluder(FVector3d(1.0e7, 0.0, 0.0), bodyR, 2.0e7);
    TZoomExpectDisc(*this, TEXT("A"), discA, 1.0, 0.0, -wholeRadiusPx, 0.0, wholeRadiusPx);
    TZoomExpectAbs(*this, TEXT("A: radius is tan(asin(0.1)) x pxPerRad"), discA.RadiusPx,
        0.1 / FMath::Sqrt(0.99) * TZOOM_PX_PER_RAD, TZOOM_PX_TOL);

    // B: the target in front of the body
    const FSOLZoomOccluder discB = TZoomOccluder(FVector3d(1.0e7, 0.0, 0.0), bodyR, 8.0e6);
    TestFalse(TEXT("B: does not occlude"), discB.bOccludes);

    // C: only the inner part of the body is in front of the target
    const FSOLZoomOccluder discC = TZoomOccluder(FVector3d(1.0e7, 0.0, 0.0), bodyR, 9.5e6);
    TZoomExpectDisc(*this, TEXT("C"), discC, 1.0, 0.0, -1608.3468017279033, 0.0, 1608.3468017279033);
    TZoomExpectAbs(*this, TEXT("C: radius is tan(inner angle) x pxPerRad"), discC.RadiusPx,
        FMath::Tan(0.08888158539392918) * TZOOM_PX_PER_RAD, TZOOM_PX_TOL);

    // D: limb 50 px right of the panel centre
    const FSOLZoomOccluder discD = TZoomOccluder(1.0e7 * FVector3d(FMath::Cos(g), FMath::Sin(g), 0.0), bodyR, 2.0e7);
    TZoomExpectDisc(*this, TEXT("D"), discD, 1.0, 0.0, 50.0, 1863.863343626551, wholeRadiusPx);

    // E: the body behind the eye
    const FSOLZoomOccluder discE = TZoomOccluder(FVector3d(-1.0e7, 0.0, 0.0), bodyR, 2.0e7);
    TestFalse(TEXT("E: does not occlude"), discE.bOccludes);

    // F: limb 30 px above the panel centre (+y is down, so the direction is (0, -1))
    const FSOLZoomOccluder discF = TZoomOccluder(1.0e7 * FVector3d(FMath::Cos(g2), 0.0, FMath::Sin(g2)), bodyR,
        2.0e7);
    TZoomExpectDisc(*this, TEXT("F"), discF, 0.0, -1.0, 30.0, 1843.8633436265509, wholeRadiusPx);

    // Signed distance of panel pixels to the disc edge (negative inside)
    TZoomExpectAbs(*this, TEXT("A at (157.5, 157.5)"), OccluderSignedDistancePx(discA, FVector2D(157.5, 157.5)),
        -1591.1247075527885, TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("D at (60, 0)"), OccluderSignedDistancePx(discD, FVector2D(60.0, 0.0)), -10.0,
        TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("D at (40, 0)"), OccluderSignedDistancePx(discD, FVector2D(40.0, 0.0)), 10.0,
        TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("D at (60, 100)"), OccluderSignedDistancePx(discD, FVector2D(60.0, 100.0)),
        -7.2302977427000314, TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("D at (40, -100)"), OccluderSignedDistancePx(discD, FVector2D(40.0, -100.0)),
        12.739376240202773, TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("D at (0, 0)"), OccluderSignedDistancePx(discD, FVector2D(0.0, 0.0)), 50.0,
        TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("F at (0, -40)"), OccluderSignedDistancePx(discF, FVector2D(0.0, -40.0)), -10.0,
        TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("F at (0, -20)"), OccluderSignedDistancePx(discF, FVector2D(0.0, -20.0)), 10.0,
        TZOOM_PX_TOL);
    TZoomExpectAbs(*this, TEXT("F at (0, 0)"), OccluderSignedDistancePx(discF, FVector2D(0.0, 0.0)), 30.0,
        TZOOM_PX_TOL);

    // A non-occluding result is infinitely far from every pixel
    const FVector2D pixels[] = {FVector2D(0.0, 0.0), FVector2D(100.0, -50.0), FVector2D(-157.5, 157.5)};
    for (const FVector2D& pixel : pixels)
    {
        TZoomExpectExact(*this, FString::Printf(TEXT("B at (%g, %g): max"), pixel.X, pixel.Y),
            OccluderSignedDistancePx(discB, pixel), maxDistance);
        TZoomExpectExact(*this, FString::Printf(TEXT("E at (%g, %g): max"), pixel.X, pixel.Y),
            OccluderSignedDistancePx(discE, pixel), maxDistance);
        TZoomExpectExact(*this, FString::Printf(TEXT("default at (%g, %g): max"), pixel.X, pixel.Y),
            OccluderSignedDistancePx(FSOLZoomOccluder(), pixel), maxDistance);
    }

    // Invalid body radius
    const FVector3d ahead(1.0e7, 0.0, 0.0);
    const double badRadii[] = {0.0, -1.0, TZOOM_NAN};
    for (const double radius : badRadii)
    {
        TestFalse(FString::Printf(TEXT("body radius %g: no occlusion"), radius),
            TZoomOccluder(ahead, radius, 2.0e7).bOccludes);
    }

    // The eye inside or on the body
    const FSOLZoomOccluder eyeInside = TZoomOccluder(FVector3d(5.0e5, 0.0, 0.0), bodyR, 2.0e7);
    const FSOLZoomOccluder eyeOnSurface = TZoomOccluder(FVector3d(1.0e6, 0.0, 0.0), bodyR, 2.0e7);
    TestFalse(TEXT("eye inside the body: no occlusion"), eyeInside.bOccludes);
    TestFalse(TEXT("eye on the body: no occlusion"), eyeOnSurface.bOccludes);

    // Invalid target distance
    const double badDistances[] = {0.0, -1.0, TZOOM_NAN};
    for (const double distance : badDistances)
    {
        TestFalse(FString::Printf(TEXT("D %g: no occlusion"), distance),
            TZoomOccluder(ahead, bodyR, distance).bOccludes);
    }

    // Invalid pixel scale
    const double badScales[] = {0.0, -1.0, TZOOM_NAN};
    for (const double scale : badScales)
    {
        TestFalse(FString::Printf(TEXT("pxPerRad %g: no occlusion"), scale),
            TZoomOccluder(ahead, bodyR, 2.0e7, scale).bOccludes);
    }

    // Zero or non-finite eye-to-body vector
    TestFalse(TEXT("zero eyeToBody: no occlusion"), TZoomOccluder(FVector3d::ZeroVector, bodyR, 2.0e7).bOccludes);
    const FSOLZoomOccluder nanEye = TZoomOccluder(FVector3d(TZOOM_NAN, 0.0, 0.0), bodyR, 2.0e7);
    const FSOLZoomOccluder infEye = TZoomOccluder(FVector3d(TZOOM_INF, 0.0, 0.0), bodyR, 2.0e7);
    TestFalse(TEXT("NaN eyeToBody: no occlusion"), nanEye.bOccludes);
    TestFalse(TEXT("+inf eyeToBody: no occlusion"), infEye.bOccludes);

    // Test-after (56b review, written after the code): a rotated camera basis (forward +Y, right -X, up +Z), so the
    // camera-space vector (a, b, c) is the world vector (-b, a, c); the discs must equal the unrotated A, D and F
    const FVector3d turnedForward(0.0, 1.0, 0.0);
    const FVector3d turnedRight(-1.0, 0.0, 0.0);
    const FVector3d turnedUp(0.0, 0.0, 1.0);
    const auto turnedDisc = [&](const FVector3d& eyeToBodyM)
    {
        return OccluderDisc(eyeToBodyM, bodyR, 2.0e7, turnedForward, turnedRight, turnedUp, TZOOM_PX_PER_RAD);
    };
    TZoomExpectDisc(*this, TEXT("turned A"), turnedDisc(FVector3d(0.0, 1.0e7, 0.0)), 1.0, 0.0, -wholeRadiusPx, 0.0,
        wholeRadiusPx);
    TZoomExpectDisc(*this, TEXT("turned D"), turnedDisc(1.0e7 * FVector3d(-FMath::Sin(g), FMath::Cos(g), 0.0)), 1.0,
        0.0, 50.0, 1863.863343626551, wholeRadiusPx);
    TZoomExpectDisc(*this, TEXT("turned F"), turnedDisc(1.0e7 * FVector3d(0.0, FMath::Cos(g2), FMath::Sin(g2))), 0.0,
        -1.0, 30.0, 1843.8633436265509, wholeRadiusPx);
    TestFalse(TEXT("turned: a body on world +X is 90 deg left of the line of sight"),
        turnedDisc(FVector3d(1.0e7, 0.0, 0.0)).bOccludes);
    TestFalse(TEXT("turned: a body on world -Y is behind the eye"), turnedDisc(FVector3d(0.0, -1.0e7, 0.0)).bOccludes);

    // Test-after: far off the line of sight (gamma 70 and 87 deg) the panel shows the cone as a conic; the disc is
    // its osculating circle at the edge point nearest the panel centre, checked against the exact cone test at 840 px
    TZoomExpectOffAxisDisc(*this, 70.0, 50.0, FVector2D(1.0, 0.0));
    TZoomExpectOffAxisDisc(*this, 70.0, -100.0, FVector2D(1.0, 0.0));
    TZoomExpectOffAxisDisc(*this, 87.0, 50.0, FVector2D(0.0, -1.0));
    TZoomExpectOffAxisDisc(*this, 87.0, -300.0, FVector2D(0.6, 0.8));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomClosingTest, "SOLTest.TargetZoom.Closing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z5: closing speed along the line of sight and the time to the target while closing; receding, crossing and bad
// input are not closing with zero time
bool FSOLTargetZoomClosingTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // Closing
    TZoomExpectClosing(*this, TEXT("head-on"), ClosingState(FVector3d(1000.0, 0.0, 0.0), FVector3d(-50.0, 0.0, 0.0)),
        true, 50.0, 20.0);
    TZoomExpectClosing(*this, TEXT("3-4-5"), ClosingState(FVector3d(300.0, 400.0, 0.0), FVector3d(-30.0, -40.0, 0.0)),
        true, 50.0, 10.0);
    TZoomExpectClosing(*this, TEXT("oblique"), ClosingState(FVector3d(1000.0, 0.0, 0.0), FVector3d(-10.0, 100.0, 0.0)),
        true, 10.0, 100.0);
    TZoomExpectClosing(*this, TEXT("Dfill at 300 km/s"), ClosingState(FVector3d(TZOOM_FILL_D, 0.0, 0.0),
        FVector3d(-300000.0, 0.0, 0.0)), true, 300000.0, 658.2712108258036);

    // Receding and crossing
    TZoomExpectClosing(*this, TEXT("receding"), ClosingState(FVector3d(1000.0, 0.0, 0.0), FVector3d(50.0, 0.0, 0.0)),
        false, -50.0, 0.0);
    TZoomExpectClosing(*this, TEXT("crossing"), ClosingState(FVector3d(1000.0, 0.0, 0.0), FVector3d(0.0, 100.0, 0.0)),
        false, 0.0, 0.0);

    // Zero or non-finite position, non-finite velocity
    const FVector3d closingVelocity(-50.0, 0.0, 0.0);
    TZoomExpectClosing(*this, TEXT("zero position"), ClosingState(FVector3d::ZeroVector, closingVelocity), false,
        0.0, 0.0);
    TZoomExpectClosing(*this, TEXT("NaN position"), ClosingState(FVector3d(TZOOM_NAN, 0.0, 0.0), closingVelocity),
        false, 0.0, 0.0);
    TZoomExpectClosing(*this, TEXT("+inf position"), ClosingState(FVector3d(TZOOM_INF, 0.0, 0.0), closingVelocity),
        false, 0.0, 0.0);
    TZoomExpectClosing(*this, TEXT("NaN velocity"), ClosingState(FVector3d(1000.0, 0.0, 0.0),
        FVector3d(TZOOM_NAN, 0.0, 0.0)), false, 0.0, 0.0);
    TZoomExpectClosing(*this, TEXT("-inf velocity"), ClosingState(FVector3d(1000.0, 0.0, 0.0),
        FVector3d(-TZOOM_INF, 0.0, 0.0)), false, 0.0, 0.0);

    // Test-after (56b review, written after the code): closing only while the time is under
    // SOL::HUD_DURATION_UNKNOWN_S (1e12 s); above it the speed is kept, the time is 0 and the T line is hidden
    TZoomExpectClosing(*this, TEXT("1e9 m at 1e-10 m/s"), ClosingState(FVector3d(1.0e9, 0.0, 0.0),
        FVector3d(-1.0e-10, 0.0, 0.0)), false, 1.0e-10, 0.0);
    TZoomExpectClosing(*this, TEXT("time overflows"), ClosingState(FVector3d(1.0e9, 0.0, 0.0),
        FVector3d(-1.0e-300, 0.0, 0.0)), false, 1.0e-300, 0.0);
    TZoomExpectClosing(*this, TEXT("exactly at the cap"), ClosingState(FVector3d(1.0e12, 0.0, 0.0),
        FVector3d(-1.0, 0.0, 0.0)), false, 1.0, 0.0);
    TZoomExpectClosing(*this, TEXT("under the cap"), ClosingState(FVector3d(9.99e11, 0.0, 0.0),
        FVector3d(-1.0, 0.0, 0.0)), true, 1.0, 9.99e11);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomTimeAndTitleTest, "SOLTest.TargetZoom.TimeAndTitle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z6: the time-to-target text ("T " plus the HUD duration) only while closing, and the "name  type" title with "--"
// when both are empty; both append to an existing buffer and keep it
bool FSOLTargetZoomTimeAndTitleTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // Time to target while closing
    struct FSOLTZoomTimeRow
    {
        double TimeS;
        const TCHAR* Expected;
    };
    const FSOLTZoomTimeRow timeRows[] = {
        {10.0, TEXT("X|T 10 s")},
        {100.0, TEXT("X|T 1:40")},
        {658.2712108258036, TEXT("X|T 10:58")},
        {3725.6, TEXT("X|T 1:02:06")},
        {200000.0, TEXT("X|T 2 d 07 h")},
    };
    for (const FSOLTZoomTimeRow& row : timeRows)
    {
        FSOLZoomClosing closing;
        closing.bClosing = true;
        closing.ClosingSpeedMps = 1.0;
        closing.TimeS = row.TimeS;
        FString text(TEXT("X|"));
        AppendTimeToTarget(text, closing);
        TestEqual(FString::Printf(TEXT("T for %g s"), row.TimeS), text, FString(row.Expected));

        // The text after "T " is exactly the HUD duration
        FString duration(TEXT("X|T "));
        SOLHudFormat::AppendDurationS(duration, row.TimeS);
        TestEqual(FString::Printf(TEXT("T for %g s matches AppendDurationS"), row.TimeS), text, duration);
    }

    // Not closing: the buffer is unchanged
    FString notClosing(TEXT("X|"));
    AppendTimeToTarget(notClosing, FSOLZoomClosing());
    TestEqual(TEXT("not closing: unchanged"), notClosing, FString(TEXT("X|")));

    // Test-after (56b review, written after the code): the label is SOLMenuText::CHASE_TIME_LABEL; a hand-built
    // closing state at or above the 1e12 s cap reads "T --" (AppendDurationS), just under it a day count; a real
    // closing state with a tiny closing speed shows no T line at all
    const FSOLTZoomTimeRow capRows[] = {
        {1.0e12, TEXT("X|T --")},
        {1.0e19, TEXT("X|T --")},
        {9.99e11, TEXT("X|T 11562500 d 00 h")},
    };
    for (const FSOLTZoomTimeRow& row : capRows)
    {
        FSOLZoomClosing closing;
        closing.bClosing = true;
        closing.ClosingSpeedMps = 1.0;
        closing.TimeS = row.TimeS;
        FString text(TEXT("X|"));
        AppendTimeToTarget(text, closing);
        TestEqual(FString::Printf(TEXT("T for %g s"), row.TimeS), text, FString(row.Expected));
        FString duration(TEXT("X|"));
        duration += SOLMenuText::CHASE_TIME_LABEL;
        SOLHudFormat::AppendDurationS(duration, row.TimeS);
        TestEqual(FString::Printf(TEXT("T for %g s is the label and AppendDurationS"), row.TimeS), text, duration);
    }
    FString tinySpeed(TEXT("X|"));
    AppendTimeToTarget(tinySpeed, ClosingState(FVector3d(1.0e9, 0.0, 0.0), FVector3d(-1.0e-10, 0.0, 0.0)));
    TestEqual(TEXT("1e9 m at 1e-10 m/s: no T line"), tinySpeed, FString(TEXT("X|")));

    // Title
    struct FSOLTZoomTitleRow
    {
        const TCHAR* Name;
        const TCHAR* TypeName;
        const TCHAR* Expected;
    };
    const FSOLTZoomTitleRow titleRows[] = {
        {TEXT("Mars"), TEXT("Planet"), TEXT("X|Mars  Planet")},
        {TEXT("Target 12"), TEXT("Dropped target"), TEXT("X|Target 12  Dropped target")},
        {TEXT("Mars"), TEXT(""), TEXT("X|Mars")},
        {TEXT(""), TEXT("Planet"), TEXT("X|Planet")},
        {TEXT(""), TEXT(""), TEXT("X|--")},
    };
    for (const FSOLTZoomTitleRow& row : titleRows)
    {
        FString text(TEXT("X|"));
        AppendTargetTitle(text, FStringView(row.Name), FStringView(row.TypeName));
        TestEqual(FString::Printf(TEXT("title (\"%s\", \"%s\")"), row.Name, row.TypeName), text,
            FString(row.Expected));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomZoomTextTest, "SOLTest.TargetZoom.ZoomText",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z7: the zoom factor readout ("MAX" at the clamp, "x", "Kx" and "Mx" forms otherwise, "--" for bad input)
bool FSOLTargetZoomZoomTextTest::RunTest(const FString& /*parameters*/)
{
    // At the clamp
    TestEqual(TEXT("MAX at Zmax"), TZoomZoomText(TZOOM_MAX_ZOOM, true), FString(TEXT("MAX")));
    TestEqual(TEXT("MAX at 2"), TZoomZoomText(2.0, true), FString(TEXT("MAX")));

    // Below the clamp
    struct FSOLTZoomTextRow
    {
        double Zoom;
        const TCHAR* Expected;
    };
    const FSOLTZoomTextRow rows[] = {
        {1.0, TEXT("1.0x")},
        {1.04, TEXT("1.0x")},
        {3.7449, TEXT("3.7x")},
        {9.94, TEXT("9.9x")},
        {37.4, TEXT("37x")},
        {TZOOM_SPLIT_ZOOM, TEXT("115x")},
        {999.4, TEXT("999x")},
        {9999.4, TEXT("9999x")},
        {12345.0, TEXT("12.3Kx")},
        {99949.0, TEXT("99.9Kx")},
        {456789.0, TEXT("457Kx")},
        {999499.0, TEXT("999Kx")},
        {5999941.973481799, TEXT("6.00Mx")},
        {9994000.0, TEXT("9.99Mx")},
        {11400000.0, TEXT("11.4Mx")},
    };
    for (const FSOLTZoomTextRow& row : rows)
    {
        TestEqual(FString::Printf(TEXT("zoom %.17g"), row.Zoom), TZoomZoomText(row.Zoom, false),
            FString(row.Expected));
    }

    // Invalid zooms
    const double badZooms[] = {0.5, 0.0, -1.0, TZOOM_NAN, TZOOM_INF};
    for (const double zoom : badZooms)
    {
        TestEqual(FString::Printf(TEXT("zoom %g: --"), zoom), TZoomZoomText(zoom, false), FString(TEXT("--")));
    }

    // Test-after (56b review, written after the code): "MAX" is the player-facing SOLMenuText label
    TestEqual(TEXT("MAX is SOLMenuText::TARGET_ZOOM_MAX"), TZoomZoomText(TZOOM_MAX_ZOOM, true),
        FString(SOLMenuText::TARGET_ZOOM_MAX));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomFovTextTest, "SOLTest.TargetZoom.FovText",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z8: the field of view readout in deg, arcmin or arcsec with three significant digits, over the whole 90 deg to
// 0.00001 deg range, and "--" for bad input
bool FSOLTargetZoomFovTextTest::RunTest(const FString& /*parameters*/)
{
    struct FSOLTZoomFovRow
    {
        double FovDeg;
        const TCHAR* Expected;
    };
    const FSOLTZoomFovRow rows[] = {
        // Degrees
        {90.0, TEXT("90.0 deg")},
        {89.99929204318242, TEXT("90.0 deg")},
        {70.12224890661125, TEXT("70.1 deg")},
        {19.84721745535681, TEXT("19.8 deg")},
        {12.3456, TEXT("12.3 deg")},
        {9.996, TEXT("10.0 deg")},
        {1.974911396686623, TEXT("1.97 deg")},
        {1.145877395366972, TEXT("1.15 deg")},
        {1.0, TEXT("1.00 deg")},
        // Arcminutes
        {0.999, TEXT("59.9 arcmin")},
        {0.9999, TEXT("60.0 arcmin")},
        {0.5, TEXT("30.0 arcmin")},
        {0.1145915781247664, TEXT("6.88 arcmin")},
        {0.0166667, TEXT("1.00 arcmin")},
        // Arcseconds
        {0.0166, TEXT("59.8 arcsec")},
        {0.011481474626637195, TEXT("41.3 arcsec")},
        {0.0123, TEXT("44.3 arcsec")},
        {0.00027778, TEXT("1.00 arcsec")},
        {0.000277, TEXT("0.997 arcsec")},
        {1.9098777876957616e-05, TEXT("0.0688 arcsec")},
        {1.0e-5, TEXT("0.0360 arcsec")},
        {1.0e-6, TEXT("0.00360 arcsec")},
    };
    for (const FSOLTZoomFovRow& row : rows)
    {
        TestEqual(FString::Printf(TEXT("FOV %.17g deg"), row.FovDeg), TZoomFovText(row.FovDeg),
            FString(row.Expected));
    }

    // The minimum FOV constant reads 0.0360 arcsec
    TestEqual(TEXT("MIN_FOV_DEG"), TZoomFovText(static_cast<double>(SOL::TargetZoom::MIN_FOV_DEG)),
        FString(TEXT("0.0360 arcsec")));

    // Full range sweep: 200 values log-spaced from 90 down to 1e-5 degrees
    const TCHAR* units[] = {TEXT(" deg"), TEXT(" arcmin"), TEXT(" arcsec")};
    constexpr int32 sweepCount = 200;
    for (int32 index = 0; index < sweepCount; ++index)
    {
        const double fovDeg = 90.0 * FMath::Pow(1.0e-5 / 90.0, static_cast<double>(index) / (sweepCount - 1));
        const FString text = TZoomFovText(fovDeg);
        const FString label = FString::Printf(TEXT("sweep %d (%.17g deg) \"%s\""), index, fovDeg, *text);
        TestFalse(label + TEXT(": not empty"), text.IsEmpty());

        // Exactly one unit at the end, and three significant digits before it
        FString number;
        bool bHasUnit = false;
        for (const TCHAR* unit : units)
        {
            if (text.EndsWith(unit, ESearchCase::CaseSensitive))
            {
                number = text.LeftChop(FCString::Strlen(unit));
                bHasUnit = true;
            }
        }
        TestTrue(label + TEXT(": ends in deg, arcmin or arcsec"), bHasUnit);
        TestEqual(label + TEXT(": three significant digits"), TZoomSignificantDigits(number), 3);
    }

    // Invalid fields
    const double badFovs[] = {0.0, -1.0, TZOOM_NAN, TZOOM_INF};
    for (const double fovDeg : badFovs)
    {
        TestEqual(FString::Printf(TEXT("FOV %g: --"), fovDeg), TZoomFovText(fovDeg), FString(TEXT("--")));
    }

    // Test-after (56b review, written after the code): far under MIN_FOV_DEG the decimals stop at 10, so the text
    // stays short (no unbounded allocation)
    TestEqual(TEXT("FOV 1e-12 deg: 10 decimals"), TZoomFovText(1.0e-12), FString(TEXT("0.0000000036 arcsec")));
    const FString tinyText = TZoomFovText(1.0e-300);
    TestTrue(FString::Printf(TEXT("FOV 1e-300 deg: short text \"%s\""), *tinyText),
        tinyText.Len() <= 32 && tinyText.EndsWith(TEXT(" arcsec"), ESearchCase::CaseSensitive));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomPanelLayoutTest, "SOLTest.TargetZoom.PanelLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z9: the panel is a square the radar's size rounded to the capture's whole-pixel side, directly above the radar's
// avoid box by the panel gap with its right edge on the HUD margin, every edge on a whole pixel, at every supported
// canvas; bad canvas sizes or scales give an invalid box
bool FSOLTargetZoomPanelLayoutTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const double radarRadiusPx = static_cast<double>(SOL::HudGeometry::RADAR_RADIUS_PX);
    const double marginPx = static_cast<double>(SOL::HudGeometry::HUD_MARGIN_PX);
    const double gapPx = static_cast<double>(SOL::TargetZoom::PANEL_GAP_PX);

    // Panel side
    struct FSOLTZoomSideRow
    {
        double Scale;
        double SidePx;
    };
    const FSOLTZoomSideRow sides[] = {{1.0, 210.0}, {1.5, 315.0}, {2.0, 420.0}, {4.0, 840.0}, {0.75, 157.5}};
    for (const FSOLTZoomSideRow& row : sides)
    {
        TZoomExpectAbs(*this, FString::Printf(TEXT("side at scale %g"), row.Scale), PanelSidePx(row.Scale),
            row.SidePx, TZOOM_PX_TOL);
        TZoomExpectAbs(*this, FString::Printf(TEXT("side at scale %g is the radar diameter"), row.Scale),
            PanelSidePx(row.Scale), 2.0 * radarRadiusPx * row.Scale, TZOOM_PX_TOL);
    }
    const double badScales[] = {0.0, -1.0, TZOOM_NAN};
    for (const double scale : badScales)
    {
        TZoomExpectExact(*this, FString::Printf(TEXT("side at scale %g: 0"), scale), PanelSidePx(scale), 0.0);
        TZoomExpectExact(*this, FString::Printf(TEXT("screen side at scale %g: 0"), scale), PanelScreenSidePx(scale),
            0.0);
    }

    // Panel rectangles at the automatic UI scale (height / 720, SDD 8 Amendment 4, as the HUD computes it): the radar's
    // avoid box top at H - 266.5 s less the 16 s gap (SDD 56 4.2, back to 16 under #61 part 61d), so unsnapped
    // (W - 226 s, H - 492.5 s)-(W - 16 s, H - 282.5 s); every edge on a whole device pixel with the side
    // floor(210 s + 0.5) (the full-quality capture side): the right edge rounds left, the top (from the unrounded
    // side) rounds down the screen. Rows at 540, 900 and 1050 have a side with a .5 / .25 fraction (157.5 -> 158,
    // 262.5 -> 263, 306.25 -> 306)
    struct FSOLTZoomRectRow
    {
        double WidthPx;
        double HeightPx;
        double MinX;
        double MinY;
        double MaxX;
        double MaxY;
    };
    const FSOLTZoomRectRow rects[] = {
        {1280.0, 720.0, 1054.0, 228.0, 1264.0, 438.0},
        {1920.0, 1080.0, 1581.0, 342.0, 1896.0, 657.0},
        {2560.0, 1440.0, 2108.0, 455.0, 2528.0, 875.0},
        {3840.0, 2160.0, 3162.0, 683.0, 3792.0, 1313.0},
        {1440.0, 1080.0, 1101.0, 342.0, 1416.0, 657.0},
        {960.0, 540.0, 790.0, 171.0, 948.0, 329.0},
        {1600.0, 900.0, 1317.0, 285.0, 1580.0, 548.0},
        {1680.0, 1050.0, 1350.0, 332.0, 1656.0, 638.0},
    };
    for (const FSOLTZoomRectRow& row : rects)
    {
        const double scale = static_cast<double>(SOLHoloMenu::UiScaleForHeight(static_cast<float>(row.HeightPx)));
        const FBox2D box = PanelRect(row.WidthPx, row.HeightPx, scale);
        const FString label = FString::Printf(TEXT("rect %gx%g at %g %s"), row.WidthPx, row.HeightPx, scale,
            *TZoomBoxText(box));
        TestTrue(label + TEXT(": valid"), box.bIsValid != 0);
        TZoomExpectAbs(*this, label + TEXT(": min x"), box.Min.X, row.MinX, TZOOM_PX_TOL);
        TZoomExpectAbs(*this, label + TEXT(": min y"), box.Min.Y, row.MinY, TZOOM_PX_TOL);
        TZoomExpectAbs(*this, label + TEXT(": max x"), box.Max.X, row.MaxX, TZOOM_PX_TOL);
        TZoomExpectAbs(*this, label + TEXT(": max y"), box.Max.Y, row.MaxY, TZOOM_PX_TOL);

        // Square with the capture's whole-pixel side, every edge on a whole pixel, the right edge on the margin (the
        // radar's right edge) less under a pixel, the bottom the gap above the radar's avoid box less up to 1.5 px or
        // plus up to 0.5 px (the top's snap plus the side's rounding), on screen
        const double side = PanelSidePx(scale);
        const double screenSide = PanelScreenSidePx(scale);
        const FBox2D radar = SOLRadar::ScreenLayout(static_cast<float>(row.WidthPx), static_cast<float>(row.HeightPx),
            static_cast<float>(scale)).AvoidBox;
        TZoomExpectExact(*this, label + TEXT(": the screen side is the full-quality capture side"), screenSide,
            static_cast<double>(CaptureSidePx(side, 1.0)));
        TestTrue(label + TEXT(": the screen side is the side rounded half up"), screenSide == FMath::FloorToDouble(
            side + 0.5));
        TZoomExpectExact(*this, label + TEXT(": width is the screen side"), box.Max.X - box.Min.X, screenSide);
        TZoomExpectExact(*this, label + TEXT(": height is the screen side"), box.Max.Y - box.Min.Y, screenSide);
        TestTrue(label + TEXT(": every edge on a whole pixel"), box.Min.X == FMath::RoundToDouble(box.Min.X)
            && box.Min.Y == FMath::RoundToDouble(box.Min.Y) && box.Max.X == FMath::RoundToDouble(box.Max.X)
            && box.Max.Y == FMath::RoundToDouble(box.Max.Y));
        const double rightSnapPx = row.WidthPx - marginPx * scale - box.Max.X;
        TestTrue(FString::Printf(TEXT("%s: right edge on the margin less %g px of snap (< 1)"), *label, rightSnapPx),
            rightSnapPx >= 0.0 && rightSnapPx < 1.0);
        TestTrue(label + TEXT(": right edge within a pixel of the radar's"), box.Max.X <= radar.Max.X
            && box.Max.X > radar.Max.X - 1.0);
        const double belowGapPx = radar.Min.Y - box.Max.Y;
        TestTrue(FString::Printf(TEXT("%s: gap above the radar box %g px, the gap less under 1.5 px or plus under 0.5"),
            *label, belowGapPx), belowGapPx < gapPx * scale + 0.5 && belowGapPx > gapPx * scale - 1.5);
        TestTrue(label + TEXT(": the top is the unrounded top rounded down the screen (under a pixel)"),
            box.Min.Y >= radar.Min.Y - gapPx * scale - side - TZOOM_PX_TOL
            && box.Min.Y < radar.Min.Y - gapPx * scale - side + 1.0);
        TestTrue(label + TEXT(": on screen"), box.Min.X >= 0.0 && box.Min.Y >= 0.0);
        TestTrue(label + TEXT(": the side is the radar's diameter"), FMath::IsNearlyEqual(side,
            2.0 * radarRadiusPx * scale, TZOOM_PX_TOL));
    }

    // Invalid canvas size or scale
    const double badValues[] = {0.0, -1.0, TZOOM_NAN};
    for (const double bad : badValues)
    {
        TestTrue(FString::Printf(TEXT("width %g: invalid box"), bad), PanelRect(bad, 1080.0, 1.0).bIsValid == 0);
        TestTrue(FString::Printf(TEXT("height %g: invalid box"), bad), PanelRect(1920.0, bad, 1.0).bIsValid == 0);
        TestTrue(FString::Printf(TEXT("scale %g: invalid box"), bad), PanelRect(1920.0, 1080.0, bad).bIsValid == 0);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomCaptureSizeTest, "SOLTest.TargetZoom.CaptureSize",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z10: the capture side is the panel side times the preset's scale, rounded, with a 32 px floor; the per-preset scale
// and refresh rate tables, clamped to the preset range
bool FSOLTargetZoomCaptureSizeTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // Capture side
    struct FSOLTZoomCaptureRow
    {
        double SidePx;
        double Scale;
        int32 Expected;
    };
    const FSOLTZoomCaptureRow rows[] = {
        {315.0, 0.5, 158},
        {315.0, 0.75, 236},
        {315.0, 1.0, 315},
        {210.0, 0.5, 105},
        {420.0, 0.75, 315},
        {840.0, 1.0, 840},
        {40.0, 0.5, 32},
        {315.0, 1.5, 315},
        {315.0, 0.0, 0},
        {315.0, TZOOM_NAN, 0},
        {0.0, 1.0, 0},
        {TZOOM_NAN, 1.0, 0},
    };
    for (const FSOLTZoomCaptureRow& row : rows)
    {
        TestEqual(FString::Printf(TEXT("capture side (%g, %g)"), row.SidePx, row.Scale),
            CaptureSidePx(row.SidePx, row.Scale), row.Expected);
    }
    TestEqual(TEXT("the 40 px panel floors at CAPTURE_MIN_SIDE_PX"), CaptureSidePx(40.0, 0.5),
        static_cast<int32>(SOL::TargetZoom::CAPTURE_MIN_SIDE_PX));

    // Per-preset scale and rate
    const double expectedScales[] = {0.5, 0.75, 1.0, 1.0, 1.0};
    const double expectedRates[] = {15.0, 20.0, 30.0, 0.0, 0.0};
    for (int32 preset = 0; preset < static_cast<int32>(std::size(expectedScales)); ++preset)
    {
        TZoomExpectExact(*this, FString::Printf(TEXT("scale of preset %d"), preset), CaptureScale(preset),
            expectedScales[preset]);
        TZoomExpectExact(*this, FString::Printf(TEXT("scale of preset %d equals the table"), preset),
            CaptureScale(preset), static_cast<double>(SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY[preset]));
        TZoomExpectExact(*this, FString::Printf(TEXT("rate of preset %d"), preset), CaptureRateHz(preset),
            expectedRates[preset]);
        TZoomExpectExact(*this, FString::Printf(TEXT("rate of preset %d equals the table"), preset),
            CaptureRateHz(preset), static_cast<double>(SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY[preset]));
    }

    // Out-of-range presets clamp
    TZoomExpectExact(*this, TEXT("scale of preset -1"), CaptureScale(-1), 0.5);
    TZoomExpectExact(*this, TEXT("scale of preset 7"), CaptureScale(7), 1.0);
    TZoomExpectExact(*this, TEXT("rate of preset -1"), CaptureRateHz(-1), 15.0);
    TZoomExpectExact(*this, TEXT("rate of preset 7"), CaptureRateHz(7), 0.0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomRefreshTest, "SOLTest.TargetZoom.Refresh",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z11: a capture once per refresh bucket of 1 / rate, every frame at rate 0 or bad rates, always when never captured,
// when time ran backwards or when forced; deterministic capture counts over ten seconds at 60 fps
bool FSOLTargetZoomRefreshTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;

    // Bucket edges
    TestFalse(TEXT("rate 15, 2.01 -> 2.06: same bucket"), ShouldCapture(2.06, 2.01, 15.0, false));
    TestTrue(TEXT("rate 15, 2.01 -> 2.07: next bucket"), ShouldCapture(2.07, 2.01, 15.0, false));
    TestFalse(TEXT("rate 30, 10.0 -> 10.03: same bucket"), ShouldCapture(10.03, 10.0, 30.0, false));
    TestTrue(TEXT("rate 30, 10.0 -> 10.034: next bucket"), ShouldCapture(10.034, 10.0, 30.0, false));

    // Every frame, never captured, time backwards, forced
    TestTrue(TEXT("rate 0: every frame"), ShouldCapture(2.06, 2.01, 0.0, false));
    TestTrue(TEXT("negative rate: every frame"), ShouldCapture(2.06, 2.01, -15.0, false));
    TestTrue(TEXT("NaN rate: every frame"), ShouldCapture(2.06, 2.01, TZOOM_NAN, false));
    TestTrue(TEXT("never captured"), ShouldCapture(2.06, TZOOM_NAN, 15.0, false));
    TestTrue(TEXT("now before last"), ShouldCapture(2.0, 3.0, 15.0, false));
    TestTrue(TEXT("forced in the same bucket"), ShouldCapture(2.06, 2.01, 15.0, true));
    TestTrue(TEXT("forced at the same time"), ShouldCapture(2.01, 2.01, 30.0, true));

    // 600 frames of 1/60 s from 0; the last capture time starts unset (NaN) and becomes now on each capture
    struct FSOLTZoomSweepRow
    {
        double RateHz;
        int32 Captures;
    };
    const FSOLTZoomSweepRow sweeps[] = {{15.0, 150}, {20.0, 200}, {30.0, 300}};
    for (const FSOLTZoomSweepRow& sweep : sweeps)
    {
        double lastS = TZOOM_NAN;
        int32 captures = 0;
        bool bCapturedFirst = false;
        for (int32 frame = 0; frame < 600; ++frame)
        {
            const double nowS = static_cast<double>(frame) / 60.0;
            if (ShouldCapture(nowS, lastS, sweep.RateHz, false))
            {
                bCapturedFirst = bCapturedFirst || frame == 0;
                lastS = nowS;
                ++captures;
            }
        }
        TestTrue(FString::Printf(TEXT("rate %g: first capture at t 0"), sweep.RateHz), bCapturedFirst);
        TestEqual(FString::Printf(TEXT("rate %g: captures in 600 frames"), sweep.RateHz), captures, sweep.Captures);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomStarsTest, "SOLTest.TargetZoom.Stars",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z12: the eye pass shows stars only up to the maximum magnification, never for NaN
bool FSOLTargetZoomStarsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    TestTrue(TEXT("magnification 1 of 2"), EyePassShowsStars(1.0, 2.0));
    TestTrue(TEXT("magnification 2 of 2"), EyePassShowsStars(2.0, 2.0));
    TestFalse(TEXT("magnification 2.0001 of 2"), EyePassShowsStars(2.0001, 2.0));
    TestFalse(TEXT("magnification 100002.5 of 2"), EyePassShowsStars(100002.5, 2.0));
    TestFalse(TEXT("NaN magnification"), EyePassShowsStars(TZOOM_NAN, 2.0));
    TestFalse(TEXT("NaN maximum"), EyePassShowsStars(1.0, TZOOM_NAN));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomCameraRotationTest, "SOLTest.TargetZoom.CameraRotation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z13: the zoom camera looks along the line of sight with the view's up kept as close as possible, falls back to
// forward x right when up is parallel, and is the identity for bad input; always a unit quaternion
bool FSOLTargetZoomCameraRotationTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const FVector3d xAxis(1.0, 0.0, 0.0);
    const FVector3d yAxis(0.0, 1.0, 0.0);
    const FVector3d zAxis(0.0, 0.0, 1.0);

    // Straight ahead with the view's axes
    const FQuat4d ahead = ZoomCameraRotation(xAxis, zAxis, yAxis);
    TZoomExpectVec(*this, TEXT("ahead: X"), ahead.RotateVector(xAxis), 1.0, 0.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("ahead: Y"), ahead.RotateVector(yAxis), 0.0, 1.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("ahead: Z"), ahead.RotateVector(zAxis), 0.0, 0.0, 1.0, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("ahead"), ahead);

    // Looking right (an unnormalised line of sight); right passed as the expected Y axis
    const FQuat4d right = ZoomCameraRotation(FVector3d(0.0, 5.0, 0.0), zAxis, FVector3d(-1.0, 0.0, 0.0));
    TZoomExpectVec(*this, TEXT("right: X"), right.RotateVector(xAxis), 0.0, 1.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("right: Z"), right.RotateVector(zAxis), 0.0, 0.0, 1.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("right: Y"), right.RotateVector(yAxis), -1.0, 0.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("right"), right);

    // Rolled view up; right passed as the expected Y axis
    const FQuat4d rolled = ZoomCameraRotation(xAxis, FVector3d(0.0, 0.6, 0.8), FVector3d(0.0, 0.8, -0.6));
    TZoomExpectVec(*this, TEXT("rolled: Z"), rolled.RotateVector(zAxis), 0.0, 0.6, 0.8, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("rolled: Y"), rolled.RotateVector(yAxis), 0.0, 0.8, -0.6, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("rolled"), rolled);

    // An up that is not orthogonal to the line of sight is made orthogonal
    const FQuat4d leaning = ZoomCameraRotation(xAxis, FVector3d(0.5, 0.0, 1.0), yAxis);
    TZoomExpectVec(*this, TEXT("leaning up: Z"), leaning.RotateVector(zAxis), 0.0, 0.0, 1.0, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("leaning up"), leaning);

    // Up parallel to the line of sight: up comes from forward x right
    const FQuat4d parallel = ZoomCameraRotation(zAxis, FVector3d(0.0, 0.0, 2.0), yAxis);
    TZoomExpectVec(*this, TEXT("parallel: X"), parallel.RotateVector(xAxis), 0.0, 0.0, 1.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("parallel: Y"), parallel.RotateVector(yAxis), 0.0, 1.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("parallel: Z"), parallel.RotateVector(zAxis), -1.0, 0.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("parallel"), parallel);

    // Identity for a zero or non-finite line of sight, or up and right both parallel to it
    TZoomExpectIdentity(*this, TEXT("zero LOS"), ZoomCameraRotation(FVector3d::ZeroVector, zAxis, yAxis));
    TZoomExpectIdentity(*this, TEXT("NaN LOS"), ZoomCameraRotation(FVector3d(TZOOM_NAN, 0.0, 0.0), zAxis, yAxis));
    TZoomExpectIdentity(*this, TEXT("+inf LOS"), ZoomCameraRotation(FVector3d(TZOOM_INF, 1.0, 0.0), zAxis, yAxis));
    TZoomExpectIdentity(*this, TEXT("up and right parallel"), ZoomCameraRotation(xAxis, FVector3d(2.0, 0.0, 0.0),
        FVector3d(-1.0, 0.0, 0.0)));

    // Test-after (56b review, written after the code): a usable up wins over a right that disagrees with it, so an
    // implementation that builds from right first fails
    const FQuat4d upFirst = ZoomCameraRotation(xAxis, zAxis, FVector3d(0.0, 0.8, 0.6));
    TZoomExpectVec(*this, TEXT("up first: Z"), upFirst.RotateVector(zAxis), 0.0, 0.0, 1.0, TZOOM_AXIS_TOL);
    TZoomExpectVec(*this, TEXT("up first: Y"), upFirst.RotateVector(yAxis), 0.0, 1.0, 0.0, TZOOM_AXIS_TOL);
    TZoomExpectUnit(*this, TEXT("up first"), upFirst);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHullBoundsTest, "SOLTest.TargetZoom.HullBounds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z14: a hull's bounding sphere from its transform and local box (centre transformed, radius the scaled box half
// diagonal), negative scale, and the zero-radius fallback for non-finite input
bool FSOLTargetZoomHullBoundsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const FVector3d unitScale(1.0, 1.0, 1.0);
    const FVector3d coneExtent(15.0, 6.0, 6.0);
    const FVector3d origin(100.0, 200.0, 300.0);
    const double coneRadius = 17.233687939614086;

    // Cone hull
    const FSOLZoomBounds cone = HullBounds(FVector3d::ZeroVector, FQuat4d::Identity, unitScale,
        FVector3d::ZeroVector, coneExtent);
    TZoomExpectVec(*this, TEXT("cone: centre"), cone.CentreM, 0.0, 0.0, 0.0, 1.0e-9);
    TZoomExpectRel(*this, TEXT("cone: radius"), cone.RadiusM, coneRadius, TZOOM_REL);
    TZoomExpectAbs(*this, TEXT("cone: diameter agrees with NPC_HULL_BOUNDING_DIAMETER_M"), 2.0 * cone.RadiusM,
        static_cast<double>(SOL::NPC_HULL_BOUNDING_DIAMETER_M), 1.0e-3);

    // Box hull
    const FSOLZoomBounds box = HullBounds(FVector3d::ZeroVector, FQuat4d::Identity, unitScale,
        FVector3d::ZeroVector, FVector3d(15.0, 7.5, 2.7));
    TZoomExpectRel(*this, TEXT("box: radius"), box.RadiusM, 16.98646520027048, TZOOM_REL);

    // Offset and rotation
    const FQuat4d quarterTurn(FVector3d(0.0, 0.0, 1.0), UE_DOUBLE_PI / 2.0);
    const FSOLZoomBounds turned = HullBounds(origin, quarterTurn, FVector3d(2.0, 1.0, 1.0), FVector3d(1.0, 0.0, 0.0),
        coneExtent);
    TZoomExpectVec(*this, TEXT("turned: centre"), turned.CentreM, 100.0, 202.0, 300.0, 1.0e-9);
    TZoomExpectRel(*this, TEXT("turned: radius"), turned.RadiusM, 31.176914536239792, TZOOM_REL);

    // Negative scale gives the radius of the positive scale
    const FSOLZoomBounds mirrored = HullBounds(FVector3d::ZeroVector, FQuat4d::Identity, FVector3d(-1.0, 1.0, 1.0),
        FVector3d::ZeroVector, coneExtent);
    TZoomExpectRel(*this, TEXT("mirrored: radius"), mirrored.RadiusM, coneRadius, TZOOM_REL);

    // Non-finite input with a finite origin: radius 0, centre at the origin
    const FVector3d nanVector(TZOOM_NAN, 0.0, 0.0);
    const FVector3d infVector(TZOOM_INF, 1.0, 1.0);
    const FSOLZoomBounds badBounds[] = {
        HullBounds(origin, FQuat4d(TZOOM_NAN, 0.0, 0.0, 1.0), unitScale, FVector3d::ZeroVector, coneExtent),
        HullBounds(origin, FQuat4d::Identity, nanVector, FVector3d::ZeroVector, coneExtent),
        HullBounds(origin, FQuat4d::Identity, infVector, FVector3d::ZeroVector, coneExtent),
        HullBounds(origin, FQuat4d::Identity, unitScale, nanVector, coneExtent),
        HullBounds(origin, FQuat4d::Identity, unitScale, FVector3d::ZeroVector, nanVector),
        HullBounds(origin, FQuat4d::Identity, unitScale, FVector3d::ZeroVector, infVector),
    };
    for (int32 index = 0; index < static_cast<int32>(std::size(badBounds)); ++index)
    {
        const FString label = FString::Printf(TEXT("non-finite input %d"), index);
        TZoomExpectExact(*this, label + TEXT(": radius 0"), badBounds[index].RadiusM, 0.0);
        TZoomExpectVec(*this, label + TEXT(": centre at the origin"), badBounds[index].CentreM, 100.0, 200.0, 300.0,
            0.0);
    }

    // A non-finite origin: radius 0, centre zero
    const FSOLZoomBounds badOrigin = HullBounds(nanVector, FQuat4d::Identity, unitScale, FVector3d::ZeroVector,
        coneExtent);
    TZoomExpectExact(*this, TEXT("NaN origin: radius 0"), badOrigin.RadiusM, 0.0);
    TZoomExpectVec(*this, TEXT("NaN origin: centre zero"), badOrigin.CentreM, 0.0, 0.0, 0.0, 0.0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomConstantsTest, "SOLTest.TargetZoom.Constants",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Z15: every SOL::TargetZoom constant by name, the quality tables' shape, and the derived checks (maximum zoom, near
// field range, star magnification, the near pass precision margin)
bool FSOLTargetZoomConstantsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoom;
    const double minFov = static_cast<double>(SOL::TargetZoom::MIN_FOV_DEG);
    const double nearFov = static_cast<double>(SOL::TargetZoom::NEAR_PASS_FOV_DEG);

    // The constants table
    TZoomExpectExact(*this, TEXT("MIN_FOV_DEG"), minFov, 1.0e-5);
    TZoomExpectExact(*this, TEXT("REFERENCE_FOV_DEG"), static_cast<double>(SOL::TargetZoom::REFERENCE_FOV_DEG), 90.0);
    TZoomExpectExact(*this, TEXT("REFERENCE_FOV_DEG is SHIP_CAMERA_BASE_FOV_DEG"),
        static_cast<double>(SOL::TargetZoom::REFERENCE_FOV_DEG), static_cast<double>(SOL::SHIP_CAMERA_BASE_FOV_DEG));
    TZoomExpectExact(*this, TEXT("NEAR_PASS_FOV_DEG"), nearFov, 1.0);
    TZoomExpectExact(*this, TEXT("NEAR_CLIP_RADII"), static_cast<double>(SOL::TargetZoom::NEAR_CLIP_RADII), 1.5);
    TZoomExpectExact(*this, TEXT("NEAR_CLIP_MIN_M"), static_cast<double>(SOL::TargetZoom::NEAR_CLIP_MIN_M), 0.1);
    TZoomExpectExact(*this, TEXT("STAR_MAX_MAGNIFICATION"),
        static_cast<double>(SOL::TargetZoom::STAR_MAX_MAGNIFICATION), 2.0);
    TestEqual(TEXT("MAX_OCCLUDERS"), static_cast<int32>(SOL::TargetZoom::MAX_OCCLUDERS), 4);
    TZoomExpectExact(*this, TEXT("PANEL_GAP_PX"), static_cast<double>(SOL::TargetZoom::PANEL_GAP_PX), 16.0);
    TZoomExpectExact(*this, TEXT("HUD_MARGIN_PX"), static_cast<double>(SOL::HudGeometry::HUD_MARGIN_PX), 16.0);
    TestEqual(TEXT("CAPTURE_MIN_SIDE_PX"), static_cast<int32>(SOL::TargetZoom::CAPTURE_MIN_SIDE_PX), 32);
    TestEqual(TEXT("TARGET_ZOOM_CVAR"), FString(SOL::TargetZoom::TARGET_ZOOM_CVAR), FString(TEXT("sol.TargetZoom")));

    // Test-after (56b review, written after the code): the finite inside-target fraction and the shared HUD time cap
    TZoomExpectExact(*this, TEXT("MAX_TARGET_FRACTION"), static_cast<double>(SOL::TargetZoom::MAX_TARGET_FRACTION),
        1.0e6);
    TZoomExpectExact(*this, TEXT("HUD_DURATION_UNKNOWN_S"), static_cast<double>(SOL::HUD_DURATION_UNKNOWN_S), 1.0e12);

    // The quality tables: one entry per preset, the Q15 values, scales in (0, 1], rates 0 or positive
    const int32 scaleCount = static_cast<int32>(std::size(SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY));
    const int32 rateCount = static_cast<int32>(std::size(SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY));
    TestEqual(TEXT("scale table has one entry per preset"), scaleCount, SOLSettingsRules::QUALITY_PRESET_COUNT);
    TestEqual(TEXT("rate table has one entry per preset"), rateCount, SOLSettingsRules::QUALITY_PRESET_COUNT);
    const double expectedScales[] = {0.5, 0.75, 1.0, 1.0, 1.0};
    const double expectedRates[] = {15.0, 20.0, 30.0, 0.0, 0.0};
    const int32 count = FMath::Min3(scaleCount, rateCount, static_cast<int32>(std::size(expectedScales)));
    double previousPeriodS = TNumericLimits<double>::Max();
    for (int32 preset = 0; preset < count; ++preset)
    {
        const double scale = static_cast<double>(SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY[preset]);
        const double rate = static_cast<double>(SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY[preset]);
        TZoomExpectExact(*this, FString::Printf(TEXT("CAPTURE_SCALE_BY_QUALITY[%d]"), preset), scale,
            expectedScales[preset]);
        TZoomExpectExact(*this, FString::Printf(TEXT("CAPTURE_RATE_HZ_BY_QUALITY[%d]"), preset), rate,
            expectedRates[preset]);
        TestTrue(FString::Printf(TEXT("scale %d in (0, 1]"), preset), scale > 0.0 && scale <= 1.0);
        TestTrue(FString::Printf(TEXT("rate %d is 0 or positive"), preset), rate >= 0.0);

        // The refresh period (0 = every frame) never grows with the preset: Low is the slowest
        const double periodS = rate > 0.0 ? 1.0 / rate : 0.0;
        TestTrue(FString::Printf(TEXT("period of preset %d not longer than the one before"), preset),
            periodS <= previousPeriodS);
        previousPeriodS = periodS;
    }

    // Derived checks
    TZoomExpectRel(*this, TEXT("maximum zoom from MIN_FOV_DEG"), ZoomFromHalfFov(TZoomDegToRad(0.5 * minFov)),
        TZOOM_MAX_ZOOM, TZOOM_REL);
    TestTrue(TEXT("NEAR_PASS_FOV_DEG above MIN_FOV_DEG"), nearFov > minFov);
    TestTrue(TEXT("NEAR_PASS_FOV_DEG at most 90"), nearFov <= 90.0);
    TestTrue(TEXT("STAR_MAX_MAGNIFICATION at least 1"),
        static_cast<double>(SOL::TargetZoom::STAR_MAX_MAGNIFICATION) >= 1.0);

    // Precision margin of the near pass (SDD 56 section 4.4): float position error across an 840 px panel
    const double marginPx = 1.0 / (2.0 * FMath::Tan(TZoomDegToRad(0.5 * nearFov))) * 840.0 / 8388608.0;
    TestTrue(FString::Printf(TEXT("near pass precision margin %.6g px under 0.01 px"), marginPx), marginPx < 0.01);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
