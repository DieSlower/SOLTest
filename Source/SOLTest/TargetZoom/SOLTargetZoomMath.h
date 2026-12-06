/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"
#include "Interaction/SOLObjectRef.h"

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

// What the zoom panel shows a picture of (SDD 56 4.2, part 56g): the target's object and its targeting candidate. The
// plan, the split and the capture size are not part of it, so crossing the split never replays the draw-in
struct FSOLZoomPanelTargetId
{
    FSOLObjectRef Object;
    int32 CandidateIndex = INDEX_NONE;

    // Returns true for a candidate (INDEX_NONE: no target)
    bool IsSet() const { return CandidateIndex != INDEX_NONE; }

    // Two ids are equal when the object and the candidate match
    bool operator==(const FSOLZoomPanelTargetId& other) const
    {
        return Object == other.Object && CandidateIndex == other.CandidateIndex;
    }
    bool operator!=(const FSOLZoomPanelTargetId& other) const { return !(*this == other); }
};

// The HUD panel's memory between HUD frames (SDD 56 4.2, user decision D2 of 2026-12-04)
struct FSOLZoomPanelMemory
{
    FSOLZoomPanelTargetId LiveTarget;   // The target the panel was last live on (another one replays the draw-in)
    FSOLZoomPanelTargetId Picture;      // The target whose picture the panel drew last frame (unset: none drawn)
};

// One HUD frame of the panel as the picture rule sees it (SDD 56 4.2, D2)
struct FSOLZoomPanelFrame
{
    bool bContinuous = false;           // The HUD drew the panel last frame too (no map, menu, warp or hidden gap)
    bool bLive = false;                 // A target is selected and the overlay is on (IsPanelLive)
    bool bFrameVisible = false;         // The frame's anim is not Closed (it opens, is open or draws out)
    bool bCaptureShown = false;         // The capture actor runs for the panel this frame (its state is answering)
    bool bCaptureCurrent = false;       // It resolved the target and holds a capture of the current key
    FSOLZoomPanelTargetId Selected;     // The selected target (unset: none)
    FSOLZoomPanelTargetId Held;         // The target of the last capture in the render targets (unset: none yet)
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

    // The panel's on-screen side in whole px at a UI scale: the full-quality capture side, CaptureSidePx(PanelSidePx,
    // 1), so the picture maps 1:1 onto the capture; 0 for a bad scale
    SOLTEST_API double PanelScreenSidePx(double uiScale);

    // The panel rectangle in canvas px, all four edges on whole device pixels, PanelScreenSidePx square: directly above
    // the radar's avoid box (SOLRadar::ScreenLayout) by PANEL_GAP_PX x the UI scale with its right edge on the HUD
    // margin; the right edge rounds left onto a whole pixel (anchor x), the top from the unrounded side rounds down the
    // screen (anchor y, away from the cards above), so the gap to the radar is PANEL_GAP_PX x s less up to 1.5 px or
    // plus up to 0.5 px (SDD 56 4.2)
    SOLTEST_API FBox2D PanelRect(double canvasWidthPx, double canvasHeightPx, double uiScale);

    // The clearance between two rects in px: the widest gap between them along x or y, 0 when they touch, negative by
    // the overlap depth when they overlap; NaN when either is invalid
    SOLTEST_API double RectClearancePx(const FBox2D& a, const FBox2D& b);

    // Whether the HUD panel is live (its frame opens or stays open): the flight HUD draws, the map is closed, the
    // overlay is on and a target is selected (SDD 56 4.10, Q3). The HUD calls it only after its flight-view early
    // returns, so there the first two are always true and Q3 is enforced by the call site; the parameters keep the
    // full contract stated and tested
    SOLTEST_API bool IsPanelLive(bool bFlightHudDrawn, bool bMapOpen, bool bEnabled, bool bTargetSelected);

    // Steps the panel's live target one HUD frame and returns whether the 0.2 s draw-in restarts from closed (D2): live
    // after a gap in the HUD frames, or live on another target than the last live one; a re-select of the same target
    // while the frame draws out reverses the draw-out instead. A gap forgets the live target and the picture
    SOLTEST_API bool StepPanelDrawIn(FSOLZoomPanelMemory& memory, bool bLive, bool bContinuous,
        const FSOLZoomPanelTargetId& selected);

    // Steps the panel's picture one HUD frame and returns whether it is drawn (D2; its opacity is the frame's fill
    // fade, so it fades in and out with the frame). Never with the frame closed or after a gap. While the capture
    // answers and the panel is live: only with a capture of the current key (else the frame alone). While the frame
    // draws out: only if the picture was drawn last frame and the render targets still hold that target. On a live
    // frame the capture does not answer yet (a re-select during the draw-out): only if the picture was drawn last
    // frame and the render targets hold the selected target. So a different target's image is never shown
    SOLTEST_API bool StepPanelPicture(FSOLZoomPanelMemory& memory, const FSOLZoomPanelFrame& frame);

    // The frame's backing opacity under the picture: the backing alpha times (1 - the picture's opacity), so an opaque
    // picture has no backing behind it and the frame alone keeps its own; inputs clamped to [0, 1], NaN reading 0
    SOLTEST_API float PanelBackdropAlpha(float backdropAlpha, float pictureOpacity);

    // The card content rect whose frameless card (grown by cardPadPx a side) is exactly the panel rect; invalid for an
    // invalid panel, a negative or NaN pad, or a pad of half the side or more
    SOLTEST_API FBox2D PanelCardContent(const FBox2D& panelRect, double cardPadPx);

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
