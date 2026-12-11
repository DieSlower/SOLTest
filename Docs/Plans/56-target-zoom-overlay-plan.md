<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Plan 56: Target zoom overlay

**Issue:** [#56](https://github.com/DieSlower/SOLTest/issues/56) (In progress in [`STATUS.md`](STATUS.md)). SDD:
[`SDDs/56-target-zoom-overlay.md`](../SDDs/56-target-zoom-overlay.md). Test-first contract:
[`56-target-zoom-overlay-contract.md`](56-target-zoom-overlay-contract.md).
Status: **in progress, parts 56a-56g-2b built and committed (remaining 56h-56n below); drafted 2026-12-02** from the user's D1-D8 (D3a / D4a amended the same day: minimum FOV 0.00001 degrees, FOV
readout). **All open questions are resolved (SDD 56 section 12, 2026-12-02, user-approved)**: Q1 = NPC path built now with a smoke-only selection hook, Q2 = panel left of the radar bottom-aligned (moved directly above the radar in part 56g-2b, gap 14 then, 16 again since 2026-12-07 under #61), Q16 = the cost gates, Q5 = part 56j in scope, the rest as recommended. **Part 56c was a go / no-go gate and passed (GO, `106c149`).**
**Persistence: none planned.** `SAVE_VERSION` 13 and `KEY_BINDING_LAYOUT_VERSION` 10 stay (D2: no key, no setting). A
part that finds it needs a saved value stops and reports; a schema change needs the user's approval.

**Every brief repeats:** the pixel rule (thresholds in 1080p reference px or the panel's device px, quality scales pixel
thresholds, resolution and refresh, never distances or counts; distance only as a derived figure; the NPC mesh pool
(`MeshBudget` 32, pool 256) and the Mid budget are hard limits, reported when they bind, never the LOD rule); the zoom
is a field-of-view rule (fill the bounding sphere, clamp `[90 deg, MIN_FOV_DEG 0.00001 deg]`); no capture narrower than
`NEAR_PASS_FOV_DEG` 1 degree (SDD 56 4.4); captures fixed in world space, never attached to the target; no temporal AA
in the captures; honest occlusion and glare (no unoccluded special case); no speed-of-light delay (deliberate); delete
temporary screenshots, read-back dumps and scratch files by exact path after use; no AI attribution in commits, PRs or
code, never the project docs filename in code comments; the file banner and comment rules of `Docs/STYLE_GUIDE.md`;
asset paths only in `SOLConstants.h`; check `Docs/TECH_DEBT.md` for the files touched (the #54 main-camera pixel rules
item, the radar contact sort, the NPC AI tiers, the per-hull plume placement cost); a decision the user has not made is
stopped and reported, never taken.

## Parts

Each part is built by its own subagent (context under about 35 %; a fresh one continues from the SDD, this plan and
the notes if it runs over), reviewed where it changes production code, full suite green (`Tools\RunTests.bat`),
`graphify update .`, metrics refreshed (`Tools\UpdateMetrics.bat`) and committed and pushed on `master`
(`Issue #56: Part 56x - ...`) with `STATUS.md`, `Docs/PROJECT_METRICS.md` and `README.md` in the same commit. Models and
efforts follow the project table; every dispatch states its `model` and `effort`.

### 56a: tests first (separate author) and stubs

1. Test author (`opus`, high, **contract only, no implementation shown**): `Source/SOLTest/Tests/TargetZoomTest.cpp`,
   cases Z1-Z15 (`SOLTest.TargetZoom.*`), constants by name.
2. Stubs (`sonnet`, medium): `Source/SOLTest/TargetZoom/SOLTargetZoomMath.{h,cpp}` with every contract signature and stub
   bodies (default structs, 0, false, empty append); the `SOL::TargetZoom` constants and `SOL::HudGeometry::HUD_MARGIN_PX`
   in `SOLConstants.h` (the HUD's file-local copy replaced by it, same value).
3. `Tools\RunTests.bat -Build -Filter SOLTest.TargetZoom`: every case fails for the right reason (a wrong value), none for
   a build error; Z15's constants may already pass. **No commit** (red suite): committed with 56b.

### 56b: pure math, formatting, layout and quality rules

Agent: `opus`, high (numerics, formats).

1. Implement every function of `SOLTargetZoomMath` per the contract (double throughout, explicit NaN and infinity
   guards, the flags from the clamp branches, the cancellation-free occluder forms, no allocation; the text functions
   append to the caller's buffer like `SOLHudFormat`).
2. Green `SOLTest.TargetZoom`, then the full suite. Nothing is wired.
3. Adversarial review (fresh `opus`, xhigh, report only) of the math; fixes; full suite; commit 56a's tests and stubs
   with this part.

### 56c: precision experiment (GO / NO-GO gate)

Agent: `opus`, high (engine reading, rendering, measurement). Editor started by the Rider run configuration for
unreal-mcp if needed; `-game` runs for the measurement; bring the editor to the front for runs, minimize after.

1. Read the engine's LWC vertex path (`LocalVertexFactory`, `TransformLocalToTranslatedWorld`, the scene-capture view
   setup in `SceneCaptureRendering.cpp`) and confirm or correct SDD 56 4.4's float assumption; report.
2. Build the minimal two-pass capture as a smoke rig, `-SOLSmokeTargetZoomPrecision` (Shipping-guarded, in
   `TargetZoom/SOLTargetZoomSmoke`): a dedicated cone-hull `UStaticMeshComponent` at scripted universe positions moving
   at 10 km/s against the player, fixed attitude, the player crossing a 10 km render-origin rebase in every case; the eye
   and near captures placed with `PlanZoomPasses` and `ZoomCameraRotation`; temporal AA off. No targeting, no HUD, no NPC
   subsystem changes.
3. Cases (SDD 56 4.4): 1x, 100x, 200x, 500x, 1,000x, 10,000x (172 km), 6,000,000x (103,400 km), the minimum FOV
   (197,481 km) and 400,000 km, at a 315 px capture (1920x1080) and an 840 px capture; 120 consecutive captures each,
   read back (`ReadPixels` on the game thread after a flush, smoke only): intensity centroid and four sub-pixel edge
   crossings. A rotating-hull case and the background checks (a planet limb behind the target, an occluding moon with the
   analytic disc).
4. **Pass (SDD 56 4.4):** each frame judged against a double-precision CPU prediction through the frame's camera. Radial
   motion set (along the line of sight plus the rebase, true picture constant): every frame-to-frame centroid and edge
   change at most 0.1 px. Radial and tangential (10 km/s across) sets and the rotating hull: the residual against the
   prediction changes at most 0.1 px frame to frame, the centroid within 0.5 px of the predicted bounds centre (the
   hull's own centroid offset removed), the filled silhouette within 1 px of the predicted extent. A limb fixed relative
   to the line of sight flickers at most 2 % of its contrast (a moving limb judged against its prediction); the occluder
   cut within 0.5 px of the analytic limb.
5. **Fail: STOP.** Report the table of measurements and the suspected source to the user; no further part starts. Pass:
   record the table in SDD 56 4.4 and here; keep the rig (the live jitter test in 56k reuses its read-back); commit.
   Temporary dumps deleted.
   **Result (2026-12-02): GO.** 1920x1080, 66 cases, 120 frames each, 644 s: 66 of 66 passed, 64 PASS and 2
   ACCEPTED-LIMIT. Full table, root cause and finding in SDD 56 4.4. Worst values against the limits:

   | Measure (limit) | 315 px | 840 px | Where |
   |---|---|---|---|
   | Radial raw centroid / edge step (0.1 px) | 0.0015 / 0.0014 | 0.0008 / 0.0020 | radial |
   | Residual step (0.1 px) | 0.0346 | **0.0865** | tangential 6Mx, MAX, 400,000 km (rotation tolerance) |
   | Centroid offset (0.5 px) | 0.135 | 0.318 | rotating |
   | Extent error (1 px) | 0.241 | 0.423 | rotating / tangential |
   | Limb flicker (0.02) | 0.0586 (accepted) | 0.0618 (accepted) | limb 1000x; limb MAX 0 |
   | Occluder cut / disc (0.5 px) | 0.167 / 1.3e-07 | 0.181 / 4.3e-07 | occluder eye 100x / split |

   - The first full run failed `limb/1000x/315` (0.058) besides the already-waived `limb/1000x/840`. The user accepted
     the 1000x limb flicker at both sizes as an engine float32 limit whose value depends on rebase timing
     (`PRECISION_ACCEPTED_LIMB_LABEL`, cap `PRECISION_ACCEPTED_FLICKER_LIMIT` 0.07, `Docs/TECH_DEBT.md`); no other case
     or limit changed.
   - Carried to 56e and 56k: `USceneComponent` keeps the old rotation when a change is under 1e-4 degrees, so at the
     minimum FOV the capture lags up to 1.69e-6 rad (the 0.0865 px residual, a 14 % margin at 840 px). The capture
     actor must make every rotation change apply, and the live jitter test checks the camera angle.
6. From the 56b review (L1): the MAX case must sit beyond 197,484 km, or take its distance from `HullBounds` (the real
   cone hull radius 17.2336879 m puts the fill boundary at 197,483,517 m, past the contract's 197,481 km for r 17.2335).

### 56d: target resolver and bounds

Agent: `opus`, high (several modules).

1. `Targeting/SOLTargetable.h`: `virtual FSOLObjectRef GetTargetObjectRef() const` (default none);
   `USOLDroppedTargetTargetable` returns `{DroppedTarget, slot}`.
2. `TargetZoom/SOLTargetZoomTargets`: `FSOLZoomTarget` and the resolver from the selected candidate (bodies by index,
   targetables by object ref): name, `SOLActionTable::TypeName`, universe position and velocity, true radius (`HullBounds`
   for hulls and dropped targets, the registry radius for bodies, `RadiusM` otherwise), render centre and radius
   (`ComputeBodyRenderPlacement` / `ComputePointRenderLocationCm`), the dedicated primitive list (accessors added on
   `ASOLBodyVisuals`, `ASOLGasGiantVisuals`, `ASOLRingVisuals`; the NPC pool component comes in 56f), `bHasVisual`.
3. Tests (test-after, the resolver's pure parts) and re-validation of `SOLTest.Targeting.*`; full suite; review; commit.
4. From the 56b review (M1, decided design note in SDD 56 4.6): `FSOLZoomTarget` also carries a drawn-extent radius =
   max(registry radius, ring outer radius, shell radius), and `PlanZoomPasses` gains a clip radius argument (a contract
   change with its tests) so the near clip never cuts rings (Saturn's outer ring is 2.35 radii) while framing stays at
   the registry radius.

**Progress (2026-12-02, built, not committed yet; the main session commits after the review):**
- Step 1 done: `ISOLTargetable::GetTargetObjectRef` (default none; `ESOLObjectKind` / `FSOLObjectRef` moved to
  the leaf header `Interaction/SOLObjectRef.h`, which `SOLTargetable.h` and `SOLActionTable.h` include); `USOLDroppedTargetTargetable` returns `{DroppedTarget, slot}` while bound to a slot,
  liveness stays `IsTargetAlive`. `USOLTargetingSubsystem` gained `GetBodyCount` and `GetCandidateTargetable`.
- Step 2 done: `TargetZoom/SOLTargetZoomTargets.{h,cpp}`: `FSOLZoomTarget`, pure helpers (`CandidateObjectRef`,
  `ObjectType`, `MeshBoxFromBounds`, `TargetBounds`, `GasGiantShellRadiusM`, `DrawnExtentRadiusM`, `AddPrimitive`),
  `FSOLZoomVisualSources` (`USTRUCT`, built once by `BuildVisualSources`), per-frame `ResolveCandidate` /
  `ResolveSelected` (no allocation). Accessors: `ASOLBodyVisuals::GetBodyMesh`, `ASOLGasGiantVisuals::GetBodyIndex`,
  `ASOLRingVisuals::GetPlanetIndex` / `GetOuterRadiusM` / `GetFarFieldComponent`, `ASOLCombatVisuals::
  GetTargetStaticMesh` / `TargetInstanceScale` (the instance scale formula moved there, used by `UpdateTargets`).
  Constant `SOL::TargetZoom::MAX_TARGET_PRIMITIVES` 4 (hard capacity). As-built differences in SDD 56 4.6.
- Step 4 done: `PlanZoomPasses(D, half, r, drawn, ...)`, clip `1.5 x max(r, drawn)`; contract Z3 and SDD 4.5.2
  updated; the 56c smoke passes the hull radius twice (unchanged behaviour).
- Step 3: tests are test-after (labelled): `Tests/TargetZoomTargetsTest.cpp` (`SOLTest.TargetZoomTargets.*`, 6 cases
  including a world case for bodies, a giant, a kindless and a dropped target), `SOLTest.TargetZoom.PassPlan` extended,
  `SOLTest.Targeting.TargetableObjectRefNoneByDefault` and `.DroppedTargetObjectRef` added. Results: `SOLTest.TargetZoom`
  25/25 (with `TargetZoomTargets` and `TargetZoomReadback`), `SOLTest.Targeting` 15/15, `SOLTest.GasGiantVisuals` 5/5;
  full suite 2254 run, 0 failed (one pass with an unrelated HTTP-timeout warning in `Npc.TunnelFarField.NoPopsAlong`).
  Re-validation: grep of every test file for the changed symbols (`PlanZoomPasses`, `ISOLTargetable`, `NEAR_CLIP_RADII`,
  `TargetInstanceScale`) finds only `TargetZoomTest.cpp` (Z3: old rows now pass drawn = r, unchanged values) and the
  `TargetingTest.cpp` fake targetable (the new default is additive); the other Targeting cases test pure picking math.
  Adversarial review fixes applied (2026-12-02): mesh framing radius = min(box half diagonal, bounds sphere x max
  |scale|) and a same-size no-mesh fallback (user decision: a 10 m target frames 10 m); no target for a non-finite
  position or a body index outside the body count; render radii exposed in metres (`RenderRadiusM`,
  `RenderDrawnExtentM`); `ensureMsgf` on a full primitive list (worst case 4 documented); `IsValid` on the actor
  sources; the leaf header above; tests added for `TargetInstanceScale`, non-body render scale and radius,
  `GetBodyCount` / `GetCandidateTargetable` / `ResolveSelected` (the bare Game world is a SOL game world through the
  project's default game mode) and the Saturn ring table extent. Results after the fixes: `SOLTest.TargetZoom` 27/27,
  `SOLTest.Targeting` 15/15, full suite 2256 run, 0 failed (the same unrelated HTTP-timeout warning). Remaining: commit.
- For 56e: call `BuildVisualSources` after the game mode spawned the visuals actors (their `BeginPlay` sets the body
  indices; it resets the struct, so set `DroppedTargetProxy` after it); `PlanZoomPasses` takes D and the radii in
  metres: either render metres (the resolver exposes `RenderRadiusM` / `RenderDrawnExtentM`, with D from the render
  centres in cm / 100) or true metres for all three, never raw cm; the near cloud layer is not a primitive (decide its
  show-flag handling).
  Ring actors are not spawned in any test (no precedent); the ring branch of the resolver is covered by review and the
  ring table data test only.

### 56e: capture actor, passes and composite

Agent: `opus`, high (rendering, engine source first).

1. `TargetZoom/SOLTargetZoomCapture` (`ASOLTargetZoomCapture`), spawned by the game mode: two
   `USceneCaptureComponent2D` (absolute transforms, `bCaptureEveryFrame` false, show flags per SDD 56 4.5.5), two
   transient FP16 render targets sized by `CaptureSidePx`, `TG_PostUpdateWork` tick, `CaptureSceneDeferred` on capture
   frames; eye at the ship, near pass ShowOnly the target's primitives, the split eye pass hiding them; the hidden lists
   of 4.5.3 (own ship, plume, dust, orbit lines, tunnels, lane lines, hologram proxies); occluder discs for the bodies
   (`OccluderDisc`, at most `MAX_OCCLUDERS`, nearest first); the star field hidden from the eye pass above
   `STAR_MAX_MAGNIFICATION`. Everything bound in `BeginPlay` unbound in `EndPlay`, no per-frame allocation.
2. `M_SOLTargetZoomPanel` by an asset script (`Tools/`, editor closed, `-SOLRebuild -SOLOnly=`): eye-pass magnification,
   near-pass coverage, the occluder signed distance (cancellation-free form), the overlay effect (scanlines, sweep, edge
   darkening, strength parameter), path in `SOLConstants.h`. The coverage mechanism (alpha or `SCCM_Composite`) chosen
   from engine source and reported.
3. The dropped-target proxy (SDD 56 4.6): one `UStaticMeshComponent` owned by the capture actor, same mesh, material and
   custom data as the instance, double transform, visible in scene captures only; placed only while a dropped target is
   selected, and the resolver's dropped-target primitive list points at it.
4. Developer cvar `sol.TargetZoom` (name in `SOLConstants.h`).
5. Smoke (start of `-SOLSmokeTargetZoom`): a planet, the Sun and a dropped target at 172 km render; capture sizes per
   preset; nothing captures without a target. Full suite; review (fresh `opus`, xhigh, report only); fixes; commit.
6. From the 56b review (M1): the near clip uses 56d's drawn-extent radius, the zoom the bounding radius.
7. From the 56b review (L6): occluders are picked by pixels first (only discs that reach the panel, `EdgeDistancePx`
   under the panel's half diagonal) and then capped at `MAX_OCCLUDERS`; the cap of 4 is a hard limit (material inputs),
   reported in the stats when it binds, never the LOD rule.
8. From the 56b review (L8): build `OccluderDisc`'s `eyeToBodyM` from universe doubles (true metres, like the target
   distance), not from float render-space locations; `PlanZoomPasses` takes `D` and `r` in the same space.

**Progress (2026-12-02, first hand-back, not committed; the main session commits after the review):**
- Done: step 1 (`TargetZoom/SOLTargetZoomCapture.{h,cpp}`, `ASOLTargetZoomCapture` spawned by `ASOLGameMode::StartPlay`,
  exposed as `GetTargetZoomCapture`), step 3 (the proxy), step 4 (cvar `sol.TargetZoom`, a `TAutoConsoleVariable` with
  the name from `SOLConstants.h`), steps 6-8 (near clip from the drawn extent, occluders pixel-first then capped, eye
  to body from universe doubles). Engine findings, the coverage choice and the as-built design: SDD 56 4.5.6.
- Gating: captures run only while `RequestPanel` was called this frame or the last (the HUD from 56g, the smoke now),
  so normal play has no capture cost until 56g draws the panel.
- Tests (spec-first: written before the helper bodies from SDD 56 4.4 finding, 4.5.4, 4.9 and Q10; no separate red run):
  `Tests/TargetZoomCaptureTest.cpp`, `SOLTest.TargetZoomCapture.*` (PlaceExact incl. the engine tolerance and the
  near-pole case, OccluderSet, OccluderFrames, NearPassRule, ForcedCapture). The first run failed PlaceExact on the
  angle metric (`FQuat::AngularDistance`'s acos floor, about 2e-8 rad; SDD 56 4.5.6): `RotationAngleRad` added and
  asserted. Results: `SOLTest.TargetZoomCapture` 5/5; full suite 2261 run, 0 failed.
- After that run: eye adaptation show flag kept on (pre-exposure needs it, SDD 56 4.5.6), `NearExposureScale` panel
  parameter (1), Q10 judged on the requested panel side, `AppliedAngleRad` measured at the start of the next tick,
  TECH_DEBT entry for the player's ribbon flame in the eye pass. **The capture path of `Tick` has not run yet** (no
  caller of `RequestPanel` before the smoke); the smoke must also cover `RequestPanel` without a target and a line of
  sight near render +-Z. Results after these changes: full suite 2261 run, 0 failed (one pass with the unrelated
  HTTP-timeout warning in `Npc.TunnelFarField.NoPopsAlong`).
- **Remaining (second hand-back):** step 2 (`Tools/UI/create_target_zoom_panel_material.py`, `M_SOLTargetZoomPanel`:
  eye sampled at `0.5 + (uv - 0.5) / Magnification`, composite `near.rgb + eye.rgb x near.a` (near.a = transmittance,
  the engine's own premultiplied blend), occluder discs (`OccluderN` = dir x, dir y, edge px, radius px in capture px,
  y down; `OccluderSignedDistancePx`'s cancellation-free form) zeroing the near layer and setting the transmittance to
  1 inside, one display curve for both layers, the overlay effect; parameter names `SOL::TargetZoomPanelParams`) and
  step 5 (`-SOLSmokeTargetZoom`, Shipping-guarded, documented in ARCHITECTURE: a planet, the Sun and a dropped target at
  172 km render; capture sizes per preset; nothing captures without a target or without `RequestPanel`; read a flat
  emissive back through each pass to confirm the near alpha polarity (1 = empty) and that both passes share the
  exposure; `GetState().AppliedAngleRad` at double rounding), then the full suite, the review and the commit.

**Progress (2026-12-02, second hand-back, not committed):**
- Done: step 2 (`Tools/UI/create_target_zoom_panel_material.py` -> `M_SOLTargetZoomPanel`, UI domain, translucent; Filmic
  port as the display curve; overlay constants `SOL::TargetZoom::PANEL_*`; new parameter names `EffectsStrength`,
  `Opacity` for 56g) and step 5 (`TargetZoom/SOLTargetZoomPanelSmoke.{h,cpp}`, `-SOLSmokeTargetZoom`, optional
  `-SOLZoomPanelDump=<folder>`, in ARCHITECTURE): 56 of 56 checks pass.
- Found by the read-back and fixed: the near scene colour arrives **unexposed** (a constant `NearExposureScale` of 1 was
  wrong as soon as the bias leaves 0): now `WorldExposureScale()` per capture (`SOLTargetZoomCapture::
  ManualExposureScale`, test `SOLTest.TargetZoomCapture.ManualExposureScale`, written after the finding: test-after).
  Also fixed in the capture actor: render targets clamp (`TA_Clamp`), the hidden-list capacity reserved from the real
  count on the first capture, a smoke-only quality preset override (`SetQualityPresetOverride`, not in Shipping).
- Confirmed by pixels: near alpha = transmittance (covered 0, empty 1); composite and occluder cut against the C++
  distance on every pixel; 0.18 grey -> 0.4612; overlay ratios; exact placement (applied angle <= 7.9e-17 rad, also
  0.05 degrees from render +-Z); capture side and rate per preset; no capture without a target or a request.
- Results: `SOLTest.TargetZoom` 33 / 33; full suite 2262 run, 0 failed (one pass with the unrelated HTTP-timeout
  warning in `Npc.TunnelFarField.NoPopsAlong`).
- Remaining for 56e: the adversarial review (fresh `opus`, xhigh), fixes, commit.

**Progress (2026-12-03, review fixes, not committed):**
- [1] `OutputLinear` scalar replaces the dead `#if SOURCE_IN_LINEAR_SPACE` (1 = linear for a Slate brush, the default;
  0 = display for Canvas / the smoke); 56g draws the picture as a Slate brush in the HUD shape layer (step 1 above).
- [2] (user decision) G vision applies to the panel: both captures hold saturation 1 and tint white in their own
  settings; the panel applies `VisionGrade(pawn G vision weight)` (tint, cos^4 vignette, AP1 saturation) to the
  composite every shown frame; `ASOLShipPawn::SetGVisionWeightOverride` (not in Shipping) for the smoke.
- [3] proxy `SetCustomData(..., false)`; the proxy is placed and its custom data pushed on capture frames only.
- [4] `ApplyPassExposure` writes the world's bias, manual method and physical camera off into the eye capture's
  settings (blend order verified); `WorldExposureBias` starts from `r.DefaultFeature.AutoExposure.Bias`; the near
  pass's missing pre-exposure explained from engine source (SDD 56 4.5.6).
- [5] lens flares off (show flag and intensity 0; grain intensity 0 too: both flags are fixed on in Shipping).
- [6] `T_SOLTargetZoomPanelDefault` (1x1 linear black, alpha 1) built by the panel script; 56g's draw rule recorded.
- [7] the smoke header's engine includes guarded; `SOLShipPawn.h` includes it only outside Shipping (a forward
  declaration is not possible: UHT defines `~ASOLShipPawn()` in the generated file, where `TUniquePtr` needs the
  complete type).
- [8] parameter FNames cached; textures set only when a render target is created; the near target allocated lazily;
  `CollectOccluders` on capture frames only; nits (unused member, script header and lambda comment, `Time` period,
  missing-material error, `ASOLCombatVisuals::GetTargetMesh`, `BodyMaterialParams::EMISSIVE_COLOR`, the dust cvar
  restored to its previous value, the volume assertions). Deferred to TECH_DEBT: `bHiddenInSceneCapture`, the
  occluder cap by coverage, the two G vision details, `M_SOLHudShape`'s same dead branch.
- [Drops] `ESOLZoomDropsRule`, a smoke-only override and the comparison (`-SOLSmokeTargetZoom -SOLZoomPanelDump=`);
  from the contact sheet the user chose **never hide** (SDD 56 D10), now the shipped default; sharp companions are
  issue #59.
- Tests (test-after, written by the implementer against the SDD text): `SOLTest.TargetZoomCapture.
  ManualExposureScale` extended (the base bias), `VisionGrade` and `DropsRule` new. Results: `SOLTest.TargetZoom`
  35 / 35; full suite 2264 run, 0 failed (the unrelated HTTP-timeout warning in `Npc.TunnelFarField.NoPopsAlong`); `-SOLSmokeTargetZoom` 67 / 67 (the first run's one failure was a meaningless
  check, the eye pass of a split Mars being black space; dropped, the "G vision 1" parity run covers it).
- Remaining for 56e: commit.

### 56f: NPC forced mesh tier and reserved pool slot

Agent: `opus`, high (Mass processors, budgets).

0. **Feasibility read first (stop and report if neither works):** read `USOLNpcTierProcessor` Evaluate / Select /
   Collect (chunk archetypes per AI tier, `SOLNpcScale::IsFarChunkActive`, the wake keys) and `ASOLNpcVisuals` pool
   placement; choose between promoting a Far target to Mid (SDD 56 4.7 item 2) and the fallback (the reserved pool
   component placed from the ship's rail in double, the entity left Far); report the choice and its expected cost.
1. `USOLNpcSubsystem::SetZoomTargetNpc(int32)` and `GetZoomTargetPoolComponent()`; the tier processor: the forced ship
   evaluated every frame (temporal cull exempt), kept out of the budget distances, AI tier at least Mid (or the fallback
   of step 0; the Mid budget minus one when promoted), render tier Mesh; mesh radius budgeted with `max(0, min(MeshBudget - 1, 256 - 1))`
   slots for the others; the target's pool slot first in its faction order; the stats overlay marks the reserved slot.
2. A smoke-only selection hook (Q1): `-SOLSmokeTargetZoom` registers a test targetable that returns `{Ship, NpcIndex}`
   (Shipping-guarded), so the NPC path runs without #40.
3. Smoke: a target at 17 km, 172 km and 197,481 km (Far: promoted or rail-placed per step 0) gets its pool mesh every frame; with 500 ships in a
   battle and `MeshBudget` 32 the target is never denied, the others hold 31; release on clear. Re-validate the NPC tier
   and budget tests (`SOLTest.NpcScaleMath.*`, `SOLTest.Npc.*`), `-SOLSmokeNpcPixel`, `-SOLSmokeNpcTraffic`; NPC update
   delta with a forced Far target at most 0.01 ms (A/B). Review; fixes; commit.

**56f progress (2026-12-04):**
- **Step 0 decision: the fallback, as a hybrid.** A Far target stays Far and is placed from its rail in double. A
  Mid or Full target stays in the CPU list with its render tier forced to Mesh. Promotion was rejected because
  `SelectChunk` and `LaneShipAiTier` demote every frame, and a CPU-tier ship holds its lane slot's blocks and keeps
  its column active (`mSlotCpuShips`, `mColumnCpuShips`). The parked-bucket ensure and the Far chunk cull are also in
  the way. Reasons, design and expected cost are in SDD 56 4.7 "Step 0 decision" and "As built".
- **Step 1 built:**
  - The subsystem: `SetZoomTargetNpc`, `GetZoomTargetShip`, `GetZoomTargetCpuIndex`, `SetZoomTargetPoolComponent` (now
    `SetZoomTargetPlacement`, review fixes below),
    `GetZoomTargetPoolComponent`, `GetZoomTargetPlacedNpc` and `GetShipPositionM`, with `mNonLaneEntities` so every NPC
    index maps to its entity.
  - The tier processor: `FFrameInputs::ZoomState`, one address range test per chunk, an Evaluate split, a Select
    force to Mesh and the Collect index.
  - `SOLNpcScale::ZoomMeshBudget`, and `SOL::NPC_MESH_POOL_SIZE` moved to `SOLConstants.h`.
  - The visuals place the target first in its faction's order. The stats line shows "(1 zoom)".
  - The resolver frames a ship by its pool mesh's `HullBounds`, in the same frame as the placement.
  - The capture sets the target every shown tick and clears it in `Release`.
- **Step 2 built:** `USOLZoomNpcSmokeTarget` and `FSOLTargetZoomNpcSmoke` (`-SOLSmokeTargetZoom -SOLZoomNpc`;
  `-SOLZoomNpcAB` for the 1M A/B), with registration in the smoke only (not in Shipping).
- **Tests:** `SOLTest.NpcScaleMath.ZoomMeshBudget`, `SOLTest.NpcStatsText.OverlayZoomMark` and the ship cases of
  `SOLTest.TargetZoomTargets.Bounds` (the old "Ship: snapshot radius with a box" case was replaced). Honest status:
  they were written by the implementer itself (not by a separate agent against the spec, as the TDD rule asks),
  before the code, but never run red (the build was mid-edit). The tier, visuals and resolver wiring are covered by the
  smoke (test-after; no Mass unit test).
- **Step 3 smoke `-SOLSmokeTargetZoom -SOLZoomNpc`: 26 / 26.** The run uses RenderHysteresis 0, so the budget is exact.
  At the default hysteresis 0.1 the first run showed 27-28 others, so the claim for default settings is "at most 31".
  Only battle ships were targeted. A lane ship (in space, docked, parked), a dead Full target and a target beyond
  1e6 km were not exercised.
- Re-validated: `SOLTest.NpcScaleMath` 36 / 36, `SOLTest.NpcStatsText` 12 / 12, `SOLTest.Npc.` 33 (1 known warning,
  `TunnelFarField.NoPopsAlong`), `SOLTest.TargetZoomTargets` 8 / 8, `SOLTest.TargetZoom` 35 / 35,
  `SOLTest.TargetZoomCapture` 8 / 8.
  - Smokes: `-SOLSmokeNpcPixel` 20 / 20, `-SOLSmokeNpcTraffic` 21 / 21, `-SOLSmokeTargetZoom` (56e panel) 67 / 67.
  - Full suite: 2266 run, 0 failed (the same known warning).
  - The three new tests were written by this agent before the code but never run red; the build was mid-edit.
  - Battle at the centre without a target: 32 meshes, budget bound.
  - Target outside the mesh radius and target inside it: the target's pool mesh is drawn every frame (80 of 80) and
    the others hold exactly 31.
  - 17 km (Full), 172 km (Mid) and 197,481 km (Far, rail-placed, CPU index none): the pool mesh is drawn every frame
    (140 of 140) where the subsystem placed it. The resolver frames the ship by the mesh's box half diagonal, and the
    near pass covers the panel centre (coverage 1.0).
  - Release on panel hide, held again when shown, release on clear.
- **Pre-existing bug fixed (found by this smoke):** the budgeted radii were taken from the double distances, but
  Select compares the float `state.DistanceM`. The next ship could round in, one over the budget (33 meshes at
  `MeshBudget` 32 with hysteresis 0). Evaluate now stages the float distance.
- **Re-measurement after the lookup fix (2026-12-04, SDD 56 4.7 "Re-measurement after the fix"): INCONCLUSIVE, not a
  PASS.**
  - Setup: four A/B runs (800 pairs) and one A/A control (200 pairs), 1M ships, clock and player pinned.
  - Deterministic added work inside the timer: 0.0073 ms. The parts are the reservation's one cold lookup at 0.0047,
    three cache hits at 0.0008 and `UpdateZoomTargetShip` at 0.0018, each CI under +-0.0001 ms. Before the fix it was
    0.0145 ms.
  - NPC update delta: +0.0096 ms (95% CI +0.0024..+0.0169). The A/A control gives +0.0082 (-0.0061..+0.0229). The CI
    does not support a PASS, and tightening it would take about 50 runs.
  - The pool-mesh placement costs +0.016 ms outside the timer.
  - `slotRange` and `evaluateRange` keep their counters in registers (DLL disassembly).
  - Gate: ACCEPTED by the user (2026-12-04) on the deterministic scoped cost of 0.0073 ms; the whole-timer delta stays
    unresolved within noise (TECH_DEBT).
  - Remaining: review done, fixes applied; commit next.
- **First Insights measurement (2026-12-04, before the fix, history): the 0.01 ms gate FAILED.**
  - Five runs at 1M ships, clock and player pinned, analysed in two batches (600 and 400 ABAB block pairs).
  - The held Far target adds five cold Mass entity lookups and the rail work: +0.0145 ms in deterministic scopes inside
    the NPC timer, each CI under +-0.0001 ms. The FAIL rests on these.
  - The NPC update delta is +0.016 ms (95% CI +0.006..+0.026, straddling the gate). The A/A control gives +0.002
    (-0.011..+0.014) ms. The smoke's own check failed in 3 of the 5 runs.
  - Evaluate, Select and Collect do not change.
  - The visuals' pool-mesh placement costs +0.018 ms outside the NPC timer.
  - No target, against a HEAD worktree build: no regression within +-0.01 ms. The range lambdas are not inlined
    (TECH_DEBT).
  - Proposed fix (user's call): two lookups at most per held frame.
- **Earlier frame-level A/B (`-SOLZoomNpcAB`, 1M ships, a Far cluster ship, alternating 30-frame blocks, 1,620 frames
  per mode): could not resolve the gate (superseded by the Insights measurement above).**
  - Median NPC update deltas over eight runs: +0.0130, +0.0100, +0.0272, +0.0048, +0.0040, -0.0097, +0.0123 and
    +0.0423 ms (mean +0.0130).
  - The A/A control (`-SOLZoomNpcABControl`, no target in either mode) over five runs: -0.0074, -0.0101, -0.0351,
    -0.0030 and +0.0317 ms (mean -0.0048, spread about +-0.035 ms).
  - The net estimate is about +0.018 ms, but within the noise.
  - Isolated per-call timings of the target's game-thread work: rail point 0.04-0.10 us, rail motion 0.10-0.23 us,
    entity lookup plus rail 0.14-0.24 us, so the deterministic added work is about 1 us per frame.
  - The Collect phase delta in the smoke's stats (+0.004 to +0.008 ms) is the lookups and `UpdateZoomTargetShip`
    counted in that phase; the `Collect` trace scope itself does not move (Insights, above).
  - The always-on cost and the redraw were measured in Insights (above).
- **Finding for the review: hull framing radius.** The drawn pool meshes are the thruster plume meshes (SDD 51), whose
  bounds include the plume section. `HullBounds` of the drawn mesh therefore frames 19.8565 m (faction 0) and 22.8427 m
  (faction 1), not the placeholder 17.2337 / 16.9865 m in SDD 56 4.6. The faction 1 bounds centre also sits 2.5 m off
  the ship point. This follows the SDD wording ("the drawn hull's mesh bounds"). Whether to frame by the plain hull
  instead is the user's call.
- **Review fixes (2026-12-04, after the adversarial review):**
  - **Framing (user decision): the plain hull.** `SOLTargetZoomTargets::NpcHullFraming` frames by
    `PlainHullMeshes[faction]`'s bounds through the pool component at true scale (17.2337 m faction 0, 16.9865 m
    faction 1, whatever `sol.NpcPlumes` draws); the drawn extent comes from the drawn (plume) mesh (19.8565 m and
    25.3427 m measured, the latter with the 2.5 m centre offset), so the near clip never cuts the glow or puffs.
  - **Float budget staging (user decision: kept)** with a red-proven regression test, and the hysteresis ulp step in
    `BudgetedRadiusM` (review finding 6: the budget is exact for kept meshes too, also red-proven in its test).
  - **Beyond 1e6 km** the reserved mesh is placed through the bodies' placement (`BodyPlacement`, pulled in and scaled),
    and the resolver takes that render scale: at 1e7 km scale 0.123, at 1e8 km 0.0146, |centre| at most 1.17e11 cm (UE's
    limit 4.40e12 cm). The rendered proof is the near pass covering the panel centre at 1e7 km (6.1 capture px,
    coverage 1.0); at 1e8 km the hull is 0.61 px, the near pass is skipped (Q10) and there is no rendered
    confirmation. The smoke's aim check (0 px) only shows that the placement and the resolver agree from the capture
    eye. The plume material's look on the scaled mesh is unchecked.
  - **Reservation:** a dead, docked or parked target reserves nothing (no forced Mesh tier, no budget cut, not placed),
    decided once before Evaluate (`UpdateZoomReservation`, `SOLNpcScale::IsZoomSlotReserved`). `UpdateZoomTargetShip`
    takes the rail path only for a Far state. `mStats.Mesh` is documented (includes a CPU-tier target, excludes a Far
    one).
  - Smoke placement tolerance 2,000 -> 300 cm (measured 0.000 cm at the plain hull centre), one battle target per
    faction, framing expected from fixed values, new 1e7 km and 1e8 km rides with world-bound, render-scale and aim
    checks. The `const_cast` is gone, the multi-line function headers are single-line, the SDD 4.7 drift is fixed.
  - Recorded in `TECH_DEBT.md` (not done): `mNonLaneEntities` memory, the Mid to Far demotion snap. The old item "a Far
    target's mesh at true render cm" was removed (fixed).
  - **New tests in this round** (written by the fixing agent, after the code): `SOLTest.NpcScaleMath.BudgetFloatStaging`
    and `.BudgetKeepUlp` (each runs the old formula in the same test and asserts it admits b + 1, the red proof),
    `SOLTest.NpcScaleMath.ZoomIndexArithmetic` (entity table index, address range test, reservation rule) and
    `SOLTest.TargetZoomTargets.NpcHullFraming` (the real hull dimensions). The dead, docked and parked paths are
    covered only by the pure reservation test (the smoke runs with combat off and targets battle ships).
  - **Results:** `SOLTest.NpcScaleMath` 39 / 39, `SOLTest.TargetZoom` 36 / 36, `SOLTest.NpcStatsText` 12 / 12,
    `SOLTest.Npc.` 33 (1 known warning); full suite 2270 run, 0 failed (the same known warning).
    `-SOLSmokeTargetZoom -SOLZoomNpc` 43 / 43, `-SOLSmokeNpcPixel` 20 / 20, `-SOLSmokeNpcTraffic` 21 / 21,
    `-SOLSmokeTargetZoom` (56e panel) 67 / 67.
  - **The 0.01 ms gate:** FAILED before the lookup fix (+0.0145 ms from five cold entity lookups). After the fix
    (one lookup) it is INCONCLUSIVE: 0.0073 ms deterministic, with a whole-timer CI up to +0.0169 ms. See SDD 56 4.7.
- Remaining: the user's decision on accepting the gate at the re-measured cost, then commit.

### 56g: HUD panel (layout, frame, picture)

Agent: `sonnet`, medium (one class, existing kit).

1. `ASOLFlightHud::DrawTargetZoom`: `PanelRect` from the HUD's `mUiScale`. **Path decided in the 56e review fix:
   the picture is a Slate brush in the HUD's shape layer (`SSOLHudShapeLayer` paint, before its glow lines)**, as
   every existing HUD panel and material draw (backings `MakeBox`, shapes `MakeCustomVerts` with `M_SOLHudShape`;
   Canvas is used only for text), with the panel MID's `OutputLinear` at its default 1 (Slate sRGB-encodes after the
   material). Draw it only while there is a target and a capture exists for the current key (`GetState().bHasTarget`
   and `GetEyeTarget()` set; a change of target, plan or size forces a capture on that same tick), else the frame
   alone (56g: prefer an explicit state flag, e.g. a capture exists for the current key, since `Tick` can return before
   capturing on a degenerate render distance and leave the last picture). Verify on screen that the picture
   matches the display read-back of the smoke (the 56e smoke reads the Canvas path, `OutputLinear` 0); the picture with the panel MID (eye and near targets, magnification, occluder discs, effect strength from `mShapeStrength`), the hologram card
   frame on the shape layer, `AddHudAvoidBox`, the 0.2 s draw-in / draw-out on select / clear; hidden per Q3.
2. Smoke: panel rect at 1280x720, 1920x1080, 2560x1440 equals `PanelRect`; no overlap with the speed card at HudScale 1
   (HudScale 2 at 720p reported); panel absent without a target, on the map, in menus, in the warp, HUD hidden.
3. Re-validate `SOLTest.HudSymbols.*` / `HudPanels.*`; full suite; review; commit.

**56g progress (2026-12-04, built and smoked, not committed; the main session reviews and commits):**
- Done: step 1 as SDD 56 4.11 "As built (part 56g)" describes: `ASOLFlightHud::DrawTargetZoom` (UI/SOLFlightHud),
  `SSOLHudShapeLayer::SetPicture` (picture layer between backings and shapes, `HUDLAYER_LAYERS_USED` 5),
  `FSOLZoomCaptureState::bCaptureCurrent` with `SOLTargetZoomCapture::NextCaptureCurrent`, the pure
  `SOLTargetZoom::IsPanelLive`, `IsPanelPictureDrawn` (replaced by `StepPanelPicture` in the review fixes), `PanelCardContent`; the HUD panel is turned off under the other
  zoom smokes and the precision gate. Step 2: `TargetZoom/SOLTargetZoomHudSmoke` (`-SOLSmokeTargetZoom -SOLZoomHud`,
  in ARCHITECTURE; `-SOLZoomPanelDump=<folder>` adds one full-window PNG).
- Tests: `Tests/TargetZoomHudTest.cpp`, `SOLTest.TargetZoomHud.*` (PanelLive, PictureDrawn, CaptureCurrent,
  CardContent), written by the implementing agent from the SDD text before the bodies, red run seen (stub values),
  then green. No separate test author (same agent). The layer paint, the HUD wiring and the capture flag in `Tick` are
  covered by the smoke, not by unit tests.
- Results: `SOLTest.TargetZoom*` 40 / 40; `-SOLSmokeTargetZoom -SOLZoomHud` 28 / 28 at 1280x720, 1920x1080 and
  2560x1440 (panel rect = `PanelRect` = the SDD table; card rect = panel, 8 ticks; first live frame without a picture,
  the picture one frame later; draw-in 0.202-0.204 s, draw-out 0.207-0.210 s; clear of the speed card; on screen vs
  read-back mean 0.0010-0.0016, p99 0.0039-0.0196; absent on the map, in the pause menu, with the HUD hidden and in the
  warp, back after each); HudScale 2 overlaps the speed card at all three sizes (reported: 1280x720 panel
  (376, 268)-(796, 688) vs speed card (16, 372)-(528, 702)); `DrawTargetZoom` 0.003 ms mean, 0.006 ms max; the 56e
  smoke 67 / 67 and `-SOLZoomNpc` 43 / 43 still pass. Full suite (`Tools\RunTests.ps1 -Build`): 2275 run, 0 failed (the known HTTP-timeout warning in
  `Npc.TunnelFarField.NoPopsAlong`).
- Other HUD smokes with the panel live: `-SOLSmokeHud` 45 / 45; `-SOLSmokeHoloMenu` 84 / 86, the same two mouse checks
  (`j-cursor-strength`, `o-overlay-tab-hover`) failing identically with `sol.TargetZoom 0`, so not caused by 56g
  (unfocused-window mouse input, not investigated). `-SOLSmokeTargetZoomPrecision` not re-run under the suppression.
- Deviations to review: the frame's ticks are on the HUD layer (HUD glow), not the menu layer like the other cards
  (the menu layer paints over the picture); no fill and no sweep line on the card (Q18 no tint, the material's sweep).
- Resolved by the user (D1-D3, 2026-12-04, applied in the review fixes below): the frame keeps the D15 corner ticks
  (SDD 4.2 no longer says "cut corners"); a target change replays the 0.2 s draw-in and on clear the picture fades out
  with the frame over 0.2 s; the frame (pad, anim, backing) follows the hologram menu strength, the picture's effects
  the HUD effects slider. (Closed: the HudScale 2 overlap with the speed card went with the setting in 56g-2a, and
  56g-2b moved the panel above the radar.)
- Not exercised: the split picture (near pass, occluder discs) through the Slate brush on screen (TECH_DEBT);
  `sol.HudRenderer 0` (Canvas fallback: no panel at all, TECH_DEBT); the degenerate render-distance path (unit-tested
  rule only); `sol.TargetZoom 0` at runtime (56k; open question under 56h).

**56g review fixes (2026-12-05, built and verified, not committed; the main session reviews and commits):**
- D2: `SOLTargetZoom::StepPanelDrawIn` / `StepPanelPicture` with `FSOLZoomPanelMemory`, `FSOLZoomPanelFrame` and
  `FSOLZoomPanelTargetId` (SOLTargetZoomMath); `FSOLZoomCaptureState::Held`, the target of the last capture, written at
  the capture site and kept by `Release`. Another target replays the draw-in; the picture fades in and out with the
  frame; a re-select of the same target during the draw-out reverses it with the held picture (no one-frame pop); the
  fading picture is never another target's (rule in SDD 4.11). `IsPanelPictureDrawn` was removed (its contract no longer
  held), `IsPanelLive` kept with a comment that its first two inputs are constant at the call site (Q3 is the call site).
- F1: `SOLTargetZoom::PanelBackdropAlpha` scales the frame's backing by 1 - the picture's opacity (no six stacked
  backing boxes under the opaque picture; the frame alone keeps its backing). F5: `SSOLHudShapeLayer` holds the picture
  material weakly, never paints it once gone and drops the brush (and its cached handle) in `ResetFrame`; the header
  comment says so. F6: the avoid box is added after the Canvas-fallback return; `bandMean` has its header; ARCHITECTURE
  says `RequestPanel` is not called under `sol.HudRenderer 0`. D1 / D3: SDD 4.2 and Q18 wording.
- F3 smoke: tolerances mean 0.004 and p99 0.03 (observed mean 0.0010-0.0016, p99 0.0039-0.0196 over the three sizes,
  so about 2.5x and 1.5x margin); the comparison records the capture count in the screenshot callback (its frame) and
  retries up to 4 shots when a capture came in between, else fails; HudScale 2: a real check that the rect equals
  `PanelRect` at that scale, the speed-card overlap logged as INFO, not counted; new steps: switch to the Moon (draw-in
  replayed, progress 0.000 on the switch frame, the Moon's picture on the switch frame, never the Earth's), clear (the
  picture at the fill fade every draw-out frame, nothing after the close), reselect from closed (first live frame has no
  picture), re-select during the draw-out (picture kept, progress continues), after the warp (the jump clears the
  target by design: no panel; reselected: back); open: no backing behind the opaque picture.
- Tests: `Tests/TargetZoomHudTest.cpp` (DrawInStep, PictureStep, SequenceSelectClear, SequenceSwitch,
  SequenceReselect, SequenceGap, BackdropAlpha; PanelLive and CaptureCurrent kept, PictureDrawn removed) and
  `Tests/HudShapeLayerTest.cpp` (Picture; RetainMode extended for the picture rect), written spec-first by a separate
  test author from the header contract; the D2 / F1 tests ran red against stubs (7 failing), then green. Test-after:
  the shape layer's picture tests (SetPicture and the F5 weak-pointer change were written before the tests, so they
  passed on their first run); the paint layer and the HUD wiring are covered by the smoke only.
- Results: `SOLTest.TargetZoomHud+HudShapeLayer+HudSymbols+HudPanels+TargetZoom` 99 / 99; full suite 2282 / 2282;
  `-SOLSmokeTargetZoom -SOLZoomHud` 42 / 42 at 1280x720, 1920x1080 and 2560x1440 (draw-in 0.201-0.205 s, draw-out
  0.207-0.208 s, replayed draw-in 0.207-0.209 s, on screen mean 0.0010-0.0016, p99 0.0039-0.0196, `DrawTargetZoom`
  0.0032-0.0034 ms mean, 0.0061-0.0101 ms max); the 56e smoke 67 / 67; `-SOLZoomNpc` 43 / 43; `-SOLSmokeHud` 45 / 45;
  `-SOLSmokeDust` 24 / 24; `-SOLSmokeChase` 26 / 26 (neither has coded baselines; their profile variants, which only
  dump stats for hand comparison, were not run); `-SOLSmokeHoloMenuProfile` 15 / 15, 5 PASS 2 NOBASE (1280x720,
  against the pre-56g baselines: gpu_ui P1 0.121 vs 0.107, P2 0.149 vs 0.114, P3 0.152 vs 0.127, cpu_total P1 0.330 vs
  0.285, P2 0.443 vs 0.402, P3 0.498 vs 0.427 ms; P0 without a target +0.001 GPU / +0.025 CPU and P4 on the map +0.026
  GPU / +0.030 CPU, so part of the rise is run-to-run drift; all inside the 0.1 ms delta budget, baselines not changed).
  `-SOLSmokeHoloMenu` 84 / 86 on the final build (twice) and 84 / 86 with the same two failures on a worktree build of
  HEAD `9d4a2cf` (same settings files): `j-cursor-strength` "cursor strength -1.00 after 0 paints" (the software cursor
  widget never painted, so its strength was never pushed) and `o-overlay-tab-hover` "hovered tab 0, item 4, 0 (once 1)
  hover cue requests, 8 hover pieces and 1 dots". The runner tried to keep the game window in front, but Windows never
  gave it the foreground in any of the runs (logged), so HEAD and 56g were compared equally without focus: the failures
  are not caused by 56g in that state, but a run with the window really in front (by hand) was not possible from here;
  cause not established (TECH_DEBT).

### 56g-2a: HUD scale setting removed, automatic scale (2026-12-05, built, verified and committed)

User decisions (grill-me, 2026-12-05): remove the HUD scale slider and setting (unpublished, unstable); the HUD scale
is s = viewport height / 720 exactly, no cap, no floor; scope only the flight HUD canvas, the hologram frames and the
settings removal (the panel move is 56g-2b, a centred / super-wide layout a later ticket). Design record: SDD 8
Amendment 4.

- Code: `SOLHoloMenu::UiScaleForHeight` (`UI/SOLHoloMenuMath.h/.cpp`, NaN / infinite / <= 0 reads 1) used by
  `ASOLFlightHud::DrawHUD`, `SSOLHoloFrame` and the zoom HUD smoke; `HUD_MAX_UI_SCALE` and the glossary's range
  static_assert removed. Settings: `FSettingsValues::HudScale` (Sanitized, AreEqual), `USOLSettingsSave::HudScale`
  (UPROPERTY, SetValues / GetValues), `HUD_SCALE_STEP/MIN/MAX`, `ESOLSettingsSlider::HudScale` (spec, getter, setter,
  handler, slider, tab table), `SOLMenuText::SETTINGS_HUD_SCALE` removed. No version constant changed (SAVE_VERSION 13,
  KEY_BINDING_LAYOUT_VERSION 10), no migration. `PanelRect` / `PanelSidePx` / `DrawTargetZoom` layout untouched.
- Old-file proof (one-off, SDD 8 Amendment 4): a schema 13 file written by the pre-removal build with HudScale 1.25
  loaded after the removal through the LoadOnce calls with every other value intact, no warning, file unchanged.
- Tests: `Tests/HudScaleTest.cpp` (ForHeight, NoCapNoFloor, InvalidHeight) written before the implementation by the
  implementing agent itself (not a separate test author) and run red against a stub (3 / 3 failing on values), then
  green. Test-after: `SettingsModel.HudScaleRemoved` (compile-time field check plus AreEqual), `SettingsRules.
  HudScaleRemoved` (no property, schema 13), the HudScale lines replaced by HUD glow in the SettingsModel tests, removed
  from the SettingsRules tests, the SolidSettings counts (8 sliders, Gameplay 7 rows), `TargetZoomHud.CardContent`
  rows (4K at 3.0 and 960x540 at 0.75 replace HudScale 2 at 720 px).
- Results: SOLTest.HudScale + SettingsModel + SettingsRules + SolidSettings + HudSymbols + HudPanels + TargetZoom
  (+ the throwaway proof) 198 / 198; full suite 2287 / 2287 (one passed with an unrelated LogHttp timeout warning in
  `Npc.TunnelFarField.NoPopsAlong`).
- Adversarial review fixes: a frame-scale check in the hologram menu smoke (`o-overlay-frame-ui-scale`: the frame's and
  the HUD's UI scale both height / 720), the frame / card clamp noted in the comments, exact tolerances in the scale
  tests. Full suite again on the final build: 2287 / 2287 (the same LogHttp warning).
- Smokes on the final build (settings files MD5-checked and restored after each run): `-SOLSmokeTargetZoom
  -SOLZoomHud` 41 / 41 at 1280x720, 1920x1080 and 2560x1440; `-SOLSmokeHud` 45 / 45; `-SOLSmokeHoloMenu` 87 / 87;
  `-SOLMenuSmoke=all` 47 passed / 3 failed (the three TECH_DEBT stale checks: thrust at Mars, Esc and Ctrl+F1; the new
  "HUD scale automatic" check passes, 1.5000 at 1080 px; the run before the review fixes gave 44 / 6, the six stale
  checks of the same TECH_DEBT entry);
  `-SOLSmokeSolidMenu` 295 / 296. The one failure, `w-help-scroll`, also fails with the same numbers on a HEAD `55c9021`
  worktree build (stale check, not caused by 56g-2a, TECH_DEBT; that cold run also failed `a-first-open` once). One
  engine ensure (precision loss in a view matrix) fired on the map-open frame in 2 of 6 zoom HUD runs, smoke still
  green; recorded in TECH_DEBT for 56k / 56m.
- Coverage limit: at 720, 1080 and 1440 px the old rule (clamp to [1, 2] times HudScale 1) and the new one give the same
  scale, so those smokes show no regression but never draw a scale above 2. (Correction, 56g-2a finish: the first
  build round wrongly said a 2160 px window was not possible on this 2560x1440 display. A windowed game is clamped to
  the desktop's work area only by smokes that do not lift the window size limit; the profile smokes lift it with
  `SWindow::SetSizeLimits` and `r.SetRes`, see the 4K runs below.) Heights under 720 px are below the supported
  minimum and were not run.
- 56g-2a finish (second agent, 2026-12-05): 4K verification and the review's findings.
  - `-SOLSmokeHoloMenuProfile -ResX=3840 -ResY=2160`, three runs on the 56g-2a build, 15 / 15 checks each (the
    verdicts read NOBASE: the stored baseline is for 1280x720). Medians, whole Slate UI pass GPU (`gpu_ui`, ms), against
    SDD 37 section 8's 37c "after" column at the same size (2026-11-11, three runs, same smoke, vsync off,
    scalability 3, HUD scale 2 under the old cap): P0 flight 0.194 -> 0.263, P1 radial 0.274 -> 0.418, P2 Overlay
    Menu 0.501 -> 0.606, P3 speed panel 0.604 -> 0.696, P4 map list 0.249 -> 0.337, P5 glow 0% 0.187 -> 0.253, P6 glow
    200% 0.196 -> 0.264. `cpu_total` 0.28-0.97 ms (unchanged range). Not like for like on its own: 37c had no target
    zoom panel (P1-P4 now draw it, the passes target Neptune) and three weeks of tickets landed since. Drift check:
    one run at 1920x1080 on the same build (where the old and new rules agree, 1.5) against 37c's 1080 column: P0
    0.117 -> 0.116, P5 0.109 -> 0.109, P6 0.117 -> 0.119, P1-P4 +0.003 to +0.020 (the zoom panel). So the 4K rise is
    the scale (shapes 1.5x per axis, 2.25x the pixels), not drift. The docs set no 4K GPU ceiling for the UI; the VR
    research's scaling rule (0.3 ms x Mpx / 3.69, section 7) gives about 0.67 ms at 8.3 Mpx, which the speed panel now
    passes (0.696, was 0.604) and the Overlay Menu nears (0.606); put to the user with the one-eye figures. The 4K proxy
    frame rule (p99 <= 10 ms) was already missed, scene-bound (frame 14.4-18.5 ms).
  - `-ResX=3840 -ResY=3744` (one XR-4 eye, scale 5.2, was 2), three runs, 15 / 15 checks each; run 2's P2 and P3 read
    `valid=no` (GPU capture spikes of 3.5 / 4.5 ms), so the medians are of runs 1 and 3: P0 0.322 -> 0.621, P1 0.404
    -> 0.975, P2 1.152 -> 1.586, P3 1.259 -> 1.646, P4 0.384 -> 0.766, P5 0.315 -> 0.606, P6 0.323 -> 0.626 (37c "after"
    -> now). The Overlay Menu passes the 1.2 ms ceiling (it was at 96%), the speed panel goes further past it, the
    flight HUD stays at about half. VR is deferred: recorded, put to the user as a question, not changed.
  - Screenshots opened: 4K P0, P1, P2 (with two native-resolution crops) and P3, the 1080 P1 and P2 for comparison,
    one-eye P2; P4-P6 and the other one-eye shots were compared by pixel difference only (4K downscaled to 1080 against
    the 1080 run: the same layout, as the rule says, the 4K layout is the 1080 layout at twice the pixels). Text crisp,
    no atlas fallback seen, every card inside the screen, the zoom panel 630 px clear of the radar label; strokes stay
    1 px and the glow pad 32 px (not scaled, TECH_DEBT, `Docs/ToDo/centred-gui-layout.md`). Seen at 1080 as well (so
    not new at 1080, but new at 4K, where the old cap drew the HUD and frames at two-thirds of this size): the Overlay
    Menu's bottom frame edge runs through the G-meter card's top line (TECH_DEBT), the radial menu on an icon near the
    right edge runs off screen, and in P3 the speed panel's bottom edge reaches the zoom panel's top-left corner. At
    one eye (near-square) the zoom panel nearly meets the speed card (VR deferred).
  - Target-zoom HUD smoke: it now lifts the window size limit for a `-ResX` / `-ResY` it is not already at
    (`ZoomHudApplyCommandLineView`, as the profile smokes do). `-SOLSmokeTargetZoom -SOLZoomHud -ResX=3840 -ResY=2160`
    40 / 40 twice (the SDD table row exists only at 1280, 1920 and 2560): viewport 3840x2160, UI scale 3.000, the
    panel (2484, 1482)-(3114, 2112), 630 px, equals PanelRect; clear of the speed card (24, 1638)-(792, 2133); one gap
    left of the radar (right edge 3114, radar left 3162); the on-screen picture matches the read-back; hide rules pass.
    At 1920x1080 41 / 41 (no resize there). The smoke rewrites `GameUserSettings.ini` with or without the resize
    (TECH_DEBT; the runners restore it). The one-eye run of this smoke was not done (the panel there is 1092 px, past
    the 840 px the precision gate measured, TECH_DEBT).
  - Review fixes: SDD 8 Amendment 4 (the HUD / frame value equality qualified, ShortestSide DPI rule, strokes and glow
    pad not scaled, the 4K correction and results), TECH_DEBT (the stroke statement fixed, strokes / glow pad not
    scaled, the XR-4 case on the no-upper-bound entry), `Docs/ToDo/centred-gui-layout.md` (the window-lift wording,
    the DPI ratio, strokes as a remaining item), the 1.5 ratio comments in the action list, speed panel and Overlay
    Menu widgets, two lines over 120 columns wrapped.
  - Tests (test-after, by this agent): the symbol builders at 0.75, 3 and 6 (`HudSymbols`), the frame and card
    geometry sweep at 0.75, 3, 6 and 100 (clamped to 16, the reference clamps the same way) and `CardRect` with the
    plain multiple at 0.75 / 3 / 6 and the clamp at 1000 / 0.01 (`HoloMenuKit`), the outline sweep at the same scales
    (`HoloMenu.Sweep` capacities); no builder misbehaved. New `SettingsRules.OldHudScaleTagLoads`: a real
    `SaveGameToMemory` payload with the HudGlow tag copied in as `HudScale` (1.25) loads through `LoadGameFromMemory`
    with every value intact; it was run red once with the copied tag left named HudGlow (glow read 1.25, three
    assertions failed), then restored byte-exact (MD5 checked).
  - Results: HudScale + HudSymbols + HoloMenu + SettingsModel + SettingsRules + TargetZoom 214 / 214; full suite
    2288 / 2288; `-SOLSmokeHoloMenu` 87 / 87; settings files MD5-checked and restored after every run.

### 56g-2b: panel directly above the radar (2026-12-05, built, smoked and documented, not committed)

User decisions (grill-me, 2026-12-05): placement D, the panel directly above the radar at full size (210 s, s = H /
720), right edge on the HUD margin, PANEL_GAP_PX 16 s above the radar's avoid box; zero overlap with the speed card,
the radar box, the target card, the info card (up to five lines), lane labels (avoid box kept) and the reticle, proved
by the smoke at 720p, 1080p, 1440p and 4K; the old left-of-radar formula deleted. Gap rule: only if the five-line info
card overlaps, lower the gap by the fewest whole UI px for at least 2 UI px of clearance (at most 8 s, else ask).

- Code: `SOLRadar::ScreenLayout` / `FSOLRadarScreenLayout` (UI/SOLRadarLayout, pure: centre, label, avoid box), used by
  `ASOLFlightHud::DrawRadar` (unchanged geometry; the box is recorded as `GetLastRadarAvoidBox` for the smoke);
  `SOL::HudGeometry::HUD_LINE_SMALL_PX` moved from the HUD's file-local constants; `SOLTargetZoom::PanelRect` stands on
  the avoid box and snaps its top left to whole device pixels (x rounds left, y rounds down the screen, away from the
  cards above; the review fixes below put all four edges on whole pixels, `PANEL_SNAP_TOLERANCE_PX` 1e-3 for the radar's float maths); `SOLTargetZoom::RectClearancePx`. Smoke: a `Layout` step after the warp reselect drops a target
  away from Earth, opens its five-line info card and checks the panel's clearance to every rect the HUD drew (CHECK and
  CLEARANCE lines); `-SOLZoomPanelDump` now saves that view; the speed-card and radar-left checks replaced by "radar box
  as drawn = ScreenLayout" and "one gap above, right edges aligned (under a pixel of snap)"; SDD table rows at four sizes.
- Measured: the small font's StrLen height is 15 px at s = 1, so the five-line info card ends at 227 s; at 16 s gap the
  panel top is 227.5 s: +0.5 s clearance, no overlap, so the gap rule did not fire and PANEL_GAP_PX stayed 16 (the
  user then chose 14 s: see the review fixes below). Snap: unsnapped, the 720p on-screen compare failed (mean 0.022, p99
  0.23: Slate snaps the picture's brush to whole pixels, half a pixel off the recorded rect); snapped, it passes.
- Rects at gap 16 (device px, superseded by the review fixes): 1280x720 (1054, 228)-(1264, 438); 1920x1080 (1581, 342)-(1896, 657); 2560x1440 (2108, 455)-(2528,
  875); 3840x2160 (3162, 683)-(3792, 1313). Clearances from the smoke (px / UI px): info card 1.0 / 1.0, 1.5 / 1.0, 1.0 /
  0.5, 2.0 / 0.667; radar box 15.5 / 15.5, 23.25 / 15.5, 32 / 16, 47.5 / 15.833; target card 153 / 153, 229.5 / 153,
  305 / 152.5, 458 / 152.667; speed card 790 UI px; reticle 396 UI px at every size.
- Tests: `SOLTest.RadarLayout.ScreenLayout`, `SOLTest.TargetZoomHud.RectClearance`, `SOLTest.TargetZoomHud.
  PanelClearance` and the rewritten `SOLTest.TargetZoom.PanelLayout` rows, written by this agent (not a separate author)
  before the bodies (stubs), run red on values (4 failing), then green; the snapped rows were changed first and run red
  (2 failing) before the snap. Test-after: the smoke's Layout step (measured once on the old layout first). Results:
  TargetZoom + RadarLayout + HudSymbols + HudPanels 132 / 132; `-SOLSmokeTargetZoom -SOLZoomHud` 48 / 48 at all four
  sizes (on screen mean 0.0008-0.0012, p99 0.0039-0.0157; `DrawTargetZoom` 0.0033-0.0040 ms mean).
- Seen in the screenshots (reported, not fixed): the info card's bottom ticks sit 1-2 px above the panel's top ticks,
  so the two frames read as touching; the selected target's world bracket and distance label can fall on the panel or in
  the gap above the radar when the target is on screen there (world-anchored, not in the zero-overlap list).
- Docs: SDD 56 (4.2 rule, table and measured clearances, D1 note, 4.11 as built, risks, change log), ARCHITECTURE (the
  panel's place and the smoke), this block. TECH_DEBT had no entry on the old overlap (nothing removed, nothing added).
  GAME_MECHANICS and the in-game help do not describe the panel position (grep), so no change.
- Verification on the final build (settings files MD5-checked and restored after every run): full suite 2291 / 2291
  (one passed with a warning); the 56e smoke 67 / 67; `-SOLZoomNpc` 43 / 43; `-SOLSmokeHud` 45 / 45; `-SOLSmokeHoloMenu`
  87 / 87; `-SOLSmokeHoloMenuProfile` 1920x1080 15 / 15 checks (7 NOBASE: the baseline is 1280x720): gpu_ui P0 0.117,
  P1 0.189, P2 0.246, P3 0.253, P4 0.167, P5 0.109, P6 0.117 ms; cpu_total P0 0.275, P1 0.344, P2 0.468, P3 0.488, P4
  0.922, P5 0.268, P6 0.272 ms (P0 / P5 / P6 match the 56g-2a 1080 drift check, 0.116 / 0.109 / 0.119).
- Review (adversarial, main session) and user decision (2026-12-05): gap 14; keep the pixel snap; the selected target's
  bracket and label stay world-anchored. A hint menu replacing the long key-hint line and moving the info card up is a
  separate later feature (out of scope here).

#### 56g-2b review fixes (2026-12-06, built and verified, not committed)

- R1 gap 14: `PANEL_GAP_PX` 14 and every pin (constants test, `PanelLayout` rows, `PanelClearance` info clearances 3.0 /
  4.5 / 5.0 / 8.0 px, the smoke's table, contract Z9 and the constants row, SDD 4.2 and 4.12), recomputed by a float32
  sweep of every height 540..4320 (scratch script, deleted): the info card clears the panel by at least 2.50 UI px
  (2.5 UI px exactly where the unrounded top is already whole, e.g. 1440; the "2.59" figure quoted before did not
  reproduce).
- R2 whole-pixel side: `SOLTargetZoom::PanelScreenSidePx` = `CaptureSidePx(PanelSidePx(s), 1)` (one function for the
  capture and the panel); `PanelRect` puts all four edges on whole pixels: right edge `floor(W - 16 s + 1e-3)` (the
  anchor in x, on the radar's right edge less under a pixel), top `ceil(RadarTop - 14 s - 210 s - 1e-3)` (the anchor in
  y, from the unrounded side, so the info card's clearance is not touched); the side's rounding goes to the left and
  bottom edges, so the radar gap is 14 s less under 1.5 px or plus under 0.5 px (sweep: -1.475..+0.475; unchanged at
  the four 16:9 sizes, whose sides are whole). Rows added at 1600x900 (1317, 287)-(1580, 550), 1680x1050 (1350,
  335)-(1656, 641); 960x540 is (790, 173)-(948, 331). The smoke checks integer edges and capture side == drawn side and
  has a 1600x900 table row. Baseline before the fix at 1600x900: 47 / 47, on-screen compare mean 0.0010 p99 0.0039
  (the compare's 15 px inset cannot see a one-pixel size difference, so the rect checks carry the fix).
- R3: the smoke's `Layout` step requires at least 2 UI px to the info card, at least 0 to the rest, and logs the
  minimum of the others; `PanelClearance` uses `HUD_LINE_SMALL_PX` and asserts the 2 UI px floor; still re-typed there:
  the small font's height 15 (smoke-measured), the Medium pitch 20 and the target card width 250 (file-local in the HUD).
- R5: `mLastRadarAvoidBox` reset at the top of `DrawHUD`; lines over 120 columns wrapped; trailing comments on
  `FSOLRadarScreenLayout`; wording. Honest limits written into SDD 4.11: the "radar box = ScreenLayout" and "panel rect
  = PanelRect" checks compare the same function on the same inputs (they only catch a canvas mismatch); card rects are
  layout maths, not ink.
- Verification on the final build (settings files MD5-checked and restored after every run; test-after, the tests
  were changed with the code): TargetZoom + TargetZoomHud + RadarLayout + HudSymbols + HudPanels 132 / 132; full suite
  2291 / 2291; `-SOLSmokeTargetZoom -SOLZoomHud` 48 / 48 at 1280x720, 1600x900, 1920x1080,
  2560x1440 and 3840x2160 (clearances in SDD 4.11; on-screen mean 0.0008-0.0012, p99 0.0039-0.0157; `DrawTargetZoom`
  0.0036-0.0041 ms mean); the 56e smoke 67 / 67; `-SOLZoomNpc` 43 / 43; `-SOLSmokeHud` 45 / 45; `-SOLSmokeHoloMenu`
  87 / 87; with a target and the panel on: `-SOLSmokeJump` 14 / 14, `-SOLSmokeMapAlign` 26 / 26, `-SOLSmokeChase`
  26 / 26, `-SOLSmokeInteract` 18 / 18, `-SOLSmokeLaneRoute` 24 / 24 (its Chase Down cases included). The runner reads
  each smoke's own final line (N == M > 0) and counts only `CHECK ... FAIL:` markers.
- Remaining: the commit (main session).

#### 2026-12-07: gap returned to 16 under #61 (SDD 61 D9, part 61d)

- `PANEL_GAP_PX` 14 -> 16 once #61 part 61c moved the info card to 75 (the reason for 14 is gone). Unrounded top
  `H - 492.5 s`; every pin above recomputed: `PanelLayout` rows (1054, 228)-(1264, 438); 1920 (1581, 342)-(1896, 657);
  2560 (2108, 455)-(2528, 875); 3840 (3162, 683)-(3792, 1313); 1600 (1317, 285)-(1580, 548); 1440x1080 / 960x540 /
  1680x1050 rows 342-657 / 171-329 / 332-638; `PanelClearance` info card 46 / 69 / 91 / 137 px, TARGET card floor
  152.5 s, the 8 s pin and the 2 UI px floor kept; the smoke's `ZOOMHUD_TABLE` tops 228 / 342 / 455 / 683 / 285.
  Contract constants table and Z9 and SDD 56 4.2 / 4.11 / 4.12 / 13 updated. The R1 / R2 text above is history at
  gap 14.

### 56h: readouts

Agent: `sonnet`, medium.

1. Title, zoom (MAX), FOV, distance (`AppendDistanceM`), time to target (`ClosingState`, `AppendTimeToTarget`), "NO
   VISUAL" and "< 1 PX" tags, on dark bands, built into the HUD's reused text buffer (no per-frame `FString` growth).
2. Smoke: every readout equals the contract function of the live values (closing and receding targets, a target beyond
   the clamp shows MAX and the minimum FOV text). Full suite; review; commit.
3. Carried from the 56g review: a frame with a degenerate render distance returns before `PlanZoomPasses` and leaves
   the last `mState.Plan` (and `View`, `DistanceM` of this frame) in the capture state; 56h's readouts must not read a
   stale plan on such a frame (the picture is already withheld there by `bCaptureCurrent`).
4. Open question for the user (from the 56g review, not changed): `sol.TargetZoom 0` at runtime makes the panel
   not live, so the frame (and the held picture) draw out over 0.2 s, while SDD 56 4.10 says the cvar "hides" the panel.
   Keep the 0.2 s draw-out, or cut it at once for the A/B profiling cvar?

### 56i: quality scaling and refresh

Agent: `sonnet`, medium.

1. `CaptureSidePx` with `CaptureScale(preset)` (targets re-created only on a size change), `ShouldCapture` with
   `CaptureRateHz(preset)` and the forced events (panel shown, target change, split switch, size change).
   From the 56b review (L9): the 114.6x split has no hysteresis and each switch forces a capture; judge whether a
   target hovering at the split capture-thrashes and add a pixel-based band if it does (report, user decides).
2. Smoke: per preset the capture size and the captures per second over 2 s (Low 15 +-1, Medium 20 +-1, High 30 +-1, Epic
   every frame). Full suite; review; commit.

### 56j: the target ship's thruster visuals in the panel (in scope, Q5 resolved)

Agent: `opus`, high.

1. For the forced zoom target only: plume, glow and burst CPU gates with the larger of the main and the panel reference
   focal; the ribbon flame fed whatever the main frustum.
2. Smoke: a burning target at 172 km gets non-zero glow and burst floats while the main view's gate would zero them,
   and its ribbon flame is fed; the flame is checked in the panel up to 115x (above it the shared ribbon flame shows only
   through the magnified eye pass, SDD 56 4.7 item 5);
   `-SOLSmokeThruster`, `-SOLSmokePlayerThruster` still pass. Review; commit.

### 56k: smoke checks, screenshots and the live jitter test

Agent: `opus`, high (visual verification).

1. `-SOLSmokeTargetZoom` complete (SDD 56 section 9): every kind and state, readouts, presets, `sol.TargetZoom 0`.
2. Screenshots at 1920x1080 (spot checks 1280x720 and 2560x1440): a planet filling the panel, the Sun (glare), a moon in
   front of its planet (occluder cut), a dropped target at 172 km, an NPC ship at 17 km and at the minimum FOV (via the
   hook), a target beyond the clamp, the panel at MAX. Each look value that seems wrong is reported with before / after
   crops, not changed silently.
3. The jitter test of 56c on the live NPC target and on a dropped target (reported against the 0.1 px / 0.5 px rule).
4. Temp captures deleted; the README candidates kept. Commit.

### 56l: performance gates

Agent: `opus`, high (profiling). `-game` runs, `-corelimit=16`, vsync off.

1. Interleaved A B B A with `sol.TargetZoom` 1 / 0, 1920x1080 Epic: GPU (single pass and split), render thread, game
   thread, NPC update delta; views of SDD 56 section 7. Gates (Q16 as answered): GPU 0.35 / 0.50 ms, render thread 0.40
   ms, game thread 0.05 ms, NPC 0.01 ms. A miss is reported with options (lower refresh, cheaper show flags, no shadows
   in the near pass), nothing relaxed without the user.
2. Records: 1280x720, 2560x1440, an 840 px panel, Low and High. VR: recorded as deferred, not run.
3. Results into SDD 56 section 7 and the notes. Commit.

### 56m: whole-ticket adversarial review

Fresh `opus`, xhigh, report only: performance and style against SDD 56, `Docs/STYLE_GUIDE.md` and
`Docs/Research/UE_PERFORMANCE_GUIDELINES.md` (capture cost and show flags, render-target churn, per-frame allocation,
`UPROPERTY` ownership of the captures, targets and MIDs, `EndPlay` cleanup, ShowOnly and hidden lists, the forced tier in
the parallel passes, the HUD draw path), briefed with the TECH_DEBT items so they are not re-reported. Fixes by an
`opus` high subagent, re-check against the SDD, full suite and the smokes re-run. Commit.

### 56n: docs, in-game help, README, close

Agent: `sonnet`, medium.

1. `Docs/GAME_MECHANICS.md` (Target zoom row, targeting rows, mesh budget note), `Menu/SOLMenuText.h` HUD text and a Help
   glossary entry for the panel (Flight HUD tab, drawn through the shared HUD code), `Docs/PLAYER_GUIDE.md` regenerated
   with `Tools\WritePlayerGuide.bat` (stale check green).
2. `Docs/ARCHITECTURE.md` (the `TargetZoom` folder, the capture actor in the frame order, the second view, the NPC forced
   target), `Docs/TECH_DEBT.md` (the #54 main-camera item narrowed to neighbours, the accepted limitations of Q4 / Q8 /
   Q9 as answered, any gate miss).
3. README gallery: 2-3 shots in `Docs/Images/56-*`. `STATUS.md` #56 to Done. Metrics. Final commit and push.
4. Re-shoot the settings screenshot `Docs/Images/46-settings-solid.png` (README gallery): it still shows the "HUD scale
   1x" row that part 56g-2a removed.

## Notes

- 2026-12-02: 56b adversarial review fixes applied (not committed yet): the shared HUD time cap
  `SOL::HUD_DURATION_UNKNOWN_S` (time to target hidden at or above it, `AppendDurationS` prints "--" there), the
  occluder disc as the osculating circle of the projected cone (SDD 56 4.5.4, contract Z4 recomputed), the finite
  `MAX_TARGET_FRACTION`, the minimum-field floor, the FOV decimals cap, `MAX` in `SOLMenuText`, `[]` quality tables, and
  test-after cases (rotated basis, 70 / 87 deg off-axis discs, up first, the cap). Deferred review items are recorded
  under 56c (L1), 56d / 56e (M1), 56e (L6, L8) and 56i (L9).

- 2026-12-02: all SDD 56 open questions resolved, user-approved (Q1, Q2, Q16 explicit, the others as recommended); no open questions left.
- 2026-12-02: drafted with SDD 56 and the contract from the user's D1-D8 and the D3a / D4a amendment (minimum FOV
  0.00001 degrees replaces 6,000,000x; FOV readout). Open questions resolved the same day, user-approved (Q19 settled by D2). `STATUS.md` #56 moved to In progress. The SDD folder's
  `README.md` has no index list, so nothing was added there.
