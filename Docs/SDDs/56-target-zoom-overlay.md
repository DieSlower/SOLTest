<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# SDD 56: Target zoom overlay (telescope panel beside the radar)

**Issue:** [#56](https://github.com/DieSlower/SOLTest/issues/56) (companion of #54: it makes ships hidden by the 1 px rule
findable). Plan: [`Plans/56-target-zoom-overlay-plan.md`](../Plans/56-target-zoom-overlay-plan.md). Test-first contract:
[`Plans/56-target-zoom-overlay-contract.md`](../Plans/56-target-zoom-overlay-contract.md). Builds on SDD 54 (pixel render
tiers, the 1 px rule, Q6 mesh pool as a hard limit), SDD 21 / 42 (HUD glow renderer, hologram cards), SDD 30 / 36
(radar), SDD 22 (object references, interaction menus), SDD 2 Amendment 1 (render placement and log depth), SDD 13
(manual exposure), SDD 51 / 55 (thruster gates).
**Status: in progress, parts 56a-56g-2b built and committed (remaining 56h-56n, see the plan). Drafted 2026-12-02 from the user's grill-me decisions D1-D8 (section 3.1), with D3 and D4 amended by the user
the same day (minimum field of view replaces the 6,000,000x cap, FOV readout added). all open questions are resolved (section 12, 2026-12-02, user-approved; Q19 is settled by D2). Part 56c (the precision experiment) was a go / no-go gate and passed (GO).**
**Persistence: none.** No toggle key and no settings field (D2): `SOL::Settings::SAVE_VERSION` stays **13** and
`KEY_BINDING_LAYOUT_VERSION` stays **10**. The quality preset is read from the existing `QualityPreset`; every new
field is transient (section 10).

**Pixel rule (project docs, user rule 2026-11-21), repeated for every part:** LOD, fade, visibility and switching
thresholds are on-screen pixels (1080p reference pixels, or the panel's own device pixels where the panel is the view),
never distance or object counts; graphics quality scales pixel thresholds, resolution and refresh, never distances.
Distance appears only as a derived figure. The fixed pools are hard limits reported as limitations when they bind: the
NPC mesh pool (`MeshBudget` 32 by default, at most `NPC_MESH_POOL_SIZE` 256 components), the Mid AI budget 100,000.
The zoom is a field-of-view rule from the target's own size and distance (D3), not an LOD.

## 1. Problem

Since #54 a ship under 1 reference px is not drawn at all, and the radar shows only the 24 nearest ships. A selected
target that is far away is therefore a bracket around nothing. The player has no way to see what is there. Issue #56
adds a telescope: a second camera that looks from the player at the selected target, zoomed so the target fills a
small panel next to the radar, with readouts. It must show what a real camera would see (planets in front, the Sun
behind), and it must be stable to a tenth of a panel pixel at every zoom down to a 0.00001 degree field of view, where
single-precision rendering cannot resolve the picture at all (section 4.4).

## 2. Goals and non-goals

**Goals**

- A square panel directly above the radar (left of it until part 56g-2b), the radar's size, with a hologram overlay
  frame, shown whenever a valid target is selected (D1, D2).
- A picture of the target from the player's position, honest about occlusion and Sun glare, zoomed so the target's
  bounding sphere fills the panel, clamped to a smallest field of view of 0.00001 degrees (D3, amended).
- Readouts: name and type, distance, zoom factor (MAX at the clamp), current field of view, time to target while
  closing (D4, amended).
- Flicker free at every zoom: the target within 0.1 px between frames and 0.5 px of the panel centre, including the
  0.00001 degree case (D6 (d)).
- NPC targets drawn as the real mesh in the panel, with a reserved mesh pool slot (D6 (a), (b)).
- Render target sized to the panel's device pixels, scaled in resolution and refresh by the quality preset, and no
  needless post effects (D5).
- Pure math, formatting and per-preset rules covered by `SOLTest.TargetZoom.*` (contract), smokes with screenshots
  and the pixel jitter test, cost gates at 1920x1080 with records at 1280x720 and 2560x1440.

**Non-goals**

- Making NPC ships selectable (that is #40, see Q1), asteroid targeting (`Docs/ToDo/minor-body-targeting.md`).
- A speed-of-light delay (D3: deliberately not simulated; the picture is the instantaneous geometric view).
- A toggle key, a settings row, a save or key-layout change (D2).
- New hull art or surface detail (D6 (e): the placeholder hull looks the same at every high zoom).
- VR (deferred until after procedural terrain; record only).
- Converting the remaining distance and count based NPC AI tiers (`Docs/TECH_DEBT.md`).

## 3. Decisions

### 3.1 User decisions (grill-me, 2026-12-02)

| # | Decision (the user's intent) | Where |
|---|---|---|
| D1 | The overlay panel sits to the **left of the radar** and is the **same size as the radar** (radar radius `RADAR_RADIUS_PX` 105 at the 720 px reference canvas, times the UI scale). It is an overlay, so it gets an overlay effect (frame and subtle scanline or edge treatment) consistent with the existing HUD style. *Place changed by the user on 2026-12-05 (part 56g-2b): directly above the radar, full size, right edges aligned (gap 16 UI px above the radar's avoid box again since 2026-12-07 under #61, SDD 61 D9; it was 14 in between)* | 4.2 |
| D2 | **Always on while a valid target is selected**, gone only when no target is selected. **No toggle key, no settings field**, so no key-binding layout bump and no save or settings schema change (`SAVE_VERSION` stays 13, `KEY_BINDING_LAYOUT_VERSION` stays 10). A developer cvar for debug and profiling is acceptable (proposed `sol.TargetZoom`, default 1), not a player setting | 4.10, 10 |
| D3 | The picture is a **second scene camera (scene capture) into a render target from the player's point of view** (direction player to target), showing what a camera sees: **occlusion by planets and Sun glare shown honestly**, no special cases, no unoccluded rendering. The target (ship, planet, moon, star, other body) is zoomed so its **bounding sphere fills the panel** (diameter from the target itself; the NPC placeholder hull: bounding diameter 34.467 m, length 30 m). Zoom `Z` means a panel field of view of `2 atan(tan(45 deg) / Z)` against the 90 degree reference chase camera, clamped to `[1, max]`. Beyond the clamp distance the target shrinks in the panel and under 1 px is the true sub-pixel dot or nothing. Whatever is targeted, however far, is attempted. **No speed-of-light delay is simulated** (deliberate simplification: the first request avoided a light delay by limiting range; the user then chose "always show, no delay") | 4.3, 4.4, 4.5 |
| D3a | **Amended 2026-12-02 (user):** the zoom limit is the **smallest field of view of the zoom camera, 0.00001 degrees** (1.7453e-7 rad), replacing the 6,000,000x cap. Constant `SOL::TargetZoom::MIN_FOV_DEG` = 0.00001 (proposed name). The equivalent zoom `tan(45 deg) / tan(halfFov)` = 11,459,155.9 is derived, not stored. A 34.467 m sphere fills the panel at 197,481 km (30 m hull length alone: 171,887 km). The 6,000,000x figure (103,401 km) is superseded | 4.3 |
| D4 | Readouts in the panel: **target name (and type)**, **distance** (same unit scaling as the target info), **zoom factor** (for example "37x", "MAX" when capped), **time to target** = distance / closing speed, shown **only while closing** (closing speed positive, from the relative velocity) | 4.8 |
| D4a | **Amended 2026-12-02 (user):** the panel also **displays the zoom camera's current field of view** with an adaptive format, next to the zoom factor; the zoom readout shows "MAX" when the FOV is clamped at the minimum | 4.8 |
| D5 | Render target = the panel's device pixels; the **quality preset scales capture resolution and refresh** (approved shape: Low half resolution at 15 Hz up to Epic full resolution every frame; exact numbers and a hysteresis-free rule proposed here); the capture excludes needless post effects; cost measured at the 1080p reference with a gate in ms (CPU and GPU) and at 1280x720 and 2560x1440 | 4.9, 7 |
| D6 | Design against the render experiments with the real NPC hull at 1x, 100x, 200x, 500x, 1,000x and 10,000x (hull 30 m, sphere 34.467 m): **(a)** a second camera inherits the player view's render tier (chosen once per frame on the CPU from the player camera, `USOLNpcSubsystem::ViewCamera`), so the target must be **forced to the real mesh tier** while the panel is open (or tiers computed per view); **(b)** the fixed mesh pool can deny the target its slot (seen beyond about 7.5 km at 500 ships), so **a slot is reserved for the selected target**; **(c)** the camera is fixed in **world space** (direction to the target), never attached to the rotating hull; **(d)** float precision: at 172 km and 10,000x a constant aim offset of about 1.7 px and 0.2 px of shot-to-shot edge flicker were measured (2 cm steps of single-precision camera-relative positions); the user wants it **flicker free at every zoom including the minimum FOV**. Design intent: place the capture camera **near the target on the line of sight** with the field of view set to match, analyse the alternatives honestly, recommend one with a validation test (within 0.1 px between shots, within 0.5 px of centre, every zoom), and **STOP and report if it fails**; **(e)** the placeholder hull has no surface detail; **(f)** far layer, culling and clipping had no problem at 172 km | 4.4, 4.5, 4.7 |
| D7 | Targets include ships, planets, moons, the Sun and other bodies: define how each kind's bounding diameter and visual representation are obtained, and what is shown when a target has no visual representation yet | 4.6 |
| D8 | README gallery shots (2-3), `GAME_MECHANICS.md`, in-game help text, `ARCHITECTURE.md`, `STATUS.md`, `TECH_DEBT.md` in the last part. VR deferred (record only). Supported resolutions: wide, 1280x720 and up | 11 |
| D9 | **Added 2026-12-03 (user, in the 56e review):** under G load the zoom panel loses vision exactly like the rest of the screen ("the user loses all vision when over the G limit"): the panel grades both layers with the main view's G vision saturation, tint and vignette | 4.5.6 |
| D10 | **Added 2026-12-03 (user, after the 56e comparison sheet):** while split on a dropped target, **other drops are never hidden** from the eye pass for now (they stay, blurred when magnified; a drop in front of the target is drawn behind it). Sharp, depth-ordered near-pass "companions" are the follow-up, issue #59 | 4.5.6, 12 |

### 3.2 Earlier decisions kept (not re-asked)

| Source | Decision | Effect here |
|---|---|---|
| SDD 54 Q1-Q6 | 1 px rule, dot 1-2 px, hull above 4 px, mesh above 16 px, pools are hard limits | Unchanged for every ship but the selected target (4.7, Q4) |
| SDD 13 D2 | Manual exposure moved by `ASOLBodyVisuals::UpdateExposure` for the main view | The captures use the same exposure (4.5.5) |
| SDD 2 Am. 1 | Render placement relative to the observer: 1:1 within 1e6 km, log depth beyond, angular size kept | Only a camera at the observer sees bodies beyond 1e6 km in the right place (4.4, 4.5) |
| SDD 22 | `FSOLObjectRef` (Body, Asteroid, DroppedTarget, Ship) and `SOLActionTable::TypeName` | Target kinds and type names (4.6, 4.8) |
| #40 (to do) | NPC ships selectable with T / R / F inside the radar range | Not built here (Q1) |

## 4. Design

### 4.1 What exists (code survey, HEAD `9ca1de1`)

| Piece | Where | State |
|---|---|---|
| Radar | `ASOLFlightHud::DrawRadar` (`UI/SOLFlightHud.cpp` ~3370), `SOLHudSymbols::AppendRadarScope` | Canvas plus glow-shape layer. Radius `RADAR_RADIUS_PX` 105 x `mUiScale`, centre `rightEdge - radius`, the scope bottom plus stalks and the range label end at `ClipY - HUD_MARGIN_PX x s` |
| UI scale | `ASOLFlightHud::DrawHUD` | As surveyed: `s = clamp(ClipY / 720, 1, 2) x HudScale` (HudScale 0.5-2.0). *Since part 56g-2a (SDD 8 Amendment 4): `s = ClipY / 720` exactly (`SOLHoloMenu::UiScaleForHeight`, no cap or floor, no HudScale setting any more): 1.0 at 720p, 1.5 at 1080p, 2.0 at 1440p, 3.0 at 4K* |
| Selection | `USOLTargetingSubsystem` | Candidates = registry bodies, then registered `ISOLTargetable`s (only dropped targets and smoke targets today). `FSOLTargetInfo` = Name, PositionM, VelocityMps, RadiusM (Unreal-handed universe, m, m/s). **NPC ships are not selectable** (the ship row's Target is greyed, #40) |
| Target card / bracket | `ASOLFlightHud::DrawTarget`, `DrawTargetCard` | Distance by `SOLHudFormat::AppendDistanceM` (m under 1 km, "%.1f km" under 0.01 AU, "%.4f AU"); bodies placed by `USOLAnchorSubsystem::ComputeBodyRenderPlacement`, others by `ComputePointRenderLocationCm` |
| Render tiers | `USOLNpcSubsystem::Update` ~1686-1711, `USOLNpcTierProcessor` | Mesh and hull radii from the hull bounding diameter at the **main camera's** reference focal (`ViewCamera`), capped by the Mid radius (2,000 km), shrunk by `MeshBudget` 32 / `InstancedBudget` 20,000. Far ships (beyond the Mid radius) are GPU-rail points only (far layer dark in flight). Full AI (attitude) only within 50 km |
| Mesh pool | `ASOLNpcVisuals` (`NPC_MESH_POOL_SIZE` 256, faction-interleaved slots) | One `UStaticMeshComponent` per Mesh-tier ship (double-precision transform), custom primitive data = thruster floats gated by the main view |
| Other main-view CPU gates | `ViewPlumeGateM`, `NpcBurstGateM`, the glow gate in `PlumeInstance`, `ASOLThrusterRibbons::IsOnScreen` | Plume, puffs, glow and the ribbon flame of a ship are zeroed or not fed when the main view sees it under their pixel edges |
| Dropped targets | `ASOLCombatVisuals::TargetMesh` (one ISM at the identity transform), `COMBAT_TARGET_RADIUS_M` 10 m | Instance positions are float render-space cm |
| Bodies | `ASOLBodyVisuals::BodyMeshes` (one component per body), `ASOLGasGiantVisuals`, `ASOLRingVisuals`, `ASOLStarField` | Components with double transforms; the Sun is emissive, its glare is bloom (`BloomIntensity` 1) |
| Exposure | `ASOLBodyVisuals::PostProcess` (unbound, `AEM_Manual`, bias set by `UpdateExposure`) | Engine eye adaptation unused |
| Scene captures | none | First use in the project |
| Engine | `USceneCaptureComponent2D::FOVAngle` (`ClampMin` 0.001 deg editor meta), `SceneCaptureRendering.cpp` builds the projection in float | Section 4.4 keeps every capture at 1 degree or wider |
| Tech debt | `TECH_DEBT.md`: "#54 view-dependent pixel rules use the main camera only ... fix when #56 adds a second view" | Section 4.7: per-view thresholds from the narrowest view cannot work at 1e7x; the forced target replaces them for the target, the neighbours stay debt (Q9) |

### 4.2 Panel geometry and look (D1, Q2, Q18)

**Size and place (decided square, Q2; moved directly above the radar in part 56g-2b, user decision "D" of
2026-12-05; gap 14 and the whole-pixel side in 56g-2b's review fixes; **2026-12-07: gap returned to 16 under #61 (SDD 61 D9, part
61d)**, so the numbers below are the gap-16 ones).** Side `2 x RADAR_RADIUS_PX x s` = 210 px at
the 720 px reference, s = ClipY / 720 (SDD 8 Amendment 4), drawn as the whole-pixel side `floor(210 s + 0.5)`
(`PanelScreenSidePx`, the same rule and function as the full-quality capture side, `CaptureSidePx(side, 1)`), so the
picture maps 1:1 onto the capture at every height. The panel stands `PANEL_GAP_PX x s` (16; it was 14 from the user's
2026-12-05 decision, taken for at least 2 UI px to the info card at its old position, and went back to 16 on 2026-12-07
under #61 once the info card moved up) above the radar's lane-label avoid box
(`SOLRadar::ScreenLayout`: the scope, its upward stems and the range label, (W - 226 s, H - 266.5 s)-(W - 16 s,
H - 16 s)), right edge on the HUD margin (the radar's right edge). All four edges are on whole device pixels (Slate
snaps each corner of the picture's brush to a pixel separately, so a half-pixel edge would draw the picture a pixel
smaller than the capture and resample it): the right edge rounds left (the anchor in x: it stays on the radar's right
edge), the top, from the unrounded side, rounds down the screen (the anchor in y: away from the cards above, so the
info card's clearance is not touched by the side's rounding), each by under a pixel; the side's rounding goes to the
left and bottom edges:

```
R      = RADAR_RADIUS_PX x s                             (2R = PanelSidePx)
side   = floor(2R + 0.5)                                 (PanelScreenSidePx = CaptureSidePx(2R, 1))
right  = floor(ClipX - HUD_MARGIN_PX x s + 1e-3)
top    = ceil(RadarAvoidBox.Min.Y - PANEL_GAP_PX x s - 2R - 1e-3)      (unrounded: ClipY - 492.5 s)
panel  = (right - side, top) .. (right, top + side)
```

The `1e-3` is `PANEL_SNAP_TOLERANCE_PX` (the radar's float maths). The gap down to the radar's avoid box is therefore
`PANEL_GAP_PX x s` less under 1.5 px or plus under 0.5 px (less under one pixel where the side is whole, as at the
four 16:9 sizes below; a float32 sweep of every height 540..4320 gives -1.475..+0.475 px). Since s = H / 720 the
column is always 720 s tall, so the full-size panel fits at every supported canvas (1280x720 and up; other aspect
ratios use the same rule, which reads only the height) with no shrink and no fallback. The table is the 16:9 rows and
1600x900, a height where 210 s has a .5 fraction (H = 12 mod 24); the zoom HUD smoke checks them:

| Canvas | s | Side (device px) | Panel (device px) |
|---|---|---|---|
| 1280x720 | 1.0 | 210 | (1054, 228)-(1264, 438) |
| 1600x900 | 1.25 | 263 (262.5) | (1317, 285)-(1580, 548) |
| 1920x1080 | 1.5 | 315 | (1581, 342)-(1896, 657) |
| 2560x1440 | 2.0 | 420 | (2108, 455)-(2528, 875) |
| 3840x2160 | 3.0 | 630 | (3162, 683)-(3792, 1313) |

**No overlap (56g-2b, measured).** With the target selected and a dropped target's five-line info card open (the
tallest card: name, type, distance, radius, shield and hull), the smoke measures the panel's clearance to every rect the
HUD drew and requires at least 2 UI px to the info card and no overlap with the rest. The small font is 15 px tall at
s = 1, so the card ends at 227 s against the panel's unrounded top at 229.5 s (2.5 s); at 16 s of gap it was 0.5 s
(1.0 / 1.5 / 1.0 / 2.0 px at the four sizes), so the user lowered the gap to 14. A float32 sweep of every height
540..4320 gives at least 2.50 UI px (at heights where the top is already whole, e.g. 1440). The measured clearances
are in 4.11 "As built (part 56g-2b)". **2026-12-06, #61 (SDD 61 D8, part 61c): #61 moved the info card to 75**
(`SOL::Interact::INFO_CARD_TOP_PX` 120 -> 75, its rect 8 UI px under the TARGET card's, 83-182 s for five lines) once
the flight key-hint line was gone; at gap 14 the five-line info card then cleared the panel by 48 / 72 / 95 / 143 px at
1280 / 1920 / 2560 / 3840 wide, and with the gap back at 16 (#61 part 61d, 2026-12-07: gap returned to 16 under #61,
SDD 61 D9) it clears it by 46 / 69 / 91 / 137 px (`SOLTest.TargetZoomHud.PanelClearance`; the TARGET card's clearance
floor is 152.5 s, the unrounded top 227.5 s less 75 s). The
card rects are layout maths (content plus padding), not measured ink: the
tick strokes, the unscaled 32 px glow pad and the glyphs are not in them, so "2 UI px clear" is between rects, not
between drawn pixels. Lane labels avoid the panel's `AddHudAvoidBox`, but that was not exercised (no lane label was on
screen in the smoke). Not in the rule and seen on screen: the selected target's world bracket and distance label (they
follow the target and can fall on the panel or in the gap above the radar; kept by the user) and the transient radial
menu. The panel is a hologram panel for the HUD's panel backing.

**Overlay look (decided, Q18; frame and strengths per the user decisions D1-D3 of 2026-12-04).** The frame is the
HUD's frameless hologram card (SDD 42 D15: the four corner ticks, glow lines in HUD Primary, and the card's faint
backing), not a cut-corner outline, on the HUD shape layer; the picture under it carries the overlay effect in its
composite material: horizontal scanlines (1 device px dark line every 3 px, 6 % darker), the hologram sweep band (the
SDD 42 idle sweep), an 8 % edge darkening over the outer 6 % of the side, no colour tint (the picture keeps true
colours). Two strengths, as every HUD card: the frame (its tick pad, its draw-in / draw-out and its backing) follows
the hologram **menu** strength (`mCardStrength`, the Menu effects slider), like every other HUD card; the picture's own
effects (scanlines, sweep, edge darkening: `EffectsStrength`) follow the **HUD** effects slider (`mShapeStrength`): at
0 an unmodified picture. On selection the frame draws in over `SOL::HoloMenu::OPEN_S` (0.2 s) and the picture fades in
with it; selecting another target replays the 0.2 s draw-in; on clearing the picture fades out together with the frame
over 0.2 s (the render targets keep the last capture, so no capture is needed for the fade). At menu strength 0 the
cards' anim is instant, so frame and picture then appear and go at once. The frame's backing shows
only as far as the picture is transparent (none behind the opaque picture). Readouts sit on dark bands inside the
picture (4.8). The scanlines and sweep are screen-fixed, so they never move the target.

### 4.3 Zoom math (D3, D3a)

Inputs: the target's bounding radius `r` (m, 4.6) and the centre distance `D` from the eye (m). All in double.

- Fill half-angle (the cone tangent to the sphere): `fill = atan2(r, sqrt((D - r)(D + r)))` for `D > r`.
- Clamp: `half = clamp(fill, minHalf, 45 deg)`, `minHalf = 0.5 x MIN_FOV_DEG` in radians = 8.726646e-8 rad (a smaller
  positive `minFovDeg` argument is floored at `MIN_FOV_DEG`, 56b review).
- Flags returned by the clamp branches (never re-derived by a float compare, so "MAX" is exact): `bAtMax = fill <=
  minHalf`, `bAtReference = fill >= 45 deg` or `D <= r` (the eye inside or at the sphere: 90 degrees, zoom 1).
- Zoom `Z = 1 / tan(half)` (= `sqrt(D^2 - r^2) / r` while unclamped), panel FOV `2 half`.
- Target fraction `tan(fill) / tan(half)`: 1 while filling, under 1 beyond the clamp (the target's apparent diameter
  over the panel side); the target's diameter in panel px = fraction x side. It is always finite: at most
  `MAX_TARGET_FRACTION` (1e6, the target covers the panel), and exactly that with the eye inside or at the sphere (56b
  review: it was `TNumericLimits<double>::Max()`, which overflows when multiplied by the side).

| D (NPC hull, r 17.2335 m) | Zoom | Panel FOV | Readouts |
|---|---|---|---|
| 30 m | 1.425 | 70.12 deg | "1.4x", "70.1 deg" |
| 1,000 m | 58.02 | 1.975 deg | "58x", "1.97 deg" |
| 1,723.4 m | 100.0 | 1.1459 deg | "100x", "1.15 deg" |
| 17.23 km | 1,000 | 0.1146 deg | "1000x", "6.88 arcmin" |
| 172 km | 9,980.6 | 0.01148 deg | "9981x", "41.3 arcsec" |
| 103,400 km (the old 6e6x) | 5,999,942 | 1.910e-5 deg | "6.00Mx", "0.0688 arcsec" |
| 197,481 km (fill at the minimum FOV) | 11,459,156 | 1e-5 deg | "MAX", "0.0360 arcsec" |
| 400,000 km | 11,459,156 (clamped) | 1e-5 deg | "MAX"; target 0.494 of the panel |

Under 1 panel px (a 315 px panel: beyond about 62 million km for the hull) the target is the true sub-pixel view: Q10
proposes "nothing" (the near pass is skipped) with a "< 1 PX" tag. Light time is not proposed as a readout (no delay is
simulated, D3).

### 4.4 Precision: the critical question (D6 (d))

**The float limit.** UE5 keeps primitive and view origins in double (LWC), but the vertex factory subtracts the view
origin and casts the camera-relative ("translated world") position to float, and the view rotation and projection run
in float. A float carries 24 significant bits, so a camera-relative position of magnitude `L` is quantised to steps of
`2^-24 .. 2^-23 x L`. Seen from the camera that is an **angle** of about 6e-8 to 1.19e-7 rad, **whatever the distance**.
Check against the measurement: 172 km is 1.72e7 cm, between 2^24 and 2^25 cm, so the step is 2 cm (as measured); 2 cm
at 172 km is 1.16e-7 rad, and at 10,000x a 315 px panel pixel is 6.36e-7 rad: 0.18 px of noise, the measured 0.2 px.

**Consequence.** Any camera whose field is narrower than a few hundred float steps cannot be stable. At the minimum
FOV a 315 px panel pixel is 1.745e-7 / 315 = 5.5e-10 rad, so one float step is 110-215 px and the **whole panel is
about 1.5 float steps wide**. At the old 6,000,000x it was 56-112 px. The fix cannot come from where the camera points
or how the target is scaled; only the ratio "camera distance over target size" (which sets the camera's field) can
shrink the angular noise relative to the picture.

**Alternatives.**

| | Approach | Verdict |
|---|---|---|
| A | Camera at the player, panel FOV down to 0.00001 deg (the experiments' setup) | Rejected: 110-215 px noise at the minimum FOV (above). Also needs `FOVAngle` below its 0.001 deg editor clamp |
| B | Double-precision camera-relative offset (camera at the player, exact math) | Rejected: the view transform after the LWC subtraction is float in every UE vertex factory and material; a double path needs engine changes to every primitive type drawn (planets, stars, Niagara, ISMs), not only the target |
| C | Re-origin the capture world, or move and scale the target toward a camera at the player (homothety about the eye) | Rejected: angles are preserved, so the float angular step is the same 1.2e-7 rad; the field is still 0.00001 deg |
| D | One camera near the target (stand-off on the line of sight) for the whole scene | Target exact, but everything else wrong: stars cover a field up to 100,000 times too wide, bodies behind are mis-scaled by `s / D` and placed for the observer's log depth, occluders between the player and the camera are behind the camera and vanish |
| **E (recommended)** | **Two passes.** An **eye pass** at the player (honest occlusion, glare, background) never narrower than 1 degree, and above 115x a **near pass** on the line of sight at a stand-off with a 1 degree field that draws only the target, composited with an exact double-precision occluder mask | Target noise about 0.002 px at every zoom; background honest to the eye pass's 1 degree resolution, magnified (soft above 115x, flicker free) |

**E in numbers.** `NEAR_PASS_FOV_DEG` = 1.0 (decided, Q20), half 0.5 deg; split zoom `Z_split = 1 / tan(0.5 deg)` =
114.59. The near pass's float noise in panel px is `2^-23 x (s / d) x N` with `s / d` = stand-off over the panel width at
the target's depth = `1 / (2 tan(0.5 deg))` = 57.3 and `N` the panel side: 0.0021 px at 315 px, 0.0057 px at 840 px.
The 0.1 px criterion allows `s / d` up to `0.1 x 2^23 / N` = 2,663 at 315 px and 999 at 840 px, so 1 degree has a margin
of 46x and 17x. The stand-off for a filled hull is `r / tan(0.5 deg)` = 1,974.8 m (the user's "about 1.7 km" example
corresponds to a 1.146 degree near field). No capture is ever set narrower than 1 degree, so the engine's 0.001 degree
`FOVAngle` clamp and float projection never matter.

**Validation (part 56c, go / no-go).** A smoke rig (`-SOLSmokeTargetZoomPrecision`) independent of targeting places a
dedicated pool-style hull mesh (the cone hull, fixed attitude, double transform) at scripted universe positions moving
at 10 km/s against the player, the player crossing at least one 10 km render-origin rebase per case, and runs the
two-pass capture at 1920x1080 Epic (panel 315 px) and at HudScale 2 on 2560x1440 (840 px is the 4K-HudScale-2 bound,
measured as an 840 px capture; *since 56g-2a there is no HudScale: 840 px is only a stress bound, larger than the 4K
panel of 630 px, while a 4320 px high view gives 1260 px, past this gate, see TECH_DEBT*). Cases: zoom 1x (D = r sqrt 2 plus 1 %), 100x, 200x, 500x, 1,000x, 10,000x (172 km),
the old 6,000,000x (103,400 km), the minimum FOV (197,481 km) and beyond it (400,000 km, target half the panel). Per
case 120 consecutive captures, read back from the render target: silhouette centroid (intensity weighted) and the four
extreme edge crossings (sub-pixel, interpolated at 50 % coverage). Each frame is judged against a **double-precision
prediction** of the same quantities (the hull's bounds centre and silhouette extremes projected on the CPU through the
frame's camera), because honest motion changes the picture: a fixed-attitude hull crossing the line of sight at 10 km/s
turns its aspect by about 0.15 px per frame at 172 km and over 1 px at 17 km. Two motion sets: **radial** (target and
player moving along the line of sight only, plus the rebase: the true picture is constant) and **tangential** (10 km/s
across the line of sight). **Pass:** in the radial set every frame-to-frame centroid and edge change at most 0.1 px; in
both sets every frame's residual against the prediction at most 0.1 px frame to frame and the centroid within 0.5 px of
the predicted bounds centre (the panel centre in the radial set; the cone hull's own centroid offset from its bounds
centre computed and removed); the filled silhouette within 1 px of the predicted extent. A rotating case (0.5 rad/s) is
judged the same way against the prediction. Background: a planet limb behind the target at 1,000x and the minimum FOV,
held fixed relative to the line of sight, varies by at most 2 % of the limb contrast at a fixed panel pixel frame to
frame (a moving limb is judged against its predicted position instead); an occluding moon cuts the target at the
analytic limb within 0.5 px. **If any case fails, STOP: report the measurements to
the user, build nothing further.** Before the rig, the part re-reads the engine's LWC vertex path to confirm the float
cast assumption (and reports if the engine differs).

**Results (part 56c, 2026-12-02): GO.** `-SOLSmokeTargetZoomPrecision` at 1920x1080, 66 cases (33 at a 315 px capture,
33 at 840 px), 120 recorded frames each, 644 s: **66 of 66 passed, 64 PASS and 2 ACCEPTED-LIMIT** (the 1000x limb case
at both sizes, below). Worst value per set and size (px are panel px; the limb step is in eye px):

| Set | Side | Cases | Verdict | Rebases | Centroid step | Edge step | Residual step | Centroid offset | Extent error | Limb flicker | Cut / disc | Camera angle (rad) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| static 10,000x | 315 | 1 | PASS | 0 | 0.0007 | 0.0014 | 0.0014 | 0.113 | 0.157 | - | - | 3.0e-08 |
| radial | 315 | 9 | PASS | 3-4 | 0.0015 | 0.0014 | 0.0015 | 0.114 | 0.159 | - | - | 4.2e-08 |
| tangential | 315 | 9 | PASS | 3-4 | (2.40) | (5.12) | 0.0346 | 0.117 | 0.167 | - | - | 1.69e-06 |
| rotating | 315 | 9 | PASS | 3-4 | (0.48) | (2.38) | 0.0182 | 0.135 | 0.241 | - | - | 4.2e-08 |
| limb (1000x, MAX) | 315 | 2 | ACCEPTED-LIMIT (1000x), PASS (MAX) | 3-4 | - | - | - | - | - | 0.0586 / 0 | - | 0 |
| occluder eye 100x | 315 | 1 | PASS | 3 | - | - | - | - | - | - | 0.167 / 4.0e-09 | 4.2e-08 |
| occluder split (1000x, MAX) | 315 | 2 | PASS | 3 | - | - | - | - | - | - | 0.086 / 1.3e-07 | 0 |
| static 10,000x | 840 | 1 | PASS | 0 | 0.0003 | 0.0017 | 0.0017 | 0.297 | 0.410 | - | - | 0 |
| radial | 840 | 9 | PASS | 14-15 | 0.0008 | 0.0020 | 0.0020 | 0.300 | 0.411 | - | - | 0 |
| tangential | 840 | 9 | PASS | 14-15 | (6.42) | (13.64) | 0.0865 | 0.302 | 0.423 | - | - | 1.69e-06 |
| rotating | 840 | 9 | PASS | 14-16 | (1.26) | (4.43) | 0.0258 | 0.318 | 0.395 | - | - | 3.0e-08 |
| limb (1000x, MAX) | 840 | 2 | ACCEPTED-LIMIT (1000x), PASS (MAX) | 13-15 | - | - | - | - | - | 0.0618 / 0 | - | 3.0e-08 |
| occluder eye 100x | 840 | 1 | PASS | 11 | - | - | - | - | - | - | 0.181 / 1.3e-08 | 4.2e-08 |
| occluder split (1000x, MAX) | 840 | 2 | PASS | 13-14 | - | - | - | - | - | - | 0.075 / 4.3e-07 | 4.2e-08 |

Limits: radial raw steps 0.1 px; residual step 0.1 px; centroid offset 0.5 px; extent error 1 px; limb flicker 0.02 of
the contrast (0.07 for the accepted case); cut and disc 0.5 px. The motion sets run 1x, 100x, 200x, 500x, 1,000x,
10,000x, 6Mx, MAX (197,484 km) and 400,000 km. Bracketed raw steps of the tangential and rotating sets are honest
motion of the picture, judged by the residual against the double-precision CPU raster, not by the raw 0.1 px rule. The
centroid offset and extent error are a near-constant bias of the instrument (the supersampled box filter against the
exact polygon), the same in the static case, well inside 0.5 px and 1 px.

**Accepted limit: limb flicker at 1,000x (user decision, 2026-12-02; `Docs/TECH_DEBT.md`).** The limb case at 1,000x
(planet behind the target, eye pass unsplit) flickers 0.059 at 315 px and 0.062 at 840 px against 0.02. Root cause: an
engine float32 limit, not a zoom error. The relative geometry is exact in double, but the camera and the planet are
placed in render space in float32 (about 0.1 cm at about 58 km, varying with the camera's offset from the render origin
between rebases), which moves the limb by about 1e-3 supersample px (limb step at most 0.003 eye px) and flips a few
binary samples of the sphere channel, which has no AA. One flipped sample is 1/16 of a coverage px, 0.0625 before the
panel's bilinear magnification. Which samples flip depends on the rebase timing, so either size can pass or flicker from
run to run (the previous full run had 315 at 0.058, a FAIL before the waiver covered it, and 840 at 0.059). The smoke
waives exactly this case, at both sizes, up to one sample's worth (`PRECISION_ACCEPTED_LIMB_LABEL`,
`PRECISION_ACCEPTED_FLICKER_LIMIT` 0.07) and reports it as ACCEPTED-LIMIT; no other case or limit is relaxed. The limb at
the minimum FOV passes (flicker 0). Fix idea: AA or more supersampling on the sphere channel, then remove the waiver.

**Finding: the scene component drops rotation changes under 1e-4 degrees (minimum-FOV margin).**
`USceneComponent::InternalSetWorldLocationAndRotation` compares the new relative rotator with `FRotator::Equals` at its
default tolerance, 1e-4 degrees (1.745e-6 rad) per component, and keeps the old rotation when the change is smaller (the
location still updates). The capture's rotation then lags the requested one until the change builds past the tolerance.
It shows wherever the line of sight turns less than 1e-4 degrees per frame: in the tangential set at 10 km/s, beyond
about 95,500 km (6Mx, MAX, 400,000 km, about 8.4e-7 rad per frame at the minimum FOV). The measured lag (camera angle)
is at most 1.69e-6 rad there, about 5e-8 rad (float noise) everywhere else. In near-pass px (1 degree field) that is
0.03 px at 315 and 0.08 px at 840, and it is the largest residual step of the run: **0.0865 px at 840 px against the 0.1
limit (a 14 % margin)**, 0.035 px at 315. The eye pass lags the same angle, 0.03 / 0.08 eye px, magnified with the
background above 115x. The rig places its captures directly with `SetWorldLocationAndRotation` and measures the lag; it
has no detour. **For 56e:** the capture actor must make every rotation change apply, for example a detour through a
rotation at least 1e-4 degrees away before the requested one, or a placement that bypasses the rotator comparison,
and the 56k live jitter test must check the lag (camera angle at most float noise).

### 4.5 Two-pass capture (recommended E)

#### 4.5.1 Actor and timing

`ASOLTargetZoomCapture` (new, `TargetZoom/`): two `USceneCaptureComponent2D` (eye, near), absolute world transforms
(never attached to the target, D6 (c)), `bCaptureEveryFrame` false, rendered with `CaptureSceneDeferred()` on capture
frames (4.9). It ticks in `TG_PostUpdateWork` (after the universe, NPC and camera updates, like `ASOLThrusterRibbons`) so
it uses this frame's render origin, target placement and camera. Two transient `UTextureRenderTarget2D` (FP16 RGBA)
created when the panel first shows and re-created only when the panel's capture size changes.

#### 4.5.2 Geometry per frame

- **Eye:** the player ship's render location (the observer, so log-placed bodies are right), not the chase camera (Q6).
  The player's own ship (hull, thruster mesh, plume, space dust) is hidden from both passes.
- **Line of sight:** from the eye to the target's render-space bounds centre (double). The orientation: forward = line
  of sight, up = the main camera's up made orthogonal (fallback the camera's right when parallel), so the picture is
  oriented like the screen (Q17).
- **Zoom:** 4.3 from the true `r` and true `D` (universe metres). Bodies are placed with their radius scaled by the same
  factor as their distance, so the angles in render space equal the true ones.
- **Pass plan:** split when `half < 0.5 deg` (zoom above 114.59).
  - Not split: one eye pass, FOV `2 half`, everything honest in one render.
  - Split: eye pass FOV 1 degree, shown magnified by `m = tan(0.5 deg) / tan(half)` about the centre (`m` up to
    100,002.5); near pass at `s = D_render x tan(half) / tan(0.5 deg)` from the target along the line of sight (1,974.8 m
    for a filled hull, growing beyond the clamp), FOV 1 degree, near clip `max(s - 1.5 max(r_render, drawn_render), 0.1 m)` (drawn: the drawn-extent radius of 4.6, 56d). At the switch
    (`half` = 0.5 deg) `s = D` and `m = 1`: the two layouts coincide.

#### 4.5.3 What each pass draws

| Content | Eye pass | Near pass (split only) |
|---|---|---|
| Target's dedicated primitives (NPC pool mesh, body mesh, gas giant shells, the body's rings, the dropped target proxy) | Drawn when not split; hidden when split | ShowOnly list = these |
| Other bodies, Sun, other ships (main-view tiers), dropped targets, bolts, effects | Drawn (while split on a drop too: never hidden, D10; magnified with the eye pass) | Not drawn |
| Star field | Drawn while `m <= STAR_MAX_MAGNIFICATION` (2.0); hidden above (a star sprite magnified past twice its size is no longer a star image) | Not drawn |
| Overlays: orbit lines, lane tunnels, lane lines, hologram proxies, space dust | Hidden (not seen by a camera, Q7) | Hidden |
| Player's own ship and plume | Hidden (Q6) | Hidden |

#### 4.5.4 Composite and occluders

The panel material (`M_SOLTargetZoomPanel`, built by an asset script, path in `SOLConstants.h`) samples the eye pass at
`uv' = 0.5 + (uv - 0.5) / m`, overlays the near pass by its coverage (alpha), and cuts the near pass by up to
`MAX_OCCLUDERS` (4) occluder discs, then applies the overlay effect. An occluder is a body (sphere) between the eye and
the target, computed on the CPU in double (contract `OccluderDisc`): with `P` the distance to its centre, `R` its radius
and `D` the target distance, nothing when the body is behind the eye or `D <= P - R` (the target is in front of all of
it); otherwise the occluding cone has the half angle `alpha = atan2(R, sqrt((P - R)(P + R)))` when `D >= sqrt((P - R)(P +
R))` (the whole disc is nearer than the target), else `beta` with `sin^2(beta / 2) = (R - P + D)(R + P - D) / (4 D P)`
(only the inner part of the disc is nearer). The panel is a perspective image (panel px = `f x tan`, `f` the panel focal
length in px = half the side over `tan(half)`, the contract's `pxPerRad`), so a cone whose axis is `gamma` off the line
of sight projects to a conic, not a circle. **The disc is the conic's osculating circle at its point nearest the panel
centre (56b review fix M2):** that point lies on the line toward the body at `tan(gamma - cone)` and the conic's radius
of curvature there is `tan(cone)` for every `gamma` (derived from the cone's implicit equation in the image plane), so the
panel gets a unit direction `n` (panel px axes, x right, y down), the signed edge distance `d0 = f tan(gamma - cone)`
(negative when the panel centre is inside), the radius `rho = f tan(cone)` and the circle centre distance `d0 + rho` (not
the body centre's projection). Against the exact angular cone test the edge error is about 1e-5 px on an 840 px panel at
the widest masked field (half 0.5 deg) for `gamma` 70-87 deg; the previous angle-space circle (`gamma f`, `cone f`) missed
by 0.31 / 0.42 px at 315 px and 0.84 / 1.11 px at 840 px there (numerical check with a throwaway script, 56b review). The
shader evaluates `|p - c| - rho` in a cancellation-free form (`d0 - p.n + p_t^2 / (|p - c| + (d0 + rho - p.n))` when
the centre is far). Bodies only: rings and atmospheres are not in the mask (Q8). Not split: no mask (the eye pass shows
occlusion itself).

#### 4.5.5 Post and anti-aliasing

Both passes: capture source final colour (tonemapped) with the world's post-process (manual exposure and bias from
`UpdateExposure`, bloom on for honest Sun glare, D3), and these show flags off: motion blur, temporal AA and TSR (their
sub-pixel jitter alone would break the 0.1 px rule; FXAA or no AA instead), depth of field, ambient occlusion, screen
space reflections, Lumen GI and reflections, volumetric fog, film grain, vignette, eye adaptation. The near pass needs
the target's coverage: the implementer picks the engine mechanism from engine source (scene colour with alpha and an
HDR-to-display step in the composite, or `SCCM_Composite`), reports it, and keeps bloom and tonemapping consistent
with the eye pass. Above 115x the Sun's glare is in the eye pass only: it does not spill over the target's silhouette
(Q8).

#### 4.5.6 As built (56e, first hand-back) and engine findings

**Coverage mechanism: alpha (engine source, UE 5.8).** `SceneCapturePixelShader.usf` writes, for `SCS_SceneColorHDR`,
`float4(SceneColor.rgb, saturate(SceneColor.a))` with the alpha kept inverted (1 = nothing drawn) and the colour
premultiplied; `SceneCaptureRendering.cpp` blends `SCCM_Composite` with `(One, SourceAlpha)` into the capture's own
target only, and only for that source. `SCCM_Composite` is not usable: the eye pass is magnified by `m` in the panel and
only the near layer is cut by the occluder discs, so the layers cannot share one target 1:1. Final-colour alpha would
need `r.PostProcessing.PropagateAlpha` (a project-wide renderer change, not made). So:
- **Eye pass `SCS_FinalColorHDR`**: `PostProcessDeviceEncodingOnly.cpp` maps it to `HDR_LinearNoToneCurve`: exposure,
  bloom and grading in linear light, no tone curve.
- **Near pass `SCS_SceneColorHDR`**: colour premultiplied, alpha = transmittance. The expectation below (from engine
  source) was **disproven by the read-back** that follows it. Both captures keep a view state
  (`bAlwaysPersistRenderingState`), so `FViewInfo::UpdatePreExposure` sets `PreExposure` to the manual exposure the
  tonemapper applies ("must match FinalLinearColor in PostProcessTonemap.usf"); without a view state it stays 1, and
  it also stays 1 with the `EyeAdaptation` show flag off (`EyeAdaptation::IsPreExposureRelevant` requires the flag).
  So, unlike 4.5.5's list, **the eye adaptation show flag stays on** in both passes: with the world's manual method no
  histogram runs (the tonemapper then uses `GetEyeAdaptationFixedExposure`, which includes the bias). The capture
  copy (`CalcFullSceneColor`) does not divide by the pre-exposure, so the near layer was expected to arrive exposed
  like the eye pass. **Read back (56e smoke): it does not.** A grey flat emissive of 1 reads 1.0 in the near pass under
  a world exposure of 0.354 (a bias of -1.5 EV), while the eye pass reads 0.358; at the default bias 0 both read 1.0
  (so a test at bias 0 cannot tell). The near scene colour arrives unexposed in UE 5.8 even with the view state and
  the eye adaptation flag on. **Correction: `NearExposureScale` is driven on every capture** by
  `ASOLTargetZoomCapture::WorldExposureBias` (`2^` of it): the engine's default bias
  (`r.DefaultFeature.AutoExposure.Bias`, 1 in UE 5.8, the base of every view's `FPostProcessSettings`, `Scene.cpp`)
  lerped through the world's unbound post-process volumes in ascending priority by their blend weights
  (`SOLTargetZoomCapture::ManualExposureBias`, tested; the world's method is manual without the physical camera, so
  the exposure is `2^bias`); a constant would be wrong because the body visuals move the bias every frame. **Review
  fix: the eye pass gets that bias by construction**: `ApplyPassExposure` writes it, with the manual method and the
  physical camera off, into the eye capture's own `PostProcessSettings` (weight 1) before every capture, and the
  capture's settings blend after the world's volumes (`SceneCaptureRendering.cpp`: `StartFinalPostprocessSettings`,
  `OverridePostProcessSettings`, `EndFinalPostprocessSettings`), so eye pass and near multiplier use one number. After the scale, near / eye = 0.997 (bias 0) and 0.988
  (bias -1.5; the eye pass reads about 1 % high at that level, unexplained), the first capture equal to the steady
  state (no pre-exposure lag). **Why (verified in engine source, review fix):** a scene colour capture
  sets `EngineShowFlags.PostProcessing = 0` (`SceneCaptureRendering.cpp`, the `CaptureSceneColor` flag) and builds
  its family with `SetResolveScene(false)`, so `EyeAdaptation::IsPreExposureRelevant`
  (`PostProcessEyeAdaptation.cpp`: it needs the eye adaptation flag, post-processing and `bResolveScene`) is false and
  the near view's `PreExposure` stays 1 whatever its view state or flags. The eye adaptation flag only matters to the
  eye pass (manual method: no histogram, the fixed exposure with the bias); the view states stay for the eye pass's
  stable exposure history. The world's unbound volume reaches captures (`FSceneView::StartFinalPostprocessSettings`
  adds the world's volumes): the eye pass matches `emissive x 2^bias` within 1.2 %.
- **Near alpha polarity (read back):** covered 0, empty 1 (the transmittance), as the composite assumes.
- **Captures are ungraded (review fix, user decision 2026-12-03: "the user loses all vision when over the G limit",
  the panel included).** The pawn's G vision volume (unbound, priority 10, saturation 0, tint 0.02, vignette 3,
  blended in by the G meter) reached only the eye pass. Both captures now hold `ColorSaturation` 1 and
  `SceneColorTint` white in their own settings (weight 1), plus grain and lens flare intensities 0 (both show flags
  are fixed on in Shipping; the `LensFlares` flag is also off), and the panel applies the grade once to the composite
  (below), so the near and eye layers lose vision identically. The smoke asserts that no other unbound volume
  overrides saturation or tint (so the neutralising strips nothing else) and that none overrides the film curve,
  blue correction, tone curve amount or tonemapping method (the panel's curve copies the engine defaults).
- **Composite (`M_SOLTargetZoomPanel`, `Tools/UI/create_target_zoom_panel_material.py`, 56e second hand-back):** UI
  domain, translucent (`Opacity` for the HUD's fade-in), one Custom node: eye sampled at `0.5 + (uv - 0.5) / m`,
  `near.rgb x NearExposureScale + eye.rgb x near.a` (the engine's premultiplied blend, right for translucent shells,
  ring annulus and glows), the occluder discs zeroing the near layer and setting the transmittance to 1 inside
  (`OccluderSignedDistancePx`'s form, anti-aliased as `saturate(d + 0.5)`), then one display curve for both layers:
  a port of the engine's Filmic `FilmToneMap` at the default film settings (slope 0.88, toe 0.55, shoulder 0.26, black
  clip 0, white clip 0.04, blue correction 0.6; `ACESCommon.ush` included for the matrices and helpers) and the sRGB
  encoding; the gamut expansion and grading are already in the eye pass, the near layer has neither (only saturated
  colours differ). Then the overlay effect in display space, scaled by `EffectsStrength` (0 = unmodified): a dark row
  every `PANEL_SCANLINE_PERIOD_PX` device rows (6 %), the idle sweep band (`HoloMenu::IDLE_SWEEP_*`, half width 2 % of
  the side), 8 % edge darkening over the outer 6 %. Read back: 0.18 grey -> 0.4612 display (sRGB of 0.18), the
  occluder cut matches the C++ signed distance on every pixel of a 315 px panel (two discs, margin 0.02 px), scanline
  ratio 0.9397, edge ratio 0.9201. The render targets clamp (`TA_Clamp`; wrap would blend the opposite edge in).
- **G vision on the composite:** `FSOLZoomVisionGrade` (`SOLTargetZoomCapture::VisionGrade(weight)`, tested: each
  override lerped from its neutral value by the pawn's `GetGVisionWeight`, as the engine blends a volume) pushed to
  `VisionSaturation`, `VisionTint`, `VisionVignette` on every shown frame where it changed (the G load moves faster
  than the 15 Hz preset). In the material, in the engine's order: tint and a cos^4 vignette (`ComputeVignetteMask`,
  square panel, so the circle space is `2 uv - 1`) on the linear composite (`PostProcessTonemap.usf`), saturation in
  AP1 before the blue correction and the film curve (`PostProcessCombineLUTs.usf` `ColorCorrect`). Weight 0 is the
  identity. Two details differ from the main view, accepted and in TECH_DEBT: the vignette is in panel space (the main
  view's mask at the panel's screen position is darker), and the eye pass's bloom is tinted with the scene (the main
  view adds bloom after the tint). The panel shows no clear-view vignette (the eye pass turns it off, the panel's edge
  darkening is its own), so only the G vision part of the vignette applies; at full G both are 3.
- **Output mode (review fix):** the old `#if SOURCE_IN_LINEAR_SPACE` branch could never compile on Slate
  (`SlateShaderCommon.ush` defines it only after the material code, SDD 46 4.7). Now a scalar `OutputLinear`: 1 (the
  default) returns the exact sRGB decode of the display value, for a Slate brush (Slate's `GammaCorrect` applies
  `LinearToSrgb` after the material); 0 returns the display value, for a Canvas tile or `DrawMaterialToRenderTarget`
  (the smoke). 56g draws the picture as a Slate brush in the HUD's shape layer, as every HUD material draw does
  (plan 56g step 1); on-screen parity of that path is verified there.
- **Default texture:** the texture parameters default to `T_SOLTargetZoomPanelDefault` (1x1 linear black, alpha 1:
  an empty near layer), built by the same script; 56g draws the picture only while there is a target and a capture
  exists for it. The `Time` input wraps at the sweep period.
- Not in the near layer: bloom (no post; above 115x the Sun's glare stays in the eye pass, Q8) and AA (its silhouette
  is not anti-aliased, as in the 56c rig). The Sun seen from 1 AU (0.27 degree half angle) is already split, so its
  own disc gets no bloom in the near layer.

**Rotation tolerance (4.4 finding).** `USceneComponent::InternalSetWorldLocationAndRotation` drops a change under
`FRotator::Equals`' 1e-4 degrees and rebuilds the quaternion from the rotator (`FRotationConversionCache`, exact compare,
pitch singularity at the poles). `SOLTargetZoomCapture::PlaceExact` calls the normal setter, then
`SetComponentToWorld` with the exact quaternion and location; the capture reads `GetComponentToWorld()`
(`SceneCaptureRendering.cpp`), and nothing re-derives it before the deferred capture renders (the captures have no
children and the actor never moves). Tests: a 1e-6 degree step, a 1e-5 cm step and a line of sight 0.05 degrees from +Z
all apply at double rounding; the state reports the applied angle (`AppliedAngleRad`) for the smoke and 56k.
**Measurement finding:** `FQuat::AngularDistance` (acos of `2 dot^2 - 1`) has a floor of about 2e-8 rad for identical
rotations, so the 56c table's 3.0e-8 / 4.2e-8 "camera angle" values are that floor, not float noise of the transform
(the 1.69e-6 rad lag is real). The angle is now measured with `SOLTargetZoomCapture::RotationAngleRad`
(`2 atan2(|v|, |w|)` of the difference, exact to double rounding); 56k's jitter check should use it.

**Other as-built decisions.**
- **Gating:** a capture runs only while `RequestPanel` was called this frame or the last (the HUD each frame it draws
  the panel, from 56g; the smoke now), `sol.TargetZoom` is 1 and the target resolves; otherwise the proxy hides and the
  state clears. So the panel stops on its own when the HUD stops drawing it (menus, map, warp).
- **Spaces:** zoom and occluders from universe doubles (true radius, true distance; body positions ecliptic, converted
  to Unreal axes before `OccluderDisc`); the pass plan, stand-off and near clip in render metres (`RenderRadiusM`,
  `RenderDrawnExtentM`, D from the render centres), since the placement keeps angles.
- **Executed after the review fixes (2026-12-03): 67 of 67 checks.** New: the volume assertions; linear output =
  sRGB decode of the display output (max error 1.8e-4); at full G vision the near and eye layers graded alike (layer
  difference 0, channel spread 2e-6), centre 0.0029 against 0.380 clear and equal to the tinted grey drawn clear
  (0.00287), corners black (vignette); the Mars panel at full G vision grey (spread 8e-6) and dimmed (0.0011 against
  0.478); the parity run at full G vision unchanged (eye pass = emissive x scale, the captures ungraded). The drops
  comparison (dump runs) placed five drops round the selected one at 1.72, 3.44, 22.9 and 172 km (m 1.5, 3, 20, 150):
  never hiding shows them magnified as blocky blurs from m 3 up (a smeared wash at 150), and a drop in front of the
  target appears behind it (the near layer is drawn over the whole eye pass).
- **Executed (56e smoke `-SOLSmokeTargetZoom`, first run 56 of 56 checks):** no capture and no render target with a request but
  no target, or a target but no request; Mars (2,000,000 km, 590x, split, one occluder disc), the Sun (from 1.6 AU,
  347x, split, m 3.03), Earth (40,000 km, 6.2x, unsplit; stars in a wide eye capture with the actor's lists), a drop at
  172 km with the line of sight 0.05 degrees from render +Z and -Z (17,200x, m 150): near coverage 0.99 of the
  predicted disc, centred within 0.08 px, no NaN or inf, every target visible; `AppliedAngleRad` at most 7.9e-17 rad;
  capture sides 158 / 236 / 315 / 315 / 315 px and rates within 15 / 20 / 30 Hz / every frame for the five presets.
  `AppliedAngleRad` is measured at the start of the next tick (what the deferred render used). The eye pass hides 4
  primitives and 2 overlay actors in `SOL_Test` (the list capacity is reserved from that count on the first capture).
- **Near pass drawn** only when split, the target has a visual and it covers at least 1 panel px (Q10, the requested
  panel side, not the capture side); occluders only
  then (the unsplit eye pass shows occlusion itself), discs reaching the panel (edge under the half diagonal) first,
  then the nearest `MAX_OCCLUDERS`; `NumReaching` above `Num` reports the hard limit binding.
- **Near cloud layer of a gas giant:** not a primitive, so not in the show-only list; the near pass turns the
  Atmosphere, Cloud and Fog show flags off (full-screen passes would write its alpha). It appears through the eye pass
  only; it matters close to a giant, where the zoom is low and the plan unsplit.
- **Dropped target:** the proxy (a one-instance `UInstancedStaticMeshComponent` at the identity, so the instance's custom
  data reaches `M_SOLTarget`; capture-only, hidden unless a live drop is selected) is always hidden from the eye pass,
  which draws the drop's own instance when unsplit. While split on a drop, the drops' instanced mesh (every drop, the
  target's own float-placed instance included) may be hidden from the eye pass, per `ESOLZoomDropsRule`
  (`SOLTargetZoomCapture::HidesDropsInEyePass`, tested): magnified, the target's own instance shows as a blurred blob
  around the sharp proxy, but hiding the mesh also removes the other drops in the panel's field. **Decided (user,
  2026-12-03, D10): never hide** (`ESOLZoomDropsRule::NeverHide`, the shipped default; the other rules stay for the
  smoke: always hide while split, hide only above `STAR_MAX_MAGNIFICATION`). **Known limits of never hiding:** the
  other drops in the panel's field, and the target's own float-placed instance behind its sharp proxy, are the eye
  pass magnified by `m` (blocky from about m 3, a smeared wash near m 150, the target's instance a soft fringe at its
  edge); a drop in front of the target is drawn behind it (the near layer is composited over the whole eye pass and
  the occluder mask covers bodies only). Fix: sharp, depth-ordered near-pass companions, issue #59 (TECH_DEBT). A
  smoke-only override (`SetDropsRuleOverride`, not in Shipping) switches the rule for the comparison, which
  `-SOLSmokeTargetZoom -SOLZoomPanelDump=` renders (a cluster of five drops around the selected one, one in front of
  it, at magnifications about 1.5, 3, 20 and 150; the last at 172 km).
- **Eye pass hidden:** the player pawn (hull, thrusters, plume, dust), `ASOLOrbitLineVisuals`, `ASOLHologramVisuals`,
  the NPC lane lines and tunnels; the star field above `STAR_MAX_MAGNIFICATION`; the target's primitives while split.
  The player's ribbon flame (shared `ASOLThrusterRibbons`) cannot be hidden alone and stays in the eye pass.
- **Render targets** are created on the first capture and resized only when the capture side changes; the side is
  `CaptureSidePx(requested side, CaptureScale(preset))`, the rate `CaptureRateHz(preset)` in real time (the rest of
  quality scaling is 56i).

### 4.6 Target kinds, bounds and visual (D7)

`ISOLTargetable` gains `virtual FSOLObjectRef GetTargetObjectRef() const` (default none); the dropped target returns
`{DroppedTarget, slot}`, #40's ship targetable will return `{Ship, NpcIndex}`. A resolver (`SOLTargetZoomTargets`)
turns the selected candidate into `FSOLZoomTarget`: kind, name, type name, universe position and velocity, true bounding
radius, render centre and radius, the dedicated primitive list, `bHasVisual`.

| Kind | Bounding radius | Render placement | Primitives (near pass, hidden from the split eye pass) |
|---|---|---|---|
| Star, planet, moon, dwarf planet (body index) | The registry radius (`FSOLTargetInfo::RadiusM`; rings and atmosphere overflow, Q12) | `ComputeBodyRenderPlacement` (log depth beyond 1e6 km, angular size kept) | `BodyMeshes[i]`, the body's gas giant shells and near cloud layer, its ring component (accessors added) |
| NPC ship (`{Ship, NpcIndex}`, after #40 or by the smoke hook) | Half the box diagonal of the **plain** hull's mesh bounds times its true scale (`HullBounds`: 17.2337 m cone, 16.9865 m box, whatever `sol.NpcPlumes` draws; user decision after the 56f review), centred at the plain hull's bounds centre | The forced pool mesh's transform (4.7), pulled in like a body beyond 1,000,000 km | The pool `UStaticMeshComponent` of its reserved slot |
| Dropped target (`{DroppedTarget, slot}`) | The mesh bounds of its instance: centre from `HullBounds`, radius the smaller of the box half diagonal and the bounds' sphere radius times the largest scale magnitude (user decision after the 56d review, so the round target fills the panel: a 10 m target frames 10 m); without the mesh, the shared sphere at its hit radius (the same size), else `COMBAT_TARGET_RADIUS_M` | `ComputePointRenderLocationCm` | A dedicated proxy `UStaticMeshComponent` (same mesh, material and custom data, double transform, visible in scene captures only), because ISM instance positions are float render-space cm (10 m steps at 1e8 m) |
| Registered targetable without a kind (smoke targets, future kinds) | `FSOLTargetInfo::RadiusM` if positive, else none (zoom 1) | `ComputePointRenderLocationCm` | None: `bHasVisual` false |
| Asteroid | Not targetable yet | - | - |

**Drawn extent for the near clip (decided design note, 56b review M1, built in 56d / 56e).** Framing stays at the
bounding radius above (the registry radius for bodies, Q12), but the near pass clip must not cut what the target draws
beyond it: `NEAR_CLIP_RADII` x the registry radius clips planetary rings (Saturn's outer ring reaches 2.35 radii) and
gas giant shells. The resolver therefore also returns a **drawn-extent radius** = max(registry radius, ring outer
radius, shell radius) (the bounding radius for hulls and dropped targets), and the pass plan's near clip uses it while
the zoom uses the bounding radius. This is a contract signature change for `PlanZoomPasses` (a separate clip radius
argument), made by 56d / 56e with their tests.

**As built (56d).** `PlanZoomPasses(D, half, r, drawn, ...)` clips at `1.5 x max(r, drawn)` (the bounding radius is the
floor). `FSOLZoomTarget` (`TargetZoom/SOLTargetZoomTargets`) carries the true bounding and drawn-extent radii and their
render values in metres (`RenderScale` = the placement's length scale at the target; `RenderRadiusM`,
`RenderDrawnExtentM`), so far log-placed bodies keep D and r in one space: `PlanZoomPasses` takes metres, render or
true, never raw cm. The resolver returns no target for a non-finite position or a body index outside the body count. The shell radius is the larger of the haze shell (1.003 r) and the near cloud layer's top (r + 42 km). Primitive
lists, with differences from the table above:
- The giant's placeholder body mesh is hidden while its shells exist, so a giant lists its deck and haze; a visible
  placeholder is listed for every other body.
- The near volumetric cloud layer is a `USceneComponent` (with its `USkyAtmosphereComponent`), not a primitive: it cannot
  be in a ShowOnly list. 56e decides how the passes treat it (show flags).
- A ring lists only its far-field annulus (`NS_SOLRingFar`, at the planet). Its near-field rock pool and dense layer
  are streamed around the camera, so they stay in the eye pass.
- A dropped target lists the capture-only proxy once 56e creates it (`FSOLZoomVisualSources::DroppedTargetProxy`);
  until then and once the drop is gone (`IsTargetAlive` false) it has no visual. Its framing radius is min(box half
  diagonal, bounds sphere x max |scale|) of the combat visuals' mesh (user decision after the 56d review: 10 m for a
  10 m target, not the 17.32 m box half diagonal); the no-mesh fallback is the same size.
- An NPC ship (`{Ship, NpcIndex}`) has its snapshot radius and no primitive when its reserved pool mesh was not drawn
  this frame (the first frame after it is selected, or a dead, docked or parked ship). Otherwise (part 56f) it is
  placed from the same frame (see 4.7, as built) and framed by the **plain hull** (user decision after the 56f
  review): `SOLTargetZoomTargets::NpcHullFraming` takes `HullBounds` of `PlainHullMeshes[faction]`'s local bounds
  through the pool component's rotation at true scale (the component scale over the render scale), so the radius is
  17.2337 m (faction 0) or 16.9865 m (faction 1) with or without `sol.NpcPlumes`. The drawn extent comes from the
  drawn (plume) mesh: its box half diagonal plus its centre's offset from the framing centre (19.8565 / 22.8427 m
  half diagonals, the faction 1 plume centre 2.5 m off), so the near clip never cuts the glow or puffs. The render
  centre is the plain hull's bounds origin through the component transform. Not checked: how the plume material
  looks on the scaled-down mesh beyond 1,000,000 km (its CPU gates take the true distance; it is a few capture px at
  1e7 km and sub-pixel at 1e8 km, where the near pass is skipped, so there is no rendered confirmation there).
`MAX_TARGET_PRIMITIVES` (4) is the inline list's hard capacity, never an LOD rule.

**No visual (Q11):** the camera still aims at the target and zooms by its radius and shows what is there (honest), the
readouts name it, and a small "NO VISUAL" tag replaces the zoom picture's empty centre note.

### 4.7 NPC target: forced mesh tier and reserved slot (D6 (a), (b))

`USOLNpcSubsystem::SetZoomTargetNpc(int32 npcIndex)` (`INDEX_NONE` clears), set each frame by the capture actor from the
resolved target. While set:

1. **Evaluate:** a CPU-tier target is evaluated every frame like every CPU-tier ship, its distance kept out of the
   budget distance lists. (As built, nothing is exempted from the temporal cull: a Far target is evaluated like any Far
   ship when its chunk is awake, its distance left out of the list, and it is drawn from the subsystem's rail
   placement, see "As built".)
2. **AI tier at least Mid (superseded by the 56f step 0 decision below: the fallback was built, a Far target stays
   Far and is placed from its rail):** a Far ship (beyond the 2,000 km Mid radius, the 197,481 km case) is promoted to Mid (rail motion, analytic and
   cheap) so it has a CPU position and a drawn attitude; a Full ship stays Full; the Mid budget for the others is reduced
   by one. **Not yet checked against `USOLNpcTierProcessor`:** AI tiers are chunk archetypes (a promotion is an archetype
   move), and Far chunks are processed only when their group is a candidate or their wake key is due
   (`SOLNpcScale::IsFarChunkActive`), so forcing one entity may wake a whole chunk every frame. **Fallback** if the
   promotion is too costly or intrusive: leave the entity Far and let `ASOLNpcVisuals` place the reserved pool component
   directly from the ship's rail (`SOLNpcRail::EvaluateM` and the rail heading, in double) for the zoom target only. The
   56f implementer picks one after reading the code and reports the choice and its cost.
3. **Render tier Mesh, slot reserved** (as built: only while the target reserves its slot, alive and in space): the
   others' mesh radius is budgeted with `max(0, min(MeshBudget - 1,
   NPC_MESH_POOL_SIZE - 1))` slots (31 at the default 32), and the target always gets a pool component (also at
   `MeshBudget` 0), placed first in its
   faction's slot order so its component is stable. Reported as a limitation in the stats overlay ("mesh budget minus
   one while a zoom target is held").
4. **Main view:** the target is the real mesh in the main view at any size (Q4): under 1 reference px that is an
   un-anti-aliased sub-pixel mesh, not #54's hidden ship.
5. **Thruster visuals of the target (Q5, recommended in scope as part 56j):** its plume, glow and burst CPU gates use the
   larger of the main view's and the panel's reference focal, and the ribbon flame is fed for it whatever the main
   frustum. One ship, no measurable cost. **What the panel then shows:** up to 115x (single eye pass) the hull's glow
   and puffs and the Niagara ribbon flame, all honest. Above 115x the sharp near pass draws only the pool mesh, so it
   shows the hull-section glow and gas puffs but **not the ribbon flame** (a shared renderer, not a dedicated primitive);
   the flame appears only through the magnified eye pass, as a soft glow at the target. A sharp flame above 115x would
   need a dedicated flame primitive for the target in the near pass (not proposed; Q5).
6. **Neighbours:** every other ship keeps the main view's tiers in both passes (dots up to 4 px, hidden under 1 px):
   the `TECH_DEBT.md` item stays open for them (Q9). Per-view tiers from the narrowest view would make every ship a mesh
   at 1e7x, so they are not proposed.

**Step 0 decision (part 56f feasibility read, 2026-12-04): the fallback, as a hybrid. A Far target is never promoted.**
Promotion to Mid was rejected after reading `USOLNpcTierProcessor`, the subsystem and the lane block moves:
- Every frame, `SelectChunk` would demote a promoted ship by distance (`SelectAiTier` against the Mid radius), and
  `LaneShipAiTier` demotes a docked lane ship at once. Holding it Mid would need a per-entity override in the hot loop.
- A promoted ship enters `mCpuShips`. That list feeds `mColumnCpuShips`, which keeps its lane column's traffic active
  (`LaneTrafficActive`), and `mSlotCpuShips`, where "a slot keeps its blocks while one flies". So a far zoom target would
  hold a lane slot's ship blocks and keep a far lane's traffic active, which changes the lane network.
- A parked lane ship (the bucket past the groups) promoted to CPU tier trips the `AddChunkView` ensure. On release, the
  demotion marks its group's wake keys dirty (`GroupWakeDirty`).
- The Far chunk would have to be visited (`IsFarChunkActive`: the group may not be a candidate, the entity sleeps).

**As built (part 56f):**
- **Reservation (review fix):** before the Evaluate pass `UpdateZoomReservation` decides whether the target reserves
  its slot this frame: its entity exists, it is alive (`FSOLNpcCombatFragment::bAlive`) and its rail is in space (not
  a parked or docked lane ship; `IsRailInSpace`, the test `UpdateZoomTargetShip` used), `SOLNpcScale::
  IsZoomSlotReserved`. Only then do the passes get its state fragment, the others' budget drop by one, the stats mark
  "(1 zoom)" and the ship get placed. A dead, docked or parked target draws nothing, so the others keep the whole
  budget.
- **Mid or Full target:** it is already in `mCpuShips` and stays there. The tier processor finds it with **one address
  range test per chunk** (`SOLNpcScale::IndexInArray`): its state fragment pointer is looked up through the NPC
  index to entity tables (`SOLNpcScale::NpcEntityTableIndex`) by the reservation and reused by the passes while its
  archetype is unchanged (see "Fix as built" under the measured cost), so no per-entity work is added for the other
  ships.
  - **Evaluate** runs the chunk that holds it in two ranges around it and keeps its distance out of the budget list.
  - **Select** forces its render tier to Mesh after the chunk loop and counts it in the mesh tier.
  - **Collect** records its CPU list index.
- **Far target:** it stays Far, with no Mass change. After Collect, `USOLNpcSubsystem::UpdateZoomTargetShip` builds it
  from its bare rail in double on the game thread: `SOLNpcRail::EvaluateM`, with the rail heading (`HullForward` of
  `HullHeadingVelocityMps`) and the radial top (`HullUpHint`) that a Mid ship gets. A target that reserved no slot is
  not placed, and the rail path is taken only when its state fragment says it is Far (otherwise not placed). It is not
  added to `mCpuShips`, so lanes, overlay icons and the HUD do not see it.
- **Budget:** the others' mesh budget is `SOLNpcScale::ZoomMeshBudget` = `max(0, min(MeshBudget - 1,
  NPC_MESH_POOL_SIZE - 1))` while the target reserves its slot (alive and in space), at any tier. The Mid budget is
  unchanged (nothing is promoted).
- **Visuals:** `ASOLNpcVisuals` places the target first on its faction's first pool mesh (slot 0 or 1, stable, also at
  `MeshBudget` 0). Beyond 1,000,000 km from the viewpoint the mesh goes through the bodies' placement
  (`FSOLRenderOrigin::BodyPlacement`: pulled in along its direction, scaled by the same factor), so it stays inside
  UE's world (a true-cm mesh at 1e8 km would sit past `UE_LARGE_HALF_WORLD_MAX`, about 43,980,465 km) and the panel
  aims at it exactly; its plume and burst gates keep the true distance. It reports the component, the plain hull's
  bounds and that render scale through `USOLNpcSubsystem::SetZoomTargetPlacement`.
  `GetZoomTargetPoolComponent()` and `GetZoomTargetPlacedNpc()` return it only for the NPC drawn this frame. A CPU
  target is skipped by the slot loop, which runs in two ranges around it. A Far target gets no ribbon feed (part 56j
  feeds the target's flame).
- **Resolver:** an NPC target with that component is framed by the plain hull (`NpcHullFraming`, 4.6). The position,
  the render centre (the component transform of the plain hull's bounds origin), `RenderScale` (the visuals' render
  scale: 1 within 1,000,000 km) and the primitive all come from the same frame as the mesh placement, not from the
  targeting snapshot (which is taken before the NPC update), so the near camera aims at the mesh at any distance.
- **Lifecycle:** the capture actor calls `SetZoomTargetNpc` right after `ResolveSelected` on every shown tick, and
  clears it in `Release` (panel hidden, `EndPlay`). A respawn also clears it. The capture ticks in `TG_PostUpdateWork`,
  after the NPC update, so a newly selected ship gets its mesh one frame later. That first frame resolves without a
  visual.
- **Stats:** the overlay's render line shows "mesh N (1 zoom)" while a target reserves its slot. `mesh N` counts the
  Mesh render tier CPU ships, so it includes a CPU-tier target (forced to Mesh) and excludes a Far one (placed from its
  rail, in no CPU list).
- **Memory:** `mNonLaneEntities` takes 8 bytes per battle or cluster ship; lane ships already had `mLaneEntities`.

**Smoke findings (56f, plan step 3):**
- **Budget rounding.** The budgeted radii were taken from double distances while Select compares the float
  `state.DistanceM`, so the next ship could round in, one over the budget. Evaluate now stages the float distance.
- **Framing radius (decided by the user after the review: the plain hull).** The drawn pool meshes are the plume
  meshes of SDD 51, so `HullBounds` of the drawn mesh framed 19.8565 m (faction 0) and 22.8427 m (faction 1). The
  ship is now framed by the plain hull (17.2337 / 16.9865 m) and the plume mesh only sets the drawn extent (4.6).
- **Budget hysteresis (review finding 6).** With hysteresis above 0 a kept mesh stays up to radius x (1 + h); where
  s[b] / (1 + h) x (1 + h) rounds above s[b], `BudgetedRadiusM` now steps the radius down an ulp, so the budget is
  exact for kept meshes too.

**Measured cost.** History: the first measurement (below) FAILED the 0.01 ms NPC update gate at five lookups per held
frame. After the fix ("Fix as built"), the re-measurement is **INCONCLUSIVE** at about 0.009 ms (see "Re-measurement
after the fix" at the end of this section).

**First measurement (2026-12-04, Unreal Insights, before the fix; the 0.01 ms NPC update gate FAILED).**

Method:
- 1M ships (the default population), the `-SOLZoomNpcAB` smoke, sim clock pinned at 2026-11-27T09:41:25Z, player state
  pinned every frame. The work was constant: about 2,081 awake candidates, 2,058 CPU ships, 0 tier changes.
- ABAB blocks of 30 frames (3 transition frames dropped), with a Far target held or not, 12,000 frames per run, traced
  with `-trace=cpu,frame` and exported headless with `TimingInsights.ExportTimingEvents`.
- Each frame is labelled by the reservation the update actually ran with. The statistic is the per-pair difference of
  block medians, with a bootstrap 95% CI over pairs.
- Two batches, analysed separately:
  - Batch 1: three runs, 600 pairs.
  - Batch 2: two runs, 400 pairs, with one more temporary scope, around `UpdateZoomReservation`.
- The temporary scopes and markers used for this were removed afterwards.

| Game-thread scope | Median free / held, batch 1 (ms) | Delta, batch 1 (95% CI) | Delta, batch 2 (95% CI) |
|---|---|---|---|
| `USOLNpcTierProcessor::Evaluate` | 0.3839 / 0.3838 | +0.0002 (-0.0024..+0.0029) | -0.0008 (-0.0040..+0.0023) |
| `USOLNpcTierProcessor::Select` | 0.3535 / 0.3530 | -0.0010 (-0.0038..+0.0017) | +0.0014 (-0.0018..+0.0046) |
| `USOLNpcTierProcessor::Collect` | 0.1450 / 0.1451 | +0.0003 (-0.0006..+0.0011) | +0.0004 (-0.0005..+0.0014) |
| `UpdateZoomReservation` (1 lookup) | not scoped | not scoped | +0.0038 (+0.0038..+0.0038) |
| `ZoomTargetState` before each pass (3 lookups) | 0.0003 / 0.0078 | +0.0074 (+0.0074..+0.0075) | +0.0069 (+0.0069..+0.0070) |
| `USOLNpcSubsystem::UpdateZoomTargetShip` | 0.0002 / 0.0040 | +0.0039 (+0.0039..+0.0040) | +0.0038 (+0.0038..+0.0038) |
| NPC update (`Update` minus `Redraw`) | 1.8817 / 1.8956 | +0.0161 (+0.0062..+0.0262) | +0.0165 (+0.0043..+0.0283) |
| `ASOLNpcVisuals::UpdateCpuShips` (outside the NPC timer) | 0.3938 / 0.4107 | +0.0174 (+0.0149..+0.0199) | +0.0191 (+0.0157..+0.0224) |
| of which the zoom pool-mesh placement | 0 / 0.0180 | +0.0183 (+0.0181..+0.0185) | +0.0187 (+0.0184..+0.0190) |
| `UWorld_SendAllEndOfFrameUpdates` | 0.9744 / 0.9750 | +0.0023 (-0.0046..+0.0094) | +0.0027 (-0.0063..+0.0117) |

What the numbers show:
- The parallel passes do not change, so the per-chunk range test costs nothing measurable.
- **The FAIL rests on the direct scopes.** All three scopes run inside the NPC update timer (`startS` to `endS`).
  - The added work is five Mass entity lookups and the rail point and motion.
  - In batch 2 they add up to **+0.0145 ms per frame** (0.0038 + 0.0069 + 0.0038), each with a CI under +-0.0001 ms.
    That is above the 0.01 ms gate even without the reservation (0.0107 ms).
  - The whole-update delta (+0.016 ms) agrees, but its CI straddles the gate.
  - The smoke's own frame-level check (median delta at most 0.01 ms) failed in 3 of the 5 runs.
- The lookups are slow because they run cold. Each one after a ParallelFor pass takes 3.2-3.8 us (the Select and
  Collect pass lookups); the one right after the reservation takes 0.8 us.
- The A/A control (two runs, 400 pairs, no target in either mode) gives an NPC update delta of +0.002
  (-0.011..+0.014) ms and every phase within +-0.004 ms. The earlier "Collect +0.004..0.008 ms" came from the
  smoke's phase stats, which count the lookups and `UpdateZoomTargetShip`; the `Collect` scope itself does not move.
- The visuals' extra pool-mesh placement costs 0.018 ms outside the NPC timer. In this scene there were no other
  meshes. When the budget binds, the placement is expected to replace another mesh's placement (not measured).

No target held (the always-on cost):
- Compared against a build of HEAD 27f9690 without the 56f changes: a worktree build, interleaved runs, plain game,
  1M ships, unpinned, the median over 20-70 s.
- Pair deltas of 56f minus HEAD: Evaluate +0.003 / -0.005 / -0.008 ms, Select +0.004 / -0.009 / -0.013 ms,
  Collect -0.001 / -0.003 / -0.006 ms, UpdateCpuShips +0.007 / +0.002 / -0.002 ms. No regression is visible at the
  run-to-run resolution of about +-0.01 ms.
  - Pair 1 is weaker: the first HEAD run was the worktree's first launch and had 3,718 frames in the window, against
    about 5,700 for the others.
- Generated code: `ZoomIndexIn` is inlined, and with no target it is one null test per chunk, with no `IndexInArray`
  call.
  - The 56f object was compiled standalone (adaptive unity, the file is modified) and HEAD's inside a unity object, so
    the inlining may differ once the file is committed. The range lambdas `evaluateRange` (tier processor) and `slotRange` (visuals) are not inlined. They are called
  once per chunk or once per frame, and they read their by-reference captures through the closure on every ship.
  HEAD kept those values in registers: in the Far-sleeping path, `minWakeKeyM` is now a load, min and store per ship
  instead of a register min. This is not measurable in the above. Fixed afterwards (see "Fix as built" below).

Fix as built (after the measurement; the gate is re-measured separately, so no pass is claimed here):
- **One entity lookup per held frame** when no entity left the target's archetype that frame (the `-SOLZoomNpc` smoke,
  with temporary counters and a fresh-lookup `ensure` at every reuse, since removed: 902 lookups over 900 held frames,
  no mismatch), two when Select's tier moves, the Mid pass or `UpdateFullAi` flushed a move there (five before):
  - `UpdateZoomReservation` makes the frame's only regular lookup (`LookUpZoomTarget`: `IsEntityActive`, then one
    `FMassEntityView` built from `GetArchetypeForEntityUnsafe`), takes the combat and state pointers from the same view
    and caches the state pointer, the NPC index and an `FMassArchetypeVersionedHandle` of the target's archetype.
  - Evaluate, Select, Collect and `UpdateZoomTargetShip` get the pointer from `ZoomTargetState()`, which returns the
    cached one while `SOLNpcScale::IsZoomStateCacheValid` holds (same target, archetype handle `IsUpToDate()`), and
    otherwise looks it up again (with `IsEntityActive`) and refreshes the cache.
- **Why the version, not a list of flush points** (engine source, `MassArchetypeData.cpp`, UE 5.8): a state fragment
  lives in its chunk's separately allocated raw memory and moves only when an entity of its archetype is removed.
  `RemoveEntityInternal` swaps the chunk's last entity into the hole and drops trailing empty chunks, so another
  ship's tier move can relocate the target. Every removal path (single and batch removal, moves to another archetype,
  shared-fragment chunk changes, destroys, `CompactEntities`) bumps the archetype's `EntityOrderVersion`, which the
  versioned handle compares. Adding entities and writing fragments do not move existing ones. So any flush (Select's
  deferred tier moves, the Mid pass, `UpdateFullAi`, the Collect pass's own flush) that touches the target's
  archetype forces a new lookup, and one that does not is safely skipped. A stale pointer is never dereferenced or
  used for the range test.
- More lookups happen only if the Evaluate or Collect pass's own flush carries a move in the target's archetype
  (neither pass defers anything itself, so only commands queued elsewhere could), up to four in the worst case.
- The pinned A/B measurement scene has 0 tier changes, so a re-measurement there sees the one-lookup case.
- Cache lifetime: reset when the target reserves no slot, on the update's early return, at respawn and in
  `Deinitialize` (the handle holds a reference to the archetype).
- Tests (test-after): `SOLTest.NpcScaleMath.ZoomIndexArithmetic` covers `IsZoomStateCacheValid`;
  `SOLTest.NpcScaleMath.ZoomStateCacheMass` checks the engine rule on a standalone entity manager (writes and adds keep
  the handle up to date and the pointer valid; another entity moved out relocates the target and makes it stale; a
  destroy makes it stale).
- The range lambdas `evaluateRange` and `slotRange` now copy their captured counters and loop invariants to locals
  and write the counters back after the loop (and around a staging flush), with identical results. Checked with
  `dumpbin /disasm` (the lambdas are still out-of-line calls, once per range): in `evaluateRange` the wake minimum, the
  staged count and the invariants stay in registers (the Far-sleeping path is a compare, a register `minsd` and a
  jump); in `slotRange` the point and dot-flame counters and the array bases stay in registers (the per-faction
  instance counters are a two-element stack array indexed by faction).
- Expected result: about 0.004 ms per held frame inside the NPC timer (one cold lookup plus the Far rail placement).
  Measured: 0.0073 ms (below).

**Re-measurement after the fix (2026-12-04, same method; verdict INCONCLUSIVE, not a PASS).**
- Same scene and method as the first measurement:
  - 1M ships, clock and player pinned.
  - Constant work: 2,081-2,084 candidates, 2,058 CPU ships, 0 tier changes.
  - Four A/B runs (800 pairs), plus one A/A control run (200 pairs).
  - The same temporary scopes, then restored byte-exact and rebuilt.
- Held-frame deltas (ms):

| Game-thread scope | Median free / held | Delta (95% CI) |
|---|---|---|
| `USOLNpcTierProcessor::Evaluate` | 0.3377 / 0.3367 | -0.0005 (-0.0023..+0.0015) |
| `USOLNpcTierProcessor::Select` | 0.3099 / 0.3104 | +0.0004 (-0.0015..+0.0022) |
| `USOLNpcTierProcessor::Collect` | 0.1334 / 0.1345 | +0.0006 (-0.0001..+0.0013) |
| `UpdateZoomReservation` (the one cold lookup) | 0.0005 / 0.0052 | +0.0047 (+0.0047..+0.0047) |
| `ZoomTargetState` before each pass (3 cache hits) | 0.0002 / 0.0010 | +0.0008 (+0.0008..+0.0008) |
| `USOLNpcSubsystem::UpdateZoomTargetShip` | 0.0002 / 0.0019 | +0.0018 (+0.0017..+0.0018) |
| Passes and zoom scopes together | | +0.0085 (+0.0045..+0.0127) |
| Rest of the NPC timer | | +0.0007 (-0.0025..+0.0039) |
| NPC update (`Update` minus `Redraw`) | 1.7281 / 1.7387 | +0.0096 (+0.0024..+0.0169) |
| Zoom pool-mesh placement (`UpdateCpuShips`, outside the NPC timer) | 0 / 0.0155 | +0.0159 (+0.0157..+0.0160) |
| `UpdateCpuShips` total | 0.3574 / 0.3748 | +0.0178 (+0.0160..+0.0196) |

- **Deterministic added work inside the timer: 0.0073 ms** (0.0047 + 0.0008 + 0.0018, each CI under +-0.0001 ms),
  half of the 0.0145 ms before the fix. The reservation's single lookup is still cold, at about 4.7 us.
- **The whole timer is not resolved.** The NPC update delta is +0.0096 ms with a 95% CI up to +0.0169 ms, and the
  scopes the zoom touches sum to +0.0085 (CI up to +0.0127). Neither CI is below the gate.
  - The A/A control resolves no better: NPC update +0.0082 (-0.0061..+0.0229), and the rest of the timer +0.0061
    (-0.0001..+0.0124), with no target in either mode.
  - Frame-level differences of a few microseconds are below this method's resolution. A CI half-width of about
    0.002 ms would need roughly 10,000 pairs (about 50 runs).
- Verdict: **ACCEPTED by the user on the deterministic scoped cost** (2026-12-04). The scoped costs inside the NPC
  update timer sum to 0.0073 ms (0.0047 + 0.0008 + 0.0018, each CI within +-0.0001 ms), under the 0.01 ms gate, and
  apply only while an NPC target is selected. The whole-timer delta (+0.0096 ms, 95% CI +0.0024..+0.0169) stays
  INCONCLUSIVE within A/A noise (+0.0082, -0.0061..+0.0229), and resolving it would take about 50 runs. The pool-mesh
  placement adds +0.0159 ms on the game thread outside the timer. Recorded in TECH_DEBT.
  - The smoke's own frame-level check passed in 2 of the 4 runs.
- **The 0.0073 ms is the best case (review finding, not measured).** The archetype version is per archetype, not per
  chunk: a Far target shares one archetype with every Far ship (a Mid target with every Mid ship), so any tier move
  anywhere in that archetype during Select's flush makes the cached handle stale and Collect does a second cold lookup
  (about 3.2-3.8 us each, so roughly 0.011 ms with two lookups, derived from the first measurement, not measured).
  The A/B scene was pinned at 0 tier changes, so it measured only the one-lookup case, and the whole-timer number
  with tier changes is unmeasured. Optional improvement: invalidate only when the target's own chunk had a removal,
  or on a compaction or shared-fragment move.
- Outside the timer, the pool-mesh placement costs 0.016 ms, as before.
- The range lambdas were re-checked in the final build's DLL (`dumpbin /disasm`):
  - `slotRange` keeps the point and dot-flame counters (`r13d`, `r15d`) and the array bases in registers. Its two
    instance counters are a stack-local array indexed by faction, and all counters are written back once after the
    loop.
  - The Far-sleeping path of `evaluateRange` is a register compare and `minsd`, as in HEAD 27f9690.
- No HEAD-against-56f timing pair was run for this re-measurement. The earlier pairs could not resolve +-0.01 ms, and
  the generated code now has the HEAD form.
- Known small effect: the target's distance is not in the budget list, so with the Full AI budget binding it does not
  take one of the 4,000 Full slots (the Full tier can hold one ship more than its budget).

### 4.8 Readouts (D4, D4a)

All inside the picture, small HUD font, on dark bands, the panel's colours (name in HUD Secondary like the target card):

| Corner | Text | Rule |
|---|---|---|
| Top left | `<name>  <type>` ("Mars  Planet", "Dropped target") | Name from the candidate, type from `SOLActionTable::TypeName` (`SOLMenuText::INTERACT_TYPE_NAMES`); no type for a kindless targetable |
| Top right, line 1 | Zoom: "3.7x", "37x", "12.3Kx", "6.00Mx", "MAX" | `AppendZoomFactor` (Q14): under 9.95 one decimal, under 9,999.5 integer, then K and M with three significant digits; "MAX" exactly when `bAtMax` |
| Top right, line 2 | FOV: "70.1 deg", "1.15 deg", "6.88 arcmin", "41.3 arcsec", "0.0360 arcsec" | `AppendFieldOfView` (Q13): degrees at 1 degree and up, arcminutes under 1 degree, arcseconds under 1 arcminute, three significant digits; "--" invalid |
| Bottom left | Distance: `SOLHudFormat::AppendDistanceM(D)` | Centre distance, exactly the target card's text |
| Bottom right | "T 10:58" only while closing | Closing speed `-(v_rel . p_rel) / |p_rel|` from the target's minus the ship's velocity; shown when finite and positive and the time `D / closing` is under `SOL::HUD_DURATION_UNKNOWN_S` (1e12 s, the HUD's shared unknown-time cap, 56b review), time through `SOLHudFormat::AppendDurationS` (to the centre, consistent with the distance; it prints "--" at or above the cap) |
| Centre (rare) | "NO VISUAL" (4.6) or "< 1 PX" (Q10) | Small, dim |

**For 56h (from the 56g review).** A frame with a degenerate render distance returns before `PlanZoomPasses`, so
`FSOLZoomCaptureState::Plan` still holds the last frame's plan; the readouts must not show a stale plan on such a frame.
Open question for the user: `sol.TargetZoom 0` at runtime makes the panel not live, so it draws out over 0.2 s (with
the held picture), while 4.10 says the cvar "hides" the panel.

### 4.9 Quality: resolution and refresh (D5, Q15)

Capture side = `max(CAPTURE_MIN_SIDE_PX, floor(panelSide x scale + 0.5))` (`CAPTURE_MIN_SIDE_PX` 32); the composite
draws it over the full panel (bilinear). Proposed table (`SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY`,
`CAPTURE_RATE_HZ_BY_QUALITY`, 0 = every frame):

| Preset | Resolution scale | Refresh | 1080p capture side |
|---|---|---|---|
| Low | 0.5 | 15 Hz | 158 |
| Medium | 0.75 | 20 Hz | 236 |
| High | 1.0 | 30 Hz | 315 |
| Epic | 1.0 | every frame | 315 |
| Cinematic | 1.0 | every frame | 315 |

**Hysteresis-free refresh rule:** a frame captures when the rate is every frame, or when `floor(now x rate) !=
floor(lastCapture x rate)` (real application time), or when forced: the panel appears, the target changes, the pass
plan switches between single and split, or the capture size changes. Deterministic, no drift, no band. Between
captures the picture holds while the readouts update every frame. The precision gate is judged on Epic.

### 4.10 Visibility and lifecycle (D2, Q3)

Shown while the flight HUD draws, the map is closed and the selected target resolves (decided, Q3: hidden with the
rest of the flight HUD in menus, during the jump warp and when the HUD is hidden; hidden on the jump map, whose camera
moves the render viewpoint so the eye pass would be wrong). While hidden no capture runs and the NPC target is released
(`SetZoomTargetNpc(INDEX_NONE)`). `sol.TargetZoom 0` hides the panel and stops everything (A/B profiling). Render
targets are kept while the actor lives and released in `EndPlay` with every binding.

### 4.11 Frame flow

```mermaid
sequenceDiagram
    autonumber
    participant Anchor as USOLAnchorSubsystem
    participant Npc as USOLNpcSubsystem
    participant Vis as ASOLNpcVisuals
    participant Cap as ASOLTargetZoomCapture
    participant Hud as ASOLFlightHud
    Anchor->>Npc: OnUniverseUpdated - Evaluate and Select with the zoom target forced (Mid, Mesh, reserved slot)
    Npc->>Vis: OnNpcsUpdated - pool mesh placed for the target
    Note over Cap: TG_PostUpdateWork, after the camera
    Cap->>Cap: resolve target, ZoomView, PlanZoomPasses, occluders, ShouldCapture
    Cap->>Cap: place eye and near captures, CaptureSceneDeferred on capture frames
    Cap->>Npc: SetZoomTargetNpc for the next frame
    Note over Hud: DrawHUD - panel picture (composite MID), frame and readouts on the shape layer
    Hud->>Cap: read render targets, magnification, occluder discs, readout values
```

**Picture draw path (implementer verifies, part 56g):** the picture is meant to be drawn beneath the frame lines and
readouts; whether a Canvas tile with the MID lands under the Slate shape layer (`SSOLHudShapeLayer`, ARCHITECTURE 3), or
the picture needs to be a brush in that layer's paint before its glow lines, is checked against the HUD code and
reported. The target set in frame N takes effect in the NPC update of frame N+1 (one frame of latency at selection, covered by
the draw-in animation).

**As built (part 56g).** The picture is a brush in the HUD layer: `SSOLHudShapeLayer::SetPicture` (one UI material over
a rect in canvas px per frame, cleared by `ResetFrame`; the layer holds the material weakly, never paints it once it is
gone and then drops the brush with its cached handle, since a widget is not a GC referencer) paints an image box on its own Slate layer between the panel
backings and the shape batch, so the frame's corner ticks and any text draw over it; the panel MID keeps `OutputLinear`
1. `ASOLFlightHud::DrawTargetZoom` (flight view with the map closed, so Q3 holds through `DrawHUD`'s early returns):
live while a target is selected and `sol.TargetZoom` is on (`SOLTargetZoom::IsPanelLive`); while live it calls
`RequestPanel(PanelSidePx)` every frame (not under the Canvas fallback, `sol.HudRenderer 0`, which has no Slate layer:
no request, no picture, no frame and no avoid box there). The picture rule is `SOLTargetZoom::StepPanelPicture` (D2,
review fixes): never with the frame closed or on the first frame after a gap in HUD frames; while the capture answers
for a live panel, only with `bCaptureCurrent` (so a new target or a degenerate distance shows the frame alone); while
the frame draws out, only if the picture was drawn last frame and the render targets still hold that target; on a live
frame the capture does not answer yet (a re-select during the draw-out), only if the picture was drawn last frame and
the render targets hold the selected target. "What the render targets hold" is `FSOLZoomCaptureState::Held`, the
target id (`FSOLZoomPanelTargetId`: object and candidate, not the split or the size) of the last capture, written at the
capture site and kept by `Release` like `CaptureCount`: the actor is the only writer of the targets, and a capture of
any other target would change `Held`, so the fading picture can never be another target's image. Index recycling of a
targetable within the 0.2 s fade cannot show a wrong image either, since nothing is captured while no target is
selected. `bCaptureCurrent` is the explicit
flag the plan asked for (`SOLTargetZoomCapture::NextCaptureCurrent`: a capture sets it, a rate-limited frame of the same
key keeps it, a key change without a capture clears it; release, no target and the degenerate render distance clear it,
and the last also resets the key so the next valid frame captures). The frame is the HUD's frameless card (SDD 42 D15)
built with the target card's anim (`HudCardUpdate`, `CardLook`: 0.2 s draw-in on select; `SOLTargetZoom::StepPanelDrawIn`
restarts it from closed after a gap in HUD frames or on another target, D2, and a re-select of the same target during
the draw-out reverses it; 0.2 s draw-out on clear) but with no fill (Q18: no tint) and no sweep line (the
picture's material draws the sweep), its card rect exactly `PanelRect` (`SOLTargetZoom::PanelCardContent`), on the HUD
layer (the menu layer would paint over the picture); its corner ticks therefore take the HUD glow. Its backing (the
card's faint tint) is scaled by `SOLTargetZoom::PanelBackdropAlpha` (the look's backdrop times 1 - the picture's
opacity, review fix F1): none under the opaque picture, which would otherwise queue the six stacked backing boxes over
the whole panel every open frame, and the card's own backing while the frame is drawn alone. The frame's tick pad, anim
and backing follow the hologram menu strength (`mCardStrength`), like every HUD card (D3). The picture's opacity is the
card's fill fade (`Opacity`), so it fades in and out with the frame; its overlay strength is the HUD effects strength
(`EffectsStrength`), both pushed only on a change. The HUD never pushes `OutputLinear` (the MID keeps its default 1,
display for Slate); the 56e panel smoke sets 0 on the shared MID, which is safe only because the HUD panel is
suppressed under that smoke. The other
`-SOLSmokeTargetZoom` parts and the precision gate turn the HUD panel off (they request the capture themselves).
Measured (after the review fixes): `DrawTargetZoom` 0.0032-0.0034 ms mean, 0.006-0.010 ms max game thread (60 open
frames, 1280x720 to 2560x1440); the
picture in a UI screenshot matches the display read-back of the same composite to a mean of 0.001-0.0016 and a p99 of
0.004-0.020 (display units). The dark band (display under 0.1) has the largest error and it falls with the panel side
(0.0090 at 210 px, 0.0037 at 315 px, 0.0024 at 420 px) while the mid band stays at 0.0008, so it is not an encode
mismatch (that would show in the mid tones and not shrink with resolution); the cause is not established (the limb
pixels of the unsplit Earth, where small offsets meet steep gradients, are a candidate).

**As built (part 56g-2b).** `PanelRect` reads the radar's avoid box from `SOLRadar::ScreenLayout` (UI/SOLRadarLayout,
pure: the radar's centre, range label and avoid box, also used by `ASOLFlightHud::DrawRadar`, so the radar and the
panel cannot drift apart; `HUD_LINE_SMALL_PX` moved to `SOL::HudGeometry` for it) and puts all four edges on whole
device pixels with the side `PanelScreenSidePx` (4.2). The HUD records the radar box it drew (`GetLastRadarAvoidBox`); the cards already recorded theirs
(`GetLastCard(...).Rect`, content plus padding). `SOLTargetZoom::RectClearancePx` (widest gap along x or y, negative
by the overlap depth) is used by the tests and by the smoke's new last step, which drops a target, opens its five-line
info card and checks the panel against the speed, target and info cards, the radar box and the reticle (4.2 for the
numbers). Before the snap the 720p on-screen comparison failed (mean 0.022, p99 0.23: the picture a row off the
recorded rect); after it, mean 0.0008-0.0012 and p99 0.0039-0.0157 at 720p to 4K. `DrawTargetZoom` 0.0033-0.0040 ms
mean (no new per-frame work beyond one more layout call; no allocation).

2026-12-07: gap returned to 16 under #61 (SDD 61 D9, part 61d). The table below was measured at gap 14 and is kept as
history: at gap 16 the panel's top moves up 2 s, so the radar-box clearance is 16 s (less up to 1.5 px), the info card
clearance is the 46 / 69 / 91 / 137 px of 4.2 (its card now at 75), and the TARGET card's is about 152.5 s.

Review fixes (gap 14, whole-pixel side): the smoke's `Layout` step now requires at least 2 UI px to the info card (no
overlap for the rest) and logs the minimum of the others. Measured clearances (device px / UI px) on the final build:

| Canvas | Info card | Radar avoid box | Target card | Speed card | Reticle |
|---|---|---|---|---|---|
| 1280x720 | 3.0 / 3.0 | 13.5 / 13.5 | 155 / 155 | 790 / 790 | 396 / 396 |
| 1600x900 | 3.25 / 2.6 | 16.875 / 13.5 | 193.25 / 154.6 | 987 / 789.6 | 494.5 / 395.6 |
| 1920x1080 | 4.5 / 3.0 | 20.25 / 13.5 | 232.5 / 155 | 1185 / 790 | 594 / 396 |
| 2560x1440 | 5.0 / 2.5 | 28.0 / 14.0 | 309 / 154.5 | 1580 / 790 | 792 / 396 |
| 3840x2160 | 8.0 / 2.667 | 41.5 / 13.833 | 464 / 154.667 | 2370 / 790 | 1188 / 396 |

On-screen comparison mean 0.0008-0.0012, p99 0.0039-0.0157 at the five sizes; the capture side equals the drawn
side exactly (263 at 1600x900). Before the whole-pixel side, 1600x900 (side 262.5) also passed the comparison (mean
0.0010, p99 0.0039): its 15 px inset hides a one-pixel size difference at the edge, so the fix is proved by the rect
checks (integer edges, capture side = drawn side), not by the picture comparison. Honest limits of the checks: "radar
box as drawn = ScreenLayout" and "panel rect = PanelRect" compare the same function on the same inputs and only catch
a canvas / viewport mismatch; the card rects are layout maths, not measured ink (the tick strokes, the unscaled 32 px
glow pad and the glyphs are invisible to the metric; in the screenshots the two frames' glows touch while the tick
strokes keep a few dark pixels apart). `DrawTargetZoom` 0.0036-0.0041 ms mean.

### 4.12 Constants (`SOLConstants.h`, namespace `SOL::TargetZoom`) and cvar

`MIN_FOV_DEG` 1.0e-5 (D3a), `REFERENCE_FOV_DEG` = `SHIP_CAMERA_BASE_FOV_DEG` (90), `NEAR_PASS_FOV_DEG` 1.0 (Q20),
`NEAR_CLIP_RADII` 1.5, `NEAR_CLIP_MIN_M` 0.1, `STAR_MAX_MAGNIFICATION` 2.0, `MAX_OCCLUDERS` 4 (a hard limit of the
panel material's inputs), `MAX_TARGET_FRACTION` 1e6 (4.3), `PANEL_GAP_PX` 16 (above the radar's avoid box since 56g-2b, 14 in its review fixes, back to 16 on 2026-12-07 under #61), `PANEL_SNAP_TOLERANCE_PX`
1e-3 (56g-2b), `CAPTURE_MIN_SIDE_PX` 32,
`CAPTURE_SCALE_BY_QUALITY[]` {0.5, 0.75, 1, 1, 1}, `CAPTURE_RATE_HZ_BY_QUALITY[]` {15, 20, 30, 0, 0} (one per preset,
size checked at compile time), overlay look values (scanline period 3 px, depth 0.06, edge darkening 0.08 over 0.06 of the side), the panel
material path, the cvar name `TARGET_ZOOM_CVAR` = "sol.TargetZoom", `MAX_TARGET_PRIMITIVES` 4 (56d: the resolver's
inline primitive list, a hard capacity). `HUD_MARGIN_PX` (16, file-local in
`SOLFlightHud.cpp`) moves to `SOL::HudGeometry` so the layout function and the HUD share it.

## 5. Pure functions (contract)

`TargetZoom/SOLTargetZoomMath.{h,cpp}` (namespace `SOLTargetZoom`): `HalfFovFromZoom`, `ZoomFromHalfFov`,
`ComputeZoomView`, `PlanZoomPasses` (its result carries the near clip), `OccluderDisc`, `OccluderSignedDistancePx`, `ClosingState`,
`AppendZoomFactor`, `AppendFieldOfView`, `AppendTargetTitle`, `AppendTimeToTarget`, `PanelSidePx`, `PanelRect`,
`CaptureSidePx`, `CaptureScale`, `CaptureRateHz`, `ShouldCapture`, `EyePassShowsStars`, `ZoomCameraRotation`,
`HullBounds`. Signatures, units, edge cases and values: the contract. Tests: `Source/SOLTest/Tests/TargetZoomTest.cpp`,
`SOLTest.TargetZoom.<Case>`.

## 6. Module edges and files

New feature folder `Source/SOLTest/TargetZoom/` (STYLE_GUIDE 14.2): `SOLTargetZoomMath`, `SOLTargetZoomTargets`
(resolver), `SOLTargetZoomCapture` (actor), `SOLTargetZoomSmoke`. It reads `Targeting`, `Ship`, `Universe` (anchor,
registry), `Npc` (subsystem, visuals), `Combat` (visuals), `Visuals` (body visuals), `GasGiants`, `MinorBodies` (rings),
`StarField`; `UI/SOLFlightHud` reads the capture actor. New edges: `Npc` gains the forced-target API (no new include of
`TargetZoom` from `Npc`), `Targeting/SOLTargetable.h` gains `GetTargetObjectRef`. The game mode spawns the actor like the
other visuals actors (the capture also reads the pawn's G vision weight, `Ship/SOLShipPawn.h`). Assets:
`M_SOLTargetZoomPanel` and its default texture `T_SOLTargetZoomPanelDefault` by a script under `Tools/` (editor
closed, `-SOLRebuild -SOLOnly=`).

## 7. Performance

- **GPU (new, the main cost):** one extra scene render of the panel's size while a target is held (two above 115x).
  Fixed per-view costs (visibility, shadows of the Sun light, sky and atmosphere LUTs, post) dominate a 315 px view.
  The near pass draws one ShowOnly primitive set. Memory: two FP16 targets, 0.8 MB at 315 px, 5.6 MB at 840 px.
- **Render-thread CPU (new):** scene visibility for each capture view (the eye pass sees the whole scene; the near pass
  is ShowOnly).
- **Game thread:** per frame one resolve, the zoom math, up to 4 occluder tests over the bodies, two transforms, the
  HUD tile and readouts: no allocation, no per-ship work. NPC side: one forced ship (no measurable change expected).
- **Gates (Q16, user-approved), 1920x1080 Epic, interleaved A B B A with `sol.TargetZoom` 1 / 0:** GPU at most **0.35 ms**
  single pass and **0.50 ms** split; render thread at most **0.40 ms**; game thread at most **0.05 ms**; NPC update
  delta with a forced Far target at most **0.01 ms**. Records (not gated): 1280x720, 2560x1440 (the 4K proxy, 420 px
  panel), an 840 px panel (HudScale 2 at 4K proxy; *since 56g-2a a stress size only, the 4K panel is 630 px*), Low and
  High presets. VR: recorded as deferred, not run.
- **Views:** Earth spawn with a planet target (single pass), a far NPC target at the minimum FOV (split, forced Far ship),
  a dropped target at 172 km, a battle with 500 ships and a held NPC target (reserved slot binding), the Sun as target.

## 8. Risks

- **Precision assumption** (section 4.4): if the engine's vertex path differs, or the near pass shows other noise
  sources (hull material using absolute world position in float, Niagara positions), 56c fails and work stops.
- **Composite mechanism** (coverage of the near pass with bloom and tonemapping consistent with the eye pass): engine
  dependent, found by the implementer from engine source.
- **Exposure:** the panel uses the main view's exposure, so a bright planet filling the panel can saturate (honest to
  the player's eye, not to a separate camera).
- **Cost** of a second scene view is well above the 0.1-0.2 ms gates of earlier tickets (Q16).
- **Main view:** the forced target is a sub-pixel mesh when far (Q4), and it reduces the others' mesh budget by one.
- **Background above 115x** is a magnified 1 degree picture: soft limbs, no stars above magnification 2, glare not over
  the target, masks for bodies only (Q8).
- **Near pass ShowOnly of shared components:** a body's gas giant or ring components drawn per body are dedicated; if a
  component draws several bodies, the others appear in the near pass at the wrong scale (implementer checks, reports).
- **Aliasing** of a small target without temporal AA (FXAA only); stable because the camera tracks the target.
- **Layout** at HudScale 2 on 1280x720 (420 px panel reaches x 376): overlap with the speed card is checked by the smoke.
  *Void since 56g-2a: the HudScale setting was removed (SDD 8 Amendment 4) and the smoke's HudScale step with it.
  Since 56g-2b the panel stands above the radar and clears every card at all supported sizes (4.2).*
- **#40 dependency** (Q1): the player cannot select a ship until #40.
- **Far NPC target** (4.7 item 2): forcing a Far entity to Mid is unverified (chunk archetypes, chunk-level wake); the
  rail-placed pool component is the fallback. 56f reads first and reports.
- **Flame above 115x** (4.7 item 5): the shared ribbon flame is not in the near pass.

## 9. Verification

- Contract tests green (`SOLTest.TargetZoom.*`, with the 56d resolver tests `SOLTest.TargetZoomTargets.*`), full suite green; re-validated: `SOLTest.Targeting.*` (interface
  default), `SOLTest.Npc.*` tier and budget tests (forced target), `SOLTest.HudSymbols.*` / `HudPanels` (layout), the
  player guide stale check.
- `-SOLSmokeTargetZoomPrecision` (56c): the go / no-go of 4.4.
- `-SOLSmokeTargetZoom` (56k), at 1920x1080 plus 1280x720 and 2560x1440: panel rect and avoid box; panel present with a
  target, absent without, hidden on the map, in menus, during a warp and with the HUD hidden (per Q3); each kind: planet
  (single pass), the Sun (glare), a moon in front of its planet (occluder disc), a dropped target at 172 km (proxy, split),
  an NPC ship via the smoke selection hook at 17 km, 172 km and 197,481 km (forced Mid / Mesh, reserved slot with 500
  ships, pool slot never denied), a target beyond the clamp (shrinks), a kindless targetable (NO VISUAL); readouts equal
  the contract functions of the live values; `sol.TargetZoom 0`; every quality preset's capture size and refresh;
  the jitter test of 4.4 repeated on the live NPC target (reported). Screenshots at 1080p kept only for the README.
- Profile (`-SOLSmokeTargetZoomProfile`, 56l): section 7.

## 10. Persistence

None. The capture actor, the forced NPC index, the render targets and every readout are transient (not `UPROPERTY`
state that is saved). No toggle key (D2), no settings field (D2): `SAVE_VERSION` 13, `KEY_BINDING_LAYOUT_VERSION` 10.
The quality preset is read, never written. A part that finds it needs a saved value stops and reports (a schema change
needs the user's approval).

## 11. Docs to sync (part 56n)

- `Docs/GAME_MECHANICS.md`: a "Target zoom" row (always on with a target, fill rule, minimum FOV 0.00001 deg, MAX, FOV
  format, readouts, time to target while closing, no light delay, quality table, hidden states, the cvar), the targeting
  rows (the zoom target is the real mesh), the Mesh budget note.
- In-game: `Menu/SOLMenuText.h` HUD text and a new Help glossary entry (Flight HUD tab) drawn through the shared HUD
  code; `Docs/PLAYER_GUIDE.md` regenerated with `Tools\WritePlayerGuide.bat` (its stale check fails otherwise).
- `Docs/ARCHITECTURE.md`: the new `TargetZoom` folder, the capture actor in the frame order (`TG_PostUpdateWork`), the
  second view and its coordinate notes, the NPC forced target.
- `Docs/TECH_DEBT.md`: the #54 main-camera item narrowed to the neighbours (Q9); the forced target's main-view look (Q4)
  if accepted; any measured gate miss.
- `Docs/Plans/STATUS.md` (#56 to Done), README gallery 2-3 shots (`Docs/Images/56-*`), metrics before each commit.

## 12. Resolved questions (2026-12-02, user-approved)

**Resolved 2026-12-03 (user, D10):** the drops rule while split on a dropped target (4.5.6): **never hide for now**;
the sharp, depth-ordered companions are issue #59. Known limits (blurred magnified drops, a drop in front drawn
behind the target) in 4.5.6.

Q1, Q2 and Q16 were answered explicitly by the user (details in the notes under the table). Q3-Q15, Q17, Q18 and Q20 are the recommended answers below, accepted by the user. Wherever this SDD says "proposed" or "recommended" for these, read "decided".

| # | Question | Resolved (user-approved) |
|---|---|---|
| Q1 | NPC ships are not selectable today (#40). How does #56 get NPC targets? | **User-approved:** build the whole NPC path in #56 (forced tier, reserved slot, bounds, `GetTargetObjectRef`) and test it through a smoke-only selection hook; players get ship targets when #40 lands (its own grill). Player-visible in #56: bodies and dropped targets |
| Q2 | "Same size as the radar": square of the radar's width, or the radar's whole box (about 210 x 250 at the reference)? | **User-approved** (the user was offered stacked-above-the-radar and next-to-target-info alternatives and chose this): panel to the LEFT of the radar, bottom-aligned with the radar, hologram overlay look like the other windows. Square, side `2 x RADAR_RADIUS_PX x s` (315 px at 1080p), bottom on the radar's label line, 16 px gap |
| Q3 | Panel in other HUD states | Follows the flight HUD (hidden in menus, warp, HUD hidden); hidden on the jump map; no capture while hidden |
| Q4 | The forced mesh tier also shows in the main view (a sub-pixel mesh when far, instead of #54's hidden ship) | Accept (one selected ship; no main-view-only path exists per instance) |
| Q5 | The target ship's flame and puffs in the panel (main-view gates zero them when far) | In scope (part 56j): for the selected ship only, gates use the larger of main and panel focal, ribbon fed regardless of the main frustum. Result: glow, puffs and flame up to 115x; above 115x sharp glow and puffs but the ribbon flame only as a soft magnified glow (a sharp flame there would need a dedicated flame primitive, not proposed) |
| Q6 | Eye point | The ship's centre with the player's own ship, plume and dust hidden from the captures (a telescope on the hull) |
| Q7 | World-space overlays in the picture | Hidden: orbit lines, lane tunnels, lane lines, hologram proxies, space dust |
| Q8 | Above 115x: background from a magnified 1 degree eye pass (soft limbs, stars hidden above magnification 2, Sun glare not over the target, occluder masks for bodies only, no ring or atmosphere masks) | Accept: honest to the precision the engine allows, flicker free |
| Q9 | Neighbouring ships use the main view's tiers in the panel (a nearby ship hidden in the main view is missing in the panel) | Accept, keep the TECH_DEBT item for neighbours |
| Q10 | Target under 1 panel px beyond the clamp: "true sub-pixel dot or nothing" | Nothing (the near pass is skipped; a sub-pixel mesh without AA would pop), tag "< 1 PX" |
| Q11 | Target without a visual | Aim and zoom by its radius (zoom 1 without one), show the honest view, tag "NO VISUAL" |
| Q12 | A body's bounding diameter | The registry radius (the disc fills the panel; rings and atmosphere overflow) |
| Q13 | FOV readout format | Three significant digits in deg / arcmin / arcsec ("1.15 deg", "6.88 arcmin", "0.0360 arcsec"); alternative: degrees only ("0.0000100 deg") |
| Q14 | Zoom readout format | "3.7x", "37x", "9981x", "12.3Kx", "457Kx", "6.00Mx", "MAX" |
| Q15 | Per-preset capture table | Low 0.5 at 15 Hz, Medium 0.75 at 20 Hz, High 1.0 at 30 Hz, Epic and Cinematic 1.0 every frame; refresh by time buckets |
| Q16 | Cost gates at 1920x1080 Epic | **User-approved:** GPU 0.35 ms single / 0.50 ms split, render thread 0.40 ms, game thread 0.05 ms, NPC delta 0.01 ms; records at 720p, 1440p, 840 px |
| Q17 | Panel orientation | Up = the main camera's up (the picture turns with the screen) |
| Q18 | Overlay look | Hologram card frame (the D15 corner ticks, D1), 6 % scanlines every 3 px, the hologram sweep, 8 % edge darkening, 0.2 s draw-in / draw-out; the picture's effects scaled by the HUD effects slider, the frame (pad, anim, backing) by the hologram menu strength like every HUD card (D3, 2026-12-04); no colour tint |
| Q19 | (Not open: D2 already allows a debug / profiling cvar.) `sol.TargetZoom`, default 1, is used as allowed | - |
| Q20 | Near-pass field `NEAR_PASS_FOV_DEG` | 1.0 degree (split at 114.6x, stand-off 114.6 r, 1.97 km for the hull, margin 17x at 840 px) |

## 13. Change log

- 2026-12-05: part 56g-2b (user decision D of 2026-12-05, built and smoked, not committed): the panel moved directly
  above the radar at full size, one 16 s gap above the radar's avoid box, right edges aligned, top left snapped to whole
  pixels; the left-of-radar formula and table deleted; `SOLRadar::ScreenLayout`, `RectClearancePx`; zero overlap with
  every HUD card measured at 720p, 1080p, 1440p and 4K with a five-line info card (4.2, 4.11 "As built (part 56g-2b)").
  The gap stays 16 s: the info card clears the panel by 0.5 s before the snap, so the user's gap rule did not fire.
- 2026-12-06: part 56g-2b review fixes (user decision of 2026-12-05, not committed): `PANEL_GAP_PX` 16 -> 14 (at least
  2.5 UI px to the five-line info card over every height 540..4320, measured 2.5-3.0 UI px at five sizes); the panel's
  side drawn as the capture's whole-pixel side (`PanelScreenSidePx`) with every edge on a whole pixel, right edge and
  top as the anchors, the radar gap now the gap less under 1.5 px or plus under 0.5 px; 1600x900 added to the table and
  the smoke; the smoke requires 2 UI px to the info card; lane-label avoidance of the panel noted as not exercised.
- 2026-12-07: gap returned to 16 under #61 (SDD 61 D9, part 61d): `PANEL_GAP_PX` 14 -> 16 once #61 moved the info card to
  75 (the reason for 14 was gone); unrounded panel top `ClipY - 492.5 s`; panel rows, constants pin and `PanelClearance`
  pins updated (4.2, 4.11, 4.12).

- 2026-12-05: part 56g review fixes and user decisions D1-D3 (built and verified, not committed): 4.2 says corner ticks
  (D1) and splits the strengths (frame on the menu strength, picture effects on the HUD slider, D3; Q18 row too); D2:
  another target replays the draw-in, the picture fades in and out with the frame, a re-select during the draw-out keeps
  it (`StepPanelDrawIn`, `StepPanelPicture`, `FSOLZoomCaptureState::Held`; rule in 4.11); the backing scales with
  1 - the picture's opacity (F1); the shape layer holds the picture material weakly (F5); no avoid box without a panel
  under the Canvas fallback (F6); `OutputLinear` note; for 56h, the stale plan on a degenerate frame and the open
  `sol.TargetZoom 0` draw-out question (4.8).

- 2026-12-04: part 56g (HUD panel: layout, frame, picture) built, not committed: the picture as a shape-layer brush,
  `bCaptureCurrent`, the frameless card frame without fill or sweep at exactly `PanelRect`, the 0.2 s draw-in /
  draw-out, the avoid box, hidden per Q3 (4.11 "As built (part 56g)"); smoke `-SOLSmokeTargetZoom -SOLZoomHud`.

- 2026-12-04: part 56f cost gate ACCEPTED by the user on the deterministic scoped cost (0.0073 ms inside the NPC timer,
  4.7 measured cost); the whole-timer delta is unresolved within noise (TECH_DEBT).
- 2026-12-04: part 56f review fixes: NPC ships framed by the plain hull (user decision; the plume mesh sets only the
  drawn extent), the float budget staging kept (user decision) with a regression test and the hysteresis ulp step, the
  zoom target's pool mesh pulled in like a body beyond 1,000,000 km (render scale to the resolver), the slot reserved
  only for a live target in space (4.6, 4.7 as built).
- 2026-12-03: part 56e review fixes: explicit `OutputLinear` (the dead `SOURCE_IN_LINEAR_SPACE` branch removed; 56g
  draws a Slate brush), G vision on the panel (D9; captures ungraded, the grade on the composite), the eye pass's
  exposure in its own settings from the engine default bias, the near pass's missing pre-exposure explained, lens
  flares and grain off, proxy custom data without a render-state rebuild on capture frames, the default texture, the
  drops rule made switchable; the user chose never hide (D10, companions issue #59).
- 2026-12-02: part 56e (second hand-back): `M_SOLTargetZoomPanel` and its script, `-SOLSmokeTargetZoom`; the read-back
  found the near scene colour unexposed, so `NearExposureScale` is now the world's exposure per capture (4.5.6); alpha
  polarity, composite, display curve and occluder cut confirmed by pixels.
- 2026-12-02: part 56e (first hand-back) built `ASOLTargetZoomCapture`; as-built notes and engine findings in 4.5.6
  (coverage by the near pass's inverted scene-colour alpha, eye pass final colour HDR without tone curve, both
  pre-exposed by view states; exact placement past the rotation tolerance; RequestPanel gating; proxy and drop hiding).
- 2026-12-02: part 56d built the resolver (`TargetZoom/SOLTargetZoomTargets`) and the drawn-extent clip; as-built notes
  in 4.6 (giant placeholder hidden, near cloud layer not a primitive, ring far field only, dropped-target proxy and NPC
  pool mesh pending 56e / 56f) and the clip formula in 4.5.2. `PlanZoomPasses` gained `drawnRadiusM` (contract Z3).
- 2026-12-02: part 56c result recorded in 4.4: GO, 66 of 66 cases (64 PASS, 2 ACCEPTED-LIMIT). The user accepted the
  1000x limb flicker at both capture sizes as an engine float32 limit (waiver capped at one sample, 0.07; TECH_DEBT).
  Finding for 56e: the scene component drops rotation changes under 1e-4 degrees, which gives the run's worst residual
  step (0.0865 px at 840 px, minimum FOV, tangential).
- 2026-12-02: all open questions resolved, user-approved: Q1 (NPC path built now, smoke-only selection hook), Q2 (panel left of the radar, bottom-aligned, radar's width, 16 px gap, hologram look; *moved above the radar in 56g-2b*), Q16 (gates GPU 0.35 / 0.50 ms, render thread 0.40 ms, game thread 0.05 ms, NPC update 0.01 ms, records at 720p / 1440p / 840 px) and Q3-Q15, Q17, Q18, Q20 as recommended. Section 12 retitled, plan and contract aligned.
- 2026-12-02: drafted from the user's D1-D8 (grill-me), D3a / D4a amendment the same day (minimum FOV 0.00001 deg, FOV
  readout), a code survey at HEAD `9ca1de1` and an engine check of `USceneCaptureComponent2D` (FOV clamp, float
  projection). Q1-Q18 and Q20 open. No SDD index list exists in `Docs/SDDs/README.md`, so none was added.
