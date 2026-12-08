<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Test contract 56: target zoom overlay

For the test author of `Source/SOLTest/Tests/TargetZoomTest.cpp` (`SOLTest.TargetZoom.<Case>`, one
`IMPLEMENT_SIMPLE_AUTOMATION_TEST` per case below with `EAutomationTestFlags::EditorContext |
EAutomationTestFlags::ProductFilter`, the flags of `Source/SOLTest/Tests/ThrusterMathTest.cpp`). Design:
[SDD 56](../SDDs/56-target-zoom-overlay.md) sections 4.2-4.9. This file gives **signatures, units and expected values
only**; the implementation does not exist yet and must not be consulted. Every expected value below was computed with a
script, not by hand.

**Status 2026-12-02:** D1-D8 are the user's decisions (with the D3a / D4a amendment: minimum FOV 0.00001 degrees, FOV
readout). The formats of Z7 / Z8 (Q13, Q14), the per-preset table of Z11 (Q15), the near-pass field of Z3 (Q20) and the
panel shape of Z10 (Q2) are **decided (SDD 56 section 12, 2026-12-02, user-approved)**; no open questions remain.
Tests read constants by name (`SOL::TargetZoom::*`) where a case says so; thresholds and fields are function arguments
otherwise.

**Amended 2026-12-02 after the 56b adversarial review** (each change below is marked "56b review"; the added test
blocks are labelled test-after in the test file, written after the code): the shared HUD time cap (Z5, Z6), the
occluder disc as the osculating circle of the projected cone with the Z4 values recomputed (M2), a finite inside-target
fraction (Z2), the minimum field floor and the FOV decimals cap (Z2, Z8), the `MAX` and `T ` labels from
`SOLMenuText` (Z6, Z7), and rotated-basis and up-first cases (Z4, Z13).

**Header:** `TargetZoom/SOLTargetZoomMath.h`, namespace `SOLTargetZoom` (pure: no UObjects, no world, no globals; double
unless stated). Constants in `SOLConstants.h` (`SOL::TargetZoom`, `SOL::HudGeometry::RADAR_RADIUS_PX`,
`SOL::HudGeometry::HUD_MARGIN_PX`, `SOL::SHIP_CAMERA_BASE_FOV_DEG`). Distances and radii in metres, angles in radians
unless a name says deg, pixels are device px of the canvas or the panel. Panel px axes: origin at the panel centre, +x
right, +y down. Camera axes as Unreal: X forward, Y right, Z up.

**Tolerances:** 1e-12 relative on angles and zooms computed in one step, 1e-9 relative on zooms, distances and
fractions, 1e-6 absolute on pixel values, exact on strings, integers and flags, unless a case says otherwise.

## Constants

| Name | Value | Pinned by |
|---|---|---|
| `SOL::TargetZoom::MIN_FOV_DEG` | 1.0e-5 | D3a (user 2026-12-02) |
| `SOL::TargetZoom::REFERENCE_FOV_DEG` | 90.0, equal to `SOL::SHIP_CAMERA_BASE_FOV_DEG` | D3 |
| `SOL::TargetZoom::NEAR_PASS_FOV_DEG` | 1.0 | SDD 56 4.4, Q20 |
| `SOL::TargetZoom::NEAR_CLIP_RADII`, `NEAR_CLIP_MIN_M` | 1.5, 0.1 | SDD 56 4.5.2 |
| `SOL::TargetZoom::STAR_MAX_MAGNIFICATION` | 2.0 | SDD 56 4.5.3 |
| `SOL::TargetZoom::MAX_OCCLUDERS` | 4 (hard limit) | SDD 56 4.5.4 |
| `SOL::TargetZoom::MAX_TARGET_FRACTION` | 1.0e6 | SDD 56 4.3, 56b review |
| `SOL::HUD_DURATION_UNKNOWN_S` | 1.0e12 (moved from `SOLHudFormat.cpp`, shared) | SDD 56 4.8, 56b review |
| `SOL::TargetZoom::PANEL_GAP_PX` | 16.0 (14 in 56g-2b review fixes, back to 16 under #61 part 61d, SDD 61 D9) | SDD 56 4.2, Q2 |
| `SOL::HudGeometry::HUD_MARGIN_PX` | 16.0 (moved from `SOLFlightHud.cpp`) | SDD 56 4.12 |
| `SOL::TargetZoom::CAPTURE_MIN_SIDE_PX` | 32 | SDD 56 4.9 |
| `SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY[]` | {0.5, 0.75, 1.0, 1.0, 1.0} (5 entries, checked at compile time) | Q15 |
| `SOL::TargetZoom::CAPTURE_RATE_HZ_BY_QUALITY[]` | {15, 20, 30, 0, 0} (0 = every frame; 5 entries) | Q15 |
| `SOL::TargetZoom::TARGET_ZOOM_CVAR` | `TEXT("sol.TargetZoom")` | D2, Q19 |
| `SOL::TargetZoom::MAX_TARGET_PRIMITIVES` | 4 (hard capacity of the resolver's primitive list; 56d, checked in `SOLTest.TargetZoomTargets.PrimitiveList`, not in Z15) | SDD 56 4.6 |

Derived (tests compute them, nothing stores them): `minHalf = 0.5 x MIN_FOV_DEG` in rad = 8.726646259971648e-8; maximum
zoom `1 / tan(minHalf)` = 11459155.902616434; split zoom `1 / tan(0.5 deg)` = 114.58865012930961; NPC hull radius
`r` = 17.2335 (half of `SOL::NPC_HULL_BOUNDING_DIAMETER_M`); fill distance at the minimum FOV `r sqrt(Zmax^2 + 1)` =
197481363.24774107 m (171887338.53924718 m for a 15 m radius, the 30 m hull length).

## Signatures

```cpp
// The fill-and-clamp result (SDD 56 4.3); default = invalid, the 90 degree reference
struct FSOLZoomView
{
    bool bValid = false;
    double HalfFovRad = UE_DOUBLE_PI / 4.0;     // Panel half field of view
    double Zoom = 1.0;                          // tan(45 deg) / tan(HalfFovRad)
    double TargetFraction = 0.0;                // Target's apparent diameter over the panel side (at most
                                                // MAX_TARGET_FRACTION, that value with the eye inside)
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
// at its point nearest the panel centre (56b review)
struct FSOLZoomOccluder
{
    bool bOccludes = false;
    FVector2D DirectionPx = FVector2D(1.0, 0.0); // Unit, from the panel centre toward the body
    double EdgeDistancePx = 0.0;                 // Signed: panel centre to the cone's edge (negative = centre inside)
    double CentreDistancePx = 0.0;               // Panel centre to the circle's centre = EdgeDistancePx + RadiusPx
    double RadiusPx = 0.0;                       // f x tan(cone)
};

// Closing state of the target (SDD 56 4.8)
struct FSOLZoomClosing
{
    bool bClosing = false;                      // Closing and the time under SOL::HUD_DURATION_UNKNOWN_S (56b review)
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
    double ZoomFromHalfFov(double halfFovRad);              // 1 / tan(half); 0 when half <= 0, >= pi/2 or not finite
    double HalfFovFromZoom(double zoom);                    // atan(1 / zoom); 0 when zoom < 1 or not finite
    FSOLZoomView ComputeZoomView(double boundingRadiusM, double distanceM, double minFovDeg);
    FSOLZoomPassPlan PlanZoomPasses(double distanceM, double halfFovRad, double boundingRadiusM, double drawnRadiusM,
        double nearPassFovDeg, double nearClipRadii, double nearClipMinM);   // drawnRadiusM: 56d (56b review M1)
    FSOLZoomOccluder OccluderDisc(const FVector3d& eyeToBodyM, double bodyRadiusM, double targetDistanceM,
        const FVector3d& forward, const FVector3d& right, const FVector3d& up, double pxPerRad);
    double OccluderSignedDistancePx(const FSOLZoomOccluder& occluder, const FVector2D& panelPx);
    FSOLZoomClosing ClosingState(const FVector3d& relativePositionM, const FVector3d& relativeVelocityMps);
    void AppendZoomFactor(FString& outText, double zoom, bool bAtMax);
    void AppendFieldOfView(FString& outText, double fovDeg);
    void AppendTargetTitle(FString& outText, FStringView name, FStringView typeName);
    void AppendTimeToTarget(FString& outText, const FSOLZoomClosing& closing);
    double PanelSidePx(double uiScale);
    double PanelScreenSidePx(double uiScale);
    FBox2D PanelRect(double canvasWidthPx, double canvasHeightPx, double uiScale);
    int32 CaptureSidePx(double panelSidePx, double scale);
    double CaptureScale(int32 qualityPreset);
    double CaptureRateHz(int32 qualityPreset);
    bool ShouldCapture(double nowS, double lastCaptureS, double rateHz, bool bForce);
    bool EyePassShowsStars(double magnification, double maxMagnification);
    FQuat4d ZoomCameraRotation(const FVector3d& lineOfSight, const FVector3d& viewUp, const FVector3d& viewRight);
    FSOLZoomBounds HullBounds(const FVector3d& originM, const FQuat4d& rotation, const FVector3d& scale,
        const FVector3d& boundsOriginLocalM, const FVector3d& boxExtentLocalM);
}
```

## Cases

**Z1. `FovZoomConversions`** (`ZoomFromHalfFov`, `HalfFovFromZoom`)
- `ZoomFromHalfFov(pi / 4)` 1.0; `(0.5 deg in rad = 0.008726646259971648)` 114.58865012930961; `(minHalf)`
  11459155.902616434 (1e-9 relative).
- `HalfFovFromZoom(1)` pi / 4; `(114.58865012930961)` 0.008726646259971648; `(11459155.902616434)` 8.726646259971648e-8
  (1e-9 relative). Round trip `ZoomFromHalfFov(HalfFovFromZoom(z))` = z for z 1, 37, 1000, 6e6 (1e-9 relative).
- Invalid: `ZoomFromHalfFov` of 0, -0.1, pi / 2, 2.0, NaN, +inf gives 0. `HalfFovFromZoom` of 0.5, 0, -3, NaN gives 0;
  of +inf gives 0.

**Z2. `ZoomView`** (`ComputeZoomView`, `minFovDeg` = `MIN_FOV_DEG` unless stated, `r` = 17.2335)

| D (m) | bValid | HalfFovRad | Zoom | TargetFraction | bAtMax | bAtReference |
|---|---|---|---|---|---|---|
| 10 | true | pi / 4 | 1.0 | `MAX_TARGET_FRACTION` (1e6; 56b review, was `TNumericLimits<double>::Max()`) | false | true |
| 17.2335 (= r) | true | pi / 4 | 1.0 | `MAX_TARGET_FRACTION` | false | true |
| 30 | true | 0.61193206116168 | 1.4249102162909155 | 1.0 | false | false |
| 100 | true | 0.1731996459776335 | 5.715834851523561 | 1.0 | false | false |
| 1000 | true | 0.017234353153670702 | 58.01790072890552 | 1.0 | false | false |
| 1723.43616534592 | true | 0.00999966668666524 | 100.0 | 1.0 | false | false |
| 17233.5 | true | 0.0010000001666667416 | 999.9994999998751 | 1.0 | false | false |
| 172000 | true | 0.00010019476760950285 | 9980.561066332826 | 1.0 | false | false |
| 1.034e8 | true | 1.6666827852998142e-07 | 5999941.973481799 | 1.0 | false | false |
| 4.0e8 | true | 8.726646259971648e-08 | 11459155.902616434 | 0.4937034081193512 | true | false |
| 6.2e10 | true | 8.726646259971648e-08 | 11459155.902616434 | 0.0031851832781893603 | true | false |

- Panel FOV `2 x HalfFovRad` in degrees: 70.12224890661125 at 30 m, 1.974911396686623 at 1000 m, 1.9098777876957616e-05
  at 1.034e8 m, exactly `MIN_FOV_DEG` (1e-12 relative) when `bAtMax`.
- Clamp boundary at the minimum FOV, `Dfill` = 197481363.24774107: `Dfill x (1 - 1e-9)` gives `bAtMax` false, Zoom
  within 1e-8 relative of 11459155.902616434, TargetFraction 1.0; `Dfill x (1 + 1e-9)` gives `bAtMax` true, TargetFraction
  under 1 and within 1e-8 of 1. At `Dfill` itself either flag is accepted.
- Reference boundary, `r sqrt 2` = 24.371849427156736: `x (1 + 1e-9)` gives `bAtReference` false and Zoom within 1e-8 of
  1; `x (1 - 1e-9)` gives `bAtReference` true, Zoom 1.0.
- 30 m hull length alone (r 15): fill at the minimum FOV `15 sqrt(Zmax^2 + 1)` = 171887338.53924718; `x (1 + 1e-9)` at
  max, `x (1 - 1e-9)` not.
- Every valid result: `Zoom` = `ZoomFromHalfFov(HalfFovRad)` (1e-12 relative), `1 <= Zoom <= 11459155.902616434`.
- `minFovDeg` as a parameter: 1.0 with D 172000 gives HalfFovRad 0.5 deg in rad (0.008726646259971648), `bAtMax` true;
  `minFovDeg` above 90 is read as 90: D 1000 then gives HalfFovRad pi / 4, Zoom 1, `bAtMax` true, `bAtReference` false.
- Invalid (`bValid` false and the defaults: HalfFovRad pi / 4, Zoom 1, TargetFraction 0, both flags false): r 0, -1, NaN,
  +inf; D 0, -5, NaN, +inf; `minFovDeg` 0, -1, NaN.
- 56b review: a positive `minFovDeg` under `MIN_FOV_DEG` is floored at it (1e-9 with D 4e8: HalfFovRad minHalf, Zoom
  11459155.902616434, `bAtMax`). TargetFraction is finite at or near the surface: D 1, r, r (1 + 1e-15) and r x 1.0001
  are `bAtReference` with a fraction in [1, `MAX_TARGET_FRACTION`].

**Z3. `PassPlan`** (`PlanZoomPasses`, near field 1.0 deg, clip radii 1.5, clip floor 0.1, r 17.2335; HalfFovRad from Z2)

| D (m) | bSplit | EyeHalfFovRad | Magnification | NearStandOffM | NearClipM |
|---|---|---|---|---|---|
| 1000 | false | 0.017234353153670702 | 1.0 | 1000 | 0 |
| 1723.43616534592 | false | 0.00999966668666524 | 1.0 | 1723.43616534592 | 0 |
| 172000 | true | 0.008726646259971648 | 87.09903690348114 | 1974.7635119157737 | 1948.9132619157738 |
| 1.034e8 | true | 0.008726646259971648 | 52360.700354800036 | 1974.7635020034843 | 1948.9132520034843 |
| 1.97483e8 (HalfFov = minHalf) | true | 0.008726646259971648 | 100002.53855582682 | 1974.7798691105656 | 1948.9296191105657 |
| 4.0e8 (HalfFov = minHalf) | true | 0.008726646259971648 | 100002.53855582682 | 3999.8984603445683 | 3974.0482103445684 |

- `NearHalfFovRad` is 0.008726646259971648 in every valid plan. Split only when HalfFovRad is strictly under it: HalfFovRad
  exactly 0.008726646259971648 with D 1974 gives `bSplit` false, Magnification 1, NearStandOffM 1974.
- Continuity: for every split row `NearStandOffM x tan(NearHalfFovRad)` equals `D x tan(HalfFovRad)` (1e-9 relative) and
  `Magnification` equals `tan(EyeHalfFovRad) / tan(HalfFovRad)`.
- Clip floor: D 1000, HalfFovRad `0.008726646259971648 / 100`: `bSplit` true, NearStandOffM 9.999746176245534 (1e-9
  relative), NearClipM exactly 0.1.
- Invalid (`bValid` false, `bSplit` false, Magnification 1, the rest 0): D 0, negative, NaN, +inf; HalfFovRad 0,
  negative, NaN, above pi / 4; near field 0, negative, NaN; r negative or NaN (r 0 is valid: the clip is `D`-based only).
- 56d (56b review M1, SDD 56 4.6; test-after): the rows above pass the drawn extent equal to r. The clip is
  `max(NearStandOffM - nearClipRadii x max(r, drawn), nearClipMinM)`: framing stays at r, the clip keeps rings and shells
  in front of it. D 172000 with drawn 2.35 r (40.498725): NearStandOffM 1974.7635119157737 and Magnification
  87.09903690348114 unchanged, NearClipM 1914.0154244157739; drawn 5 (under r): NearClipM 1948.9132619157738 (r clips);
  r 0 and drawn 0: valid, NearClipM 1974.7635119157737; r 0 and drawn 2.35 x 17.2335: 1914.0154244157739. Saturn (r
  58232 km, drawn 2.35 r) at D 1e10, HalfFovRad 0.005823232910955846: split, NearStandOffM 6672839412.14106, NearClipM
  6467571612.14106 (1.5 x 2.35 r in front of the centre). Drawn negative, NaN or +inf: invalid. Values by script.

**Z4. `Occluder`** (`OccluderDisc`, `OccluderSignedDistancePx`; forward (1, 0, 0), right (0, 1, 0), up (0, 0, 1),
pxPerRad 18047.712395366263 = 157.5 / tan(0.5 deg), the panel focal length in px (half the side over tan of the half
field); body radius 1e6, centre distance 1e7 unless stated; `g` = asin(0.1) + atan(50 / pxPerRad), `g2` = asin(0.1) +
atan(30 / pxPerRad))

**56b review (M2):** the disc is the osculating circle, in the perspective panel, of the projected occluding cone at its
point nearest the panel centre: `EdgeDistancePx = f tan(gamma - cone)`, `RadiusPx = f tan(cone)`, `CentreDistancePx =
EdgeDistancePx + RadiusPx` (`gamma` the body centre's angle off the line of sight, `cone` its occluding half angle,
`f` = pxPerRad). The values below were recomputed by script for this form (the angle-space form gave 1807.79 px for A).

| Case | eyeToBodyM | D | bOccludes | DirectionPx | EdgeDistancePx | CentreDistancePx | RadiusPx |
|---|---|---|---|---|---|---|---|
| A whole disc in front | (1e7, 0, 0) | 2e7 | true | (1, 0) | -1813.863343626551 | 0 | 1813.863343626551 |
| B target in front of the body | (1e7, 0, 0) | 8e6 | false | - | - | - | - |
| C inner part in front | (1e7, 0, 0) | 9.5e6 | true | (1, 0) | -1608.3468017279033 | 0 | 1608.3468017279033 |
| D limb right of centre | 1e7 (cos g, sin g, 0) | 2e7 | true | (1, 0) | 50.0 | 1863.863343626551 | 1813.863343626551 |
| E body behind the eye | (-1e7, 0, 0) | 2e7 | false | - | - | - | - |
| F limb above centre | 1e7 (cos g2, 0, sin g2) | 2e7 | true | (0, -1) | 30.0 | 1843.8633436265509 | 1813.863343626551 |

- Pixel values 1e-6 absolute; directions 1e-12. The inner half angle of C is `2 asin(sqrt((R - P + D)(R + P - D) / (4 D
  P)))` = 0.08888158539392918 rad, its radius `tan` of that times pxPerRad; A's is `tan(asin(0.1))` = `0.1 / sqrt(0.99)`
  times pxPerRad.
- Signed distance (`OccluderSignedDistancePx`, negative inside, 1e-6 absolute): A at (157.5, 157.5) -1591.1247075527885;
  D at (60, 0) -10.0, (40, 0) 10.0, (60, 100) -7.2302977427000314, (40, -100) 12.739376240202773, (0, 0) 50.0; F at
  (0, -40) -10.0, (0, -20) 10.0, (0, 0) 30.0.
- 56b review, rotated basis (forward (0, 1, 0), right (-1, 0, 0), up (0, 0, 1); the camera vector (a, b, c) is the world
  (-b, a, c)): A, D and F built in that frame give the same discs; a body on world +X (90 deg left) and one on world -Y
  (behind) do not occlude.
- 56b review, far off axis: `gamma` 70 deg (limb at 50 and -100 px, toward +x) and 87 deg (limb at 50 px toward -y, -300
  px toward (0.6, 0.8)), f = 420 / tan(0.5 deg) (an 840 px panel at the widest masked field), body radius 1e6 at `R /
  sin(cone)`, D 10x that: `EdgeDistancePx` equals the limb offset (1e-6), and on 41 rows across the panel the exact edge
  (bisection of the angular test: the angle between the pixel's ray and the body centre equals the cone) is within 0.01
  px of the circle (`OccluderSignedDistancePx`); the angle-space circle missed by 0.8-1.1 px there.
- A non-occluding result gives `TNumericLimits<double>::Max()` for every pixel.
- Invalid (false): body radius 0, negative, NaN; eye inside or on the body (P <= R); D 0, negative, NaN; pxPerRad 0,
  negative, NaN; a zero or non-finite `eyeToBodyM`.

**Z5. `Closing`** (`ClosingState`, relative = target minus ship; closing only while the time is under
`SOL::HUD_DURATION_UNKNOWN_S` 1e12 s, 56b review)
- (1000, 0, 0), (-50, 0, 0): closing, 50, 20. (300, 400, 0), (-30, -40, 0): closing, 50, 10. (1000, 0, 0), (-10, 100, 0):
  closing, 10, 100. (197481363.24774107, 0, 0), (-300000, 0, 0): closing, 300000, 658.2712108258036 (1e-9 relative).
- Receding (1000, 0, 0), (50, 0, 0): not closing, ClosingSpeedMps -50, TimeS 0. Crossing (1000, 0, 0), (0, 100, 0): not
  closing, 0, 0 (exactly zero is not closing).
- Zero or non-finite position, or a non-finite velocity: not closing, 0, 0.
- 56b review, the cap: (1e9, 0, 0), (-1e-10, 0, 0): not closing, 1e-10, 0. (1e9, 0, 0), (-1e-300, 0, 0) (the time
  overflows): not closing, 1e-300, 0. (1e12, 0, 0), (-1, 0, 0) (exactly at the cap): not closing, 1, 0. (9.99e11, 0, 0),
  (-1, 0, 0): closing, 1, 9.99e11.

**Z6. `TimeAndTitle`** (`AppendTimeToTarget`, `AppendTargetTitle`; appends to an existing "X|" buffer, which is kept)
- Closing with TimeS 10: "X|T 10 s"; 100: "X|T 1:40"; 658.2712108258036: "X|T 10:58"; 3725.6: "X|T 1:02:06"; 200000:
  "X|T 2 d 07 h" (the text after "T " is exactly `SOLHudFormat::AppendDurationS` of TimeS). Not closing: "X|" unchanged.
- 56b review: "T " is `SOLMenuText::CHASE_TIME_LABEL`. Hand-built closing with TimeS 1e12 or 1e19: "X|T --"
  (`AppendDurationS` prints "--" at or above the cap); 9.99e11: "X|T 11562500 d 00 h". `ClosingState` of (1e9, 0, 0),
  (-1e-10, 0, 0) appends nothing.
- Title: ("Mars", "Planet") "X|Mars  Planet" (two spaces); ("Target 12", "Dropped target") "X|Target 12  Dropped target";
  ("Mars", "") "X|Mars"; ("", "Planet") "X|Planet"; ("", "") "X|--".

**Z7. `ZoomText`** (`AppendZoomFactor` into an empty buffer; Q14)
- `bAtMax` true: "MAX" for any zoom, including 11459155.902616434 and 2.0.
- `bAtMax` false: 1.0 "1.0x"; 1.04 "1.0x"; 3.7449 "3.7x"; 9.94 "9.9x"; 37.4 "37x"; 114.58865012930961 "115x"; 999.4
  "999x"; 9999.4 "9999x"; 12345.0 "12.3Kx"; 99949.0 "99.9Kx"; 456789.0 "457Kx"; 999499.0 "999Kx"; 5999941.973481799
  "6.00Mx"; 9994000.0 "9.99Mx"; 11400000.0 "11.4Mx". (Rule: under 9.95 "%.1fx"; under 9999.5 "%.0fx"; under 99950
  "%.1fKx" of z / 1e3; under 999500 "%.0fKx"; under 9.995e6 "%.2fMx" of z / 1e6; else "%.1fMx". The test values avoid the
  exact boundaries.)
- Invalid (`bAtMax` false): 0.5, 0, -1, NaN, +inf give "--".
- 56b review: "MAX" is `SOLMenuText::TARGET_ZOOM_MAX`.

**Z8. `FovText`** (`AppendFieldOfView` into an empty buffer; Q13; the field in degrees)
- 90.0 "90.0 deg"; 89.99929204318242 "90.0 deg"; 70.12224890661125 "70.1 deg"; 19.84721745535681 "19.8 deg"; 12.3456
  "12.3 deg"; 9.996 "10.0 deg"; 1.974911396686623 "1.97 deg"; 1.145877395366972 "1.15 deg"; 1.0 "1.00 deg".
- 0.999 "59.9 arcmin"; 0.9999 "60.0 arcmin"; 0.5 "30.0 arcmin"; 0.1145915781247664 "6.88 arcmin"; 0.0166667 "1.00
  arcmin".
- 0.0166 "59.8 arcsec"; 0.011481474626637195 "41.3 arcsec"; 0.0123 "44.3 arcsec"; 0.00027778 "1.00 arcsec"; 0.000277
  "0.997 arcsec"; 1.9098777876957616e-05 "0.0688 arcsec"; 1.0e-5 (`MIN_FOV_DEG`) "0.0360 arcsec"; 1.0e-6 "0.00360 arcsec".
- Rule: degrees at 1 and above, arcminutes (x 60) from 1 arcminute, else arcseconds (x 3600); three significant
  digits: decimals `max(0, 2 - floor(log10 v))`, and if rounding printed a fourth significant digit ("10.00") one decimal
  fewer; units " deg", " arcmin", " arcsec". The test values avoid the exact unit boundaries.
- Full range sweep: for 200 values log-spaced from 90 down to 1e-5 degrees, the text is non-empty, ends in one of the
  three units, and its number has exactly three significant digits.
- Invalid: 0, -1, NaN, +inf give "--".
- 56b review: at most 10 decimals, so far under `MIN_FOV_DEG` the text stays short: 1e-12 "0.0000000036 arcsec"; 1e-300
  at most 32 characters, ending in " arcsec".

**Z9. `PanelLayout`** (`PanelSidePx`, `PanelScreenSidePx`, `PanelRect`; Q2)
- `PanelSidePx`: 1.0 gives 210; 1.5 315; 2.0 420; 4.0 840; 0.75 157.5; 0, negative, NaN give 0. Equals
  `2 x SOL::HudGeometry::RADAR_RADIUS_PX x s`.
- `PanelScreenSidePx` (part 56g-2b): the panel's on-screen side, `CaptureSidePx(PanelSidePx(s), 1)` =
  `floor(PanelSidePx(s) + 0.5)`, so the full-quality capture maps 1:1 onto the panel; 0 for a bad scale.
- `PanelRect` (Min, Max), 1e-6 absolute (rewritten in part 56g-2b, the panel directly above the radar, gap 16 again
  since 2026-12-07 under #61 part 61d, SDD 61 D9, at s = `UiScaleForHeight(H)` = H / 720): (1280, 720) (1054,
  228)-(1264, 438); (1920, 1080) (1581, 342)-(1896, 657); (2560, 1440) (2108, 455)-(2528, 875); (3840, 2160) (3162,
  683)-(3792, 1313); (1440, 1080) (1101, 342)-(1416, 657); (960, 540) (790, 171)-(948, 329); (1600, 900) (1317,
  285)-(1580, 548); (1680, 1050) (1350, 332)-(1656, 638). (With gap 14 the tops were 230 / 345 / 459 / 689 / 345 / 173
  / 287 / 335.)
- Every valid rect is square with side `PanelScreenSidePx(s)` and all four edges on whole pixels. Its right edge is
  `floor(W - HUD_MARGIN_PX x s + 1e-3)` (on the radar's right edge, less under a pixel); its top is
  `ceil(RadarTop - PANEL_GAP_PX x s - PanelSidePx(s) - 1e-3)` with `RadarTop` the top of the radar's avoid box
  (`SOLRadar::ScreenLayout`, `H - 266.5 s`): x rounds left, y rounds down the screen (away from the cards above). The
  side's rounding goes to the left and bottom edges, so the gap down to the radar's avoid box is `PANEL_GAP_PX x s`
  less under 1.5 px or plus under 0.5 px (exactly less under one pixel where the side is whole, as at the four 16:9
  sizes).
- Invalid (an invalid `FBox2D`, `bIsValid` false): width or height 0, negative, NaN; scale 0, negative, NaN.

**Z10. `CaptureSize`** (`CaptureSidePx`, `CaptureScale`, `CaptureRateHz`; Q15)
- `CaptureSidePx`: (315, 0.5) 158; (315, 0.75) 236; (315, 1.0) 315; (210, 0.5) 105; (420, 0.75) 315; (840, 1.0) 840; (40,
  0.5) 32 (the floor `CAPTURE_MIN_SIDE_PX`); (315, 1.5) 315 (scale clamped to 1); (315, 0) 0; (315, NaN) 0; (0, 1) 0;
  (NaN, 1) 0. Rule `max(CAPTURE_MIN_SIDE_PX, floor(side x scale + 0.5))` for a positive side and scale.
- `CaptureScale`: presets 0-4 give 0.5, 0.75, 1.0, 1.0, 1.0 (= the constant table); -1 gives 0.5, 7 gives 1.0 (clamped).
- `CaptureRateHz`: presets 0-4 give 15, 20, 30, 0, 0; -1 gives 15, 7 gives 0.

**Z11. `Refresh`** (`ShouldCapture`)
- Rate 15: last 2.01, now 2.06 false; now 2.07 true. Rate 30: last 10.0, now 10.03 false; now 10.034 true.
- Rate 0, negative or NaN: true. Last NaN (never captured): true. Now before last (2.0 after 3.0): true. `bForce`: true
  with any times.
- Deterministic: over 600 frames of 1/60 s from 0 at rate 15 exactly 150 captures (each bucket once, the first at t 0
  with last NaN), and at rate 20 exactly 200, at rate 30 exactly 300. Times `k / 60.0` computed in double.

**Z12. `Stars`** (`EyePassShowsStars`)
- (1, 2) true; (2, 2) true; (2.0001, 2) false; (100002.5, 2) false; NaN magnification false; max NaN false.

**Z13. `CameraRotation`** (`ZoomCameraRotation`; checked by rotating the unit axes, 1e-12 absolute)
- LOS (1, 0, 0), up (0, 0, 1), right (0, 1, 0): X to (1, 0, 0), Y to (0, 1, 0), Z to (0, 0, 1).
- LOS (0, 5, 0), up (0, 0, 1): X to (0, 1, 0), Z to (0, 0, 1), Y to (-1, 0, 0).
- LOS (1, 0, 0), up (0, 0.6, 0.8): Z to (0, 0.6, 0.8), Y to (0, 0.8, -0.6).
- LOS (1, 0, 0), up (0.5, 0, 1) (not orthogonal): Z to (0, 0, 1).
- Parallel: LOS (0, 0, 1), up (0, 0, 2), right (0, 1, 0): X to (0, 0, 1), Y to (0, 1, 0), Z to (-1, 0, 0) (up from
  `forward x right`).
- Identity: zero LOS; non-finite LOS; up and right both parallel to LOS. Every result is a unit quaternion.
- 56b review, up first: LOS (1, 0, 0), up (0, 0, 1), right (0, 0.8, 0.6): Z to (0, 0, 1), Y to (0, 1, 0).

**Z14. `HullBounds`** (`HullBounds`)
- Cone hull: origin 0, identity, scale (1, 1, 1), bounds origin 0, extent (15, 6, 6): centre 0, radius 17.233687939614086
  (its diameter agrees with `SOL::NPC_HULL_BOUNDING_DIAMETER_M` 34.467 within 1e-3 m).
- Box hull: extent (15, 7.5, 2.7): radius 16.98646520027048.
- Offset and rotation: origin (100, 200, 300), rotation 90 degrees about +Z (`FQuat4d(FVector3d(0, 0, 1), pi / 2)`), scale
  (2, 1, 1), bounds origin (1, 0, 0), extent (15, 6, 6): centre (100, 202, 300), radius 31.176914536239792 (1e-9).
- Negative scale (-1, 1, 1) gives the radius of (1, 1, 1). Any non-finite input: radius 0, centre = origin if finite else
  zero.

**Z15. `Constants`**
- Every value of the constants table by name (with `MAX_TARGET_FRACTION` and `HUD_DURATION_UNKNOWN_S`, 56b review); `REFERENCE_FOV_DEG == SOL::SHIP_CAMERA_BASE_FOV_DEG`; both quality tables
  have `SOLSettingsRules::QUALITY_PRESET_COUNT` (5) entries, scales in (0, 1], rates 0 or positive and non-increasing in
  their period (Low slowest).
- Derived checks: `ZoomFromHalfFov(0.5 x MIN_FOV_DEG in rad)` 11459155.902616434 (1e-9), `NEAR_PASS_FOV_DEG` above
  `MIN_FOV_DEG` and at most 90, `STAR_MAX_MAGNIFICATION` at least 1.
- Precision margin (the SDD 4.4 bound, as a test of the constant): `1 / (2 tan(0.5 x NEAR_PASS_FOV_DEG)) x 840 x 2^-23`
  is under 0.01 (px).

## Resolver tests (56d, test-after)

`Source/SOLTest/Tests/TargetZoomTargetsTest.cpp` (`SOLTest.TargetZoomTargets.*`: CandidateObjectRef, ObjectType,
Bounds, DrawnExtent, PrimitiveList, ResolveInWorld) covers `TargetZoom/SOLTargetZoomTargets` (SDD 56 4.6). It was
written after the code, against SDD 56 4.6, and is not part of this contract's spec-first cases. After the 56d review
(user decision) a dropped target's mesh framing radius is min(box half diagonal, bounds sphere x max |scale|): the 10 m
target on the 50 cm body sphere at `TargetInstanceScale` 20 frames 10 m (not 17.32 m); `HullBounds` (Z14) is unchanged.

## Capture helper tests (56e, spec-first)

`Source/SOLTest/Tests/TargetZoomCaptureTest.cpp` (`SOLTest.TargetZoomCapture.*`) covers the pure helpers of
`TargetZoom/SOLTargetZoomCapture` (namespace `SOLTargetZoomCapture`), written before their bodies:
- `PlaceExact(component, locationCm, rotation)`: a 1e-6 degree rotation step, a 1e-5 cm location step and a line of
  sight 0.05 degrees from +Z apply within 1e-12 rad; the plain `SetWorldLocationAndRotation` drops the 1e-6 degree step
  (the engine behaviour of SDD 56 4.4, guarded so a changed engine is noticed). Angles by `RotationAngleRad(a, b)`
  (`2 atan2(|v|, |w|)`): 0 within 1e-15 for identical rotations, the 1e-6 degree step within 1e-15 (added after the
  first run showed `FQuat::AngularDistance`'s acos floor of about 2e-8 rad).
- `OfferOccluder(set, disc, distanceM, body, sidePx)`: not occluding or an edge at or beyond the half diagonal is not
  counted; reaching discs count in `NumReaching`; the nearest `MAX_OCCLUDERS` kept ascending.
- `CollectOccluders(positionsEcliptic, radii, observerEcliptic, skip, D, cameraRotation, half, sidePx, set)`: ecliptic +Y
  shows left (x < 0), +Z up (y < 0); behind the eye and beyond the target nothing; the skipped body and mismatched
  arrays give nothing.
- `IsNearPassDrawn(plan, view, bHasVisual, sidePx)`: split, a visual and `TargetFraction x side >= 1` (Q10).
- `IsCaptureForced(previous, current)`: appearing, a new object or candidate, a plan switch or a new side; not when
  unchanged or hidden.

## Re-validated existing tests (not new cases; the implementing parts walk them)

- `SOLTest.Targeting.*` (the new `ISOLTargetable::GetTargetObjectRef` default), `SOLTest.NpcScaleMath.*` and the tier and
  budget tests (forced zoom target, `MeshBudget` minus one), `SOLTest.HudSymbols.*` / `SOLTest.HudPanels.*` (the HUD
  margin constant moved), `SOLTest.HudFormat.*` (reused distance and duration texts; 56b review: `AppendDurationS` prints "--" at or above 1e12 s,
999999999999 s reads "11574074 d 01 h"), `SOLTest.PlayerGuide.UpToDate`.
