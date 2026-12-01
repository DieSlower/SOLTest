<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Test contract 55: thruster gas bursts (translation and rotation)

For the test authors of `Source/SOLTest/Tests/ThrusterBurstTest.cpp` (`SOLTest.ThrusterBurst.<Case>`, one
`IMPLEMENT_SIMPLE_AUTOMATION_TEST` per case below with `EAutomationTestFlags::EditorContext |
EAutomationTestFlags::ProductFilter`, the flags of `Source/SOLTest/Tests/ThrusterMathTest.cpp`). Design:
[SDD 55](../SDDs/55-thruster-gas-bursts.md) sections 4.2-4.9. This file gives **signatures, units and expected values
only**; the implementation does not exist yet and must not be consulted. The existing burst functions
(`ThrustAxes`, `BurstStrength`, `BurstLengthM`, `BurstExhaustDir`) are already tested in `SOLTest.Thruster.GasBursts`
(contract 51 case 13) and are used here only as building blocks.

**Two authors, two groups.** Group A (plan part 55a: translation, shared look, layout) and group R (plan part 55c:
rotation) are written by separate subagents, each from this file only. Part 55b implements group A; until part 55d the
mixing and the shader mirror ignore the rotation terms, so the group R cases on `W` fail for the right reason. Group R's
jet-code values (case R3) may already pass after 55b, since the table is a design fact.

**Status 2026-11-28:** SDD 55 Q1-Q20 are all resolved by the user (tau 0.1 s, quality-scaled burst and glow fades, phase
in float 2, game time, rotation in scope, 14 jets, packed 12-bit pairs in 6 floats, Q16 references, Q17 minimum impulse
0, Q18 look, Q19 lit translucent with a small ambient floor (emissive = the ambient floor only, no port glow; mechanism decided 2026-11-28), Q20 no Mid rotation puffs). Nothing here is provisional and
no gate remains: groups A and R may both be written. **Tests use constant names, never literal indices**
(`SOL::ThrusterMaterialParams::CUSTOM_*`, `CUSTOM_DATA_FLOATS`, `SOL::Thruster::BURST_JET_COUNT`). Thresholds,
references, the time constant, the minimum impulse and the quality factor are function arguments; a test reads a `SOL::`
constant only where a case says so.

**Coordinator rulings (2026-11-28, on the ambiguities the group A author found; written into the cases below):**

1. `SOL::Thruster::BURST_PULSE_GATE` and the material parameter names `SOL::ThrusterMaterialParams::BURST_LIFE` /
   `BURST_AMBIENT` join the constants list (SDD 55 4.9); the implementer adds them (no test reads them before then).
2. A13's empty last bullet is removed (nothing was missing from the case).
3. A12: every variation row changes only the named input from the base (t 2/15, radial 0, pixel alpha 1, strength 1,
   noise 1, jet phase 0.75, emission time 0).
4. A8: `bWarPower` is false throughout.
5. Where the dt rule and the tau rule of A1 disagree, that is dt 0, negative or NaN with tau 0, negative or NaN,
   `BurstSmoothingWeight` is 0 and `SmoothBurstThrust` returns the previous value. dt +inf with tau +inf also gives 0
   (the 55c author's reading, to confirm). The other pairs already agree: dt +inf with a bad tau gives 1, and a bad dt
   with tau +inf gives 0.
6. A jet whose intensity exactly equals `minImpulse` fires (`u >= minImpulse` keeps it; only `u < minImpulse` is 0).
7. A7's reference preset is `SOL::NPC_TUNNEL_QUALITY_REFERENCE_PRESET` (3).
8. A11's 1e-4 near-edge exception applies in both directions (a zeroed gate with an alpha > 0, and a kept gate with
   every alpha 0).
9. "Pairwise more than 0.005 apart" (A14, R8) is the plain distance `|a - b|`, not the wrap-around distance.
10. `JetPhase` values are checked to 1e-5 absolute (an all-float implementation).
11. `UnpackJetPair` (C++ and mirror) rounds a non-integer packed value to the nearest integer before decoding.
12. `BurstPhase` of a negative index (`INDEX_NONE` included) is 0.

**Headers:**

- `Visuals/SOLThrusterMath.h`, namespace `SOLThruster` (double / float as given, pure: no UObjects, no world, no
  globals).
- `Visuals/SOLThrusterMirror.h`, namespace `SOLThrusterMirror` (header-only, `inline`, float: the C++ copy of the burst
  functions of `Shaders/Private/SOLThruster.ush`).
- Constants in `SOLConstants.h` (`SOL::Thruster`, `SOL::ThrusterMaterialParams`, `SOL::STANDARD_GRAVITY_MPS2`).

**Units and conventions:** thrust in G in the hull frame (X nose, Y right, Z top) unless a name says m/s^2; angular
rates and accelerations in hull axes X roll, Y pitch, Z yaw with the SDD 2 signs (+pitch: the nose gains +Z, +roll: the
top gains +Y, +yaw: the nose gains +Y; `SOLNewtonianFlight.cpp`); lengths and distances in metres unless a name says
cm; pixel sizes in 1080p-reference px. Tolerances: 1e-6 absolute on strengths, alphas, intensities and floats, 1e-9
relative on double lengths and weights, 1e-5 relative on float vectors, exact equality on packed integers, unless a
case says otherwise. `g0` = 9.80665. Every expected value below was computed with a script, not by hand.

## Constants

| Name | Value | Pinned by |
|---|---|---|
| `SOL::Thruster::BURST_SMOOTHING_TAU_S` | 0.1 | user Q2 (2026-11-28) |
| `SOL::Thruster::BURST_MIN_G`, `BURST_REF_G` | 0.05, 1.5 | SDD 51 Q32 (existing) |
| `SOL::Thruster::BURST_LENGTH_HULL_DIVISOR` | 6 | SDD 51 Q32 (existing) |
| `SOL::Thruster::CONE_FADE_LOW_PX`, `CONE_FADE_HIGH_PX` | 0.5, 1.0 | existing (the edges at quality factor 1) |
| `SOL::Thruster::BURST_BASE_RADIUS_LENGTHS`, `BURST_TAIL_RADIUS_LENGTHS` | 0.12, 0.4 | existing |
| `SOL::Thruster::BURST_PHASE_STEP` | 0.6180339887498949 | Q7 |
| `SOL::Thruster::PLAYER_BURST_PHASE` | 0.0 | Q7 |
| `SOL::Thruster::BURST_JET_COUNT` | 14 | Q11 (c), Q13 |
| `SOL::Thruster::BURST_JET_TRANSLATION[14]` | {1, 1, 2, 3, 2, 3, 4, 5, 4, 5, 0, 0, 0, 0} | SDD 55 4.2, Q13 |
| `SOL::Thruster::BURST_JET_ROTATION[14]` | {0, 0, 5, 6, 6, 5, 3, 4, 4, 3, 1, 1, 2, 2} | SDD 55 4.2, Q13 |
| `SOL::Thruster::BURST_JET_PHASE_STEP` | 0.41421356237309515 (sqrt 2 - 1) | Q18 (a) |
| `SOL::Thruster::BURST_LIFE_MIN_S`, `BURST_LIFE_MAX_S` | 0.15, 0.4 | Q11 (d), Q18 (c) |
| `SOL::Thruster::BURST_MIN_IMPULSE` | 0.0 | Q17 |
| `SOL::Thruster::BURST_AMBIENT_FLOOR` | 0.4 | Q19 (user 2026-11-28; raised from 0.1 by the user 2026-11-29) |
| `SOL::Thruster::BURST_ROT_REF_ROLL_RADPS2`, `_PITCH_`, `_YAW_` | 4.0, 3.0, 3.0 (= `SOL::PLAYER_ANGULAR_ACCEL_*`) | Q16 |
| `SOL::Thruster::BURST_ROT_MIN_FRACTION`, `BURST_ROT_REF_FRACTION` | 0.05, 1.0 | Q16 |
| `SOL::Thruster::BURST_PACK_LEVELS`, `BURST_PACK_BASE` | 2047, 4096 | Q15 |
| `SOL::ThrusterMaterialParams::CUSTOM_BURST_PHASE` | 2 | Q8; tests use the name |
| `SOL::ThrusterMaterialParams::CUSTOM_JETS_X`, `_Y`, `_Z` | 3, 4, 5 | Q15; tests use the names |
| `SOL::ThrusterMaterialParams::CUSTOM_DATA_FLOATS` | 6 | Q15; tests use the name |
| `SOL::Thruster::BURST_PULSE_GATE` | false | Q18 (b), SDD 55 4.9 (ruling 1; added by the implementer) |
| `SOL::ThrusterMaterialParams::BURST_LIFE`, `BURST_AMBIENT` | `"ThrusterBurstLife"`, `"ThrusterBurstAmbient"` | SDD 55 4.9 (ruling 1; added by the implementer) |

Translation codes: 0 none, 1 reverse (force -X), 2 lateral + (force +Y), 3 lateral - (force -Y), 4 vertical + (force
+Z), 5 vertical - (force -Z). Rotation codes: 0 none, 1 roll +, 2 roll -, 3 pitch +, 4 pitch -, 5 yaw +, 6 yaw -. Jet
gas directions by index: +X, +X, -Y, +Y, -Y, +Y, -Z, +Z, -Z, +Z, -Y, +Y, -Z, +Z.

## Signatures

```cpp
// The six per-ship burst commands: translation strengths (Reverse in [0, 1], Lateral right minus left and Vertical up
// minus down in [-1, 1]) and rotation strengths (Roll, Pitch, Yaw in [-1, 1], SDD 2 signs)
struct FSOLBurstInstance
{
    float Reverse = 0.0f;
    float Lateral = 0.0f;
    float Vertical = 0.0f;
    float Roll = 0.0f;
    float Pitch = 0.0f;
    float Yaw = 0.0f;
};

// One step of the rotation smoother: the smoothed angular rate and the smoothed angular acceleration
struct FSOLAngularAccelStep
{
    FVector3f RateEmaRadPerS = FVector3f::ZeroVector;
    FVector3f AccelRadPerS2 = FVector3f::ZeroVector;
};

// The hulls that carry a jet table
enum class ESOLBurstHull : uint8 { NpcCone, NpcBox, Player };

namespace SOLThruster
{
    // 1 - exp(-dt / tau): the EMA weight of one step
    double BurstSmoothingWeight(double dtS, double tauS);

    // previous + (current - previous) x BurstSmoothingWeight(dt, tau), componentwise (any units)
    FVector3f SmoothBurstThrust(const FVector3f& previous, const FVector3f& current, double dtS, double tauS);

    // EMA of the angular rate, then the smoothed angular acceleration (newEma - previousEma) / dt, or
    // (rate - previousEma) / tau at dt 0 (SDD 55 4.4)
    FSOLAngularAccelStep SmoothAngularAccel(const FVector3f& previousRateEma, const FVector3f& rateRadPerS, double dtS,
        double tauS);

    // Translation strengths of a hull-frame thrust (G); rotation fields 0
    FSOLBurstInstance TranslationBursts(const FVector3f& burstLocalG, float minG, float refG);

    // Rotation strengths (Roll, Pitch, Yaw) of an angular acceleration against a per-axis reference
    FVector3f RotationBursts(const FVector3f& angularAccelRadPerS2, const FVector3f& refRadPerS2, float minFraction,
        float refFraction);

    // A jet's codes and UV5.y jet code (jetIndex x 64 + rotation x 8 + translation); -1 for an index out of range
    int32 BurstJetTranslation(int32 jetIndex);
    int32 BurstJetRotation(int32 jetIndex);
    int32 JetCode(int32 jetIndex);
    FVector3f BurstJetGasDir(int32 jetIndex);                       // unit; zero out of range
    FVector3d BurstJetPortM(ESOLBurstHull hull, int32 jetIndex);    // hull frame metres from the constants

    // One jet's intensity u_i = clamp(max(0, T . f_i) + max(0, W . r_i), 0, 1), 0 when u_i < minImpulse (equal fires,
    // ruling 6); 0 out of range
    float JetIntensity(int32 jetIndex, const FSOLBurstInstance& commands, float minImpulse);
    // All jets' intensities into out (at most out.Num(), BURST_JET_COUNT values)
    void MixJets(const FSOLBurstInstance& commands, float minImpulse, TArrayView<float> out);
    float MaxJetIntensity(const FSOLBurstInstance& commands, float minImpulse);

    // A puff's life from its intensity: lerp(minS, maxS, saturate(u))
    float PuffLifetimeS(float strength, float minS, float maxS);

    // The ship-level gate: the commands (clamped, NaN as 0) or all zero when the largest jet puff is at or under the
    // quality-scaled low edge: f (L_hull / 6) MaxJetIntensity / d <= CONE_FADE_LOW_PX x qualityScale
    FSOLBurstInstance BurstFloats(const FSOLBurstInstance& commands, double hullLengthM, double distanceM,
        double focalRefPx, double qualityScale, float minImpulse);

    // The player's burst values: BurstFloats(TranslationBursts(thrust, BURST_MIN_G, BURST_REF_G) with the rotation of
    // RotationBursts(accel, BURST_ROT_REF_*, BURST_ROT_MIN_FRACTION, BURST_ROT_REF_FRACTION), PLAYER_HULL_LENGTH_M,
    // distanceM, focalRefPx, qualityScale, BURST_MIN_IMPULSE)
    FSOLBurstInstance PlayerBursts(const FVector3f& thrustLocalG, const FVector3f& angularAccelRadPerS2,
        double distanceM, double focalRefPx, double qualityScale);

    // A ship's flicker phase in [0, 1) from its population index
    float BurstPhase(int32 npcIndex);

    // The burst material's ThrusterBurstShape and the glow material's ThrusterGlowFade at a quality factor
    FVector4f BurstShapeVector(double qualityScale);
    FVector4f GlowFadeVector(double qualityScale);

    // PlumeInstance with the glow gate scaled by the quality factor (Q6)
    FSOLPlumeInstance PlumeInstance(double gMain, bool bWarPower, double hullLengthM, double nozzleRadiusM,
        double distanceM, double focalRefPx, double qualityScale);

    // The packed per-axis pair (Q15): sign-magnitude 12-bit translation x BURST_PACK_BASE + rotation
    float PackJetPair(float translation, float rotation);
    FVector2f UnpackJetPair(float packed);

    // Whether a ship's per-ship floats are not all idle (the ranged upload's key)
    bool HasThrusterFloats(const FSOLPlumeInstance& plume, const FSOLBurstInstance& bursts);

    // Writes the per-ship floats in the SOL::ThrusterMaterialParams layout, at most out.Num()
    void ThrusterCustomData(const FSOLPlumeInstance& plume, const FSOLBurstInstance& bursts, float burstPhase,
        TArrayView<float> out);
}

namespace SOLThrusterMirror
{
    // SOLTH_UnpackJetPair
    inline FVector2f UnpackJetPair(float packed);

    // SOLTH_JetStrength: a jet's intensity from its jet code and the three packed floats (CUSTOM_JETS_X / _Y / _Z)
    inline float JetStrength(float jetCode, const FVector3f& packed, float minImpulse);

    // SOLTH_JetPhase: frac(shipPhase + jetIndex x step); shipPhase for a negative index
    inline float JetPhase(float shipPhase, float jetIndex, float step);

    // The pixel alpha of SOLTH_BurstVertex for a puff of size burstLengthM x strength at distanceCm
    inline float BurstVertexAlpha(float burstLengthM, float strength, float distanceCm, float focalRefPx,
        const FVector4f& burstShape);

    // SOLTH_BurstOpacity; interp0 = (t along, radial fraction, pixel alpha, strength u), burst = ThrusterBurst (max
    // opacity, pulse Hz, pulse depth, jet phase step), life = ThrusterBurstLife (min s, max s, minimum impulse, gate)
    inline float BurstOpacity(const FVector4f& interp0, float noise, float jetPhase, float timeS, const FVector4f& burst,
        const FVector4f& life);
}
```

## Group A: translation, shared look and layout (part 55a author)

**A1. `Smoothing`** (`BurstSmoothingWeight`, `SmoothBurstThrust`; SDD 55 4.3, Q2)
- Weight with tau 0.1: dt 1/60 gives 0.15351827510938587; 1/30 0.28346868942621073; 1/120 0.07995558537067671; 0.1
  0.6321205588285577; 0.25 0.9179150013761012; 1.0 0.9999546000702375.
- Edge cases: dt 0, negative or NaN gives 0; dt +inf gives 1; tau 0, negative or NaN gives 1 (no smoothing); tau +inf
  gives 0. dt 0, negative or NaN with tau 0, negative or NaN (the two rules disagree) gives 0, so `SmoothBurstThrust`
  returns the previous value; dt +inf with tau +inf gives 0 too (ruling 5).
- Step from zero to (0, g0, 0), tau 0.1: after 1 step of 1/60 the Y component is 1.505499992601459; after 2 steps
  2.779878223161549; after 6 steps of 1/60 (0.1 s) 6.198985078236073 and after 3 steps of 1/30 (0.1 s)
  6.198985078236074 (both g0 (1 - e^-1): frame-rate independent); after 5 steps of 1/30 7.9544130694330235. Tolerance
  1e-4 relative (float accumulation). X and Z stay 0.
- Decay: from (g0, 0, 0) with current zero, after 6 steps of 1/60 X is 3.607664921763926 (g0 e^-1), 1e-4 relative.
- dt 0 returns previous unchanged; dt 2.0 (a hitch) within 1e-6 relative of current.
- A non-finite component in current: returns previous unchanged (the sample is ignored). A non-finite component in
  previous with a finite current: returns current. Both non-finite: returns zero.

**A2. `TranslationBursts`** (SDD 55 4.2; minG 0.05, refG 1.5 unless stated)
- (-1.5, 1.0, -0.5) G: Reverse 1.0, Lateral 0.6551724137931034, Vertical -0.3103448275862069; Roll, Pitch, Yaw 0.
- (2, 0, 0): all 0 (pure forward, no burst). (0.04, -0.04, 0.05): all 0 (under the ramp; exactly 0.05 gives 0).
- (-1.0, -2.0, 3.0): Reverse 0.6551724137931034, Lateral -1.0, Vertical 1.0 (clamped).
- Sign rule: Lateral > 0 only for +Y thrust, < 0 only for -Y; Vertical > 0 only for +Z thrust; a zero component gives 0.
- A NaN or infinite component zeroes only its own axis: (NaN, 1.0, 0) gives Reverse 0, Lateral 0.6551724137931034.
- Ramp as parameters: minG 0.1, refG 0.6, (0, 0.35, 0): Lateral 0.5.

**A3. `MixTranslation`** (`JetIntensity`, `MixJets`, `MaxJetIntensity` with rotation commands 0; SDD 55 4.2)
- Commands (Reverse 0.6, Lateral 0.4, Vertical -0.7), minImpulse 0: u by jet index 0..13 = 0.6, 0.6, 0.4, 0, 0.4, 0,
  0, 0.7, 0, 0.7, 0, 0, 0, 0 (down thrust fires the top jets 7 and 9, gas +Z; right thrust the left jets 2 and 4).
- Lateral -0.5 alone: jets 3 and 5 are 0.5, all others 0. Vertical 0.3 alone: jets 6 and 8 are 0.3. Reverse alone:
  jets 0 and 1 only. The roll jets 10-13 never fire for translation.
- minImpulse 0.5 on the first commands: 0.6, 0.6, 0, 0, 0, 0, 0, 0.7, 0, 0.7, 0, 0, 0, 0.
- `MaxJetIntensity` of the first commands 0.7; with minImpulse 0.8, 0.
- Out-of-range commands are clamped (Reverse 1.5 gives jets 0 and 1 at 1.0); a NaN command is read as 0.
- `JetIntensity(i, ...)` equals `MixJets` element i for every i; index -1 and `BURST_JET_COUNT` give 0.
- `MixJets` into a view of 3 floats writes only 3 (element past the view keeps a sentinel -7 in a larger buffer viewed
  short); an empty view writes nothing.

**A4. `BurstFloats`** (ship-level gate; commands from `TranslationBursts((-1.5, 1.0, -0.5), 0.05, 1.5)` = (1,
0.6551724137931034, -0.3103448275862069, 0, 0, 0) unless stated; hull 30 m, focal 960, scale 1, minImpulse 0)
- d 1000 m: the commands unchanged (largest puff 4.8 px). d 5000 m: unchanged (0.96 px; the shader itself collapses the
  0.298 px vertical jets). d 10000 m: all 0 (0.48 px).
- Scale 10 at d 1000 m: all 0 (4.8 px under 5). Scale 2.2 at d 2000 m: unchanged (2.4 px over 1.1).
- Boundary (alpha 0 at the low edge, as the shader): commands (1, 0, 0, 0, 0, 0): d 9600 m (exactly 0.5 px) all 0;
  d 9599 m unchanged.
- Minimum impulse: commands (0, 0.2, 0, 0, 0, 0) at d 100 m: minImpulse 0 unchanged (9.6 px); minImpulse 0.25 all 0
  (no jet survives).
- Clamping and bad values: commands (1.5, -2, NaN, 0, 0, 0) at d 100 m give (1, -1, 0, 0, 0, 0). Hull length 0,
  negative, NaN or inf: all 0; distance 0, negative, NaN or +inf: all 0; focal 0, negative or NaN: all 0. Quality scale
  0, negative, NaN or inf is read as 1.

**A5. `Phase`** (`BurstPhase`; Q7)
- `BurstPhase(0)` 0.0; `(1)` 0.6180339887498949; `(2)` 0.2360679774997898; `(7)` 0.3262379212492643; `(1000)`
  0.033988749894888315; `(999999)` 0.3707159061450511 (computed in double, returned as float; 1e-6 absolute).
- Always in [0, 1) for every index 0 .. 2,000,000 sampled in steps of 997, and deterministic. `INDEX_NONE` and any
  negative index give 0 (ruling 12). `SOL::Thruster::PLAYER_BURST_PHASE` is in [0, 1).

**A6. `PlayerTranslation`** (`PlayerBursts` with angular acceleration 0; Q5, SDD 51 Q8)
- Equals `BurstFloats(TranslationBursts(thrust, (float)BURST_MIN_G, (float)BURST_REF_G), PLAYER_HULL_LENGTH_M, d, f,
  scale, (float)BURST_MIN_IMPULSE)` field for field (constant names) for thrusts (-1.5, 0, 0), (0, 2, 0), (0, -2, 0),
  (0, 0, 2), (0, 0, -2), (-1, -2, 3) at d 60 m, f 960, scales 1 and 10. At d 60 m, scale 10, thrust (-1.5, 0, 0):
  Reverse 1.0 (53.3 px, far above the 5 px edge).
- Main thrust does not leak: (3, 0, 0) gives all 0. No smoothing: the result depends only on this call's inputs.

**A7. `ShapeVectors`** (`BurstShapeVector`, `GlowFadeVector`; Q4, Q6)
- `BurstShapeVector(1)` = (0.12, 0.4, 0.5, 1.0) and equals `SOLThrusterMirror::MaterialVectors().BurstShape`; `(10)` =
  (0.12, 0.4, 5.0, 10.0); `(2.2)` = (0.12, 0.4, 1.1, 2.2); `(4.6)` = (0.12, 0.4, 2.3, 4.6). Scale 0, negative, NaN or
  inf: as 1.
- For every preset 0..4, `BurstShapeVector(SOLLaneNetwork::LaneTunnelQualityScale(preset))` has z / w equal to 0.5 /
  1.0 times `RIBBON_VANISH_PX_BY_QUALITY[preset] / RIBBON_VANISH_PX_BY_QUALITY[3]`, the reference index read as
  `SOL::NPC_TUNNEL_QUALITY_REFERENCE_PRESET` (3, ruling 7) (Low 5 / 10, Medium 2.3 / 4.6, High
  1.1 / 2.2, Epic and Cinematic 0.5 / 1).
- `GlowFadeVector(1)` = (0.5, 1.0, 0, 0) and equals `MaterialVectors().GlowFade`; `(10)` = (5, 10, 0, 0); `(2.2)` =
  (1.1, 2.2, 0, 0); bad scale as 1.

**A8. `GlowScaled`** (`PlumeInstance` with `qualityScale`; Q6)
- `bWarPower` false throughout (ruling 4).
- At scale 1 equals the existing 6-argument `PlumeInstance` for G 1.65, hull 30, `r_n` 1.5, f 960 at d 1000, 7000 and
  7300 m (the glow's 0.5 px edge is 7200 m).
- At scale 10: glow zero at d 720 m and beyond (the 5 px edge, `f 3.75 / 5`), non-zero at d 700 m; scale 2.2: edge at
  3272.7 m. Bad scale as 1.

**A9. `Packing`** (`PackJetPair`, `UnpackJetPair`, `SOLThrusterMirror::UnpackJetPair`; Q15)
- `PackJetPair`: (0, 0) gives 0; (1, -1) 8388607; (0.6, 0.3) 5030502; (-0.7, -0.5) 14261248; (0.4, -0.5) 3357696;
  (-0.7, 0.2) 14258585; (-1e-5, 0.2) 409 (a value that rounds to magnitude 0 carries no sign bit); (1.5, -2) 8388607
  (clamped); (NaN, 0.2) 409; the 12-bit field limits: (1, 1) 8386559, (-1, 0) 16773120, (0, -1) 4095, (-1, -1) 16777215
  (the largest packed value, 2^24 - 1); the translation field never spills into the rotation field (every pair's packed
  value divided by 4096, floored, equals the translation field alone, and the remainder the rotation field, on the sweep).
- `UnpackJetPair`: 5030502 gives (0.5999022960429897, 0.29995114802149486); 14261248 gives (-0.7000488519785051,
  -0.5002442598925256); 0 gives (0, 0). A negative, NaN or infinite input, or one above 16777215, gives (0, 0). A
  non-integer input is rounded to the nearest integer before decoding (ruling 11).
- Round trip: for both slots and every v in [-1, 1] in steps of 0.001, |unpack(pack(v)) - v| <= 0.5 / 2047 + 1e-7; every
  packed value is an integer in [0, 16777215] and `(double)packed` equals its integer exactly.
- The mirror's `UnpackJetPair` equals the C++ one for every packed value of the round-trip sweep.

**A10. `CustomData`** (`HasThrusterFloats`, `ThrusterCustomData`; SDD 55 4.9, 4.10)
- `HasThrusterFloats`: plume b 0 and all six bursts 0 gives false; b 0.38 and bursts 0 true; b 0 with any one of the six
  burst fields non-zero (Reverse 0.5, Lateral -0.2, Vertical 0.1, Roll 0.1, Pitch -0.1, Yaw 0.1, one at a time) true. A
  plume with c > 0 but b 0 and no bursts: false.
- `ThrusterCustomData(plume {c 0.35, b 0.6641, L 15.583}, bursts {0.6, 0.4, -0.7, 0.3, -0.5, 0.2}, phase 0.618,
  out[CUSTOM_DATA_FLOATS])` writes `out[CUSTOM_COLOUR]` 0.35, `out[CUSTOM_BRIGHTNESS]` 0.6641, `out[CUSTOM_BURST_PHASE]`
  0.618, `out[CUSTOM_JETS_X]` 5030502 (pack(Reverse, Roll)), `out[CUSTOM_JETS_Y]` 3357696 (pack(Lateral, Pitch)),
  `out[CUSTOM_JETS_Z]` 14258585 (pack(Vertical, Yaw)), packed values exact; the plume length is not written anywhere (no
  index holds 15.583). 
- A view shorter than the layout writes only its first `out.Num()` floats (a view of 1 float gets the colour; an element
  past the view keeps a sentinel -7). An empty view writes nothing.
- `PlumeCustomData` is unchanged: its burst floats stay 0 (re-validated by `SOLTest.NpcThrust.PlumeInstance`, not here).

**A11. `MirrorAlpha`** (`SOLThrusterMirror::BurstVertexAlpha`; shape (0.12, 0.4, 0.5, 1) unless stated)
- Size 5 m, strength 1, focal 960: distance 600,000 cm gives 0.6; 480,000 cm 1.0; 960,000 cm 0.0. Size 5, strength
  0.5, 300,000 cm: 0.6. Shape (0.12, 0.4, 5, 10) at 60,000 cm, size 5, strength 1: 0.6.
- Strength 0 or negative: 0. Distance 0: 1 (the shader's "very close" branch). NaN strength: 0.
- **CPU / GPU agreement:** for the A4 commands, hull 30, focal 960, scales {1, 2.2, 4.6, 10}, over distances from 50 m
  to 20 km in steps of 1 %: when `BurstFloats` writes all zero, every jet's `BurstVertexAlpha(30 / 6, u_i, d x 100, 960,
  BurstShapeVector(scale))` is 0; when it writes the commands, at least one jet's alpha is > 0, except within 1e-4
  relative of the low edge in either direction (float rounding; ruling 8). This pins the ship-level gate to the shader's collapse.

**A12. `MirrorOpacity`** (`PuffLifetimeS`, `SOLThrusterMirror::BurstOpacity`, `JetPhase`; SDD 55 4.7, Q18 (c); burst
(0.25, 9, 0.35, 0.41421356237309515), life (0.15, 0.4, 0, 0) unless stated)
- `PuffLifetimeS(u, 0.15, 0.4)`: u 0 gives 0.15, 0.5 0.275, 1 0.4; u 1.5 0.4; u -1 or NaN 0.15; min = max = 0.25 gives
  0.25 for any u (the fixed-life alternative).
- **Superseded 2026-11-29 (look-check fix, user decision: softer facing falloff, softened port rim):** facing
  `saturate(1 - r^2)` and along `saturate(1 - t) x smoothstep(saturate(5 t))`; the base point moves to t 0.2 (along
  exactly 0.8, as before), and the rows below are re-pinned in `SOLTest.ThrusterBurst` as: base 0.2, phase 0.25 0.13,
  noise 0 0.07, strength 0.5 0.1, radial 0.6 0.128, radial 1 0, pixel alpha 0.6 0.12, along t 0 0 (no port rim), t 0.1
  0.1125, the new peak t 0.19143 0.20106083315456283, t 0.5 0.125, t 1 0; phase 0 at emission 0 0.165, at emission
  0.75 / 9 0.2; gate u 0.5 phase 0.25 0.065. The travel row is unchanged (along(0.2) = 0.8 and along(0.5) = 0.5 still
  hold). The original rows follow for the record.
- Each variation row changes only the named input from the base t 2/15, radial 0, pixel alpha 1, strength 1, noise 1,
  jet phase 0.75, emission time 0 (ruling 3).
- With the emission time at 0 (`timeS = t x PuffLifetimeS(u, 0.15, 0.4)`): interp0 (2/15, 0, 1, 1), noise 1, jet phase
  0.75 gives 0.21666666666666667 (the peak, 0.25 x 0.8667). Phase 0.25: 0.14083333333333334. Noise 0:
  0.07583333333333334. Strength 0.5: 0.10833333333333334. Radial 0.6: 0.17333333333333334. Pixel alpha 0.6: 0.13. Along
  the puff (phase 0.75): t 0 gives 0.05, t 0.5 0.125, t 1 0.
- Time enters only through the emission time `timeS - t x life`: phase 0 at emission 0 gives 0.17875; phase 0 at
  emission 0.75 / 9 gives 0.21666666666666667 (1e-5, the shader's 6.2831853).
- Travel: u 1, noise 1, phase 0.1, T0 0.123: `BurstOpacity` at (t 0.2, time T0 + 0.2 x 0.4) divided by along(0.2) =
  0.8 equals the same at (t 0.5, time T0 + 0.5 x 0.4) divided by along(0.5) = 0.5 (both 0.16408708909216607, 1e-5):
  a pulse band born at the port is carried outward over the puff's life.
- Pulse gate on (life.w 1): u 0.5, phase 0.25, emission 0: 0.07041666666666667; phase 0.75: 0.
- Never above 0.25 x strength for strength, t, radial and noise in [0, 1] (11 steps each, phase and time 0).
- `JetPhase(shipPhase, jetIndex, 0.41421356237309515)`: (0, 0) 0; (0, 1) 0.41421356237309515; (0, 2)
  0.8284271247461903; (0.6180339887498949, 13) 0.0028102996001315717 (1e-5 absolute, ruling 10); always in [0, 1); a
  negative index gives the ship phase.

**A13. `MirrorJetsTranslation`** (`SOLThrusterMirror::JetStrength` with rotation 0)
- Packed (pack(0.6, 0), pack(0.4, 0), pack(-0.7, 0)) gives `JetStrength(JetCode(i), packed, 0)` equal to the A3 u_i
  within 1e-3 (quantisation) for every jet; minImpulse 0.5 as the A3 minimum-impulse row.
- A code with translation 0 and rotation 0 gives 0; a negative or NaN code gives 0; codes as floats round to the
  nearest integer (`JetCode(2) + 0.4` reads as jet 2).

**A14. `Constants`** (group A)
- `BURST_SMOOTHING_TAU_S` 0.1 and > 0. `BURST_PHASE_STEP` in (0, 1); `BurstPhase(i)` for i = 0..63 pairwise more than
  0.005 apart (plain distance, ruling 9). `CUSTOM_BURST_PHASE`, `CUSTOM_JETS_X`, `_Y`, `_Z` differ from each other and from `CUSTOM_COLOUR` and
  `CUSTOM_BRIGHTNESS`; every one is in [0, `CUSTOM_DATA_FLOATS`).
- `BURST_JET_COUNT` 14; both code tables have `BURST_JET_COUNT` entries; translation codes in [0, 5], rotation codes in
  [0, 6]. `BURST_PACK_BASE` > 2 x `BURST_PACK_LEVELS` + 1 and `BURST_PACK_BASE` squared <= 2^24.
- `BURST_LIFE_MIN_S` <= `BURST_LIFE_MAX_S`, both in [0.15, 0.4]; `BURST_MIN_IMPULSE` in [0, 1); `BURST_AMBIENT_FLOOR` in
  (0, 0.5] (a small non-zero floor, Q19; a pure material value, no function uses it). `BURST_PACK_LEVELS` = 2^11 - 1 (12-bit
  sign-magnitude pair, one sign bit plus 11 magnitude bits).

## Group R: rotation (part 55c author)

**R1. `AngularSmoothing`** (`SmoothAngularAccel`; SDD 55 4.4; tau 0.1)
- Form: `RateEma = previous + (rate - previous) x BurstSmoothingWeight(dt, tau)`, `Accel = (RateEma - previous) / dt`
  for dt > 0 (the mean slope over the step), `Accel = (rate - previous) / tau` at dt 0.
- From previous (0, 0, 0), rate (0, 0, 1) rad/s, dt 1/60: RateEma.Z 0.15351827510938587, Accel.Z 9.211096506563152. The
  next step (same rate) from that: RateEma.Z 0.2834686894262106, Accel.Z 7.797024859009485. After 60 steps of 1/60:
  RateEma.Z 0.9999546000702375, Accel.Z 0.0004940250003482305 (1e-5 absolute): a steady turn is quiet; the sum of Accel
  x dt over the 60 steps equals RateEma.Z (1e-5). X and Y stay 0.
- Ramp at 3 rad/s^2 on pitch (rate Y = 3 n dt at step n), 0.5 s: dt 1/60 for 30 steps gives Accel.Y 2.9797861590027486
  and RateEma.Y 1.226163489234904; dt 1/30 for 15 steps Accel.Y 2.979786159002742; dt 1/120 for 60 steps
  2.9797861590027352 (all = 3 (1 - e^-5): frame-rate independent, 1e-4 relative). After 2 s at dt 1/60 Accel.Y is within
  1e-6 of 3 (unbiased).
- Signs: a rising rate on any axis gives a positive acceleration on that axis, a falling one negative.
- dt 0: previous (0.2, 0, 0), rate (1, 0, 0) gives RateEma (0.2, 0, 0) and Accel (8.0, 0, 0) (held while paused).
- **Seed:** a non-finite component in the previous EMA (the unset state) with a finite rate gives RateEma = rate and
  Accel = 0 (no phantom puff on the first sample of a turning ship). A non-finite rate component: RateEma = previous,
  Accel = 0. Both non-finite: Accel = 0 and RateEma non-finite (still unset).
- tau 0, negative or NaN: RateEma = rate, Accel = 0. tau +inf: RateEma = previous, Accel = 0.
- dt 0 with tau 0 (both degenerate): RateEma = previous, Accel = 0 (the 55c author's reading of ruling 5 for this
  function, to be confirmed; no other negative, NaN or infinite dt value is pinned for R1).
- The 2 s "within 1e-6 of 3" check depends on the arithmetic: a script gives 4.8e-7 for double maths on the float state
  and 1.1e-5 for an all-float implementation. Resolved (coordinator ruling, 2026-11-28; part 55b/55d): the
  implementation keeps the float state but computes the EMA step and its mean slope in double, the slope from the
  unrounded double EMA, so the test keeps 1e-6 unchanged (differencing the float-rounded EMA gives 1.1e-5 even in
  double).

**R2. `RotationBursts`** (Q16; ref (4, 3, 3), minFraction 0.05, refFraction 1.0 unless stated)
- Acceleration (2.0, -1.5, 3.0): (0.4736842105263158, -0.4736842105263158, 1.0).
- (0.15, 0.6, 4.5): roll 0 (0.0375 of reference, under 0.05), pitch 0.15789473684210523, yaw 1.0 (clamped). Exactly
  0.05 of reference gives 0.
- Parameters: minFraction 0.1, refFraction 0.5, acceleration (0, 1.2, 0): pitch 0.75 (1e-6).
- A NaN or infinite axis gives 0 on that axis only; a reference axis 0, negative or NaN gives 0 on that axis.

**R3. `JetTable`** (`BurstJetTranslation`, `BurstJetRotation`, `JetCode`, `BurstJetGasDir`, `BurstJetPortM`; SDD 55 4.2,
Q13, Q14)
- Codes by index equal the constant tables; `JetCode(i)` for i = 0..13 = 1, 65, 170, 243, 306, 363, 412, 485, 548, 605,
  648, 712, 784, 848 (all < 2048, exact in half-float UVs); `JetCode(-1)` and `JetCode(14)` give -1.
- Gas directions by index as in the Constants section; for every jet with a translation code the force `-gas` is the
  coded force axis.
- **SDD 2 signs:** for every hull (`NpcCone`, `NpcBox`, `Player`) and every jet with a rotation code, with `p =
  BurstJetPortM(hull, i)` and `f = -BurstJetGasDir(i)`, the sense `(p.Z f.Y - p.Y f.Z, p.X f.Z - p.Z f.X, p.X f.Y - p.Y
  f.X)` (roll, pitch, yaw) has the coded axis component non-zero with the coded sign.
- **Couples:** for every hull and each unit rotation command (+-roll, +-pitch, +-yaw, translation 0), the jets with u > 0
  (`MixJets`) give a net force `sum(u f)` of zero and a net sense `sum(u sense)` that is zero on the two other axes and has
  the commanded sign on the commanded axis (1e-9 absolute on the zeros). For each unit translation command (rotation 0)
  the net sense is zero on all three axes (symmetric stations, Q14) and the net force points along the command.
- Stations: on every hull jets 0-1 share the bow x, jets 2, 3, 6, 7 the fore x, jets 4, 5, 8, 9 the aft x, jets 10-13 the
  roll x; bow x > fore x > 0 > aft x; fore x = -aft x (Q14).

**R4. `MixRotation`** (`JetIntensity`, `MixJets`, `MaxJetIntensity` with rotation; SDD 55 4.2)
- Commands (0.6, 0.4, -0.7, Roll 0.3, Pitch -0.5, Yaw 0.2), minImpulse 0: u = 0.6, 0.6, 0.6, 0, 0.4, 0.2, 0, 1.0
  (clamped from 1.2), 0.5, 0.7, 0.3, 0.3, 0, 0. minImpulse 0.25: the same with jet 5 at 0. `MaxJetIntensity` 1.0.
- Pure rotation 0.5: +yaw fires jets 2 and 5; -yaw 3 and 4; +pitch 6 and 9; -pitch 7 and 8; +roll 10 and 11; -roll 12
  and 13; each at 0.5, all others 0. The bow jets 0 and 1 never fire for rotation.
- Equality fires (ruling 6): Roll 0.3 alone with minImpulse 0.3 gives jets 10 and 11 at 0.3 (a single-term jet, so the
  value is bit-equal to the threshold).

**R5. `BurstFloatsMixed`** (the ship-level gate with rotation; hull 30, focal 960, scale 1, minImpulse 0)
- Commands (0, 0.3, 0, 0, 0, Yaw 0.3) at d 5000 m: unchanged (jet 2 at u 0.6 is 0.576 px); the translation alone (0,
  0.3, 0, 0, 0, 0) at d 5000 m: all 0 (0.288 px); the mixed commands at d 6000 m: all 0 (0.48 px).
- Rotation only (0, 0, 0, 0, 0, 0.5): d 4799 m unchanged, d 4800 m all 0 (exactly 0.5 px).
- Out-of-range rotation values clamp (Pitch 2 gives 1) and NaN gives 0, as A4.

**R6. `PlayerRotation`** (`PlayerBursts` with an angular acceleration; Q11 (a), Q16)
- Equals `BurstFloats` of `TranslationBursts(thrust, BURST_MIN_G, BURST_REF_G)` with the rotation fields set from
  `RotationBursts(accel, (BURST_ROT_REF_ROLL_RADPS2, _PITCH_, _YAW_), BURST_ROT_MIN_FRACTION, BURST_ROT_REF_FRACTION)`,
  hull `PLAYER_HULL_LENGTH_M`, minImpulse `BURST_MIN_IMPULSE` (constant names), for accelerations (0, 3.0, 0), (4.0, 0,
  0), (0, -1.5, 0), (0, 0, 2.0), (2.0, -1.5, 3.0) with thrust zero and with thrust (-1, 2, 0), at d 60 m, f 960, scales
  1 and 10.
- With the recommended constants (Q16): accel (0, 3.0, 0), thrust 0 gives Pitch 1.0 and all other fields 0.

**R7. `MirrorJetsRotation`** (`SOLThrusterMirror::JetStrength` with rotation)
- Packed (pack(0.6, 0.3), pack(0.4, -0.5), pack(-0.7, 0.2)) gives `JetStrength(JetCode(i), packed, 0)` equal to the R4
  u_i within 1e-3 for every jet; with minImpulse 0.25 equal to the R4 minimum-impulse row.
- For 200 random commands (fixed seed, each field uniform in its range), `JetStrength` agrees with `JetIntensity` within
  1e-3 for every jet, both at minImpulse 0 (pinned by the 55c author: a non-zero threshold would flip on quantisation).

**R8. `ConstantsRotation`**
- `BURST_ROT_MIN_FRACTION` < `BURST_ROT_REF_FRACTION`; the three `BURST_ROT_REF_*_RADPS2` > 0.
- `BURST_JET_PHASE_STEP` in (0, 1); `JetPhase(0, j, step)` for j = 0..13 pairwise more than 0.005 apart (plain
  distance, ruling 9).
- Every rotation sense (codes 1-6) is served by exactly two jets, and every translation code 2-5 by exactly two jets,
  code 1 (reverse) by the bow pair.
- No stern jets: on every hull every jet port's x (`BurstJetPortM`) is ahead of the hull's main nozzles
  (`NPC_NOZZLE_X_M` for the NPC hulls, `PLAYER_NOZZLE_X_M` for the player).

## Re-validated existing tests (not new cases; the implementing parts walk them)

- `SOLTest.Thruster.GasBursts` (contract 51 case 13): unchanged contract.
- `SOLTest.Thruster.ThrustGate` (contract 51 case 19): `NpcThrustGateM` unchanged (burst term 9600 m at f 960, hull
  30 m).
- `SOLTest.Thruster.MaterialMirror`, `SOLTest.Thruster.MaterialAssets`: the burst shape vector unchanged at scale 1; `ThrusterBurstAmbient` default `BURST_AMBIENT_FLOOR` (0.4);
  `ThrusterBurst.w` is the jet phase step (no emissive strength); the new `ThrusterBurstLife` defaults; the rebuilt
  `M_SOLThrusterBurst` is lit translucent, its emissive input the ambient floor only (`ThrusterBurstAmbient` x `ThrusterBurstColour` x `SUN_ILLUMINANCE_LUX` / pi, no port glow; Q19 mechanism, user 2026-11-28) and keeps its slots; the three meshes carry 14
  burst cones whose jet codes read back equal `JetCode(0..13)`.
- `SOLTest.NpcThrust.PlumeInstance`: its float-2 assertion becomes the phase (Q8).
- `SOLTest.PlayerThruster.*`: `PlayerPlume` unchanged.
