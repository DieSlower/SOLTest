/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomMath.h"

#include "Menu/SOLMenuText.h"
#include "Menu/SOLSettingsRules.h"
#include "SOLConstants.h"
#include "UI/SOLHudFormat.h"
#include "UI/SOLRadarLayout.h"

#include <iterator>
#include <limits>

// Names here carry a ZOOM_MATH / ZoomMath prefix so unity builds do not collide with other anonymous namespaces
namespace
{
    constexpr double ZOOM_MATH_QUARTER_PI = UE_DOUBLE_PI / 4.0;              // The 90 degree reference half field
    constexpr double ZOOM_MATH_HALF_PI = UE_DOUBLE_PI / 2.0;                 // A half field must stay under this
    constexpr double ZOOM_MATH_DEG_TO_RAD = UE_DOUBLE_PI / 180.0;            // Degrees -> radians
    constexpr double ZOOM_MATH_PARALLEL_SIN2 = 1.0e-12;                      // sin^2 under this reads as parallel
    constexpr double ZOOM_MATH_ARCMIN_PER_DEG = 60.0;                        // FOV readout units
    constexpr double ZOOM_MATH_ARCSEC_PER_DEG = 3600.0;
    constexpr int32 ZOOM_MATH_FOV_SIG_DIGITS = 3;                            // FOV readout significant digits
    constexpr int32 ZOOM_MATH_FOV_NUMBER_CHARS = 64;                         // Stack buffer for the FOV exponent probe
    constexpr int32 ZOOM_MATH_FOV_MAX_DECIMALS = 10;                         // FOV readout decimals cap (bounded text)

    // Zoom factor readout bands (Q14): below each bound the matching format applies
    constexpr double ZOOM_MATH_ONE_DECIMAL_MAX = 9.95;                       // "%.1fx"
    constexpr double ZOOM_MATH_WHOLE_MAX = 9999.5;                           // "%.0fx"
    constexpr double ZOOM_MATH_KILO_DECIMAL_MAX = 99950.0;                   // "%.1fKx"
    constexpr double ZOOM_MATH_KILO_WHOLE_MAX = 999500.0;                    // "%.0fKx"
    constexpr double ZOOM_MATH_MEGA_TWO_DECIMALS_MAX = 9.995e6;              // "%.2fMx", else "%.1fMx"
    constexpr double ZOOM_MATH_KILO = 1.0e3;
    constexpr double ZOOM_MATH_MEGA = 1.0e6;

    // Readout texts (the player-facing labels live in SOLMenuText)
    constexpr const TCHAR* ZOOM_MATH_TEXT_INVALID = TEXT("--");
    constexpr const TCHAR* ZOOM_MATH_TEXT_TITLE_GAP = TEXT("  ");
    constexpr const TCHAR* ZOOM_MATH_TEXT_DEG = TEXT(" deg");
    constexpr const TCHAR* ZOOM_MATH_TEXT_ARCMIN = TEXT(" arcmin");
    constexpr const TCHAR* ZOOM_MATH_TEXT_ARCSEC = TEXT(" arcsec");

    constexpr int32 ZOOM_MATH_PRESET_COUNT = static_cast<int32>(std::size(SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY));
    static_assert(ZOOM_MATH_PRESET_COUNT == SOLSettingsRules::QUALITY_PRESET_COUNT,
        "One capture scale per quality preset");
    static_assert(static_cast<int32>(std::size(SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY)) ==
        SOLSettingsRules::QUALITY_PRESET_COUNT, "One capture rate per quality preset");

    //////////////////////////////////////////////////////////////////////////
    // Returns whether every component of a vector is finite
    bool ZoomMathIsFinite(const FVector3d& vector)
    {
        return FMath::IsFinite(vector.X) && FMath::IsFinite(vector.Y) && FMath::IsFinite(vector.Z);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a value is finite and strictly positive
    bool ZoomMathIsPositive(const double value)
    {
        return FMath::IsFinite(value) && value > 0.0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Normalises a finite non-zero vector without overflow or underflow; false (out untouched) otherwise
    bool ZoomMathUnit(const FVector3d& vector, FVector3d& outUnit)
    {
        if (!ZoomMathIsFinite(vector))
        {
            return false;
        }
        const double largest = FMath::Max3(FMath::Abs(vector.X), FMath::Abs(vector.Y), FMath::Abs(vector.Z));
        if (!(largest > 0.0))
        {
            return false;
        }
        const FVector3d scaled = vector / largest;
        outUnit = scaled / scaled.Size();
        return true;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the clamped preset index into the per-preset quality tables
    int32 ZoomMathPresetIndex(const int32 qualityPreset)
    {
        return FMath::Clamp(qualityPreset, 0, ZOOM_MATH_PRESET_COUNT - 1);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the decimal exponent of a positive value after rounding to the readout's significant digits
    int32 ZoomMathRoundedExponent(const double value)
    {
        // "%.2e" rounds to three significant digits, so 9.996 reads as 1.00e+01 and gives exponent 1
        TCHAR buffer[ZOOM_MATH_FOV_NUMBER_CHARS];
        FCString::Snprintf(buffer, ZOOM_MATH_FOV_NUMBER_CHARS, TEXT("%.*e"), ZOOM_MATH_FOV_SIG_DIGITS - 1, value);
        const TCHAR* exponentMark = FCString::Strchr(buffer, TEXT('e'));
        if (exponentMark == nullptr)
        {
            exponentMark = FCString::Strchr(buffer, TEXT('E'));
        }
        return exponentMark != nullptr ? FCString::Atoi(exponentMark + 1) : 0;
    }
}

//////////////////////////////////////////////////////////////////////////
// Zoom from the half field: 1 / tan(half); 0 when half <= 0, >= pi/2 or not finite
double SOLTargetZoom::ZoomFromHalfFov(const double halfFovRad)
{
    if (!ZoomMathIsPositive(halfFovRad) || halfFovRad >= ZOOM_MATH_HALF_PI)
    {
        return 0.0;
    }
    return 1.0 / FMath::Tan(halfFovRad);
}

//////////////////////////////////////////////////////////////////////////
// Half field from the zoom: atan(1 / zoom); 0 when zoom < 1 or not finite
double SOLTargetZoom::HalfFovFromZoom(const double zoom)
{
    if (!FMath::IsFinite(zoom) || zoom < 1.0)
    {
        return 0.0;
    }
    return FMath::Atan(1.0 / zoom);
}

//////////////////////////////////////////////////////////////////////////
// The view that makes the target's bounding sphere fill the panel, clamped to [minFov, 90 deg] (SDD 56 4.3)
FSOLZoomView SOLTargetZoom::ComputeZoomView(const double boundingRadiusM, const double distanceM,
    const double minFovDeg)
{
    FSOLZoomView view;
    if (!ZoomMathIsPositive(boundingRadiusM) || !ZoomMathIsPositive(distanceM) || FMath::IsNaN(minFovDeg) ||
        !(minFovDeg > 0.0))
    {
        return view;
    }

    // A minimum field is floored at MIN_FOV_DEG and one above the 90 degree reference reads as the reference
    const double minFovFlooredDeg = FMath::Max(minFovDeg, SOL::TargetZoom::MIN_FOV_DEG);
    const double minHalf = FMath::Min(0.5 * minFovFlooredDeg * ZOOM_MATH_DEG_TO_RAD, ZOOM_MATH_QUARTER_PI);
    view.bValid = true;

    // Eye inside or at the sphere: the reference view, the target covering the panel (a finite fraction)
    if (distanceM <= boundingRadiusM)
    {
        view.HalfFovRad = ZOOM_MATH_QUARTER_PI;
        view.Zoom = 1.0;
        view.TargetFraction = SOL::TargetZoom::MAX_TARGET_FRACTION;
        view.bAtReference = true;
        return view;
    }

    // Fill half-angle of the tangent cone, cancellation-free: tan(fill) = r / sqrt((D - r)(D + r))
    const double tangentM = FMath::Sqrt(distanceM - boundingRadiusM) * FMath::Sqrt(distanceM + boundingRadiusM);
    const double fill = FMath::Atan2(boundingRadiusM, tangentM);
    const double tanFill = boundingRadiusM / tangentM;

    // The clamp: each branch sets its own flag, so MAX never depends on a later float compare
    if (fill <= minHalf)
    {
        view.HalfFovRad = minHalf;
        view.Zoom = ZoomFromHalfFov(minHalf);
        view.TargetFraction = tanFill / FMath::Tan(minHalf);
        view.bAtMax = true;
    }
    else if (fill >= ZOOM_MATH_QUARTER_PI)
    {
        view.HalfFovRad = ZOOM_MATH_QUARTER_PI;
        view.Zoom = 1.0;
        view.TargetFraction = FMath::Min(tanFill, SOL::TargetZoom::MAX_TARGET_FRACTION);
        view.bAtReference = true;
    }
    else
    {
        view.HalfFovRad = fill;
        view.Zoom = tangentM / boundingRadiusM;
        view.TargetFraction = 1.0;
    }
    return view;
}

//////////////////////////////////////////////////////////////////////////
// The eye pass and, when the half field is strictly under the near half field, the near pass (SDD 56 4.5.2); the clip
// radius is the larger of the bounding and the drawn-extent radius (SDD 56 4.6, 56b review M1)
FSOLZoomPassPlan SOLTargetZoom::PlanZoomPasses(const double distanceM, const double halfFovRad,
    const double boundingRadiusM, const double drawnRadiusM, const double nearPassFovDeg, const double nearClipRadii,
    const double nearClipMinM)
{
    FSOLZoomPassPlan plan;
    const bool bInputValid = ZoomMathIsPositive(distanceM) && ZoomMathIsPositive(halfFovRad) &&
        halfFovRad <= ZOOM_MATH_QUARTER_PI && !FMath::IsNaN(nearPassFovDeg) && nearPassFovDeg > 0.0 &&
        FMath::IsFinite(boundingRadiusM) && boundingRadiusM >= 0.0 && FMath::IsFinite(drawnRadiusM) &&
        drawnRadiusM >= 0.0 && FMath::IsFinite(nearClipRadii) && nearClipRadii >= 0.0 &&
        FMath::IsFinite(nearClipMinM) && nearClipMinM >= 0.0;
    if (!bInputValid)
    {
        return plan;
    }

    // A near field above the 90 degree reference reads as the reference
    const double nearHalf = FMath::Min(0.5 * nearPassFovDeg * ZOOM_MATH_DEG_TO_RAD, ZOOM_MATH_QUARTER_PI);
    plan.bValid = true;
    plan.NearHalfFovRad = nearHalf;

    // Not split: one eye pass at the panel field
    if (halfFovRad >= nearHalf)
    {
        plan.EyeHalfFovRad = halfFovRad;
        plan.Magnification = 1.0;
        plan.NearStandOffM = distanceM;
        return plan;
    }

    // Split: the eye pass at the near field magnified, the near pass at the stand-off that frames the same extent
    const double tanHalf = FMath::Tan(halfFovRad);
    const double tanNear = FMath::Tan(nearHalf);
    plan.bSplit = true;
    plan.EyeHalfFovRad = nearHalf;
    plan.Magnification = tanNear / tanHalf;
    plan.NearStandOffM = distanceM * (tanHalf / tanNear);
    // The clip never cuts what the target draws past its bounding sphere (Saturn's rings reach 2.35 radii)
    const double clipRadiusM = FMath::Max(boundingRadiusM, drawnRadiusM);
    plan.NearClipM = FMath::Max(plan.NearStandOffM - nearClipRadii * clipRadiusM, nearClipMinM);
    return plan;
}

//////////////////////////////////////////////////////////////////////////
// The disc of a body nearer than the target in panel px: the osculating circle of its projected occluding cone
FSOLZoomOccluder SOLTargetZoom::OccluderDisc(const FVector3d& eyeToBodyM, const double bodyRadiusM,
    const double targetDistanceM, const FVector3d& forward, const FVector3d& right, const FVector3d& up,
    const double pxPerRad)
{
    FSOLZoomOccluder occluder;
    if (!ZoomMathIsFinite(eyeToBodyM) || !ZoomMathIsPositive(bodyRadiusM) || !ZoomMathIsPositive(targetDistanceM) ||
        !ZoomMathIsPositive(pxPerRad))
    {
        return occluder;
    }

    // Body centre in the camera basis; behind the eye (or a bad basis) it cannot reach the line of sight
    const double along = FVector3d::DotProduct(eyeToBodyM, forward);
    const double across = FVector3d::DotProduct(eyeToBodyM, right);
    const double vertical = FVector3d::DotProduct(eyeToBodyM, up);
    const double centreM = eyeToBodyM.Size();
    if (!FMath::IsFinite(along) || !FMath::IsFinite(across) || !FMath::IsFinite(vertical) ||
        !FMath::IsFinite(centreM) || !(along > 0.0))
    {
        return occluder;
    }

    // Eye inside or on the body, or the target in front of all of it
    const double nearSurfaceM = centreM - bodyRadiusM;
    if (!(nearSurfaceM > 0.0) || targetDistanceM <= nearSurfaceM)
    {
        return occluder;
    }

    // Occluding cone as (sin, cos) up to one positive factor: the whole disc (R, sqrt((P - R)(P + R)), no asin) when
    // the target is beyond the tangent distance, else only the inner part nearer than the target
    const double farSideM = centreM + bodyRadiusM;
    const double tangentM = FMath::Sqrt(nearSurfaceM) * FMath::Sqrt(farSideM);
    double coneSin = bodyRadiusM;
    double coneCos = tangentM;
    if (targetDistanceM < tangentM)
    {
        const double sinHalfSquared = (targetDistanceM - nearSurfaceM) * (farSideM - targetDistanceM) /
            (4.0 * targetDistanceM * centreM);
        const double coneRad = 2.0 * FMath::Asin(FMath::Sqrt(FMath::Clamp(sinHalfSquared, 0.0, 1.0)));
        coneSin = FMath::Sin(coneRad);
        coneCos = FMath::Cos(coneRad);
    }

    // In the image plane (panel px = f x tan, f = pxPerRad the panel focal length) the cone is a conic whose point
    // nearest the panel centre lies at tan(gamma - cone) toward the body (gamma: the body centre's angle off the line
    // of sight) and whose radius of curvature there is tan(cone) for any gamma; the disc is that osculating circle
    // (edge error about 1e-5 px on an 840 px panel)
    const double offAxisM = FMath::Sqrt(across * across + vertical * vertical);
    const double tanEdge = (offAxisM * coneCos - along * coneSin) / (along * coneCos + offAxisM * coneSin);
    const double edgePx = tanEdge * pxPerRad;
    const double radiusPx = coneSin / coneCos * pxPerRad;
    const double centrePx = edgePx + radiusPx;
    if (!FMath::IsFinite(edgePx) || !FMath::IsFinite(radiusPx) || !FMath::IsFinite(centrePx))
    {
        return occluder;
    }

    // Direction toward the body in panel px (x right, y down)
    occluder.bOccludes = true;
    occluder.DirectionPx = offAxisM > 0.0 ? FVector2D(across / offAxisM, -vertical / offAxisM) : FVector2D(1.0, 0.0);
    occluder.EdgeDistancePx = edgePx;
    occluder.CentreDistancePx = centrePx;
    occluder.RadiusPx = radiusPx;
    return occluder;
}

//////////////////////////////////////////////////////////////////////////
// Signed distance from a panel pixel to the disc's circle (negative inside), cancellation-free for far centres
double SOLTargetZoom::OccluderSignedDistancePx(const FSOLZoomOccluder& occluder, const FVector2D& panelPx)
{
    if (!occluder.bOccludes || !FMath::IsFinite(panelPx.X) || !FMath::IsFinite(panelPx.Y))
    {
        return TNumericLimits<double>::Max();
    }

    // Split the pixel into its part along the disc direction and the part across it
    const double alongPx = panelPx.X * occluder.DirectionPx.X + panelPx.Y * occluder.DirectionPx.Y;
    const double acrossPx = panelPx.Y * occluder.DirectionPx.X - panelPx.X * occluder.DirectionPx.Y;
    const double towardCentrePx = occluder.CentreDistancePx - alongPx;
    const double toCentrePx = FMath::Sqrt(towardCentrePx * towardCentrePx + acrossPx * acrossPx);

    // |p - c| - radius = (edge - p.n) + (|p - c| - (centre - p.n)), the second term rewritten without cancellation
    if (towardCentrePx >= 0.0)
    {
        const double denominator = toCentrePx + towardCentrePx;
        const double bulgePx = denominator > 0.0 ? acrossPx * acrossPx / denominator : 0.0;
        return (occluder.EdgeDistancePx - alongPx) + bulgePx;
    }
    return toCentrePx - occluder.RadiusPx;
}

//////////////////////////////////////////////////////////////////////////
// Closing speed along the line of sight (positive closing) and the time to the target while closing
FSOLZoomClosing SOLTargetZoom::ClosingState(const FVector3d& relativePositionM, const FVector3d& relativeVelocityMps)
{
    FSOLZoomClosing closing;
    if (!ZoomMathIsFinite(relativePositionM) || !ZoomMathIsFinite(relativeVelocityMps))
    {
        return closing;
    }
    FVector3d lineOfSight;
    const double distanceM = relativePositionM.Size();
    if (!ZoomMathUnit(relativePositionM, lineOfSight) || !ZoomMathIsPositive(distanceM))
    {
        return closing;
    }

    // Closing speed is the rate the distance shrinks; + 0.0 turns a crossing's -0 into 0
    const double closingSpeedMps = -FVector3d::DotProduct(lineOfSight, relativeVelocityMps) + 0.0;
    if (!FMath::IsFinite(closingSpeedMps))
    {
        return closing;
    }
    closing.ClosingSpeedMps = closingSpeedMps;

    // Closing only while the time is under the HUD's unknown cap (an overflowed time is not under it either)
    const double timeS = closingSpeedMps > 0.0 ? distanceM / closingSpeedMps : 0.0;
    if (closingSpeedMps > 0.0 && timeS < SOL::HUD_DURATION_UNKNOWN_S)
    {
        closing.bClosing = true;
        closing.TimeS = timeS;
    }
    return closing;
}

//////////////////////////////////////////////////////////////////////////
// Appends the zoom factor readout: "MAX" at the clamp, else "3.7x", "37x", "12.3Kx", "457Kx", "6.00Mx" or "11.4Mx"
void SOLTargetZoom::AppendZoomFactor(FString& outText, const double zoom, const bool bAtMax)
{
    if (bAtMax)
    {
        outText.Append(SOLMenuText::TARGET_ZOOM_MAX);
        return;
    }
    if (!FMath::IsFinite(zoom) || zoom < 1.0)
    {
        outText.Append(ZOOM_MATH_TEXT_INVALID);
        return;
    }

    // The bands of Q14, each bound placed where the narrower format would round up into the next band
    if (zoom < ZOOM_MATH_ONE_DECIMAL_MAX)
    {
        outText.Appendf(TEXT("%.1fx"), zoom);
    }
    else if (zoom < ZOOM_MATH_WHOLE_MAX)
    {
        outText.Appendf(TEXT("%.0fx"), zoom);
    }
    else if (zoom < ZOOM_MATH_KILO_DECIMAL_MAX)
    {
        outText.Appendf(TEXT("%.1fKx"), zoom / ZOOM_MATH_KILO);
    }
    else if (zoom < ZOOM_MATH_KILO_WHOLE_MAX)
    {
        outText.Appendf(TEXT("%.0fKx"), zoom / ZOOM_MATH_KILO);
    }
    else if (zoom < ZOOM_MATH_MEGA_TWO_DECIMALS_MAX)
    {
        outText.Appendf(TEXT("%.2fMx"), zoom / ZOOM_MATH_MEGA);
    }
    else
    {
        outText.Appendf(TEXT("%.1fMx"), zoom / ZOOM_MATH_MEGA);
    }
}

//////////////////////////////////////////////////////////////////////////
// Appends the field of view with three significant digits in deg (1 and above), arcmin (from 1') or arcsec
void SOLTargetZoom::AppendFieldOfView(FString& outText, const double fovDeg)
{
    if (!ZoomMathIsPositive(fovDeg))
    {
        outText.Append(ZOOM_MATH_TEXT_INVALID);
        return;
    }

    // Unit pick: degrees, else arcminutes, else arcseconds
    double value = fovDeg;
    const TCHAR* unit = ZOOM_MATH_TEXT_DEG;
    if (fovDeg < 1.0)
    {
        value = fovDeg * ZOOM_MATH_ARCMIN_PER_DEG;
        unit = ZOOM_MATH_TEXT_ARCMIN;
        if (value < 1.0)
        {
            value = fovDeg * ZOOM_MATH_ARCSEC_PER_DEG;
            unit = ZOOM_MATH_TEXT_ARCSEC;
        }
    }

    // Decimals from the exponent of the rounded value, so a round-up ("9.996" -> "10.0") keeps three digits; capped so
    // a field far under MIN_FOV_DEG still prints a short text
    const int32 decimals = FMath::Clamp(ZOOM_MATH_FOV_SIG_DIGITS - 1 - ZoomMathRoundedExponent(value), 0,
        ZOOM_MATH_FOV_MAX_DECIMALS);
    outText.Appendf(TEXT("%.*f"), decimals, value);
    outText.Append(unit);
}

//////////////////////////////////////////////////////////////////////////
// Appends the "name  type" panel title, either part alone when the other is empty, "--" when both are
void SOLTargetZoom::AppendTargetTitle(FString& outText, const FStringView name, const FStringView typeName)
{
    if (name.IsEmpty() && typeName.IsEmpty())
    {
        outText.Append(ZOOM_MATH_TEXT_INVALID);
        return;
    }
    outText.Append(name.GetData(), name.Len());
    if (!name.IsEmpty() && !typeName.IsEmpty())
    {
        outText.Append(ZOOM_MATH_TEXT_TITLE_GAP);
    }
    outText.Append(typeName.GetData(), typeName.Len());
}

//////////////////////////////////////////////////////////////////////////
// Appends "T " and the HUD duration of the time to the target while closing ("T --" at the unknown cap); else nothing
void SOLTargetZoom::AppendTimeToTarget(FString& outText, const FSOLZoomClosing& closing)
{
    if (!closing.bClosing)
    {
        return;
    }
    outText.Append(SOLMenuText::CHASE_TIME_LABEL);
    SOLHudFormat::AppendDurationS(outText, closing.TimeS);
}

//////////////////////////////////////////////////////////////////////////
// The panel side in px at a UI scale: the radar's diameter; 0 for a bad scale
double SOLTargetZoom::PanelSidePx(const double uiScale)
{
    if (!ZoomMathIsPositive(uiScale))
    {
        return 0.0;
    }
    return 2.0 * static_cast<double>(SOL::HudGeometry::RADAR_RADIUS_PX) * uiScale;
}

//////////////////////////////////////////////////////////////////////////
// The panel's on-screen side in whole px: the full-quality capture side of the panel side; 0 for a bad scale
double SOLTargetZoom::PanelScreenSidePx(const double uiScale)
{
    const double sidePx = PanelSidePx(uiScale);
    return sidePx > 0.0 ? static_cast<double>(CaptureSidePx(sidePx, 1.0)) : 0.0;
}

//////////////////////////////////////////////////////////////////////////
// The panel rectangle in canvas px: one gap above the radar's avoid box, right edge on the HUD margin (the radar's
// right edge), every edge on a whole pixel; invalid for bad input
FBox2D SOLTargetZoom::PanelRect(const double canvasWidthPx, const double canvasHeightPx, const double uiScale)
{
    if (!ZoomMathIsPositive(canvasWidthPx) || !ZoomMathIsPositive(canvasHeightPx) || !ZoomMathIsPositive(uiScale))
    {
        return FBox2D(ForceInit);
    }
    const FBox2D radar = SOLRadar::ScreenLayout(static_cast<float>(canvasWidthPx), static_cast<float>(canvasHeightPx),
        static_cast<float>(uiScale)).AvoidBox;
    if (!radar.bIsValid)
    {
        return FBox2D(ForceInit);
    }
    const double sidePx = PanelSidePx(uiScale);
    const double screenSidePx = PanelScreenSidePx(uiScale);
    const double maxX = canvasWidthPx - static_cast<double>(SOL::HudGeometry::HUD_MARGIN_PX) * uiScale;
    const double maxY = radar.Min.Y - SOL::TargetZoom::PANEL_GAP_PX * uiScale;

    // Every edge on whole device pixels with the capture's side (Slate snaps each corner of the picture's brush to a
    // pixel; the capture maps 1:1 onto the panel): the right edge rounds left (it stays on the radar's right edge, less
    // under a pixel), the top, from the unrounded side, rounds down the screen (away from the cards above by under a
    // pixel); the side's rounding goes to the left and bottom edges
    const double snapPx = SOL::TargetZoom::PANEL_SNAP_TOLERANCE_PX;
    const double rightPx = FMath::FloorToDouble(maxX + snapPx);
    const double topPx = FMath::CeilToDouble(maxY - sidePx - snapPx);
    return FBox2D(FVector2D(rightPx - screenSidePx, topPx), FVector2D(rightPx, topPx + screenSidePx));
}

//////////////////////////////////////////////////////////////////////////
// The clearance between two rects in px: the widest gap along x or y (negative by the overlap depth), NaN if invalid
double SOLTargetZoom::RectClearancePx(const FBox2D& a, const FBox2D& b)
{
    if (!a.bIsValid || !b.bIsValid)
    {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double gapX = FMath::Max(b.Min.X - a.Max.X, a.Min.X - b.Max.X);
    const double gapY = FMath::Max(b.Min.Y - a.Max.Y, a.Min.Y - b.Max.Y);
    return FMath::Max(gapX, gapY);
}

//////////////////////////////////////////////////////////////////////////
// Whether the HUD panel is live: the flight HUD draws, the map is closed, the overlay is on, a target is selected
bool SOLTargetZoom::IsPanelLive(const bool bFlightHudDrawn, const bool bMapOpen, const bool bEnabled,
    const bool bTargetSelected)
{
    return bFlightHudDrawn && !bMapOpen && bEnabled && bTargetSelected;
}

//////////////////////////////////////////////////////////////////////////
// Steps the live target one HUD frame; true when the draw-in restarts (a gap, or another target)
bool SOLTargetZoom::StepPanelDrawIn(FSOLZoomPanelMemory& memory, const bool bLive, const bool bContinuous,
    const FSOLZoomPanelTargetId& selected)
{
    // A gap in the HUD frames forgets the live target and the picture (the anim restarts from closed anyway)
    if (!bContinuous)
    {
        memory = FSOLZoomPanelMemory();
    }
    if (!bLive)
    {
        return false;
    }
    const bool bRestart = !bContinuous || !memory.LiveTarget.IsSet() || memory.LiveTarget != selected;
    memory.LiveTarget = selected;
    return bRestart;
}

//////////////////////////////////////////////////////////////////////////
// Steps the picture one HUD frame; true when it is drawn
bool SOLTargetZoom::StepPanelPicture(FSOLZoomPanelMemory& memory, const FSOLZoomPanelFrame& frame)
{
    bool bDrawn = false;
    if (frame.bFrameVisible && frame.bContinuous)
    {
        if (frame.bLive && frame.bCaptureShown)
        {
            // The capture answers: only a capture of the current key (else the frame alone)
            bDrawn = frame.bCaptureCurrent;
        }
        else
        {
            // The draw-out, or a re-select before the capture answers: the picture of last frame, still held
            const bool bHeldShown = memory.Picture.IsSet() && frame.Held == memory.Picture;
            bDrawn = bHeldShown && (!frame.bLive || frame.Selected == memory.Picture);
        }
    }
    memory.Picture = bDrawn ? frame.Held : FSOLZoomPanelTargetId();
    return bDrawn;
}

//////////////////////////////////////////////////////////////////////////
// The frame's backing opacity under the picture: backing alpha x (1 - picture opacity), clamped
float SOLTargetZoom::PanelBackdropAlpha(const float backdropAlpha, const float pictureOpacity)
{
    const float backdrop = FMath::IsNaN(backdropAlpha) ? 0.0f : FMath::Clamp(backdropAlpha, 0.0f, 1.0f);
    const float picture = FMath::IsNaN(pictureOpacity) ? 0.0f : FMath::Clamp(pictureOpacity, 0.0f, 1.0f);
    return backdrop * (1.0f - picture);
}

//////////////////////////////////////////////////////////////////////////
// The card content whose frameless card is the panel rect: the panel shrunk by the card pad a side; invalid if bad
FBox2D SOLTargetZoom::PanelCardContent(const FBox2D& panelRect, const double cardPadPx)
{
    if (!panelRect.bIsValid || !(cardPadPx >= 0.0))
    {
        return FBox2D(ForceInit);
    }
    const FVector2D minPx = panelRect.Min + FVector2D(cardPadPx, cardPadPx);
    const FVector2D maxPx = panelRect.Max - FVector2D(cardPadPx, cardPadPx);
    if (!(maxPx.X > minPx.X) || !(maxPx.Y > minPx.Y))
    {
        return FBox2D(ForceInit);
    }
    return FBox2D(minPx, maxPx);
}

//////////////////////////////////////////////////////////////////////////
// The capture render target side in px: the panel side times the scale (at most 1), rounded, with a floor; 0 if bad
int32 SOLTargetZoom::CaptureSidePx(const double panelSidePx, const double scale)
{
    if (!ZoomMathIsPositive(panelSidePx) || !ZoomMathIsPositive(scale))
    {
        return 0;
    }
    const double sidePx = FMath::FloorToDouble(panelSidePx * FMath::Min(scale, 1.0) + 0.5);
    const double clampedPx = FMath::Clamp(sidePx, static_cast<double>(SOL::TargetZoom::CAPTURE_MIN_SIDE_PX),
        static_cast<double>(MAX_int32));
    return static_cast<int32>(clampedPx);
}

//////////////////////////////////////////////////////////////////////////
// The capture scale of a quality preset, the preset clamped to the table
double SOLTargetZoom::CaptureScale(const int32 qualityPreset)
{
    return SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY[ZoomMathPresetIndex(qualityPreset)];
}

//////////////////////////////////////////////////////////////////////////
// The capture rate of a quality preset in Hz (0 = every frame), the preset clamped to the table
double SOLTargetZoom::CaptureRateHz(const int32 qualityPreset)
{
    return SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY[ZoomMathPresetIndex(qualityPreset)];
}

//////////////////////////////////////////////////////////////////////////
// Whether the panel is captured this frame: once per refresh bucket of 1 / rate, always when forced or unknown
bool SOLTargetZoom::ShouldCapture(const double nowS, const double lastCaptureS, const double rateHz, const bool bForce)
{
    if (bForce || !ZoomMathIsPositive(rateHz) || !FMath::IsFinite(lastCaptureS) || !FMath::IsFinite(nowS) ||
        nowS < lastCaptureS)
    {
        return true;
    }

    // Capture on entering a new bucket (bucket index = floor(time x rate))
    return FMath::FloorToDouble(nowS * rateHz) != FMath::FloorToDouble(lastCaptureS * rateHz);
}

//////////////////////////////////////////////////////////////////////////
// Whether the eye pass shows stars at this magnification (never for NaN)
bool SOLTargetZoom::EyePassShowsStars(const double magnification, const double maxMagnification)
{
    return !FMath::IsNaN(magnification) && !FMath::IsNaN(maxMagnification) && magnification <= maxMagnification;
}

//////////////////////////////////////////////////////////////////////////
// The zoom camera rotation: X along the line of sight, Z the view up made orthogonal (fallback forward x right)
FQuat4d SOLTargetZoom::ZoomCameraRotation(const FVector3d& lineOfSight, const FVector3d& viewUp,
    const FVector3d& viewRight)
{
    FVector3d forward;
    if (!ZoomMathUnit(lineOfSight, forward))
    {
        return FQuat4d::Identity;
    }

    // Up: the view up minus its part along the line of sight, unless (nearly) parallel to it
    FVector3d up;
    FVector3d upUnit;
    bool bHaveUp = false;
    if (ZoomMathUnit(viewUp, upUnit))
    {
        const FVector3d upOrtho = upUnit - FVector3d::DotProduct(upUnit, forward) * forward;
        bHaveUp = upOrtho.SizeSquared() > ZOOM_MATH_PARALLEL_SIN2 && ZoomMathUnit(upOrtho, up);
    }

    // Fallback: forward x right, with right made orthogonal the same way
    FVector3d rightUnit;
    if (!bHaveUp && ZoomMathUnit(viewRight, rightUnit))
    {
        const FVector3d rightOrtho = rightUnit - FVector3d::DotProduct(rightUnit, forward) * forward;
        bHaveUp = rightOrtho.SizeSquared() > ZOOM_MATH_PARALLEL_SIN2 &&
            ZoomMathUnit(FVector3d::CrossProduct(forward, rightOrtho), up);
    }
    if (!bHaveUp)
    {
        return FQuat4d::Identity;
    }

    // Right-handed axes as Unreal's: X x Y = Z, so Y = Z x X; the matrix rows are the rotated axes
    const FVector3d side = FVector3d::CrossProduct(up, forward);
    const FMatrix44d axes(forward, side, up, FVector3d::ZeroVector);
    FQuat4d rotation(axes);
    rotation.Normalize();
    return rotation;
}

//////////////////////////////////////////////////////////////////////////
// The bounding sphere of a hull from its transform and local box: centre transformed, radius the scaled half diagonal
FSOLZoomBounds SOLTargetZoom::HullBounds(const FVector3d& originM, const FQuat4d& rotation, const FVector3d& scale,
    const FVector3d& boundsOriginLocalM, const FVector3d& boxExtentLocalM)
{
    FSOLZoomBounds bounds;
    if (!ZoomMathIsFinite(originM))
    {
        return bounds;
    }
    bounds.CentreM = originM;
    const bool bRotationFinite = FMath::IsFinite(rotation.X) && FMath::IsFinite(rotation.Y) &&
        FMath::IsFinite(rotation.Z) && FMath::IsFinite(rotation.W);
    if (!bRotationFinite || !ZoomMathIsFinite(scale) || !ZoomMathIsFinite(boundsOriginLocalM) ||
        !ZoomMathIsFinite(boxExtentLocalM))
    {
        return bounds;
    }

    // Scale, rotate, translate (Unreal's transform order); the radius ignores the scale's sign
    const FQuat4d unitRotation = rotation.GetNormalized();
    bounds.CentreM = originM + unitRotation.RotateVector(boundsOriginLocalM * scale);
    bounds.RadiusM = (boxExtentLocalM * scale).Size();
    return bounds;
}
