<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Plan 55: Thruster gas bursts (RCS puffs, translation and rotation)

**Issue:** [#55](https://github.com/DieSlower/SOLTest/issues/55) (Done in [`STATUS.md`](STATUS.md), implemented 2026-11-30).
SDD: [`SDDs/55-thruster-gas-bursts.md`](../SDDs/55-thruster-gas-bursts.md). Test-first contract:
[`55-thruster-gas-bursts-contract.md`](55-thruster-gas-bursts-contract.md). Research:
[`Research/RCS_TRANSLATION_ROTATION_AND_GAS_LOOK.md`](../Research/RCS_TRANSLATION_ROTATION_AND_GAS_LOOK.md). Follows
SDD 51 4.6 and plan 51 part 51g.
Status: **Q1-Q20 all resolved by the user 2026-11-28** (tau 0.1 s; rotation puffs in scope; 14 jets, packed 6-float layout,
reference accelerations roll 4 / pitch and yaw 3 rad/s^2, minimum impulse off, per-jet pulse phase, **Q19 lit translucent
with a small ambient floor `BURST_AMBIENT_FLOOR` 0.1 (0.4 since the user's look check 2026-11-29), changed from the recommendation**, no rotation puffs on Mid hull-drawn
ships). **No gate remains before 55a**: no question is open, every part may start in order. Decisions are in SDD 55
section 3.2, the contract and this plan.
**Persistence: none planned.** `SAVE_VERSION` 13 and `KEY_BINDING_LAYOUT_VERSION` 10 stay. A part that finds it needs
a saved setting stops and reports; a schema change needs the user's approval.

**Every brief repeats:** the pixel rule (LOD, fade and visibility thresholds in 1080p reference pixels, quality scales
the pixel thresholds, never distance or counts; distance only as a derived figure; the fixed pools, hull budget
20,000, mesh pool 256, Full AI budget 4,000, are hard limits reported as limitations, never the LOD rule); puffs stay on
hull-drawn ships only (SDD 51 Q27, translation and rotation alike); the main plume keeps its unsmoothed source; the
SDD 51 Q21 gates are not relaxed; the cold-gas look (no glow at the ports, no additive blend, no emissive; the main
nozzle glow unaffected); delete temporary screenshots, GIF frames and scratch files after use; no AI attribution in
commits, PRs or code; the file banner and comment rules of `Docs/STYLE_GUIDE.md`; check `Docs/TECH_DEBT.md` for the
files touched (thruster flame CPU gate, translucent smear, the 20,000-hull upload, the string-path cook gap for
`/Game/SOL/Fx`, #54 flame data uncapped); a decision the user has not made is stopped and reported, never taken.

## Parts

Each part is built by its own subagent (context under about 35%; a fresh one continues from the SDD, this plan and
the part notes if it runs over), then reviewed where it changes production code, full suite green
(`Tools\RunTests.bat`), metrics refreshed (`Tools\UpdateMetrics.bat`) and committed and pushed on `master`
(`Issue #55: Part 55x - ...`) with `STATUS.md`, `Docs/PROJECT_METRICS.md` and `README.md` in the same commit. Models
and efforts follow the project table; every dispatch states its `model` and `effort`. Rotation additions have their
own parts (55c, 55d, 55g, 55i).

### 55a: tests first, group A (translation, shared look, layout; separate author)

1. Test author (`opus`, high, **contract only, no implementation shown**): `Source/SOLTest/Tests/ThrusterBurstTest.cpp`
   (`SOLTest.ThrusterBurst.*`), contract cases A1-A14; indices and sizes through the constant names.
2. Stubs (`sonnet`, medium): every signature of the contract (group A and R) in `Visuals/SOLThrusterMath.h` and
   `Visuals/SOLThrusterMirror.h` with stub bodies (zero / false / the input); the new constants in `SOLConstants.h`
   (SDD 55 4.9 list, including `BURST_AMBIENT_FLOOR` 0.1, 0.4 since 2026-11-29; `CUSTOM_BURST_PHASE` and `CUSTOM_JETS_X / _Y / _Z` added at indices 2-5 beside the old
   `CUSTOM_PLUME_LENGTH_M` and `CUSTOM_BURST_*` names, which the asset script and the existing C++ users still read, so
   both are kept until 55e rebuilds the material and 55f moves the C++ users, then the old names are removed;
   `BURST_JET_COUNT` and the jet code tables added beside `BURST_PORT_COUNT` on the same terms; the per-hull fore / aft / roll port
   constants wait for 55d (Q14); `BURST_EMISSIVE` kept until 55e rebuilds the material, then removed there).
3. `Tools\RunTests.bat -Build -Filter SOLTest.ThrusterBurst`: every A case fails for the right reason (wrong value), none
   for a build error. **No commit** (the suite is red): tests and stubs are committed with 55b.

### 55b: group A math and float mirror

Agent: `opus`, high (numerics, parity).

1. Implement the group A functions in `Visuals/SOLThrusterMath.cpp` and the mirror bodies in `SOLThrusterMirror.h`
   (statement for statement with the shader functions that 55e will write; header comments naming each other), explicit
   NaN guards. `MixJets`, `JetIntensity`, `MaxJetIntensity` and the mirror's `JetStrength` use the translation terms
   only until 55d (so the group R rotation cases fail for the right reason); `JetCode` and the code tables are complete.
2. Green group A, `SOLTest.Thruster`, `SOLTest.NpcThrust`, `SOLTest.PlayerThruster`, then the full suite except the
   group R cases (not written yet). Nothing is wired.
3. Adversarial review (fresh `opus`, xhigh, report only) of the math and mirror; fixes; full suite; commit 55a's tests
   and stubs with this part.

### 55c: tests first, group R (rotation; separate author, not 55a's)

1. Test author (`opus`, high, contract only, no implementation shown): add contract cases R1-R8 to
   `Tests/ThrusterBurstTest.cpp` (a different subagent from 55a's author).
2. `Tools\RunTests.bat -Build -Filter SOLTest.ThrusterBurst`: the rotation cases fail for the right reason (R3's code
   values may already pass, the table is 55b's); group A stays green. **No commit.**

### 55d: rotation math (angular smoothing, rotation strengths, mixing with W, jet geometry)

Agent: `opus`, high.

1. Implement `SmoothAngularAccel` (NaN seed), `RotationBursts`, the rotation terms of `JetIntensity` / `MixJets` /
   `MaxJetIntensity` and of the mirror's `JetStrength`, `BurstJetGasDir`, `BurstJetPortM` (from the constants), the
   rotation part of `PlayerBursts`; the Q16 constant values; the Q14 per-hull fore / aft / roll port constants
   (replacing `*_SIDE_PORT_*`; the script still reads the old names until 55e, so keep both until then).
2. Green `SOLTest.ThrusterBurst` (A and R), full suite. Nothing is wired.
3. Adversarial review (fresh `opus`, xhigh, report only); fixes; full suite; commit 55c's tests with this part.

### 55e: material and mesh re-authoring, one rebuild

Agent: `opus`, high (material graph script, baked HLSL, mesh sections, asset rebuild). Editor closed.

1. `Shaders/Private/SOLThruster.ush`: `SOLTH_UnpackJetPair`, `SOLTH_JetStrength`, `SOLTH_JetPhase`, the new
   `SOLTH_BurstVertex` (packed float3, minimum impulse, scaled edges) and `SOLTH_BurstOpacity` (jet phase, life and
   travel, optional pulse gate), matching the 55b / 55d mirror statement for statement; the header comment's float layout
   and UV5.y jet code.
2. `Tools/Fx/create_thruster_assets.py`: `burst_ports` becomes the 14-jet list (order, gas directions and jet codes of
   SDD 55 4.2, positions from the Q14 constants), `verify_mesh` checks a jet code; `build_burst`: lit translucent per
   Q19 (with the small ambient floor, scalar `ThrusterBurstAmbient` default `BURST_AMBIENT_FLOOR` 0.1 (0.4 since 2026-11-29), mechanism recorded and reported: user option A 2026-11-28, emissive = `ThrusterBurstAmbient` x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX` / pi only, no port glow), base colour `ThrusterBurstColour`, the three packed floats (`CUSTOM_JETS_*`), the phase
   from `CUSTOM_BURST_PHASE` (no `PerInstanceRandom`), `ResolvedView.GameTime`, the `ThrusterBurst` vector's w = jet
   phase step and the new `ThrusterBurstLife` vector. Remove `BURST_EMISSIVE`.
3. One rebuild (Q10, extended to the meshes): `-SOLRebuild -SOLOnly=` `M_SOLThrusterBurst`, `SM_SOLNpcHullCone`,
   `SM_SOLNpcHullBox`, `SM_SOLPlayerThrusters` (nothing else). Read back and record the compiled instruction counts (VS
   462 / PS 118 before) and the burst section's vertex count per hull (6 cones before, 14 after).
4. Extend `SOLTest.Thruster.MaterialAssets` / `MaterialMirror` (lit translucent, emissive connected only to the ambient floor term, new vector defaults,
   14 jet codes read back from each mesh); full suite. Commit (shader, script, assets, constants, tests). Until 55f the
   floats 3-5 are written 0 (idle) and float 2 holds the old plume length (read as a phase, harmless).

### 55f: NPC translation wiring (Collect smoothing, placement, upload range, burst and glow MIDs)

Agent: `opus`, high (Mass processor, parallel passes, renderer). Read engine source first for any Mass access or MID
oddity.

1. `Npc/SOLNpcFragments.h`: transient `FVector3f BurstThrustLocalG` on `FSOLNpcAttitudeFragment` (zero on creation,
   zeroed with `AchievedAccelMps2` on a respawn in `SOLNpcFullAiProcessor`).
2. `Npc/SOLNpcTierProcessor`: Collect gets read-write access to the attitude fragment and `FFrameInputs::RealDeltaS`
   (set by `USOLNpcSubsystem`), the weight computed once per frame; on Full ships with flame data `SmoothBurstThrust` of
   `HullThrustLocalG(thrustMps2, drawn basis)` (Q12); `FSOLNpcCpuShip::BurstCommands` (new `FSOLBurstInstance`) from
   `TranslationBursts` of the smoothed vector (Full) or the raw projected rail thrust (Mid); zero otherwise. Main plume
   untouched.
3. `Npc/SOLNpcVisuals.cpp` `UpdateCpuShips`: the quality factor once per frame; per hull-drawn ship `BurstFloats(...)`
   and `BurstPhase(NpcIndex)` through `ThrusterCustomData`; the per-task slot range keyed on `HasThrusterFloats`; a
   burst MID and a glow MID created once in `BeginPlay`, set on the `Burst` and `Glow` slots of both ISMs and the pool
   meshes (restored after a `sol.NpcPlumes` switch), their edges from `BurstShapeVector(k)` / `GlowFadeVector(k)` only
   when `k` changes; the quality-scaled `PlumeInstance` glow gate (Q6). Move the remaining C++ users off
   `CUSTOM_PLUME_LENGTH_M`, `CUSTOM_BURST_*` and `BURST_PORT_COUNT` and remove those names (55a kept them).
4. Developer cvar `sol.ThrusterBursts` (default 1; 0 writes the burst values as 0 and skips the smoothers), name in
   `SOLConstants.h`.
5. Extend `Npc/SOLThrusterSmoke` (`-SOLSmokeThruster`): pushed floats equal `ThrusterCustomData` of the ship's own
   `BurstFloats(BurstCommands, ...)`; a burst-only ship is uploaded; no burst values on dot or hidden ships; a braking or
   accelerating lane ship has no puff, a U-turn ship rotation puffs only (no side puffs, user decision 2026-11-28); `sol.ThrusterBursts 0` zeroes them; the glow is zero
   at the hull-to-dot switch on every preset. Re-baseline nothing silently.
6. Re-validate `SOLTest.NpcRail.*`, `SOLTest.Npc.HullFlip.*`, `SOLTest.NpcThrust.*` (walk each test), full suite,
   `-SOLSmokeThruster`, `-SOLSmokeNpcPixel`, `-SOLSmokeNpcTraffic`.
7. Adversarial review of the diff (fresh `opus`, xhigh, report only); fixes; re-check against the SDD; full suite and
   smokes again; commit.

### 55g: NPC rotation wiring

Agent: `opus`, high.

1. `FSOLNpcAttitudeFragment`: transient `FVector3f BurstRateEmaRadPerS`, default NaN (unset), reset to NaN on a respawn.
   Confirm `AngularVelocityRadPerS` is the Full AI's post-step rate in ship-local SDD 2 axes (report the finding).
2. Collect: `SmoothAngularAccel` on every Full ship with flame data (the shared weight), `RotationBursts` with the Q16
   constants into `BurstCommands`' rotation fields on non-Point Full ships; Mid ships per Q20 (none).
3. Extend `-SOLSmokeThruster`: a Full ship starting and stopping a yaw / pitch turn fires that axis's couple (jet
   intensities from `MixJets` of the pushed commands), a steady turn shows none, the first sample after promotion shows
   none (seed), a lane flip shows its start and stop puffs.
4. Full suite, the smokes of 55f; adversarial review (fresh `opus`, xhigh, report only); fixes; commit.

### 55h: player translation wiring

Agent: `sonnet`, medium (one file plus the smoke).

1. `Ship/SOLShipPawn.cpp` `UpdateThrusterPlume`: `PlayerBursts(mPlumeThrustG, zero, distanceM, focal, k)` and
   `PLAYER_BURST_PHASE` through `ThrusterCustomData`, sent only on change; the player's burst and glow MIDs with the
   scaled edges (Q5, Q6). No smoothing of translation (SDD 51 Q8).
2. Extend `Ship/SOLPlayerThrusterSmoke` (`-SOLSmokePlayerThruster`): states reverse, strafe left / right, up, down; per
   state the pushed floats and a crop at each jet port (`BurstJetPortM`): puff pixels at the fired jets only, none at
   idle and at pure forward thrust.
3. Re-validate `SOLTest.PlayerThruster.*`; full suite; the smoke. Adversarial review (fresh `opus`, xhigh); fixes;
   commit.

### 55i: player rotation wiring

Agent: `sonnet`, medium.

1. Pawn: an `FVector3f` rotation smoother (NaN at start, reset to NaN on possess, jump and teleport; the implementer
   finds and reports the events), `SmoothAngularAccel` on `State.AngularVelocityRadPerS` with the game frame's delta,
   the acceleration into `PlayerBursts`.
2. Extend `-SOLSmokePlayerThruster`: pitch, yaw and roll turn start and stop (the couple's two jets show puffs, the
   others none), a steady turn quiet, no puff on the first frame after a jump.
3. Full suite; the smoke; adversarial review (fresh `opus`, xhigh); fixes; commit.

### 55j: look check, screenshots and GIFs

Agent: `opus`, high (visual verification). The editor is started by the Rider run configuration for unreal-mcp; bring
it to the front for runs, minimize after.

1. **Look (SDD 55 4.7):** screenshots at 1920x1080 (spot checks 1280x720 and 4K): player reverse, strafe, up / down,
   combined; player pitch, yaw and roll start and stop; an NPC U-turn (rotation puffs only), a braking NPC (no puff), an NPC lane flip, a
   manoeuvring battle ship (no shimmer from the 0.1 s smoothing); a puff on the day side and on the night side (Q19: the ambient floor 0.1, 0.4 since 2026-11-29, keeps it faintly visible, check it does not read as a glow; a floor change is reported with before / after crops); a
   paused frame (puffs still pulsing, the game continues during the pause, Q9); each band of the pixel-readability table (0.5-1, 1-4, 4-20, over 20 px). Check
   "a few metres, nearly transparent, grey-white, cold gas, clearly not the flame, no glow at the ports". A start value
   that looks wrong is **reported with before / after crops**, not changed silently.
2. **GIFs (issue #55):** the player's reverse and strafe puffs, a player turn start and stop, an NPC U-turn (rotation puffs only); frames
   deleted after encoding, only the GIFs meant for the README kept.
3. Results into SDD 55 (as-built look) and this plan's notes. Temp captures deleted. Commit.

### 55k: A/B profile against the SDD 51 Q21 gates (incl. VR floor record)

Agent: `opus`, high (profiling). `-game` runs for profiles.

1. Interleaved A B B A, `sol.ThrusterBursts` 1 / 0 and the #51 set on / off: Earth spawn (1M NPCs, Epic, combat on and
   off), a lane ride-along, a close manoeuvring battle (the most puffs and turns), the player strafing, reversing and
   turning close up: Collect, `STAT_SOL_NpcRedraw`, frame and GPU deltas; the burst vertex cost of 14 cones (SDD 55 7)
   and the lit translucency's pixel cost separately where Insights allows; the flame ribbon tick re-measured (0.054 ms
   must not grow). Report the burst increment and the #51 totals against 0.10 / 0.12 ms CPU and 0.20 ms GPU; no gate
   relaxed; a miss is reported with the options of SDD 55 7 for the user to choose.
2. **VR floor (record only):** one eye 3840x3744 and two eyes 7680x3744 in the battle and player views against
   `Docs/Research/VR_PERFORMANCE_TARGETS.md`; recorded in the SDD, not gated.
3. Results into SDD 55 (measured section) and this plan's notes. Commit.

#### A/B result (55k)

Measured 2026-11-29 (evening, one session, the runs interleaved A B B A after a discarded warm-up). Tree A = HEAD
7417002 (worktree), tree B = the #55 work with the `BurstMaxIntensityClamped` lookup and the `BurstFloats` early exit.
`-game -windowed`, scalability groups 3 in both trees' `GameUserSettings.ini` (the SOL preset value itself is not logged), vsync off, `-corelimit=16`. "Plumes on / off" is the smoke's own A / B state. Each figure is
the pooled mean of 4 windows per state per run (ribbon runs: 8); per-run values in brackets. All runs exited 0 with the smoke's SUMMARY line (profile mode runs no checks), no fatal error or assertion.

**1920x1080, Earth spawn view, combat on (`-SOLSmokeThruster -SOLSmokeThrusterProfile`), ms:**

| Series | Redraw on | Redraw off | **Redraw delta** (per run) | Collect delta | GPU delta |
|---|---|---|---|---|---|
| Tree A | 0.3017 | 0.2209 | **0.0809** (0.0937, 0.0680) | 0.0358 | 0.0279 |
| Tree B | 0.3401 | 0.2340 | **0.1061** (0.1065, 0.1058) | 0.0556 | 0.0118 |
| Tree B, `sol.ThrusterBursts 0` | 0.3271 | 0.2497 | **0.0774** (0.0888, 0.0660) | 0.0344 | 0.0256 |

Burst increment (B minus B with bursts 0): 0.0287 ms redraw. B minus A: 0.0252 ms. Lane ride-along redraw delta: A
0.0019, B 0.0056, B bursts 0 0.0049.

**Flame ribbon tick, plumes on (`-SOLSmokeThrusterRibbons`), ms:** 1920x1080 spawn A 0.0597 (0.0683, 0.0512), B
0.0536 (0.0525, 0.0548); lane A 0.0352, B 0.0345. 2560x1440 spawn A 0.0533, B 0.0536; lane A 0.0319, B 0.0334.

**1M NPC ramp (`-SOLNpcRamp -SOLNpcCount=1000000`), 1M stage, frame mean / p99 ms (NPC mean ms):**

| Run | 1920x1080 | 2560x1440 |
|---|---|---|
| A 1 | 7.44 / 11.31 (1.753) | 7.46 / 9.94 (1.718) |
| B 2 | 7.58 / 10.52 (1.782) | 7.43 / 9.16 (1.733) |
| B 3 | 7.27 / 9.45 (1.707) | 7.50 / 9.35 (1.763) |
| A 4 | 7.50 / 11.34 (1.782) | 7.37 / 8.76 (1.718) |

All five stages (10k, 100k, 250k, 500k, 1M) PASS in all eight runs.

**2560x1440 (the 4K proxy; viewport 2560x1440 confirmed in the log, the desktop's work area is 2560x1392), spawn
view, combat on, record only (the gates are at 1920x1080):**

| Series | Redraw delta (per run) | Collect delta | GPU delta (per run) |
|---|---|---|---|
| Tree A | 0.0821 (0.0708, 0.0935) | 0.0365 | 0.1676 (0.1103, 0.2248) |
| Tree B | 0.1016 (0.1147, 0.0885) | 0.0537 | 0.0816 (0.1980, -0.0348) |
| Tree B, bursts 0 | 0.0855 (0.0953, 0.0757) | n/a | 0.1287 (0.2401, 0.0173) |

The GPU delta at 2560x1440 swings by about 0.2 ms from run to run, so it does not resolve the bursts' GPU cost.

**Earlier blocks the same day (reference only):** 18:14, tree A on default settings and tree B **before** the lookup /
early-exit build: redraw delta A 0.0735 (0.0702, 0.0767), B 0.1034 (0.1038, 0.1030), B bursts 0 0.0769; ribbon spawn A
0.0531, B 0.0532; GPU delta A 0.0426, B 0.0248; one A ramp all stages PASS (1M mean 8.27, p99 12.21); player close-up (`-SOLSmokePlayerThruster
-SOLSmokePlayerThrusterProfile`, A A / B B runs) plumes on minus off: GPU A 0.0953, B 0.0018; game thread A +0.0946,
B -0.0919 (noise dominated). 18:54, tree B
after the build, not interleaved with A: redraw delta 0.1006 (0.1055, 0.1088, 0.0857, 0.1025), bursts 0 0.0824.

**Gate verdicts (SDD 51 Q21, not relaxed):**

- **NPC redraw CPU, 0.10 ms at 1920x1080, combat on: MISS** (closed by the follow-up below: PASS at 0.0802 ms after the
  Collect burst gate). Tree B 0.1061 ms, 0.0061 ms over. Without the puffs the
  #51 set measures 0.077-0.081 ms (tree A and B with bursts 0 agree), and the puffs add about 0.025-0.029 ms. All six
  tree B runs after the build give 0.0857-0.1088 ms (mean of the six 0.1025 ms).
- **GPU, 0.20 ms at 1920x1080: PASS** (tree B 0.0118 ms, A 0.0279 ms, both within the noise).
- **Flame ribbon CPU, 0.054 ms, must not grow vs A: PASS, equal within the noise.** Spawn: B 0.0536 (0.0525, 0.0548)
  against A's low run 0.0512 and the 18:14 A figure 0.0531 (A's pooled 0.0597 holds one high run, 0.0683), at the
  0.054 gate; 1440p 0.0536 against 0.0533. Lane: 1080p B 0.0345 against A 0.0352; at 1440p both B runs (0.0338, 0.0321)
  sit above both A runs (0.0315, 0.0316), 0.0334 against 0.0319 pooled, record only.
- **1M NPC ramp: PASS**, every stage in every run at both resolutions; no A / B difference beyond the noise.
- Combat off (0.12 ms) and the close manoeuvring battle view were not measured in 55k (measured in the final review:
  both miss, see "Worst-case views" below).

**Options for the redraw miss (the user decides, nothing changed):** (1) accept the 0.006 ms overshoot and record it in
`Docs/TECH_DEBT.md`; (2) a further CPU pass on the burst work in the placement loop (`MaxJetIntensity` and the burst
packing per hull); (3) skip the burst floats on hulls whose puffs are below a pixel size (pixel threshold,
quality-scaled, per the pixel LOD rule); (4) SDD 55 7's vertex options (fewer cone sides, a cheaper early-out) target
the GPU, which passes, so they would not close this CPU miss.

#### Redraw gate follow-up (55k, 2026-11-29 / 30)

**User decision 2026-11-29:** option (3) first (skip the burst floats of hulls whose puffs are below a quality-scaled
pixel size), re-measure; on a further miss, relax the gate to 0.11 ms with a deferred ToDo. **Change:** every
hull-drawn ship already passed `BurstFloats`' full-strength early exit (a full puff is at least 0.53 k px where a hull
is drawn, SDD 55 4.6), so that exit skipped nothing. Collect now writes burst commands only inside
`SOLThruster::NpcBurstGateM` (full-strength puff over `BURST_CPU_GATE_PX` 1 px x k: 4.8 km at Epic, f 960), so a
farther hull takes the placement pass's idle path (no `BurstFloats`, packing or upload range). The smoothers still
step. Visible change: puffs of 0.5 k-1 k px on hulls past the gate are no longer drawn (SDD 55 4.6). The 1 px x k
value was chosen by the implementing agent within the brief's latitude; **the user accepted it as is on 2026-11-30 (SDD
55 Q21 resolved): a hard cut, no fade, no hysteresis, the pop at the gate accepted (about 1 x 0.8 px Epic, 2.2 x 1.8
High, 4.6 x 3.7 Medium, 10 x 8 Low) and recorded in `Docs/TECH_DEBT.md`**; no lower value was measured. In the spawn view
about 93 % of the hulls are past the gate (A windows: 236-277 hulls, 16-24 with burst commands, 220-258 past the gate).
Tests: `SOLTest.ThrusterBurst.NpcBurstGate` (literal gate distances, bad inputs, the gate inside `BurstFloats`' reach;
written test-after by the implementing agent, not against a separate spec); smoke P8b's oracle expects no command
past the gate and reports the count.

**Re-measure** (main tree after the change, 2026-11-30 02:20-02:35, same settings and flags as above, `-corelimit=16`,
bursts-0 runs interleaved: off on on off on on off on, plus one earlier on run; ms, spawn view, 1920x1080, combat on):

| Series | Redraw delta per run | Mean (spread) | Collect delta mean |
|---|---|---|---|
| After, bursts on (6 runs) | 0.0745, 0.0968, 0.0750, 0.0720, 0.0837, 0.0792 | **0.0802** (0.0720-0.0968) | 0.0546 |
| After, `sol.ThrusterBursts 0` (3 runs) | 0.1037, 0.0690, 0.0877 | 0.0868 (0.0690-0.1037) | 0.0368 |
| Before (55k above, six tree B runs) | 0.0857-0.1088 | 0.1025 (interleaved pair 0.1061) | 0.0556 |

GPU delta after, bursts on: 0.0160, 0.0084, 0.0266, 0.0171, 0.0272, 0.0254 (mean 0.0201 ms; gate 0.20 ms PASS). No
warm-up run was discarded in this session. Lane ride-along redraw delta after: on 0.0061 mean (0.0020-0.0090), bursts 0 0.0042. The bursts-on and bursts-0 means
now agree within the noise (the burst increment is no longer resolved; run-to-run spread about 0.025-0.035 ms, four to
six times the old 0.006 ms miss). Different session from the "before" figures (day drift caveat): the bursts-0 mean
here, 0.0868, sits near the earlier 0.0774-0.0824, so the drop is not a lower baseline.

**Verdict: NPC redraw CPU gate 0.10 ms at 1920x1080, combat on: PASS** (mean of six 0.0802 ms, every run under 0.10),
with the 1 px x k cut (Q21, accepted by the user 2026-11-30). Not relaxed; no ToDo filed. The margin (about 0.02 ms) is smaller than the
run-to-run spread, so a single future run can still read over 0.10 (one bursts-0 run read 0.1037).

No regression elsewhere (one run each, 1920x1080): flame ribbon tick, plumes on, spawn 0.0506 ms (8 windows,
0.0434-0.0548; before B 0.0536, gate 0.054), lane 0.0342 (before 0.0345); 1M ramp all five stages PASS, 1M frame mean /
p99 7.13 / 9.00 ms, NPC mean 1.735 ms (before B 7.58 / 10.52 and 7.27 / 9.45, 1.782 and 1.707). Smokes after the
change: `-SOLSmokeThruster` 16/16 (P8b: 298,054 Full hull ship-frames, 275,969 past the gate, 0 mismatches; P8d
pairs 77 / 95 / 77), `-SOLSmokePlayerThruster` 78/78, `-SOLSmokeNpcPixel` 20/20, `-SOLSmokeNpcTraffic` 21/21.
Tests: `SOLTest.ThrusterBurst` 24/24, `SOLTest.Thruster` 61/61, `SOLTest.PlayerThruster` 7/7, `SOLTest.Npc` 273/273
(one passed with a warning in that run, none in the full run), full suite 2225/2225.

**Caveats:** VR floor not run (VR work is deferred). 1280x720 not run. Settings: the new tree A runs read byte-identical
copies of the main tree's `SOLSettings.sav` and `GameUserSettings.ini` (both trees log "slot SOLSettings loaded"); the
18:14 tree A block ran on defaults. Day drift: only this session's interleaved runs are compared; figures from other
days are not used. The player close-up series was not re-run after the build. The battle view and combat off were not
measured.

#### Worst-case views (final-review M1, 2026-11-30 evening local, log stamps 2026-12-01 01:25-02:15 UTC)

Main tree after the final-review fixes, 1920x1080, `-game -windowed`, `-corelimit=16`, `-ExecCmds="r.VSync 0"` (plus
`sol.ThrusterBursts 0` and / or `sol.Npc.Combat 0` per series), the player's settings (Epic: burst gate 4,800 m). Four
runs per state, interleaved on, off, off, on, on, off, off, on per series; no run discarded, no warm-up run. Each run is
the A minus B (plumes on minus off) delta of the NPC profile's own windows (4 + 4 per view, `STAT_SOL_NpcRedraw`
dumpave over 240 frames). New in the profile: a battle view between the spawn and lane views (the hull-drawn Full ship
with the most hulls within the burst gate, ridden at 260 m: 228 of 248 hulls inside the gate in run 1). Every bursts-on
run's A windows had burst commands (checked per run: spawn 15-26 hulls, battle 252-314, combat off battle 486-496) and
every bursts-off run's had 0. The battle target died and was re-picked 0-2 times per combat-on run (none with combat
off). Single-run GPU deltas over 0.20 ms: spawn 0.300 (bursts on) and battle 0.230 (bursts off), noise in both. Redraw delta in ms, mean (per run):

| View | Gate | Bursts on | Bursts off | Burst increment | Verdict |
|---|---|---|---|---|---|
| Spawn, combat on | 0.10 | 0.0759 (0.0680, 0.0827, 0.0765, 0.0765) | 0.0834 (0.0742, 0.0945, 0.0908, 0.0742) | -0.008 (noise) | PASS |
| Battle, combat on | 0.10 | 0.1482 (0.1462, 0.1498, 0.1550, 0.1418) | 0.1452 (0.1618, 0.1278, 0.1565, 0.1348) | +0.003 | **MISS** |
| Spawn, combat off | 0.12 | 0.1335 (0.1263, 0.1375, 0.1400, 0.1302) | 0.1223 (0.1120, 0.1262, 0.1250, 0.1260) | +0.011 | **MISS** |
| Battle, combat off | 0.12 | 0.2576 (0.2650, 0.2597, 0.2478, 0.2580) | 0.2173 (0.2175, 0.2127, 0.2257, 0.2133) | +0.040 | **MISS** |
| Lane, combat on / off | 0.10 / 0.12 | 0.0051 / 0.0037 | 0.0041 / 0.0032 | about 0 | PASS |

GPU delta (gate 0.20 ms), means: spawn 0.057 on / -0.098 off, battle -0.014 / 0.094, combat off spawn -0.015 / 0.029,
combat off battle 0.121 / 0.085: **PASS** in every view (run-to-run swings up to 0.3 ms, so the bursts' GPU share is not
resolved). Combat off keeps every ship alive, so more hulls are drawn (spawn 381-434 past the gate against 216-255 with
combat on).

**Player close-up** (`-SOLSmokePlayerThruster -SOLSmokePlayerThrusterProfile -SOLSmokePlayerThrusterManoeuvre`, new:
the windows fly reverse, strafes, up, down, pitch / yaw starts and stops and a roll, 0.5 s legs, by hand; A / B is
`sol.PlayerPlume` 1 / 0, which also removes the bursts): GPU delta mean -0.207 ms bursts on (-0.079, -0.260, -0.485,
-0.004), -0.035 bursts off (-0.058, -0.085, -0.061, 0.066): **not resolved, remains open.** The per-run deltas span
0.55 ms, wider than the 0.20 ms gate, and the legs follow the phase clock (5.5 s cycle) while a window is about 1.4 s, so
A and B windows fly different legs; puff frames in the bursts-on A windows ranged from 0 to 298 of 300 (one window that
should have covered pitch / yaw starts logged only 14, so whether the stick turns the ship in profile mode is not
verified). To fix: drive the leg from the window's frame index so every window flies the whole cycle, log translation
and rotation puff frames apart, verify the turns, and re-run.

**Verdicts (SDD 51 Q21, not relaxed):** the close manoeuvring battle view misses the 0.10 ms redraw gate and combat off
misses the 0.12 ms gate at both the spawn and the battle view. With `sol.ThrusterBursts 0` on this tree the same views
also miss (0.145 battle, 0.122 combat off spawn, 0.217 ms combat off battle), and the puffs add about 0.003, 0.011 and
0.040 ms there, which suggests most of the cost is the #51 set; HEAD (without the #55 changes) was not measured in these
views, so that is an inference, not a measurement. Per the brief the optimisation stopped here; nothing was changed.
Options for the user: (0) measure HEAD in a worktree in the battle and combat-off views to split #51 from #55; (1) accept the battle and combat-off figures (or set per-view gates) and record them as debt; (2) a CPU pass
on the per-hull placement work of the #51 set in dense views (`PlumeInstance`, packing and the upload range of hundreds
of hulls inside the gates); (3) a quality-scaled pixel gate on the plume / glow floats like the burst gate (pixel LOD
rule; a visible change, the user's call); (4) a tighter burst gate (`BURST_CPU_GATE_PX` above 1) saves at most the burst
increment (0.04 ms in the worst view), so it cannot close the misses alone.

**Final measurement and user decision (2026-11-30):** HEAD (the #54 build) was then measured on its own in the same views
(option 0), 1080p Epic redraw delta, plumes on minus off: battle combat on 0.133 ms, spawn combat off 0.126 ms, battle
combat off 0.216 ms. With #55 the figures are 0.148 / 0.134 / 0.258 ms, so #55 adds about 0.015 / 0 / 0.04-0.07 ms and
the misses come mostly from the #51 / #54 per-hull plume placement. The spawn view with combat on read 0.128 ms in two
late runs against 0.076 ms earlier (HEAD 0.091 ms): noisy, to be re-checked. **The user approved accepting the three
misses** (option 1); the debt (a CPU pass or a pixel gate on the plume and glow floats) is recorded in
`Docs/TECH_DEBT.md`.

### 55l: whole-ticket adversarial review

Fresh `opus`, xhigh, report only: performance and style against the SDD, `Docs/STYLE_GUIDE.md` and
`Docs/Research/UE_PERFORMANCE_GUIDELINES.md` (custom data and upload ranges, packed floats, Mass access and parallel
writes, per-frame allocation, MID churn, vertex cost, translucency and overdraw), briefed with the TECH_DEBT items above
so they are not re-reported. Fixes by an `opus` high subagent, then re-check against the SDD, full suite and the smokes
re-run. Commit.

### 55l2: review fixes (2026-11-28)

Fixes for the adversarial review, decided in SDD 55 3.3, built by an `opus` high subagent, then the full suite and the
smokes re-run and a commit.

1. **H1:** the Collect pass converts the Full AI rate into the drawn hull frame, `(-roll, pitch, -yaw)`, before
   smoothing (`SOLThruster::NpcDrawnHullRate`); the smoke oracle (P8b) derives its rate from the drawn basis; a unit test
   ties the AI rate to the torque sense of the drawn couple.
2. **M1:** scalar `ThrusterBurstSunlight` (default 1) on the player's burst material, driven from
   `ASOLBodyVisuals::GetShipSunTransmittance`; NPC puffs unchanged.
3. **M2 / M3:** cone normals corrected for non-uniformly scaled NPC hulls; burst material Specular 0, Roughness 1.
4. **M4:** pause, no code change (the puffs keep pulsing, Q9 amended).
5. **M5:** all puffs hidden while the time warp is above 1x, smoothers re-seeded (NaN) so they restart cleanly at 1x;
   the player's rotation smoother steps on the flight step's own real delta.
6. **M6:** `BurstThrustLocalG` is NaN = unset: re-seeded on creation / promotion, on leaving flame data, while
   `sol.ThrusterBursts 0` and on a time jump.
7. **LOW:** the player's glow CPU gate uses the quality-scaled gate (Q6); idle-hull fast path in the float writer;
   all-zero early-out in `SOLTH_JetStrength`.
8. U-turns: rotation puffs only (no side puffs), already reflected in 55f and 55j.

### 55m: docs, in-game text, README, metrics, close

Agent: `sonnet`, medium.

1. `Docs/GAME_MECHANICS.md` thruster rows (14 jets, mixing, translation and rotation strengths, length, opacity, life
   and pulsing, scaled fade, hull-drawn only, NPC smoothing tau 0.1 s, rotation from angular acceleration, the glow's
   scaled fade); in-game Info text (`Menu/SOLMenuText.h` plume paragraph: reverse, side and vertical thrust and the start
   and stop of a turn show short grey gas puffs) and `Docs/PLAYER_GUIDE.md` regenerated (`-SOLWritePlayerGuide`, stale
   check green).
2. `Docs/SDDs/51-thruster-plume.md` (4.6 points to SDD 55; Q30's time constant and Q31's port table marked superseded;
   the stale 4.14 / 7 / 9 names rewritten, TECH_DEBT item removed; glow statements, Q6), SDD 54 4.7 glow sentence (Q6),
   `Docs/ARCHITECTURE.md` (burst data flow, packed layout), `Docs/TECH_DEBT.md` (Mid hull-drawn edge cases: unsmoothed translation and no rotation puffs, Q3 / Q20, the user-approved limitation).
3. README gallery: 2-3 shots or GIFs in `Docs/Images/` (`55-*`). `Docs/Plans/STATUS.md` #55 to Done. Metrics. Final
   commit and push.

## Notes

- 2026-11-27: drafted with SDD 55 and the contract; Q1-Q12 open; `STATUS.md` #55 moved to In progress.
- 2026-11-28: user answers folded in (Q1-Q12; tau 0.1 s; Q11 changed: rotation puffs in scope). Parts re-split from
  55a-55h to 55a-55m (rotation tests, math, NPC and player wiring as their own parts; material and mesh re-authoring as
  one rebuild; look, profile and review separate). Open questions Q13-Q20 gate the parts named in the status line.
- 2026-11-28 (later): user answered Q13-Q20 (14 jets; Q14-Q18 and Q20 as recommended; Q19 changed to lit translucent plus
  a small ambient floor 0.1). Gate removed, nothing blocks 55a. `BURST_AMBIENT_FLOOR` added to the 55a constants and the
  material parameter `ThrusterBurstAmbient` to 55e.
- 2026-11-28 (55e, first agent, **stopped before the rebuild**): the Q19 ambient floor has no non-emissive mechanism
  in the legacy lit-translucent model (the project's ambient floors, M_SOLBody and the gas giants, are all emissive);
  the choice is put to the user, and `create_thruster_assets.py` refuses to rebuild `M_SOLThrusterBurst` while
  `BURST_AMBIENT_MECHANISM` is `None`. Done, not yet run in Unreal: the 55e shader functions in `SOLThruster.ush`
  (beside the legacy 6-port entry points the baked material still calls; NaN guards as bit tests, checked with the
  SDK dxc), the script (14-jet `burst_ports`, jet-code `verify_mesh`, the new burst graph: lit, forward-shaded per
  pixel `TLM_SurfacePerPixelLighting`, base colour, packed floats and ship phase in the vertex stage, jet phase
  interpolated, `ThrusterBurstLife`, `ThrusterBurstAmbient` 0.1), `BURST_EMISSIVE` and `*_SIDE_PORT_*` removed, the
  mirror's `Burst.w` = jet phase step plus `BurstLife` / `BurstAmbient`, `SOLTest.Thruster.MaterialAssets` extended
  (red until the rebuild: old burst defaults, 6 cones). Next: the user's floor decision, then the one rebuild, the
  SM6 dump check, removing the legacy entry points, the filtered and full suites.
- 2026-11-28 (55e, continuation, **rebuild done**): user decisions folded in. (1) Q19 mechanism = option A, an
  emissive floor: Emissive = `ThrusterBurstAmbient` (0.1, 0.4 since 2026-11-29, slider 0-0.5) x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX`
  / pi, two Multiply nodes and one Constant fed by parameters only (no port glow, no gas profile); the translucent
  blend weights it by the opacity (not multiplied again in the graph). The compiled shader folds it into a preshader
  constant (no per-pixel cost). `BURST_AMBIENT_MECHANISM` records it; the script now runs a preflight that resolves every
  Unreal Python name the burst graph uses before touching an asset. `SOLTest.Thruster.MaterialAssets`: the emissive
  assertion flipped test-after to "emissive = (ambient scalar x colour vector) x lux / pi, nothing else". (2) Player
  ports moved onto the hull surface (`SOLConstants.h`; the user's rule, the values picked here and awaiting the user's
  confirmation): fore / aft +-1 m (between the canopy and the tail fin, clear of
  the engines), roll x 6 m (ahead of the canopy and of the wing's leading edge), radius 1.5 m; static_asserts hold; no
  test pins the player values. Residual clipping (port points all clear): the aft side puffs start 0.125 m above the
  wing root and their 0.4 m base disc skims the wing; the fore side puffs' outer tails reach past the wing's leading
  edge. Rebuild (`-SOLRebuild -SOLOnly=M_SOLThrusterBurst,SM_SOLNpcHullCone,SM_SOLNpcHullBox,SM_SOLPlayerThrusters
  -AllowCommandletRendering`, one run): no compile errors; `M_SOLThrusterBurst` VS 799 / PS 1776 instructions, 6
  samplers (before VS 462 / PS 118; the causes are not isolated, likely the forward-shaded per-pixel lit translucency of
  Q19 for the PS and the 14-jet unpack plus lit interpolants for the VS; to be measured in 55k); the SM6 base pass VS holds the NaN / inf guards as 20 `and i32 ..., 2139095040` / `icmp eq` bit tests
  (dump with `r.DumpShaderDebugInfo=1`, `r.D3D.DumpD3DAsmFile=1`, deleted after); 14 burst cones per hull read back
  (player 172 triangles = 2 glow quads + 14 x 12). Only the four selected assets changed. Legacy 6-port `.ush` overloads
  and `SOLTH_PORT_*` removed after the rebuild (the trimmed `.ush` compiles as a DXIL library with the SDK dxc; no
  material calls the removed signatures). No smoke screenshot: the player and NPC burst floats are not written until
  the 55f-55i wiring, so the visual check is left to 55j.
- 2026-11-28 (55f, implementation, **not yet reviewed or committed**): NPC translation wiring done. Collect writes the
  attitude fragment (`BurstThrustLocalG`, zeroed on a respawn in `SOLNpcFullAiProcessor`), one EMA weight per frame
  (`SOLThruster::SmoothBurstThrustByWeight`, new, the dt / tau overload delegates to it; test-after
  `SOLTest.NpcThrust.BurstSmoother`), `FSOLNpcCpuShip::BurstCommands` (Full hull: smoothed, Mid hull: raw, dots and
  `sol.ThrusterBursts 0`: zero; rotation fields left 0 for 55g beside the translation smoother). `ASOLNpcVisuals`:
  quality factor once per frame, `BurstFloats` + `BurstPhase` through `ThrusterCustomData` (idle ships skip the jet
  gate), upload range on `HasThrusterFloats` (burst-only ships uploaded), the quality-scaled `PlumeInstance` glow gate,
  one burst and one glow MID (BeginPlay, re-applied after a `sol.NpcPlumes` switch, edges only on a k change). Cvar
  `sol.ThrusterBursts` (`SOL::THRUSTER_BURSTS_CVAR`, `USOLNpcSubsystem::AreThrusterBurstsEnabled`, read once on the game
  thread; 55h can use it). `BURST_PORT_COUNT` and `CUSTOM_BURST_REVERSE / _LATERAL / _VERTICAL` removed;
  **`CUSTOM_PLUME_LENGTH_M` kept until 55h** (the player's `PlumeCustomData`, its smoke and `SOLTest.NpcThrust` still
  use float 2 as the length). `-SOLSmokeThruster` extended: P5 compares all six floats, P6a-e (burst-only upload,
  phases per ship, none on dots or Mid non-lane ships, none on braking / accelerating lane ships, `sol.ThrusterBursts 0`
  at the spawn view, the shared scaled MIDs), P7 hand-over on every preset in the shipped functions (anchored on the
  live hull radius); P1 / P4 / P5 re-based off the plume length (float 2 is the phase). Results: full suite 2218 green;
  `-SOLSmokeThruster` 10/10 and `-SOLSmokeThruster -SOLSmokeThrusterRibbons` 4/4 at 1920x1080, **live runs at Epic (k 1)
  only** (the scaled fades at Low / Medium / High are covered by P7's math, not seen on screen). Findings for the user /
  later parts: (1) **the U-turn lane ship showed no side puff** (one sample, ribbon run; a lane hull faces its thrust,
  `SOLNpcRail::HullHeadingVelocityMps`, so step 5's "a U-turn ship side puffs" and 55j's NPC U-turn GIF do not hold by
  construction); (2) at the spawn view nearly every battle hull puffs (401 hulls with a puff in one frame, burst-only
  instanced frames 11108 against 9278 lit ones), so the ranged upload is near-full there: for 55j / 55k, nothing
  tuned; (3) no hull Mid ship off a lane was seen (that case holds by construction only); (4) 1 of 4 `-SOLSmokeThruster`
  runs crashed after "Game engine shut down" (access violation in Engine.dll, no symbols, log not kept), the other three
  and the ribbon run exited clean. The respawn
  reset and the Collect smoothing have no direct test. Remaining: adversarial review, `-SOLSmokeNpcPixel` /
  `-SOLSmokeNpcTraffic`, `graphify update`, commit; SDD 54 4.7 glow sentence in 55m; the docs' "mesh pool 32" was stale
  (`NPC_MESH_POOL_SIZE` 256), now corrected to 256 in both docs.
- 2026-11-29 (55h + 55i together, implementation, **not yet reviewed or committed**): `ASOLShipPawn::UpdateThrusterPlume`
  writes `ThrusterCustomData(plume, bursts, PLAYER_BURST_PHASE)` (send on change kept); `UpdatePlayerBursts`:
  translation from the step's `ThrustLocalG` unsmoothed, rotation from `SmoothAngularAccel` on `State.AngularVelocityRadPerS`
  (tau 0.1 s, the clamped `FApp::GetDeltaTime()` the NPC smoothers use, not the dilated world delta), then `PlayerBursts`
  at the applied preset's `k`; `sol.ThrusterBursts 0` returns zero and NaN-resets the smoother (the NPC path only skips
  it), as do `sol.PlayerPlume 0` and a possess. Re-seed events found: possess / unpossess (`NotifyControllerChanged`),
  every `USOLShipSubsystem::SetState` teleport (jump arrival and about 20 smoke placements; new `GetTeleportCount`) and
  every pilot reset (jump arrival, despawn / spawn, `GetPilotResetCount`). The pawn's own burst and glow MIDs
  (`UPROPERTY` members, created once in BeginPlay, set by slot name, edges only on a `k` change). `PlayerPlume`
  unchanged (its glow CPU gate stays unscaled, SDD 4.5; the material fade is scaled). `PlumeCustomData` and
  `CUSTOM_PLUME_LENGTH_M` removed; `SOLTest.NpcThrust.PlumeInstance` layout block moved to `ThrusterCustomData`
  (test-after); new test-after `SOLTest.PlayerThruster.BurstSequence`. `-SOLSmokePlayerThruster` extended (73/73 at
  1920x1080): Q1 compares all six floats; no puff at idle, 1 / 3 / 9 G forward; reverse, strafe L / R, up, down fire the
  jet table's set for that command alone; `sol.ThrusterBursts 0`; pitch / yaw / roll start (alpha 0.96-0.97 of the Q16
  reference, sign of the ship's own rate change), steady spin quiet, stop the opposite couple; first sample after a
  teleport adding 0.5 rad/s roll exactly 0; MIDs on both slots with `k`-scaled edges. **Deviation:** no jet-port pixel
  crops (no readback helper exists; the runner deletes the shots), left to 55j's look check. Live runs at Epic (`k` 1)
  only. Full suite 2221 green; `-SOLSmokeThruster` 16/16, `-SOLSmokeNpcPixel` 20/20, `-SOLSmokeNpcTraffic` 21/21, all
  four exits clean (no Engine.dll exit crash). Remaining: adversarial review (55f-55i), `graphify update`, commit.
- 2026-11-29 (look-check fixes, user decisions, **not yet reviewed or committed**): (A) the player's puff translation
  is smoothed like the NPCs' (`ASOLShipPawn::mBurstThrustEmaG`, `SmoothBurstThrust`, tau 0.1 s, NaN-seeded, re-seeded
  at the rotation smoother's four sites, stepped on `GetLastStepRealDeltaS`; the flame keeps the raw thrust). Test-after
  `SOLTest.PlayerThruster.BurstSequence` extended (ramp, hold, release, seed literals); `-SOLSmokePlayerThruster` gains
  B6 (first non-zero sample a ramp under 0.6, steady 1.0 / reverse >= 0.95) and restores `sol.ThrusterBursts` in
  PitchStart's second frame (the reverse residue would have outlasted the 0.35 s turn check). (B) Burst cone sides
  `SOL::Thruster::BURST_CONE_SIDES_NPC` 6 / `_PLAYER` 16 (script reads them; player mesh 452 triangles = 4 + 14 x 32);
  `SOLTH_BurstOpacity` / mirror: facing `1 - r^2`, along `(1 - t) x smoothstep(5 t)`; ThrusterBurst opacity cases
  re-pinned at t 0.2. One rebuild (`M_SOLThrusterBurst`, `SM_SOLPlayerThrusters`; only those two changed): VS 851 / PS
  729 instructions, 3 samplers, 0 errors; SM6 VS 24 `and i32 ..., 2139095040` NaN / inf bit tests. Results: full suite
  2223 green; `-SOLSmokeThruster` 16/16, `-SOLSmokePlayerThruster` 78/78, `-SOLSmokeNpcPixel` 20/20,
  `-SOLSmokeNpcTraffic` 21/21 at 1920x1080 (Epic only). Not checked by eye (no look-smoke shots). Remaining: look check,
  adversarial review, commit.
- 2026-11-28 (review fixes): H1, M1-M6 and the LOW items are decided and listed in part 55l2 and SDD 55 3.3. User
  decisions: lane U-turn shows rotation puffs only, no pause freeze (the game continues, Q9), player ports confirmed
  as built (Q14).
- 2026-11-30 (docs sync): STATUS #55 moved to Done, the final measurement and the user's acceptance of the three redraw misses recorded (55k, TECH_DEBT), game mechanics, in-game Info text, architecture and SDD 51 / 54 pointers synced.
