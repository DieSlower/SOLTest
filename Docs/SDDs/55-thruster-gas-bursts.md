<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# SDD 55: Thruster gas bursts (RCS puffs, translation and rotation)

**Issue:** [#55](https://github.com/DieSlower/SOLTest/issues/55) (split from #51, plan part 51g). Plan:
[`Plans/55-thruster-gas-bursts-plan.md`](../Plans/55-thruster-gas-bursts-plan.md). Test-first contract:
[`Plans/55-thruster-gas-bursts-contract.md`](../Plans/55-thruster-gas-bursts-contract.md). Research:
[`Research/RCS_TRANSLATION_ROTATION_AND_GAS_LOOK.md`](../Research/RCS_TRANSLATION_ROTATION_AND_GAS_LOOK.md) (one jet set
for translation and rotation, the mixing formula, the cold-gas look, the pixel-readability table). Builds on SDD 51
(section 4.6 gas bursts, Q7, Q27-Q32; 4.2 thrust sources; 4.10 per-instance custom data; R8 clock), SDD 54 (pixel
render tiers, Q7 flames on dots, Q12 quality factor), SDD 52 D8 (1080p-reference pixels) and SDD 2 (rotation sign
conventions).
**Status: Q1-Q20 ALL RESOLVED by the user 2026-11-28 (section 3.2); scope EXPANDED to rotation puffs (Q11 changed to in
scope). Q13-Q20 (raised by the expansion) were answered the same day, Q19 changed from the recommendation (small
ambient floor). No open questions remain. **Built: code, assets and tests are done (2026-11-30), committed in `9ca1de1`, issue closed; the look and
the measurements are in sections 4.7 and 7.**
**Review (2026-11-28): the adversarial review ran. Its findings H1, M1-M6 and the LOW items were fixed (section 3.3);
the user decisions on U-turns, pause and the player ports are folded in.** (The findings were fixed, section 3.3.)
**Persistence: none.** `SOL::Settings::SAVE_VERSION` stays 13 and `KEY_BINDING_LAYOUT_VERSION` stays 10. The quality
factor is read from the existing `QualityPreset`; every new field is transient (section 10). No save schema change is
needed by any resolved decision.

**Pixel rule (project docs, user rule 2026-11-21), repeated for every part:** LOD, fade, visibility and switching
thresholds are on-screen pixels (1080p reference pixels), never distance or object counts; graphics quality scales the
pixel thresholds. Distance appears only as a derived figure. The fixed pools (hull budget 20,000, mesh pool 256, Full AI
budget 4,000) are hard limits, reported as limitations when they bind, never used as the LOD rule. Kilometre figures
below assume the reference focal `f` = 960 (90 degrees, 16:9); the game's real focal is lower, so real distances are
shorter in proportion to `f` (SDD 54 4.7 note); the pixel figures are exact.

## 1. Problem

Only forward thrust shows anything: reverse, strafe and vertical thrust light nothing (`GAME_MECHANICS.md`, player and
NPC thruster rows: "until the 51g gas bursts"), and turning shows nothing at all. SDD 51 designed short, nearly
transparent gas puffs for translation (section 4.6) and #51 built the pure math, constants, burst material, shader and
mesh sections, but never fed them: every burst float is written as 0 (`SOLThruster::PlumeCustomData`), so the puffs
have never been drawn or seen. Issue #55 wires them on the player and the hull-drawn NPCs, smooths the NPC source,
and (user 2026-11-28) adds **rotation puffs** at the start and stop of a turn from one shared RCS jet set, with a
cold-gas look; it verifies the look, profiles it and documents it.

## 2. Goals and non-goals

**Goals**

- Reverse, lateral and vertical thrust show gas bursts on the player and on hull-drawn NPCs, from a shared 14-jet RCS
  set (section 4.2), sized and faded per SDD 51 Q32, visually distinct from the main flame.
- **Rotation puffs:** the start and stop of a turn (hull angular acceleration) fire the couple jets of that axis;
  steady turns are quiet (section 4.4).
- NPC translation bursts from the Collect pass's thrust vector smoothed by an EMA with tau 0.1 s in the hull frame;
  NPC rotation from the Full AI's angular rate, smoothed the same way (sections 4.3, 4.4).
- Visibility by the puff's own on-screen length, with the thresholds scaled by graphics quality (project rule).
- Cold-gas look: grey-white translucent expanding gas, no glow at the ports, no additive blend, no emissive glow (the emissive pin carries only the Q19 ambient floor), puff life
  0.15-0.4 s with a fast rise and slow fall, about 9 Hz pulsing, opacity at most 0.25 (section 4.7).
- No per-frame allocation, no new per-ship pass, inside the SDD 51 Q21 gates (which already include the bursts; the
  rotation puffs are inside the same gates).
- GIFs and screenshots of reverse, strafe, vertical and turn puffs (issue #55 asks for GIFs).

**Non-goals**

- Bursts on dot-drawn or hidden ships: Q27 stands (SDD 54 Q7 amended the flame only). Section 4.8 shows a burst is
  under 0.6 px where a hull becomes a dot.
- Rotation puffs on Mid hull-drawn ships (no angular source; Q20, user-approved: none, a recorded limitation).
- Sound (SDD 51 D9), a new hull (TECH_DEBT, the 30 m placeholder), VR work (record only until after procedural
  terrain), a hypergolic-style start flash (research report: kept out of the default look).
- The flame CPU gate miss at the spawn view (TECH_DEBT, 0.054 ms against 0.05 ms): bursts do not touch the flame
  store, so the figure must not move; it is not fixed here.

## 3. Decisions

### 3.1 Earlier decisions (user, SDD 51 grill 2026-11-20 / 21; not re-asked)

| # | Decision | Where | State |
|---|---|---|---|
| SDD 51 Q7 | Reverse, lateral and vertical thrust show clear gas bursts: short, nearly transparent puffs, visually different from the main flame, on the player and NPCs; NPC per-direction thrust from the acceleration vector | 4.2, 4.3 | Kept |
| SDD 51 Q27 | Bursts only on ships drawn with a hull mesh, never on dots; the burst's own on-screen pixel size decides its fade | 4.6, 4.8 | Kept (rotation puffs alike) |
| SDD 51 Q30 | NPC burst acceleration only for ships with a drawn hull, smoothed over about 0.25 s in the existing Collect pass, its cost profiled | 4.3 | **Time constant superseded by Q2 (0.1 s, user 2026-11-28)**; the rest kept |
| SDD 51 Q31 | Fixed per-hull port table in `SOLConstants.h`: a bow pair plus 4 side ports, no stern ports | 4.2 | **Superseded by the 14-jet table (Q11 (c), user 2026-11-28)**; the bow pair, "fixed per-hull table in `SOLConstants.h`" and "no stern ports" kept |
| SDD 51 Q32 | Very small next to the main plume: `L_b = L_hull / 6 x s`; opacity scales with G, clamped at `BURST_REF_G` 1.5 G | 4.2, 4.7 | Kept (rotation puffs use the same length rule) |
| SDD 51 Q3 | Mid non-lane ships (cluster, battle, orbit rails) have no thrust model: no plume, no bursts | 4.3 | Kept |
| SDD 51 Q8 | The player's thrust is the time-weighted mean of the flight step's substeps, no extra smoothing | 4.5 | Kept for the flame; the player's rotation source is smoothed (Q11 (a)) and, since the 2026-11-29 look check (user decision), its puff translation too (the NPCs' 0.1 s EMA, 4.5) |
| SDD 51 Q21 | Gates for the whole #51 set, bursts included: NPC redraw CPU delta at most 0.10 ms (0.12 ms combat off, 51c), GPU at most 0.20 ms at 1920x1080; interleaved A/B; VR recorded only | 7 | Kept; rotation puffs inside the same gates |
| Issue #55 | "exclude gravity and Mid non-lane ships"; renderer wiring, tests, profile, review, GIFs | 4.3, 9 | Kept |

### 3.2 Resolved for #55 (user, 2026-11-28)

| # | Decision | Where |
|---|---|---|
| Q1 | NPC translation source = the Collect pass's existing thrust vector (lane rail thrust plus the Full AI's deviation velocity change); gravity and Mid non-lane ships drop out by construction | 4.3 |
| Q2 | Smoothing = exponential moving average, **tau = 0.1 s** (chosen after previews), frame-rate independent weight `alpha = 1 - exp(-dt / tau)` | 4.3, 4.4 |
| Q3 | Smoothing state on the Full ships' `FSOLNpcAttitudeFragment`, updated for every Full ship with flame data; Mid hull-drawn ships use their raw rail thrust | 4.3 |
| Q4 | Burst pixel fade 0.5-1 px scaled by the shared quality factor (Low x10, Medium x4.6, High x2.2, Epic and Cinematic x1) through a material instance | 4.6 |
| Q5 | The player alike: the same scaled fade, no exemption | 4.5, 4.6 |
| Q6 | Fix the nozzle-glow pop at the hull switch in #55: scale the glow fade (material and CPU gate) the same way; correct the SDD 54 4.7 and SDD 51 statements | 4.6, 11 |
| Q7 | Flicker phase per ship from the NPC index (`BurstPhase`), fixed (`PLAYER_BURST_PHASE`) for the player | 4.7 |
| Q8 | The phase travels in per-ship float 2 (unused since R10), renamed `CUSTOM_BURST_PHASE` | 4.9 |
| Q9 | Game-time clock (`ResolvedView.GameTime`). **Amended 2026-11-28 (user):** the game and all game elements continue during the pause and open menus, so the puffs keep pulsing with game time like the flames; nothing freezes for the pause menu | 4.7 |
| Q10 | One rebuild of `M_SOLThrusterBurst` by `create_thruster_assets.py` with the editor closed. **Consequence of Q11 (c), flagged:** the same single script run also rebuilds the three thruster meshes (`SM_SOLNpcHullCone`, `SM_SOLNpcHullBox`, `SM_SOLPlayerThrusters`), because the burst section grows from 6 to 14 cones | 4.9 |
| Q11 | **CHANGED: rotation puffs IN SCOPE.** (a) driver = hull angular acceleration (start / stop of a turn), smoothed like thrust in the hull frame with tau 0.1 s; NPC source the Full AI's heading change (its attitude angular rate), the player's angular rate; steady turns quiet. (b) On hull-drawn ships and the player, the same pixel fades as translation bursts, quality-scaled. (c) Port layout per the research report: bow pair, fore and aft side jets L / R / U / D, plus tangential roll jets, one shared set for translation and rotation, mixing `u_i = clamp(max(0, f_i . T) + max(0, r_i . W), 0, 1)` (minimum impulse bit and pulse phase hash optional, Q17, Q18). (d) Look: cold gas, grey-white translucent expanding gas, no glow at the ports, no additive blend, no emissive (glow; the Q19 floor later uses the emissive pin), life 0.15-0.4 s with a fast rise and slow fall, about 9 Hz pulsing, opacity at most 0.25, per the report's pixel-readability table; the nozzle main-engine glow is unaffected | 4.2, 4.4, 4.7 |
| Q12 | Smooth in the hull frame (project the raw thrust on the drawn basis, then smooth) | 4.3 |
| Q13 | **14 jets** (the report's 10 plus 4 tangential roll jets), chosen by the user after seeing the 10-vs-14 diagram. Each jet fires only for its table entry (roll jets never for translation, the bow pair never for rotation), so a rotation is always a pure couple | 4.2 |
| Q14 | Port stations accepted: fore and aft symmetric about the hull origin (cone +-6 m, box +-10 m, player +-4 m), roll jets at mid-hull on the surface (cone radius 3 m, box y 7.5 / z 2.7 m, player 1.5 m), bow pair unchanged, equal strength per couple (unit torque weights); the player values are checked against the mesh surface and reported. **Player amended 2026-11-28 (part 55e):** the user ruled that the player's ports move onto the hull surface so no puff starts inside the canopy, tail fin, engines or wing; the values fore / aft +-1 m and roll jets x 6 m (radius 1.5 m unchanged) were picked by the 55e implementer and are now **user-confirmed as built (2026-11-28)** (fore / aft is forced near +-1 m by the R3 symmetry, the canopy and the fin; roll x is free, 6 m departs from "mid-hull", the other clear band is about 0.4-1.35 m; a change needs another `SM_SOLPlayerThrusters` rebuild) | 4.2 |
| Q15 | **Packed layout**: translation and rotation of each axis packed into one float (sign-magnitude, 12 bits each), the per-ship custom data stays 6 floats (no upload or memory growth) | 4.9 |
| Q16 | Reference turn accelerations roll 4.0, pitch and yaw 3.0 rad/s^2 for every ship (the player's envelope), puffs ramp from 5 % to full (1.0) of the reference | 4.4 |
| Q17 | Minimum impulse bit off (`BURST_MIN_IMPULSE` 0), kept as a tunable for the look check | 4.2 |
| Q18 | Per-jet pulse phase (`frac(shipPhase + jetIndex x (sqrt 2 - 1))`), pulse-width gate off but kept as a material switch, puff life `lerp(0.15 s, 0.4 s, u)` | 4.7 |
| Q19 | **CHANGED from the recommendation: lit translucent WITH A SMALL AMBIENT FLOOR** so puffs stay faintly visible in planet shadow. No glow at the ports. Floor `BURST_AMBIENT_FLOOR` = 0.1 of the lit result (a tunable, default small, flagged for the look check in 55j); **raised to 0.4 by the user after the look check (2026-11-29)**. **Mechanism decided by the user 2026-11-28 (option A, part 55e):** a small emissive floor, Emissive = `ThrusterBurstAmbient` x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX` / pi, from parameters only (no port glow), weighted by the translucent blend's opacity (at most 0.25) so it reads as a faint grey | 4.7, 4.9 |
| Q20 | Mid hull-drawn ships get no rotation puffs; recorded as a limitation in `TECH_DEBT.md` when implementing (55m) | 4.4 |

### 3.3 Review fixes (2026-11-28)

The adversarial review (H1, M1-M6, LOW) is resolved as follows. The user decisions on U-turns, pause and the player
ports are folded into Q9, Q14 and sections 4.4, 4.7 and 9.

| # | Fix |
|---|---|
| H1 | NPC rotation puffs fired the mirror couple for roll and yaw. The Full AI's attitude and rate are right-handed ecliptic axes (local Y = left), but the drawn hull is built from `EclipticToUnreal(heading / top)` with `y = z x x` (local Y = right). The Collect pass now converts the AI rate into the drawn hull frame, `(-roll, pitch, -yaw)`, before smoothing (`SOLThruster::NpcDrawnHullRate`). The smoke oracle (P8b) derives its rate from the drawn basis, and a unit test ties the AI rate to the torque sense of the drawn couple. Translation and the player are unaffected |
| M1 | The player's burst material gets a scalar `ThrusterBurstSunlight` (default 1) that multiplies the lit base colour, driven from the ship's sunlight transmittance (`ASOLBodyVisuals::GetShipSunTransmittance`), so player puffs darken to the ambient floor in planet shadow. NPC puffs unchanged |
| M2 | Burst cone normals corrected for non-uniformly scaled NPC hulls |
| M3 | Burst material Specular 0, Roughness 1 |
| M4 | Pause: user decision (Q9 amended), the game continues during the pause and open menus, so the puffs keep pulsing. No code change |
| M5 | All puffs (translation and rotation, NPC and player) are hidden while the time warp is above 1x, like the space dust. The smoothers are re-seeded (NaN) and restart cleanly when the warp returns to 1x, which also covers the flight step's kinematic attitude snap on long warp substeps. The player's rotation smoother steps on the flight step's own real delta |
| M6 | The NPC translation smoother (`BurstThrustLocalG`) is NaN = unset like the rotation one: re-seeded from the raw thrust on creation or promotion, when a ship leaves flame data, while the bursts are off (`sol.ThrusterBursts 0`) and on a time jump, so there is no grow-in from zero |
| LOW | The player's glow CPU gate uses the quality-scaled gate (Q6), superseding the "unscaled" statement of 4.5. Small CPU fast paths: idle hull in the float writer, all-zero early-out in `SOLTH_JetStrength` |
| U-turn | User decision: a lane U-turn shows rotation puffs only, no side (translation) puffs |

## 4. Design

### 4.1 What already exists (code survey, HEAD `7417002`)

| Piece | Where | State |
|---|---|---|
| Axis split | `SOLThruster::ThrustAxes` (`Visuals/SOLThrusterMath`) | Main, Reverse, Right, Left, Up, Down (G, each >= 0); tested (`SOLTest.Thruster.GasBursts`) |
| Strength, length, exhaust | `BurstStrength(g, minG, refG)`, `BurstLengthM(L_hull, s)`, `BurstExhaustDir` | Built and tested; `BURST_MIN_G` 0.05, `BURST_REF_G` 1.5, `BURST_LENGTH_HULL_DIVISOR` 6 |
| Port table | `SOL::Thruster::*_PORT_*` (SDD 51 Q31) | Bow pair plus 4 centre-line side ports on the cone, box and player hulls; `BURST_PORT_COUNT` 6: **replaced** (4.2) |
| Mesh sections | `Tools/Fx/create_thruster_assets.py` (`burst_ports`, `thruster_sections`) | Slot `Burst`: 6 flaring cones (6 sides) built at full length, UV5.y the port code 0-4: **replaced by 14 cones with jet codes** |
| Material | `M_SOLThrusterBurst` (translucent, **unlit**, emissive `BURST_COLOUR x BURST_EMISSIVE`, ISM usage) | Vertex `SOLTH_BurstVertex`, pixel `SOLTH_BurstOpacity` (`Shaders/Private/SOLThruster.ush`); compile-checked only, never seen by eye: **re-authored** (4.7, 4.9) |
| Per-ship floats | `SOL::ThrusterMaterialParams` 3 / 4 / 5 | Reverse, lateral, vertical; **always written 0** (`PlumeCustomData`): **re-laid out** (4.9) |
| Look constants | `BURST_MAX_OPACITY` 0.25, `BURST_BASE_RADIUS_LENGTHS` 0.12, `BURST_TAIL_RADIUS_LENGTHS` 0.4, `BURST_FLICKER_HZ` 9, `BURST_FLICKER_DEPTH` 0.35, `BURST_EMISSIVE` 0.6, `BURST_COLOUR` grey-white | `SOLThrusterMirror::MaterialVectors` (`SOLTest.Thruster.MaterialAssets` pins them): `BURST_EMISSIVE` goes (no emissive glow; the emissive pin carries only the Q19 ambient floor) |
| Burst pixel fade | `ThrusterBurstShape.zw` = `CONE_FADE_LOW_PX` 0.5, `CONE_FADE_HIGH_PX` 1.0 | A fixed material default, not quality-scaled: **scaled** (Q4) |
| Flicker | `SOLTH_BurstOpacity` | Phase = `PerInstanceRandom`, clock `ResolvedView.RealTime`: **per-ship float, game time** (Q7-Q9) |
| NPC thrust | `USOLNpcTierProcessor::CollectChunk` | `FSOLNpcCpuShip::ThrustLocalG` = lane rail thrust plus, on a Full ship, its AI deviation acceleration (`FSOLNpcAttitudeFragment::AchievedAccelMps2`), projected on the drawn hull basis; zero for Coast, Flip and non-lane rails; unsmoothed |
| NPC angular rate | `FSOLNpcAttitudeFragment::AngularVelocityRadPerS` (Full ships only) | Ship-local axes X roll, Y pitch, Z yaw, written by the Full AI's 6-DOF step (`SOLNewtonian` under the class envelope) |
| Player angular rate | `FSOLShipStateFragment::State.AngularVelocityRadPerS` | Same axes and signs (SDD 2: +pitch forward gains +up, +roll up gains +right, +yaw forward gains +right; `SOLNewtonianFlight.cpp` negates roll and pitch for the right-handed quaternion) |
| Collect gate | `SOLThruster::NpcThrustGateM` | Burst term `f BurstLengthM(L_hull, 1) / CONE_FADE_LOW_PX` = 9.6 km for a 30 m hull; still a conservative bound for rotation puffs (same maximum length) |
| NPC custom data upload | `ASOLNpcVisuals::UpdateCpuShips` | Ranged `SetCustomData` over slots with `plume.Brightness > 0`: a burst-only ship would never be uploaded |
| Player | `ASOLShipPawn::UpdateThrusterPlume` | `PlayerPlume` then `PlumeCustomData` into the `ThrusterMesh` custom primitive data, sent only on change |

### 4.2 Jet set and mixing (Q11 (c), Q13, Q14, Q17; all user-approved)

One set of 14 jets serves translation and rotation (research report section 1: the report's 10 jets, bow pair plus
fore and aft side jets L / R / U / D, plus 4 tangential roll jets). Hull frame X nose, Y right, Z top; "gas" is the
exhaust direction, the force on the ship `f = -gas`. Every jet is axis-aligned, so the mixing formula is exact with
unit vectors: each jet has a **translation code** (the force axis it serves, or none) and a **rotation code** (the
rotation sense it serves, or none), from the report's fire table (Q13, user-approved: roll jets serve rotation only,
the bow pair translation only).

| Index | Jet | Port (station, offset) | Gas | Translation (force) | Rotation (SDD 2 sense) |
|---|---|---|---|---|---|
| 0 | Bow right | bow, +Y | +X | reverse (-X) | none |
| 1 | Bow left | bow, -Y | +X | reverse (-X) | none |
| 2 | Fore left | fore, -Y | -Y | +Y (strafe right) | +yaw (nose right) |
| 3 | Fore right | fore, +Y | +Y | -Y | -yaw |
| 4 | Aft left | aft, -Y | -Y | +Y | -yaw |
| 5 | Aft right | aft, +Y | +Y | -Y | +yaw |
| 6 | Fore bottom | fore, -Z | -Z | +Z (up) | +pitch (nose up) |
| 7 | Fore top | fore, +Z | +Z | -Z | -pitch |
| 8 | Aft bottom | aft, -Z | -Z | +Z | -pitch |
| 9 | Aft top | aft, +Z | +Z | -Z | +pitch |
| 10 | Roll top | mid, +Z | -Y | none | +roll (up gains +right) |
| 11 | Roll bottom | mid, -Z | +Y | none | +roll |
| 12 | Roll right | mid, +Y | -Z | none | -roll |
| 13 | Roll left | mid, -Y | +Z | none | -roll |

Signs follow SDD 2 (`SOLNewtonianFlight.cpp`): with a jet at `p` and force `f`, the sense it drives is
`(p.Z f.Y - p.Y f.Z, p.X f.Z - p.Z f.X, p.X f.Y - p.Y f.X)` (roll, pitch, yaw): the right-handed `p x f` with roll and
pitch negated. The table holds when the fore station is ahead of the hull origin and the aft station behind it
(Q14); the contract checks every coded sign against this formula and the port constants. Every rotation sense fires
a **couple** (net force zero): +yaw = jets 2 + 5, +pitch = 6 + 9, +roll = 10 + 11, and so on. Pure translation fires
jets that share the same force, whose torques cancel when the fore and aft stations are symmetric about the origin
(Q14, user-approved: symmetric stations; the bow pair's yaw arms cancel by the pair's symmetry).

**Commands.** `T` = the translation strengths (Reverse in [0, 1], Lateral and Vertical in [-1, 1], the existing
SDD 51 4.6 ramp on the hull-frame G: `BurstStrength(g, BURST_MIN_G, BURST_REF_G)`). `W` = the rotation strengths
(Roll, Pitch, Yaw in [-1, 1]) from the smoothed angular acceleration (4.4). Per jet:

`u_i = clamp(max(0, T_axis(i) x sign_t(i)) + max(0, W_axis(i) x sign_r(i)), 0, 1)`, then the minimum impulse bit:
`u_i = 0 if u_i < MIB` (Q17, user-approved: MIB 0, the parameter kept tunable for the look check).

Example (contract): `T` = (Reverse 0.6, Lateral 0.4, Vertical -0.7), `W` = (Roll 0.3, Pitch -0.5, Yaw 0.2) gives
u = 0.6, 0.6, 0.6, 0, 0.4, 0.2, 0, 1 (clamped from 1.2), 0.5, 0.7, 0.3, 0.3, 0, 0.

**Puff size.** A jet's puff length is `L_b = L_hull / 6 x u_i` (Q32, the same rule for every jet): 5 m on a 30 m NPC
hull and 3.33 m on the 20 m player at `u` = 1.

| Component G | 0.05 | 0.5 | 0.825 | 1.0 | 1.5 and above |
|---|---|---|---|---|---|
| Strength `s` | 0 | 0.310345 | 0.534483 | 0.655172 | 1 |
| `L_b`, 30 m NPC hull | 0 | 1.552 m | 2.672 m | 3.276 m | 5.0 m |
| `L_b`, 20 m player hull | 0 | 1.034 m | 1.782 m | 2.184 m | 3.333 m |

**Port stations (Q14, user-approved values, provisional on the placeholder hulls like SDD 51 Q31):** the bow pair is
unchanged; the fore and aft stations are symmetric about the hull origin; the roll jets sit at the origin station on
the hull surface. The player's ports are user-confirmed as built: fore / aft +-1 m, roll jets x 6 m.

| Hull | Bow pair (x, +-y) | Fore / aft station x | Side offset y / z at the stations | Roll jets (x, y, z) |
|---|---|---|---|---|
| NPC cone (faction 0, radius `(15 - x) / 5`) | 7.5, 1.5 (unchanged) | +6 / -6 | 1.8 at fore, 4.2 at aft (the local radius) | x 0, radius 3.0 |
| NPC box (faction 1, 30 x 15 x 5.4 m) | 15.0, 3.75 (unchanged) | +10 / -10 | y 7.5, z 2.7 (the faces) | x 0, y 7.5 / z 2.7 |
| Player (20 m) | 8.0, 1.2 (unchanged) | +1 / -1 (was +4 / -4: fore top inside the canopy, aft top inside the tail fin, aft side ports on the engines' front faces; moved in 55e per the user's 2026-11-28 rule, values picked by the implementer) | 1.5 (on the fuselage) | x 6 (was 0: roll L / R fired down through the wing's leading edge), radius 1.5 |

No jet lies behind the main nozzles (the aft stations -6 m, -10 m and -4 m are ahead of the nozzle planes -15 m,
-15 m and -8 m): "no stern ports" (SDD 51 Q31) holds.

### 4.3 NPC translation source (Q1, Q2, Q3, Q12)

The burst source is the thrust vector the Collect pass already builds for the main plume, before projection:
`thrustMps2 = LaneThrustMps2(rail) + AchievedAccelMps2` (the second term on Full ships only). It is the ship's
velocity change minus the free-fall part, so gravity and the Mid non-lane ships drop out by construction (Q1).

**Smoothing (Q2):** an exponential moving average with `BURST_SMOOTHING_TAU_S` = 0.1 s:
`y += (x - y) (1 - exp(-dt / tau))`, `dt` the NPC frame's real delta (the clock the Full AI steps with). Frame-rate
independent; one vector of state per ship; the weight is a frame constant, computed once per frame. Step response:
63.2 % after 0.1 s, 86.5 % after 0.2 s, 95.0 % after 0.3 s; at 60 fps the per-frame weight is 0.153518; a 2 s hitch
gives weight 0.999999998 (the new value). The main plume keeps the unsmoothed source.

**Smoothing frame (Q12):** the raw thrust is projected on the drawn hull basis (`SOLThruster::HullThrustLocalG`) and
the hull-frame vector (G) is smoothed. World-frame smoothing would show phantom side thrust on a turning ship burning
along its nose, `G omega tau / (1 + omega^2 tau^2)`: on a 1.65 G burn with tau 0.1 s that is 0.082 G (strength 0.022)
at 0.5 rad/s, 0.163 G (0.078) at 1 rad/s, 0.253 G (0.140) at 1.57 rad/s and 0.346 G (0.204) at 2.2 rad/s (scripted).

**State (Q3):** a transient `FVector3f BurstThrustLocalG` (hull frame, G) on `FSOLNpcAttitudeFragment` (Full ships
only, at most the 4,000 Full budget), updated for every Full ship with flame data (inside the thrust gate), so it is
never stale when a ship becomes a hull. It starts as NaN (unset) like the rotation state (review M6) and is re-seeded from the first raw sample, so there is no grow-in
from zero: on promotion, respawn, a time jump, when a ship leaves flame data, while the bursts are off and above 1x warp. Mid hull-drawn ships (only while
the Full budget binds; the hull switch is 4 px, about 8.3 km, inside the 50 km Full radius) use their raw projected
rail thrust, which is analytic and noise-free except a Turn's start and end (TECH_DEBT note, 11).

### 4.4 Rotation source (Q11 (a), Q16, Q20; all user-approved)

**Driver:** the hull's angular acceleration, smoothed with the same EMA (tau 0.1 s) in hull axes. A steady turn has
zero angular acceleration, so it is quiet; the start of a turn fires the couple of that axis and the stop fires the
opposite couple, the way a real RCS starts and stops a rotation.

**Smoothed derivative from one state vector.** The angular rates are already in hull (ship-local) axes, so the hull
frame needs no projection (Q12 holds by construction). Rather than differencing two frames and then smoothing (two
state vectors), the EMA is applied to the angular **rate** and the smoothed acceleration is read from it:

`e_new = e + (omega - e) (1 - exp(-dt / tau))`, `alpha_s = (e_new - e) / dt` (the mean slope of the smoothed rate over
the frame; at a zero `dt`, `alpha_s = (omega - e) / tau`, the filter's instantaneous slope, and `e` is unchanged. The pause
menu does not produce a zero delta: the game continues and the puffs keep pulsing, Q9)

This is the derivative of the low-passed rate, so `alpha_s` is the angular acceleration low-passed with time constant
tau, from one `FVector3f` of state, and its sum over frames is exactly the change of the smoothed rate. The mean-slope
form is frame-rate independent and unbiased: a ramp at 3 rad/s^2 (the player's pitch envelope) gives 2.97979 rad/s^2
after 0.5 s at 30, 60 and 120 fps alike (= 3 (1 - e^-5), the continuous value) and converges to exactly 3, so a
full-authority turn reaches the full puff (Q16). The form `(omega - e_new) / tau` was rejected: it reads 2.74 at 60 fps
and 2.51 at 30 fps on the same ramp. Other values (contract): a rate step 0 to 1 rad/s at 60 fps gives 9.2111 rad/s^2
on the first frame, 7.7970 on the second, 0.00049 after 1 s.

**Seed (not zero):** the state starts as NaN (unset); the first sample sets `e = omega`, `alpha_s = 0`. A zero seed
would show a phantom full puff of `omega / tau` on the first sample of a ship already turning (a promoted Full ship, the
player after a jump). The NPC fragment field defaults to NaN and is reset to NaN on a respawn; the player's pawn member
starts NaN and is reset to NaN when the pawn is possessed, jumps or teleports (implementer finds the events, reports).

**Sources (Q11 (a)):** NPC = `FSOLNpcAttitudeFragment::AngularVelocityRadPerS` (the Full AI's heading change rate from
its 6-DOF step; the implementer confirms it is the post-step rate in ship-local SDD 2 axes, the fragment comment says so
while `FSOLNpcCombat`'s ship comment is ambiguous, and reports); player = `FSOLShipStateFragment::State.
AngularVelocityRadPerS` (end of the flight step), stepped with the flight step's own real delta (review M5).

**State:** a transient `FVector3f BurstRateEmaRadPerS` on `FSOLNpcAttitudeFragment` (+12 bytes; with Q3's
`BurstThrustLocalG`, +24 bytes per Full ship, 96 KB at the 4,000 budget), updated for every Full ship with flame data
like Q3. Player: one `FVector3f` member on `ASOLShipPawn`.

**Strength (Q16, user-approved):** per axis `W_k = sign(alpha_k) x clamp((|alpha_k| / alphaRef_k - minF) / (refF -
minF), 0, 1)` with `alphaRef` = the player's envelope (roll 4.0, pitch 3.0, yaw 3.0 rad/s^2, `SOL::PLAYER_ANGULAR_
ACCEL_*`) for every ship, `minF` 0.05 and `refF` 1.0 (full authority = full puff, as `BURST_REF_G` 1.5 G is the
player's full reverse). Example: `alpha` (2.0, -1.5, 3.0) gives `W` (0.473684, -0.473684, 1.0).

**Mid hull-drawn ships (Q20, user-approved):** no rotation puffs: they have no attitude fragment and no angular rate,
they exist only while the Full budget binds, and their rail heading changes only at a Turn's start and end. Recorded in
`TECH_DEBT.md` as a limitation when implementing (plan 55m).

### 4.5 Player source (SDD 51 Q8, Q5, Q11)

Translation: `FSOLShipStateFragment::ThrustLocalG` (substep time-weighted mean), smoothed for the puffs only by the
NPCs' EMA (`SOLThruster::SmoothBurstThrust` in the hull frame, tau 0.1 s, `ASOLShipPawn::mBurstThrustEmaG`, NaN =
unset and re-seeded from the step thrust on a possess, teleport, jump, pilot reset, `sol.ThrusterBursts 0`,
`sol.PlayerPlume 0` and warp above 1x, exactly like the rotation smoother, stepped on the same flight-step real delta).
**Look-check fix 2026-11-29 (user decision):** this replaced "no extra smoothing (SDD 51 Q8)", whose puffs popped on and
off in one frame; a 1.5 G reverse burn from rest now reaches 0.12 of full on its first 60 fps frame, 0.62 after 0.1 s
and 0.99 after 0.5 s, and falls under `BURST_MIN_G` 0.34 s after release. A side effect: a reverse puff after full
forward thrust waits about 0.11 s while the smoothed X component crosses zero. The flame keeps the raw thrust. Rotation: the smoothed angular acceleration of 4.4 (the derivative needs the
smoothing). A new pure `SOLThruster::PlayerBursts(thrustLocalG, angularAccelRadPerS2, distanceM, focalRefPx,
qualityScale)` composes `TranslationBursts`, `RotationBursts` and `BurstFloats` with the `SOL::` constants; `PlayerPlume`
does not change. `sol.PlayerPlume 0` hides the bursts with the rest of `ThrusterMesh` (already so). The player's
3.33 m puff at the 60 m chase camera is 53 px, so it never reaches a fade edge in flight; the same scaled fade applies
(Q5, no exemption).

### 4.6 Pixel rule and quality scaling (Q4, Q5, Q6, SDD 51 Q27)

The shader fades each puff by its true on-screen length `px = f L_b / d` (port-to-camera distance, reference px):
alpha 0 at the low edge, 1 at the high edge, linear between (`SOLTH_BurstVertex`). Both edges are multiplied by the
shared quality factor `k` = `RIBBON_VANISH_PX_BY_QUALITY[preset] / [Epic]` (Low 10, Medium 4.6, High 2.2, Epic and
Cinematic 1; `SOLLaneNetwork::LaneTunnelQualityScale`, the factor of SDD 53's tunnel classes and SDD 54 Q12's hull
switch). One `UMaterialInstanceDynamic` of `M_SOLThrusterBurst` owned by `ASOLNpcVisuals` is set on the `Burst` slot of
both hull ISMs and the 256 pool meshes; its `ThrusterBurstShape.zw` is rewritten only when the preset changes
(`BurstShapeVector(k)`). The player's `ThrusterMesh` gets its own burst instance (Q5). Rotation puffs use the same
material, edges and rule (Q11 (b)).

Full-strength puff (5 m on the 30 m hull) at the hull-to-dot switch (promoted at `4 k` px, kept down to `4 k / 1.1`):

| Preset (`k`) | Hull at switch (px) | Puff at switch (px) | Alpha, fixed 0.5-1 px | Alpha, scaled `0.5 k`-`k` px |
|---|---|---|---|---|
| Low (10) | 40.0 / 36.4 | 5.80 / 5.28 | 1 / 1 (pops) | 0.16 / 0.055 |
| Medium (4.6) | 18.4 / 16.7 | 2.67 / 2.43 | 1 / 1 (pops) | 0.16 / 0.055 |
| High (2.2) | 8.8 / 8.0 | 1.28 / 1.16 | 1 / 1 (pops) | 0.16 / 0.055 |
| Epic, Cinematic (1) | 4.0 / 3.64 | 0.58 / 0.53 | 0.16 / 0.055 | 0.16 / 0.055 |

With scaling the hand-over is the same on every preset: at most 0.16 of the puff's 0.25 maximum opacity at promotion
and 0.055 at demotion. Derived distances at `f` 960, Epic: a full-strength NPC puff is 1 px at 4.8 km and gone at
9.6 km. **Since 55k** an NPC hull's puffs end at the Collect burst gate (1 px x k, 4.8 km at Epic; see below), well
before the hull switch, so the hand-over figures above apply to the shader fade only, not to NPC hulls.

**Nozzle glow (Q6, fix here).** SDD 54 4.7 states the glow is "already 0" where a hull becomes a dot; that holds only
at Epic and Cinematic. The glow (3.75 m) at the kept-down switch is 3.96 px on Low, 1.82 px on Medium and 0.87 px on
High against its fixed 0.5-1 px fade (alpha 1, 1 and 0.74), so it pops off. #55 scales the glow edges by `k` the same
way: a glow `UMaterialInstanceDynamic` with `ThrusterGlowFade` = `GlowFadeVector(k)` on the `Glow` slots (NPC ISMs, pool
meshes, the player), and the CPU zero gate in a quality-scaled `PlumeInstance` overload. Alpha is then 0 at the switch
on every preset; on Low the glow shows only from 5 px (hull about 46 px). The glow's look is unchanged (Q11 (d)). SDD 54
4.7 and the SDD 51 statements are corrected (11).

**CPU zero gate (ship level).** To keep the ranged upload small and agree with the shader, the CPU writes all six
burst values of a ship as 0 when its **largest** jet puff is at or under the scaled low edge:
`f (L_hull / 6) max_i(u_i) / d <= 0.5 k` (ship-centre distance; the port offset, at most 15 m, only moves the cut where
the alpha is already about 0). A jet can be visible from the sum of a translation and a rotation demand while each
alone is not, so the gate uses the mixed `u_i`, not the commands. Below that bound every jet's alpha is 0 in the
shader; above it the shader still collapses each jet under its own edge. `NpcThrustGateM` keeps its unscaled burst
term (9.6 km): with `k >= 1` and `u_i <= 1` no puff reaches farther.

**Collect burst gate (55k redraw optimisation, user decision 2026-11-29).** By the table above every hull-drawn ship
passes the full-strength test of `BurstFloats` (a full puff is at least 0.53 k px where a hull is drawn, over the 0.5 k
edge), so that early exit skips no hull. Collect therefore writes burst commands only for a hull whose full-strength
puff is longer than `BURST_CPU_GATE_PX` x k = **1 px x k** (the fade's top, the "puffs under about 1 px are not seen"
rule): `SOLThruster::NpcBurstGateM(L_hull, f, k)` = `f BurstLengthM(L_hull, 1) / (1 px x k)`, a pixel-derived distance
(4.8 km at Epic and f 960, 2.18 km High, 1.04 km Medium, 480 m Low) in `FFrameInputs::BurstGateM`, tested on the
squared distance Collect already computes. A farther hull keeps zero commands, so the placement pass takes its idle
path (no `BurstFloats`, no packing, not in the upload range). The Full ships' smoothers step as before, so a hull that
crosses the gate inward shows its smoothed puff at once. The test is `SOLThruster::NpcHasBurstCommands` (hull-drawn,
gate positive, squared distance strictly below the squared gate), shared by Collect and the smoke. **Visible change,
accepted as is by the user on 2026-11-30 (Q21): a hard cut, no fade and no hysteresis band, so a puff pops off at the
gate.** A puff between 0.5 k and 1 k px on a hull past the gate is no longer drawn. At the gate a full-strength puff is
1 x k reference px long and about 0.8 x k px wide at shader alpha 1 (peak opacity 0.20), so the pop is:

| Preset (`k`) | Gate at f 960 | Full-strength puff at the gate (px, length x width) |
|---|---|---|
| Epic, Cinematic (1) | 4.8 km | about 1 x 0.8 |
| High (2.2) | 2.18 km | about 2.2 x 1.8 |
| Medium (4.6) | 1.04 km | about 4.6 x 3.7 |
| Low (10) | 480 m | about 10 x 8 |

Weaker puffs pop proportionally dimmer (their strength sets the length). A ship holding near the gate distance can
flicker as it crosses back and forth. Recorded as accepted debt in `Docs/TECH_DEBT.md`. Hulls inside the gate are
unchanged (same `BurstFloats`, same 0.5 k edge). The player path is unchanged.

### 4.7 Look: cold gas (Q11 (d), Q7, Q9, Q17, Q18, Q19; all user-approved)

Per the research report section 2: a grey-white expanding gas puff, **no glow at the ports, no flame, no additive
blend, no emissive glow**; it never competes with the orange main flame. The main-engine nozzle glow is unaffected.

- **Blend and shading (Q19, user-decided 2026-11-28, changed from the recommendation):** translucent (not additive).
  "No emissive" means the gas is lit by the scene, not self-lit: the material becomes **lit translucent** with
  `BURST_COLOUR` (0.82, 0.85, 0.90) as its base colour (`BURST_EMISSIVE` is removed), **plus a small ambient floor** so
  a puff stays faintly visible in a planet's shadow instead of going black. `BURST_AMBIENT_FLOOR` = 0.4 (a fraction of
  the fully lit result, a material scalar parameter `ThrusterBurstAmbient`, default 0.4, range 0 to 0.5; first set to
  0.1, raised to 0.4 by the user after the look check, 2026-11-29). **Mechanism (user, 2026-11-28, option A; the legacy lit-translucent model has no
  non-emissive term that lifts the lit result):** the emissive pin carries the floor and nothing else, Emissive =
  `ThrusterBurstAmbient` x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX` / pi (a sunlit Lambertian puff's radiance is
  colour x E / pi at normal incidence, so the floor is that fraction of it), built from material parameters and one
  constant only: no port glow, no gas profile, no noise. The translucent blend multiplies the colour by the opacity (at
  most 0.25), so the floor reads as a faint grey, not a glow (no explicit opacity factor in the graph, which would
  square it). It is a pure material value, so no C++ function
  uses it; the constant is pinned by tests (contract A14, material assets). The look part (plan 55j) verifies the day
  and night sides and reports before / after crops if the floor value changes.
- **Shape:** a flaring cone from the port, radius 0.12 to 0.4 puff lengths, noise-dissolved at the edge, length
  `L_b` from the jet's `u_i`.
- **Life and travel (Q18 (c)):** a puff is one valve pulse whose gas travels from the port to the tip over its life
  `life(u) = lerp(0.15 s, 0.4 s, u)` (Q18 (c), user-approved). The along-cone profile is the
  gas age profile, fast rise and slow fall: `along(t) = saturate(1 - t) x smoothstep(saturate(5 t))` (0 at the port,
  peak 0.8042 at `t` = 0.191, about 19 % of life). **Look-check fix 2026-11-29 (user decision):** this replaced
  `saturate(1 - t) x saturate(6 t + 0.2)` (0.2 at the port, peak 0.8667 at `t` = 2/15), whose bright band right at
  the port read as a crisp rim; the smoothstep is a hand polynomial `r^2 (3 - 2 r)` on the NaN-safe clamp. The noise
  drifts outward at one tile per life.
- **Pulsing (Q18 (a), (b)):** pulses at `BURST_FLICKER_HZ` 9 Hz, depth 0.35, evaluated at the gas's emission time
  `time - t x life`, so the pulses read as bands born at the port and carried outward. Phase per jet:
  `jetPhase = frac(shipPhase + jetIndex x BURST_JET_PHASE_STEP)` (`BURST_JET_PHASE_STEP` = sqrt(2) - 1, so the jets of
  one ship do not pulse in sync; Q18 (a), user-approved). The report's pulse-width gate `u *= step(phase, u)` stays off
  (Q18 (b), user-approved), kept as a material switch for the look check.
- **Opacity:** `BURST_MAX_OPACITY (0.25) x u x pixel alpha x facing x along x lerp(0.35, 1, noise) x pulse`; the peak
  is 0.201 (0.25 x 0.8042; 0.217 before the 2026-11-29 fix), so "nearly transparent" holds at every strength. Facing
  is `saturate(1 - r^2)` of the screen-radial fraction `r` (look-check fix 2026-11-29: was `sqrt(1 - r^2)`, whose
  infinite slope at the silhouette drew the cone's facets as straight lines at about 30 m).
- **Cone sides:** `SOL::Thruster::BURST_CONE_SIDES_NPC` 6 on the NPC hulls (196 burst vertices each, unchanged) and
  `BURST_CONE_SIDES_PLAYER` 16 on the player's mesh (look-check fix 2026-11-29, user decision: 476 burst vertices, 448
  triangles). In pixels: the player's 1.33 m tail radius is 44 px at 30 m on the 1080p reference; 16 sides keep the
  chord sagitta `r (1 - cos(pi / 16))` under 1 px up to a 52 px radius (6 sides: 13 % of the radius, 6 px there).
- **Phase (Q7, Q8):** `shipPhase = BurstPhase(NpcIndex) = frac(NpcIndex x 0.6180339887)`, the player
  `PLAYER_BURST_PHASE` 0, sent in per-ship float 2.
- **Clock (Q9):** `ResolvedView.GameTime`; it keeps running during the pause and open menus, so the puffs keep pulsing like the flames.
- **Readability by pixel size** (report table, 1080p reference, before quality scaling): under 0.5 px nothing (CPU 0,
  shader collapsed); 0.5-1 px a faint pale smear fading in; 1-4 px a short soft translucent streak, direction
  readable; 4-20 px a cone with visible taper and noise; over 20 px (the player at chase distance, about 53 px) the full
  puff with noise dissolve and pulsing. The look part checks each band.
- Start values (opacity 0.25, radii, pulse, life, colour) are checked by eye in screenshots and GIFs (plan 55j); any
  change of a start value is reported to the user with before / after shots, not made silently.

### 4.8 Hull-drawn only (SDD 51 Q27 kept)

The puffs are a hull section, so they exist only where the hull is drawn (mesh pool or instanced). By the 4.6 table a
full-strength puff is at most 0.58 px (Epic) where a hull becomes a dot, at the same ratio on every preset once
scaled, so a dot ship has no puff worth drawing and no dot path is added. Rotation puffs follow the same rule.

### 4.9 Exact change list (assets, layout, constants)

**Per-ship float layout (`SOL::ThrusterMaterialParams`; Q15, user-approved: packed, 6 floats):**

| Float | Today | Packed (chosen, Q15) | Plain (not chosen) |
|---|---|---|---|
| 0 | `CUSTOM_COLOUR` c | unchanged | unchanged |
| 1 | `CUSTOM_BRIGHTNESS` b | unchanged | unchanged |
| 2 | `CUSTOM_PLUME_LENGTH_M` (read by no section since R10) | `CUSTOM_BURST_PHASE` (Q8) | `CUSTOM_BURST_PHASE` |
| 3 | `CUSTOM_BURST_REVERSE` | `CUSTOM_JETS_X` = pack(Reverse, Roll) | `CUSTOM_BURST_REVERSE` |
| 4 | `CUSTOM_BURST_LATERAL` | `CUSTOM_JETS_Y` = pack(Lateral, Pitch) | `CUSTOM_BURST_LATERAL` |
| 5 | `CUSTOM_BURST_VERTICAL` | `CUSTOM_JETS_Z` = pack(Vertical, Yaw) | `CUSTOM_BURST_VERTICAL` |
| 6-8 | none | none | `CUSTOM_BURST_ROLL`, `_PITCH`, `_YAW` |
| `CUSTOM_DATA_FLOATS` | 6 | **6 (unchanged)** | **9** |

Packing (pure `PackJetPair` / `UnpackJetPair`, mirrored in the shader): each value is quantised to sign and magnitude,
`m = round(min(|v|, 1) x 2047)`, `q = m + 2048` if `v < 0` and `m > 0`, else `m`; the float holds `q_T x 4096 + q_W`, an
integer at most 16,777,215 = 2^24 - 1, exact in a 32-bit float (custom data and custom primitive data are 32-bit; the
material reads their sum, one of which is 0). An all-idle float is exactly 0, so an ISM slot that was never written
decodes as "no puff". Resolution 1 / 2047 (0.0005), invisible at opacity 0.25. Decode per burst vertex: one round to the nearest
integer (a non-integer packed value is rounded first, contract ruling 11), one `floor`, one multiply-subtract and two
sign tests per value.

**Perf / memory consequence (flagged as asked):** the packed layout keeps the NPC custom data at 6 floats (24 bytes per
hull instance), so the upload and the GPU instance data do not grow. The plain layout needs **9 floats**: 36 bytes per
instance, **+50 % custom data** on both hull ISMs (at the 20,000-hull budget 480 KB grows to 720 KB of instance custom
data, and every ranged upload is 50 % larger); it is simpler to read in the smoke and needs no decode.

**Mesh (`Tools/Fx/create_thruster_assets.py`):** `burst_ports` becomes the 14-jet list of 4.2 (order, gas directions,
positions from the new constants); each cone carries in UV5.y the **jet code** `jetIndex x 64 + rotationCode x 8 +
translationCode` (translation 0 none, 1 reverse, 2 lateral +, 3 lateral -, 4 vertical +, 5 vertical -; rotation 0 none,
1 roll +, 2 roll -, 3 pitch +, 4 pitch -, 5 yaw +, 6 yaw -; codes 1 .. 848, exact in half-float UVs, which hold integers
to 2048). UV channels unchanged (UV0, UV2-UV5); `BURST_SEGMENTS` 6 unchanged (since 2026-11-29 `SOL::Thruster::BURST_CONE_SIDES_NPC` 6 and `_PLAYER` 16, 4.7); the burst section grows from 6 to 14 cones
on `SM_SOLNpcHullCone`, `SM_SOLNpcHullBox` and `SM_SOLPlayerThrusters`; the Hull and Glow sections are unchanged;
`verify_mesh` checks the last triangle's jet code.

**Material (`M_SOLThrusterBurst`, one rebuild with the meshes, editor closed, `-SOLRebuild -SOLOnly=` the material and
the three meshes):** lit translucent per Q19 with the ambient floor (scalar `ThrusterBurstAmbient`, default `BURST_AMBIENT_FLOOR` 0.4), emissive = the ambient floor only (`ThrusterBurstAmbient` x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX` / pi, no port glow), base colour `ThrusterBurstColour`, opacity from the
pixel stage; vertex inputs the three packed floats (or the six plain ones, Q15) instead of Reverse / Lateral / Vertical;
pixel inputs the ship phase from `CUSTOM_BURST_PHASE` (no `PerInstanceRandom`), `ResolvedView.GameTime`; vector
parameters `ThrusterBurst` = (max opacity, pulse Hz, pulse depth, **jet phase step**; w was the emissive) and a new
`ThrusterBurstLife` = (life min s, life max s, minimum impulse, pulse gate 0 / 1). The compiled instruction counts (VS
462 / PS 118 before) are read back and recorded.

**Shader (`Shaders/Private/SOLThruster.ush`):** `SOLTH_PORT_*` and `SOLTH_BurstPortStrength` replaced by
`SOLTH_UnpackJetPair` and `SOLTH_JetStrength(jetCode, packed3, minImpulse)`; `SOLTH_BurstVertex` takes the packed float3
and the life vector; `SOLTH_BurstOpacity` gains the jet phase, the life and travel term and the optional gate;
`SOLTH_JetPhase`. New argument lists, hence the rebuild. `Visuals/SOLThrusterMirror.h` mirrors each (`UnpackJetPair`,
`JetStrength`, `JetPhase`, `BurstVertexAlpha`, `BurstOpacity`).

**Constants (`SOLConstants.h`, `SOL::Thruster`):** new `BURST_SMOOTHING_TAU_S` 0.1, `BURST_PHASE_STEP` 0.6180339887498949,
`PLAYER_BURST_PHASE` 0, `BURST_JET_COUNT` 14 (replaces `BURST_PORT_COUNT` 6), `BURST_JET_TRANSLATION[14]` and
`BURST_JET_ROTATION[14]` (the codes of 4.2), `BURST_JET_PHASE_STEP` 0.41421356237309515 (Q18), `BURST_ROT_REF_*_RADPS2`
(Q16: = `PLAYER_ANGULAR_ACCEL_*`), `BURST_ROT_MIN_FRACTION` 0.05, `BURST_ROT_REF_FRACTION` 1.0 (Q16),
`BURST_MIN_IMPULSE` 0 (Q17), `BURST_AMBIENT_FLOOR` 0.4 (Q19, raised from 0.1 on 2026-11-29), `BURST_LIFE_MIN_S` 0.15, `BURST_LIFE_MAX_S` 0.4 (Q18 (c)), `BURST_PULSE_GATE` false (Q18
(b)), `BURST_PACK_LEVELS` 2047 and `BURST_PACK_BASE` 4096 (Q15); per hull `*_FORE_PORT_X_M`, `*_AFT_PORT_X_M`,
`*_FORE_PORT_Y_M` / `_Z_M`, `*_AFT_PORT_Y_M` / `_Z_M`, `*_ROLL_PORT_X_M` / `_Y_M` / `_Z_M` (Q14) replacing
`*_SIDE_PORT_*`; removed `BURST_EMISSIVE`. `SOL::ThrusterMaterialParams`: the float names of the layout table, new
`BURST_LIFE` (`"ThrusterBurstLife"`) and `BURST_AMBIENT` (`"ThrusterBurstAmbient"`). The developer cvar name `sol.ThrusterBursts`.

**No layout bump of anything persisted:** the custom-data layout is transient GPU data; `SAVE_VERSION` 13 and
`KEY_BINDING_LAYOUT_VERSION` 10 stay; no config or settings field changes.

### 4.10 Frame flow

1. Subsystem: Evaluate, budgets, Select (unchanged).
2. Collect (**changed**): for each live ship with flame data, as today `thrustMps2` and `ThrustLocalG`; **new**, on a
   Full ship: `BurstThrustLocalG = SmoothBurstThrust(previous, HullThrustLocalG(thrustMps2, drawn basis), realDeltaS,
   tau)` and `(BurstRateEmaRadPerS, alpha_s) = SmoothAngularAccel(previous, AngularVelocityRadPerS, realDeltaS, tau)` in
   its attitude fragment; then `FSOLNpcCpuShip::BurstCommands` (new `FSOLBurstInstance`, 24 bytes): on a non-Point Full
   ship `TranslationBursts(BurstThrustLocalG)` plus `RotationBursts(alpha_s)`, on a non-Point Mid ship the translation
   of its raw projected rail thrust and no rotation (Q20), else zero; since 55k only inside the burst gate
   (`NpcBurstGateM`, 4.6), zero beyond it.
3. `ASOLNpcVisuals::UpdateCpuShips` (**changed**): for each hull-drawn ship `BurstFloats(BurstCommands,
   NPC_HULL_LENGTH_M, d, f, k, BURST_MIN_IMPULSE)` (the ship-level gate) and `BurstPhase(NpcIndex)` through
   `ThrusterCustomData` (packing); the upload range keys on `HasThrusterFloats` (glow or any burst value); the burst and
   glow MIDs' edges set on a preset change (Q4, Q6).
4. Pawn `UpdateThrusterPlume` (**changed**): `SmoothAngularAccel` on the pawn's state, then `PlayerBursts` into the same
   floats, sent on change.
5. GPU: `SOLTH_BurstVertex` (unpack, mix, scaled edges from the MID) and `SOLTH_BurstOpacity` (jet phase, life and
   travel, game time), lit translucent.

Developer cvar `sol.ThrusterBursts` (1; 0 writes every burst value as 0, skips both smoothers and re-seeds them to NaN) for the A/B profile,
on the R9 precedent.

## 5. Pure functions (contract)

`Visuals/SOLThrusterMath.{h,cpp}` (namespace `SOLThruster`): `BurstSmoothingWeight`, `SmoothBurstThrust`,
`SmoothAngularAccel`, `TranslationBursts`, `RotationBursts`, `BurstJetTranslation` / `BurstJetRotation` / `JetCode`,
`JetIntensity`, `MixJets`, `MaxJetIntensity`, `PuffLifetimeS`, `BurstFloats` (ship-level quality-scaled gate),
`NpcBurstGateM` (the Collect burst gate, 55k; tested in `SOLTest.ThrusterBurst.NpcBurstGate`),
`PlayerBursts`, `BurstPhase`, `BurstShapeVector`, `GlowFadeVector` and the quality-scaled `PlumeInstance` overload (Q6),
`PackJetPair` / `UnpackJetPair` (Q15), `HasThrusterFloats`, `ThrusterCustomData` (the new writer; `PlumeCustomData`
keeps its contract with zero bursts, so its tests stay valid), `BurstJetPortM` (a jet's port position on a hull, from
the constants, for the sign test and the smoke's crops). `Visuals/SOLThrusterMirror.h` (float, statement for statement
with `SOLThruster.ush`): `UnpackJetPair`, `JetStrength`, `JetPhase`, `BurstVertexAlpha`, `BurstOpacity`. Signatures, edge
cases and values: the contract.

## 6. Module edges

None new. `Npc/SOLNpcTierProcessor` already uses `Visuals/SOLThrusterMath`; `Npc/SOLNpcVisuals` already reads
`SOLLaneNetwork::LaneTunnelQualityScale` and the settings; the pawn already reads the settings.

## 7. Performance

- **CPU, Collect:** per Full ship with flame data one shared weight (one `exp` per frame), two 3-vector EMA updates,
  one subtract-and-scale, written to the entity's own fragment (chunk tasks, no shared state); per hull ship one more
  `HullThrustLocalG` projection and six strength ramps. At most 4,000 smoothers.
- **CPU, placement:** per hull ship `MaxJetIntensity` (14 jets of two adds and a clamp each), one pixel test and three
  packs in the existing parallel pass; the upload range may widen by burst-only ships. No allocation: the scratch arrays
  are sized as today. Memory: `FSOLNpcCpuShip` +24 bytes (2.4 MB at the 100,000 Mid budget), attitude fragment +24
  bytes (96 KB at 4,000 Full).
- **GPU, vertex:** **new cost.** The burst vertex shader runs for every hull's burst cones every frame (collapsed when
  idle); 14 cones instead of 6 is 2.33 times the burst vertices per hull: 14 vertices per cone (two rings of 7,
  `Section.cone` at 6 sides, `BURST_CONE_SIDES_NPC`; the single player mesh has 16 since 2026-11-29), 84 to 196 per hull, so at the 20,000-hull budget 2.24 M more vertex invocations per frame. The decode and the collapse test come first, so an idle vertex exits early.
  Measured in the A/B part; if it misses the gate, fewer sides per cone or a cheaper early-out are offered to the user
  (not decided here).
- **GPU, pixel:** new translucent puff pixels while firing (overdraw in a close battle); lit translucency (Q19) costs
  more per pixel than today's unlit; measured in the battle and player views.
- **Custom data:** 6 floats per hull instance with Q15 packed (unchanged); 9 floats (+50 %) with the plain layout.
- **Gates (SDD 51 Q21, not changed):** the #51 set with translation and rotation puffs on must stay inside 0.10 ms
  NPC redraw CPU (0.12 combat off) and 0.20 ms GPU at 1920x1080; the burst increment alone (`sol.ThrusterBursts` A/B) is
  reported; the flame CPU gate figure (0.054 ms) must not grow. Views: Earth spawn (1M NPCs, Epic, combat on), a lane
  ride-along, a close manoeuvring battle (the most bursts and turns), the player strafing, reversing and turning close
  up. Interleaved A B B A, `stat` / Unreal Insights.
- **VR floor (record only):** one eye 3840x3744 and two eyes 7680x3744 against `VR_PERFORMANCE_TARGETS.md` (10.0 /
  9.5 ms p99), recorded, not gated.
- **Measured (plan 55k):** the first A/B missed the redraw gate (0.1061 ms, six runs 0.0857-0.1088, mean 0.1025; the
  burst increment 0.029 ms). User decision 2026-11-29: the Collect burst gate of 4.6 (`NpcBurstGateM`, 1 px x k), then
  re-measure. After it: redraw delta **0.0802 ms** mean of six (0.0720-0.0968), `sol.ThrusterBursts 0` 0.0868 (three
  runs, 0.0690-0.1037), so the burst increment is inside the noise. **Gate verdict: PASS at 0.10 ms, not relaxed,
  with the 1 px x k cut (Q21, accepted by the user 2026-11-30; no lower value measured).** GPU delta 0.0201 ms (0.20 ms
  PASS); ribbon tick 0.0506 ms and the 1M ramp unchanged: see plan 55k.
- **Worst-case views (final review M1, 2026-12-01, four runs per state, plan 55k):** redraw delta bursts on / off: close
  manoeuvring battle (combat on) 0.1482 / 0.1452 ms, **MISS** at 0.10; combat off spawn 0.1335 / 0.1223 ms and combat
  off battle 0.2576 / 0.2173 ms, **MISS** at 0.12; spawn (combat on) 0.0759 ms PASS; lane PASS. GPU PASS in every view
  (the player close-up manoeuvre: not resolved, see plan 55k). With the bursts off the same views miss too and the
  puffs add 0.003-0.040 ms, which suggests most of the cost is the #51 set. Not relaxed in the code; see the final
  measurement below.
- **Final measurement and user decision (2026-11-30, 1080p Epic redraw delta, plumes on minus off):** close manoeuvring
  battle with combat on **0.148 ms** (gate 0.10), spawn view with combat off **0.134 ms** and battle with combat off
  **0.258 ms** (gate 0.12): the three **MISS**, and the user approved accepting them. The HEAD (#54) build measured on
  its own in the same views gave 0.133 / 0.126 / 0.216 ms, so most of the miss is the #51 / #54 per-hull plume set;
  #55 adds about 0.015 / 0 / 0.04-0.07 ms. Spawn view with combat on read 0.128 ms in two late runs against 0.076 ms
  earlier (HEAD 0.091 ms): noisy, to be re-checked. Recorded in `Docs/TECH_DEBT.md` (per-hull plume placement CPU cost in
  dense views; schedule a CPU pass or a pixel gate on the plume and glow floats).

## 8. Risks

- **Vertex cost of 14 cones** on every hull, idle or not (section 7).
- **Lit translucency** cost and its look in shadow (Q19); the translucency lighting volume reaches only a limited range
  from the camera (to be verified for the mode chosen), which is why per-pixel forward shading is used (Q19). The ambient floor (0.4 since 2026-11-29) keeps
  shadowed puffs faintly visible and must stay small enough not to read as a glow (checked in 55j).
- **Translucent sort and smear.** Translucent puffs over additive flames sort per primitive (one ISM per faction);
  render-space translucency has no motion vectors (TECH_DEBT).
- **Overdraw** in a dense, close, manoeuvring battle; measured.
- **Never-seen look.** The material was only compile-checked; first screenshots may need start-value changes (reported).
- **Full AI noise.** A deviation acceleration or angular rate that flips sign every few frames would, with tau 0.1 s
  (less smoothing than the 0.25 s first proposed), show more flicker of side or rotation puffs; the battle GIF checks it.
- **Packed floats** must survive the GPU Scene instance path exactly (32-bit); the smoke reads a rendered state, and the
  plain layout is the fallback (Q15).
- **Mid hull-drawn ships** unsmoothed (translation) and without rotation puffs (Q20) while the Full budget binds.
- **Player re-seed events** (possess, jump, teleport) must reset the rotation smoother, or a phantom puff shows once.

## 9. Verification

- Contract tests green (`SOLTest.ThrusterBurst.*`), full suite green; re-validated (not just re-run):
  `SOLTest.Thruster.GasBursts`, `SOLTest.Thruster.ThrustGate` (unchanged value), `SOLTest.Thruster.MaterialMirror` and
  `SOLTest.Thruster.MaterialAssets` (burst vectors, the rebuilt lit burst material, the 14 jet codes read back from the
  three meshes), `SOLTest.NpcThrust.PlumeInstance` (float 2 is the phase), `SOLTest.PlayerThruster.*`,
  `SOLTest.NpcRail.*`, `SOLTest.Npc.HullFlip.*` (Collect change).
- Smokes: `-SOLSmokeThruster` gains burst checks (pushed floats equal `ThrusterCustomData` of the ship's
  `BurstFloats(BurstCommands, ...)`; a braking or accelerating lane ship inside the burst gate has no translation puff; a
  Mid U-turn ship has rotation puffs only, while a Full ship that really thrusts sideways during the turn shows side
  puffs (P6c reports them, never asserts zero; user accepted 2026-11-29); every hull past the burst gate has all six
  commands 0 and the P6b / P8c / P8e / P8f counts are of in-gate hulls only (P6f, review M3); a Full ship starting or stopping a turn fires that axis's couple and a steady turn none; no burst value on a
  dot or hidden ship; a burst-only ship is uploaded; `sol.ThrusterBursts 0` zeroes them); `-SOLSmokePlayerThruster`
  gains reverse, strafe left / right, up, down, turn start / stop for pitch, yaw and roll, with crops at each jet port
  (puff pixels at the fired jets only); `-SOLSmokeNpcTraffic`, `-SOLSmokeNpcPixel`, `-SOLSmokeLaneMerge`,
  `-SOLSmokeAutoLanes` still pass.
- Screenshots and GIFs at 1920x1080 (and 1280x720 / 4K spot checks): player reverse, strafe, vertical, pitch / yaw /
  roll start and stop; an NPC U-turn (rotation puffs only); a braking NPC (no puff); a manoeuvring battle ship; a paused frame (puffs
  still pulsing, Q9); a puff on the day side and on the night side (Q19). Temp captures deleted after use, the README shots kept.

## 10. Persistence

None. `FSOLNpcAttitudeFragment::BurstThrustLocalG` and `BurstRateEmaRadPerS`, `FSOLNpcCpuShip::BurstCommands` and the
pawn's smoother are plain transient fields (not `UPROPERTY`, never saved); the quality factor is read from the existing
`QualityPreset`. `SAVE_VERSION` 13, `KEY_BINDING_LAYOUT_VERSION` 10. If a part finds it needs a saved setting it stops
and reports (a schema change needs the user's approval).

## 11. Docs to sync

- (Done in #55.) `Docs/GAME_MECHANICS.md`: the NPC and player thruster rows ("until the 51g gas bursts" goes): the 14 jets, the
  mixing, strengths (translation G ramp, rotation ramp), length, opacity, life and pulsing, the scaled pixel fade,
  hull-drawn only, the NPC smoothing (tau 0.1 s), rotation from angular acceleration (steady turns quiet); the glow row
  (Q6 scaled fade).
- In-game Info text (`Menu/SOLMenuText.h`, the plume paragraph): one sentence that reverse, side and vertical thrust and
  the start and stop of a turn show short grey gas puffs from small jets on the hull; `Docs/PLAYER_GUIDE.md` regenerated
  (`-SOLWritePlayerGuide`, its stale check).
- `Docs/SDDs/51-thruster-plume.md`: 4.6 points here; Q30's time constant and Q31's port table marked superseded by
  SDD 55; the stale names of 4.14, 7 and 9 rewritten to the as-built set (TECH_DEBT item, fixed now that SDD 51 is
  edited); its glow statements corrected (Q6). `Docs/SDDs/54-hide-subpixel-ships.md` 4.7 glow sentence corrected (Q6).
- `Docs/ARCHITECTURE.md`: the burst data flow (Collect smoothing of thrust and angular rate, the new CPU ship field, the
  burst and glow MIDs, the packed layout).
- `Docs/TECH_DEBT.md`: remove the SDD 51 stale-names item; add the Mid hull-drawn edge cases (unsmoothed translation,
  no rotation puffs, Q3 / Q20).
- `Docs/Plans/STATUS.md` (#55 In progress, Done at the end), README gallery 2-3 shots or GIFs, metrics before each
  commit.

## 12. Open questions

None. Q13-Q20 were answered by the user on 2026-11-28 and moved into the resolved-decisions table (section 3.2): Q13 14
jets (chosen after the 10-vs-14 diagram), Q14 stations accepted, Q15 packed 12-bit pairs in 6 floats, Q16 reference
accelerations roll 4 / pitch and yaw 3 rad/s^2 with a 5 % to full ramp, Q17 minimum impulse off (tunable), Q18 per-jet
phase with no pulse gate and life 0.15-0.4 s, **Q19 lit translucent with a small ambient floor (changed from the
recommendation)**, Q20 no rotation puffs on Mid hull-drawn ships. No gate remains before 55a.
- **Q21 (resolved, user-approved 2026-11-30):** `BURST_CPU_GATE_PX` stays 1.0, a hard cut with no fade and no
  hysteresis (the Collect burst gate of 4.6; it closed the redraw gate at 0.0802 ms). The pop at the gate is accepted:
  a full-strength NPC puff is cut at shader alpha 1 (peak opacity 0.20) at about 1 x 0.8 px on Epic and Cinematic,
  2.2 x 1.8 px on High, 4.6 x 3.7 px on Medium and 10 x 8 px on Low (480 m); a ship holding near the gate distance can
  flicker. Recorded in `Docs/TECH_DEBT.md` as accepted debt, with the other accepted items of the final review (NPC
  puffs sunlit in planet shadow, as the NPC hulls on lighting channel 0; Mid translation unsmoothed; the burst and glow
  materials loaded by string path).
- **Implementer's call, reported (technical, no look or behaviour change):** the A/B cvar `sol.ThrusterBursts`; the
  thrust smoother NaN-seeded (M6); the CPU ship-level zero gate; `NpcThrustGateM` unchanged; the new test
  file `Tests/ThrusterBurstTest.cpp` (`SOLTest.ThrusterBurst.*`); the player's re-seed events; confirming the NPC
  angular rate's frame.

## 13. Change log

- 2026-11-27: drafted from SDD 51 4.6 / Q7 / Q27-Q32, SDD 54 and a code survey at HEAD `7417002`; open questions
  Q1-Q12 listed.
- 2026-11-28: user answers folded in: Q1, Q3-Q10, Q12 accepted as recommended; Q2 EMA with tau 0.1 s (after previews);
  **Q11 changed: rotation puffs in scope** (angular-acceleration driver, the research report's shared jet set and
  mixing, cold-gas look). SDD 51 Q30 (time constant) and Q31 (port table) superseded. Design for rotation, the 14-jet
  table, the packed layout and the change list added; open questions Q13-Q20 raised by the expansion.
- 2026-11-28 (later): user answered Q13-Q20. Q13 = 14 jets (after the 10-vs-14 diagram), Q14, Q15 (packed, 12 bits each,
  6 floats), Q16, Q17, Q18, Q20 accepted as recommended; **Q19 changed: lit translucent with a small ambient floor**
  (`BURST_AMBIENT_FLOOR` 0.1, tunable, flagged for the look check; mechanism later decided as an emissive floor, option A, 2026-11-28). All moved to section 3.2;
  section 12 emptied; the gate on the plan parts removed.
- 2026-11-28 (review): adversarial review findings H1, M1-M6 and the LOW items resolved (section 3.3). User decisions: a
  lane U-turn shows rotation puffs only, the game continues during the pause so puffs keep pulsing (Q9 amended), the
  player ports are confirmed as built (Q14). "Mesh pool 32" corrected to 256.
- 2026-11-30 (55k follow-up): the redraw miss (0.1061 ms) closed per the user's 2026-11-29 decision with the Collect
  burst gate (4.6, `BURST_CPU_GATE_PX` 1 px x k, `NpcBurstGateM`); re-measured 0.0802 ms, gate passed (7).
- 2026-11-30 (docs sync): the document brought to the as-built state: status, the NaN-seeded thrust smoother (M6) and the pool size (256) corrected, the final measurement and the user's acceptance of the three redraw misses added (7), the docs of section 11 done (game mechanics, in-game Info text, architecture, SDDs 51 and 54, status, tech debt). `SMOKE_NPC_PIXEL_SIM_DATE` pinned for SDD 54's smoke.
- 2026-11-30 / 12-01 (final review): Q21 resolved (the hard cut accepted with its per-preset pop, 4.6, 12); the
  accepted debt recorded in `Docs/TECH_DEBT.md`; P6c documented as reported, not asserted (a Full ship that really
  thrusts sideways in a turn shows side puffs, 9); the gate predicate moved to `SOLThruster::NpcHasBurstCommands`
  and the smoke's P6b / P8c / P8e / P8f counts limited to in-gate hulls with the new P6f check; the worst-case views
  measured (7): the battle and combat-off views miss the redraw gates (bursts off misses too; HEAD not measured).
