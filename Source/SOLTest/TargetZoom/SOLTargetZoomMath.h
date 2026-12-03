/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

// Pure math of the target zoom overlay (SDD 56 sections 4.2-4.9): zoom and field conversions, the fill-and-clamp view,
// the pass plan, occluder discs, closing state, readout texts, panel layout, capture quality and refresh, camera
// rotation and hull bounds. Double precision, no UObjects, no world access, no global state; the contract is
// Docs/Plans/56-target-zoom-overlay-contract.md.

// The fill-and-clamp result (SDD 56 4.3); default = invalid, the 90 degree reference
struct FSOLZoomView
{
    bool bValid = false;
    double HalfFovRad = UE_DOUBLE_PI / 4.0;     // Panel half field of view
    double Zoom = 1.0;                          // tan(45 deg) / tan(HalfFovRad)
    double TargetFraction = 0.0;                // Target's apparent diameter over the panel side (finite: at most
                                                // SOL::TargetZoom::MAX_TARGET_FRACTION, that value with the eye inside)
    bool bAtMax = false;                        // Clamped at the minimum FOV (the readout shows MAX)
    bool bAtReference = false;                  // Clamped at 90 degrees (target as large as the view, or eye inside)
};

// The pass plan (SDD 56 4.5.2)
struct FSOLZoomPassPlan
{
    bool bValid = false;
    bool bSplit = false;                        // Eye pass plus near pass
    double EyeHalfFovRad = 0.0;
    double Magnification = 1.0;                 // Eye-pass picture magnification in the panel
    double NearStandOffM = 0.0;                 // Near camera distance to the target centre (split), else the distance
    double NearHalfFovRad = 0.0;
    double NearClipM = 0.0;                     // Near pass clip (split only, else 0)
};

// One occluding body's disc in panel px (SDD 56 4.5.4): the osculating circle of the body's projected occluding cone
// at its point nearest the panel centre
struct FSOLZoomOccluder
{
    bool bOccludes = false;
    FVector2D DirectionPx = FVector2D(1.0, 0.0); // Unit, from the panel centre toward the body
    double EdgeDistancePx = 0.0;                 // Signed: panel centre to the cone's edge (negative = centre inside)
    double CentreDistancePx = 0.0;               // Panel centre to the circle's centre (EdgeDistancePx + RadiusPx,
                                                 // not the body centre's projection)
    double RadiusPx = 0.0;                       // The edge's radius of curvature, f x tan(cone)
};

// Closing state of the target (SDD 56 4.8)
struct FSOLZoomClosing
{
    bool bClosing = false;                      // Closing and the time under SOL::HUD_DURATION_UNKNOWN_S
    double ClosingSpeedMps = 0.0;               // Positive when closing (also above the time cap), negative receding
    double TimeS = 0.0;                         // Distance / closing speed while closing, else 0
};

// A hull's bounding sphere in the world (SDD 56 4.6)
struct FSOLZoomBounds
{
    FVector3d CentreM = FVector3d::ZeroVector;
    double RadiusM = 0.0;
};

namespace SOLTargetZoom
{
    // 1 / tan(half); 0 when half <= 0, >= pi/2 or not finite
    SOLTEST_API double ZoomFromHalfFov(double halfFovRad);

    // atan(1 / zoom); 0 when zoom < 1 or not finite
    SOLTEST_API double HalfFovFromZoom(double zoom);

    // The view that makes the target fill the panel, clamped to [minFovDeg floored at MIN_FOV_DEG, 90 deg]
    SOLTEST_API FSOLZoomView ComputeZoomView(double boundingRadiusM, double distanceM, double minFovDeg);

    // The eye pass and, when the field is under the near field, the near pass; the near clip keeps nearClipRadii times
    // the larger of the bounding and the drawn-extent radius (rings, shells) in front of the target centre. Distance
    // and radii in one space (true or render metres)
    SOLTEST_API FSOLZoomPassPlan PlanZoomPasses(double distanceM, double halfFovRad, double boundingRadiusM,
        double drawnRadiusM, double nearPassFovDeg, double nearClipRadii, double nearClipMinM);

    // The disc of a body in front of the target, in panel px; pxPerRad is the panel focal length in px (half the side
    // over tan of the half field: px per unit tangent, px per radian at the centre)
    SOLTEST_API FSOLZoomOccluder OccluderDisc(const FVector3d& eyeToBodyM, double bodyRadiusM, double targetDistanceM,
        const FVector3d& forward, const FVector3d& right, const FVector3d& up, double pxPerRad);

    // Signed distance from a panel pixel to the disc edge (negative inside), max when it does not occlude
    SOLTEST_API double OccluderSignedDistancePx(const FSOLZoomOccluder& occluder, const FVector2D& panelPx);

    // Closing speed along the line of sight and the time to the target (closing only under HUD_DURATION_UNKNOWN_S)
    SOLTEST_API FSOLZoomClosing ClosingState(const FVector3d& relativePositionM, const FVector3d& relativeVelocityMps);

    // Appends the zoom factor readout ("MAX", "3.7x", "12.3Kx", "6.00Mx")
    SOLTEST_API void AppendZoomFactor(FString& outText, double zoom, bool bAtMax);

    // Appends the field of view readout in degrees, arcminutes or arcseconds
    SOLTEST_API void AppendFieldOfView(FString& outText, double fovDeg);

    // Appends the "name  type" panel title
    SOLTEST_API void AppendTargetTitle(FString& outText, FStringView name, FStringView typeName);

    // Appends "T " and the time to the target while closing
    SOLTEST_API void AppendTimeToTarget(FString& outText, const FSOLZoomClosing& closing);

    // The panel side in px at a UI scale
    SOLTEST_API double PanelSidePx(double uiScale);

    // The panel rectangle in canvas px, left of the radar at the bottom right
    SOLTEST_API FBox2D PanelRect(double canvasWidthPx, double canvasHeightPx, double uiScale);

    // The capture render target side in px
    SOLTEST_API int32 CaptureSidePx(double panelSidePx, double scale);

    // The capture scale of a quality preset
    SOLTEST_API double CaptureScale(int32 qualityPreset);

    // The capture rate of a quality preset in Hz (0 = every frame)
    SOLTEST_API double CaptureRateHz(int32 qualityPreset);

    // Whether the panel is captured this frame
    SOLTEST_API bool ShouldCapture(double nowS, double lastCaptureS, double rateHz, bool bForce);

    // Whether the eye pass shows stars at this magnification
    SOLTEST_API bool EyePassShowsStars(double magnification, double maxMagnification);

    // The zoom camera rotation: X along the line of sight, Z toward view up
    SOLTEST_API FQuat4d ZoomCameraRotation(const FVector3d& lineOfSight, const FVector3d& viewUp,
        const FVector3d& viewRight);

    // The bounding sphere of a hull from its transform and local box
    SOLTEST_API FSOLZoomBounds HullBounds(const FVector3d& originM, const FQuat4d& rotation, const FVector3d& scale,
        const FVector3d& boundsOriginLocalM, const FVector3d& boxExtentLocalM);
}
