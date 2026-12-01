/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "Visuals/SOLThrusterRibbons.h"

#include "CoreMinimal.h"

class ASOLNpcVisuals;
class ASOLOrbitLineVisuals;
class ASOLShipPawn;
class ASOLThrusterRibbons;
class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLNpcSubsystem;
class USOLShipSubsystem;
class UWorld;

/**
 * Verification-only NPC thruster plume script (-SOLSmokeThruster, SDD 51 part 51c). It requests a 1M population (unless
 * one is already requested), turns NPC combat (sol.Npc.Combat; not for the profile), the space dust, the orbit lines,
 * the lane lines and the tunnels off in memory, so no player setting is read or written. The viewpoint then rides
 * along (pinned every frame at a fixed offset, at the ship's own velocity) with the hardest-burning Earth-Mars lane ship
 * that stays in Accelerate or Brake, and later with one that stays in Coast or Flip at a hull-drawn distance inside
 * the plume gate (at the default radii the 50 km Full radius lies beyond the hull radius and the plume gate, so every
 * hull checked there is a Full ship and P2 has no Mid half). Over a window of frames every CPU ship is
 * scanned against what the renderer actually pushed (ASOLNpcVisuals::GetPushedPlume): P1 the hull-drawn lane ships in
 * Accelerate or Brake inside the plume gate with a plume of at least 1 reference px have b > 0 and L > 0, b near
 * SOLThruster::PlumeBrightness of the rail G (the worst error per AI tier reported; Full ships add their AI's
 * acceleration); P2 coasting or flipping ones are seen dark (Full ones with b > 0, from their
 * AI's acceleration, are reported; a Mid one with b > 0 would fail); P3 only a dot with flame data (live, inside the
 * plume gate, SDD 54 section 4.7) has a plume thrust (its flame is fed; the burning ones are counted; a dot's pushed
 * plume floats are reported, never written by construction since the glow is a hull section); P4 after sol.NpcPlumes 0
 * and back to 1 the burning ship's b is nonzero again; P5 every hull-drawn ship's pushed floats (battle ships
 * included, pool and instanced) equal SOLThruster::ThrusterCustomData of the quality-scaled PlumeInstance of its own
 * plume thrust, BurstFloats of its own BurstCommands and BurstPhase of its NPC index (SDD 55 4.10). Issue #55 adds P6
 * (gas bursts): a burst-only ship (b 0) is uploaded and every puff ship has its own phase (a); a braking or
 * accelerating lane ship inside the burst gate has no puff (b; Mid ships fail, Full ones are reported); U-turn ships'
 * side puffs inside the burst gate are reported, never asserted (c; a Mid lane U-turn shows rotation puffs only, user
 * decision 2026-11-28; a Full ship that really thrusts sideways in the turn shows side puffs, accepted 2026-11-29);
 * sol.ThrusterBursts 0 zeroes every burst value (d); every hull past the burst gate (SOLThruster::NpcHasBurstCommands
 * false) has all six commands 0, with at least one past-gate and one in-gate commanded sample (f); and P7, the
 * hull-to-dot hand-over on every quality preset in the shipped functions (the glow 0 at the switch, a full puff's alpha
 * there the same on every preset); and P8, the rotation puffs (SDD 55 4.4) against an oracle of each Full ship's drawn
 * hull turn (its frame-to-frame change of the DRAWN basis, Unreal axes, smoothed like Collect): none on Mid hulls (a),
 * Full commands equal the oracle's (b), none on a first sample (c), start / stop couples of opposite sign seen (d),
 * none on a steady turn (e), none on the Collect pass after a clock set (f, the TimeJump phase), Flip-window puffs
 * reported (g); c, e and f count in-gate hulls only (past the gate the commands are zero by construction); P6b and
 * a, c, d fail on too few samples. The scans also run at the spawn view first (the battles' hulls and the dot-drawn
 * ships). One screenshot (Thruster_<w>x<h>_lane.png) frames the burning ship side-on. Each check logs a LogSOL PASS /
 * FAIL line, then a SUMMARY line, and the game quits.
 *
 * With -SOLSmokeThrusterProfile (-game only) it instead profiles sol.NpcPlumes 1 (A) against 0 (B, the plain hull
 * meshes, no custom floats and no Collect thrust) in interleaved windows (A B B A ...), first at the Earth spawn view
 * (the ship not moved) and then riding along with the hardest-braking Earth-Mars lane ship. Per window: a settle, then
 * `stat dumpave` of STAT_SOL_NpcRedraw over the window with three ProfileGPU frames, and the window means of the NPC
 * Collect pass, the whole NPC update, the GPU frame and the game thread logged as one PROFILE line. Between the two it
 * rides inside a battle near the spawn view (the hull-drawn Full ship with the most hulls within the burst gate, at
 * 260 m; SDD 55 7's close manoeuvring battle view) for the same windows.
 *
 * With -SOLSmokeThrusterRibbons (SDD 51 part 51e step 7, combat left on) it checks the thruster ribbons instead: a
 * screenshot at the Earth spawn view (the battles' turning ships), the frozen-frame no-pop pair there (time dilation at
 * its minimum and the ribbons' clock frozen; sol.ThrusterRibbonNiagaraPx at the preset's value twice, then huge twice,
 * so every NPC ribbon moves to the strip pool, with anti-aliasing off and then with the project's; then
 * sol.ThrusterRibbons 0 for the ribbon mask; without the HUD, the camera, anchor and trail counts logged and checked per
 * shot and the Niagara-drawn trails' screen places logged for the crops), the player thrusting while turning (its two
 * ribbons, side view), a ride with a lane ship in a U-turn and one with a burning lane ship at 22 km (the 1 px line).
 * With -SOLSmokeThrusterProfile too, the interleaved windows switch sol.ThrusterRibbons 1 (A) / 0 (B, the Niagara set
 * also deactivated) instead of sol.NpcPlumes, without ProfileGPU frames, and log the ribbons' own tick time and counts.
 */
class SOLTEST_API FSOLThrusterSmoke
{
public:

    // Caches the subsystems and actors, sets up the overrides and the population, and starts the first phase
    void Start(ASOLShipPawn& pawn);

    // Runs one frame of the script (from the pawn's tick); returns true once it has finished
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // Script phases, in order (the profile flag goes from WaitPopulation to the Profile phases)
    enum class ESOLThrusterPhase : uint8
    {
        WaitPopulation,     // Until the population is uploaded (times out)
        SpawnScan,          // P1-P3 scanned every frame at the spawn view (the battles' CPU ships and dots)
        BurstsOff,          // sol.ThrusterBursts 0 for a few frames at the spawn view, where the battle ships puff
                            // (P6d: every burst value 0), then 1 again
        TimeJump,           // A clock set at the spawn view (P8f: the rotation smoothers re-seed, no false puff)
        SeedSweep,          // The viewpoint jumps beyond the flame reach and back to the spawn view a few times (P8c:
                            // the battles' Full hulls first sampled with flame data again on each return)
        BurnSettle,        // Riding along with a burning lane ship; anchor and tiers settle
        BurnScan,           // P1-P3 scanned every frame
        PlumesOff,          // sol.NpcPlumes 0 for a few frames
        PlumesOn,           // sol.NpcPlumes 1 again; then P4
        Shot,             // The screenshot is written while still riding along
        CoastSettle,        // Riding along with a coasting lane ship at a hull-drawn distance inside the plume gate
        CoastScan,          // P1-P3 scanned every frame
        FlipSettle,         // Riding along with a lane ship whose Flip window opens soon, at the coast ride distance
        FlipScan,           // Its Flip window's start scanned (P8g, reported)
        MidRespawn,         // The Full AI budget set to 0 in memory (a respawn: every hull-drawn ship is then Mid)
        MidSettle,          // Riding along with a burning lane ship, now a Mid hull, at the burn ride distance
        MidScan,            // P1-P3, P6b and P8a on Mid hulls scanned every frame; then the verdicts
        ProfileSpawn,      // Interleaved windows at the Earth spawn view
        ProfileBattleSettle,    // Riding inside a battle near the spawn view (most hulls inside the burst gate)
        ProfileBattle,      // Interleaved windows in the battle (SDD 55 7, the close manoeuvring battle view)
        ProfileLaneSettle,  // Riding along with a braking lane ship; settle
        ProfileLane,        // Interleaved windows in the lane
        RibbonSpawn,        // Ribbons: the spawn view settles; one screenshot
        RibbonPlayer,       // The player thrusts while turning (side view); one screenshot
        RibbonTurnSettle,   // Riding along with a lane ship in a U-turn; one screenshot
        RibbonPop,          // The frozen-frame no-pop shots (still riding the U-turn ship)
        RibbonFarSettle,    // Riding along with a burning lane ship at 22 km; one screenshot
        Done,
    };

    // Accumulated scan results (P1-P3) over the scan windows
    struct FScan
    {
        int32 Frames = 0;
        int32 Dots = 0;                     // Dot-drawn ship-frames seen
        int32 DotGlows = 0;                 // ...with pushed plume floats (reported: none by construction)
        int32 DotThrustNoData = 0;          // ...with a nonzero plume thrust but no flame data (P3 fails on any)
        int32 DotBurning = 0;               // ...with flame data and a nonzero main-engine thrust (SDD 54 4.7: their
                                            // flames are fed)
        int32 Hulls = 0;                    // Hull-drawn ship-frames seen
        int32 BurnSeen[2] = { 0, 0 };       // Per AI tier (0 Full, 1 Mid): Accelerate / Brake ship-frames checked
        int32 BurnLit[2] = { 0, 0 };        // ...with b > 0 and L > 0
        int32 BurnClose[2] = { 0, 0 };      // ...with b within the tier's tolerance of the rail G's brightness
        double BurnWorstErr[2] = { 0.0, 0.0 };
        int32 CoastSeen[2] = { 0, 0 };      // Coast / Flip ship-frames checked
        int32 CoastLit[2] = { 0, 0 };       // ...with b > 0
        double CoastMaxB[2] = { 0.0, 0.0 };
        int32 Turns = 0;                    // Skipped: in a U-turn
        int32 Transitions = 0;              // Skipped: the thrust state changes within a short step
        int32 Small = 0;                    // Skipped: the rail G's plume under 1 reference px
        int32 Unreadable = 0;               // Hull-drawn ships whose pushed floats could not be read
        int32 FloatChecked[2] = { 0, 0 };   // P5 per layer (0 pool, 1 instanced): hull ship-frames compared...
        int32 FloatLit[2] = { 0, 0 };       // ...of them with an expected plume...
        int32 FloatMismatch[2] = { 0, 0 };  // ...and with floats off the expected ones
        int32 FloatEdge = 0;                // Skipped: near the 0.5 px cut
        float FloatWorstB = 0.0f;
        int32 FloatPackedMismatch = 0;      // ...of the mismatches, with a burst float or the phase off (P5, P6a)
        int32 BurstLit = 0;                 // P6a: compared hull ship-frames with an expected puff...
        int32 BurstOnly[2] = { 0, 0 };      // ...of them with b 0 (reverse or strafe only), per layer (0 pool, 1
                                            // instanced: the ranged upload that missed them before #55)
        int32 MidNonLaneSeen = 0;           // Hull-drawn Mid ship-frames off a lane (no thrust model, Q1)...
        int32 MidNonLanePuff = 0;           // ...with burst commands (none by construction; any fails P6a)
        int32 BurstEdge = 0;                // Skipped: the largest puff near the scaled 0.5 px cut
        int32 BurnPuffSeen[2] = { 0, 0 };   // P6b per AI tier: Accelerate / Brake ship-frames (P1 set) inside the
                                            // burst gate (past it the commands are zero by construction)...
        int32 BurnPuff[2] = { 0, 0 };       // ...of them with a translation burst
        int32 TurnSeen = 0;                 // P6c: hull-drawn lane ship-frames in a U-turn inside the plume gate and
                                            // the burst gate...
        int32 TurnSidePuff = 0;             // ...with a lateral or vertical burst command
        int32 GatePast = 0;                 // P6f: hull-drawn ship-frames past the burst gate (NpcHasBurstCommands
                                            // false)...
        int32 GatePastCommanded = 0;        // ...of them with any of the six burst commands not 0 (any fails)
        int32 GateInside = 0;               // ...and inside it...
        int32 GateInsideCommanded = 0;      // ...of them with a burst command (at least one required)
        int32 DotBursts = 0;                // Dot-drawn ship-frames with burst commands (none by construction)
        TSet<int32> PuffShips;              // Distinct NPCs seen with a pushed puff...
        TSet<int32> PuffPhaseKeys;          // ...and their distinct pushed phases (x 1e6, rounded)
        TSet<int32> BurnShips;              // Distinct NPCs checked in Accelerate / Brake
        TSet<int32> CoastShips;             // Distinct NPCs checked in Coast / Flip
    };

    // One Full ship's rotation oracle (P8, SDD 55 4.4): its drawn hull basis last frame, the turn rate derived from the
    // hull's frame-to-frame turn and a shadow of the Collect smoother on that rate
    struct FRotShadow
    {
        FQuat4d Orientation = FQuat4d::Identity;    // From HeadingDirection / HeadingTop
        FVector3d RateRadPerS = FVector3d::ZeroVector;  // Derived, ship-local SDD 2 axes
        FVector3f Ema = FVector3f(0.0f);            // The shadow smoother's state (NaN until the first derived rate)
        uint32 LastCollect = 0;                     // The Collect pass it was last seen in (Full, flame data, alive)
        double TrackedS = 0.0;                      // Time since the shadow's first derived rate
        bool bExact = false;                        // The shadow seeded on the same sample as the real smoother
        int32 SteadyFrames[3] = { 0, 0, 0 };        // Per axis: frames in a row with a near-constant derived rate...
        double SteadyS[3] = { 0.0, 0.0, 0.0 };      // ...and their summed real time (s)
        int8 LastSign[3] = { 0, 0, 0 };             // Per axis: the sign of the last rotation command not 0
    };

    // Accumulated rotation-puff results (P8)
    struct FRotScan
    {
        int32 Frames = 0;                   // Collect passes scanned
        int32 FullHulls = 0;                // Full hull-drawn ship-frames with flame data
        int32 GatedHulls = 0;               // ...of them past the burst gate (the oracle expects no command there)
        int32 MidHulls = 0;                 // P8a: Mid hull-drawn ship-frames...
        int32 MidRotation = 0;              // ...with a rotation command (Q20: none; any fails)
        int32 Compared = 0;                 // P8b: Full hull ship-frames compared against the shadow...
        int32 ComparedPuffs = 0;            // ...of them with a rotation command
        int32 Mismatch = 0;                 // ...off by more than the tolerance
        float WorstError = 0.0f;
        int32 Seeds = 0;                    // P8c: first Full-with-flame-data samples seen on a hull inside the burst
                                            // gate (P8c, P8e and P8f count in-gate hulls only: past the gate the
                                            // commands are zero by construction, P6f)...
        int32 SeedPuffs = 0;                // ...with a rotation command (none: the NaN seed)
        int32 Pairs[3] = { 0, 0, 0 };       // P8d per axis: a rotation puff after one of the opposite sign (start /
                                            // stop couples)
        int32 PuffFrames[3] = { 0, 0, 0 };  // Per axis: Full hull ship-frames with a rotation command
        int32 Steady[3] = { 0, 0, 0 };      // P8e per axis: steady-turn ship-frames (a rate held for 0.5 s)...
        int32 SteadyPuffs[3] = { 0, 0, 0 }; // ...with a command on that axis (none; any fails)
        int32 JumpFrames = 0;               // P8f: Collect passes that re-seeded (a time jump)...
        int32 JumpHulls = 0;                // ...their Full hull ship-frames...
        int32 JumpPuffs = 0;                // ...with a rotation command (none; any fails)
        int32 FlipSeen = 0;                 // P8g (reported): Full hull lane ship-frames in the Flip window...
        int32 FlipPuffs = 0;                // ...with a rotation command
        TSet<int32> FlipShips;
    };

    // Runs the actions of a phase's start (target picks, cvar switches, the screenshot)
    void EnterPhase(ESOLThrusterPhase phase);

    // Runs a phase's end checks
    void ExitPhase(ESOLThrusterPhase phase);

    // Returns the phase after this one
    ESOLThrusterPhase NextPhase(ESOLThrusterPhase phase) const;

    // Returns the minimum real duration (s) and frame count of a phase (0 for the frame-driven ones)
    static double GetPhaseDuration(ESOLThrusterPhase phase);
    static int32 GetPhaseFrames(ESOLThrusterPhase phase);

    // Logs the verdicts and the SUMMARY line, restores the cvars and takes the closing screenshot (which quits)
    void Finish(ASOLShipPawn& pawn);

    // Finds the Earth-Mars lane and its rail indices; false without the lane
    bool BuildLane();

    // Picks an Earth-Mars lane ship whose thrust state is one of the wanted ones (Coast also accepts Flip) now and
    // holdS later, off the U-turns: of the burns the hardest, else (and on ties) the one nearest to a fraction of the
    // lane (from Earth); INDEX_NONE if none
    int32 PickTarget(bool bBurn, bool bBrakeOnly, double holdS, double laneFraction) const;

    // Starts riding along with a lane ship at a distance on the lane's up side (the camera looking down at it)
    void StartRide(int32 npcIndex, double distanceM);

    // Pins the ship (each frame) at the ride's offset from the target, at the target's velocity, facing it
    void PinRide();

    // Starts (or re-starts) the profile's battle ride on the hull-drawn Full ship with the most hulls within the burst
    // gate around it; leaves no target (logged) if none
    void StartBattleRide();

    // Returns the CPU ship index of an NPC this frame, or INDEX_NONE
    int32 FindCpuShip(int32 npcIndex) const;

    // Scans every CPU ship this frame for P1-P3, P5 and P6a-c
    void ScanFrame();

    // Scans every hull-drawn CPU ship with sol.ThrusterBursts 0 (P6d): no burst command, no pushed jet float
    void ScanBurstsOff();

    // Scans the rotation puffs of a new Collect pass (P8a-g) against the oracle of each Full ship's hull turn;
    // bScanning false (outside the rotation scan phases) forgets every shadow
    void ScanRotation(bool bScanning);

    // Returns how many hull-drawn CPU ships hold a pushed puff (a jet float not 0)
    int32 CountPushedPuffs() const;

    // Checks the hull-to-dot hand-over on every quality preset in the shipped functions (P7, SDD 55 4.6): the glow is
    // zero at the switch, a full puff's alpha there is the same small value on every preset
    void CheckHandOver();

    // Checks that both hull ISMs and the pool meshes draw their Burst and Glow slots with the visuals' shared material
    // instances and that those hold BurstShapeVector(k) / GlowFadeVector(k) of the live quality factor (P6e)
    void CheckThrusterMaterials();

    // Runs one frame of an interleaved profile; returns true once every window is done
    bool TickProfile(const TCHAR* view, UWorld* world, float realDeltaSeconds);

    // Requests a screenshot (with or without the HUD) named Thruster_<width>x<height>_<name>.png
    void TakeShot(const TCHAR* name, bool bShowUi = true) const;

    // Runs one frame of the frozen-frame no-pop shots; returns true once every shot is written
    bool TickPop(UWorld* world);

    // Freezes (time dilation at its minimum, the ribbons' clock fixed) or thaws the game
    void SetFrozen(UWorld* world, bool bFrozen);

    // Logs the ribbons' counts, camera and anchor under a label, and the drawn NPC trails (all Niagara ones, the
    // longest pool ones and the longest at least farM away) with their screen places; returns the Niagara-drawn count
    int32 LogRibbons(const TCHAR* label, double farM) const;

    // Picks an Earth-Mars lane ship in a U-turn now and holdS later; INDEX_NONE if none
    int32 PickTurnTarget(double holdS) const;

    // Picks an Earth-Mars lane ship off the U-turns whose Flip window opens between leadMinS and leadMaxS from now;
    // INDEX_NONE if none
    int32 PickFlipTarget(double leadMinS, double leadMaxS) const;

    // Returns the coast ride's distance: half the hull radius or the scaled glow gate, whichever is nearer (a Full
    // hull-drawn ship inside the gate at the default radii)
    double GetHullRideDistanceM() const;

    // Places the ship for the seed sweep: beyond the flame reach in the first part of each cycle, else at the spawn
    // view (both carried along at the spawn view's velocity)
    void PinSeedSweep();

    // Returns whether a phase ends with a ribbon screenshot
    static bool IsRibbonShotPhase(ESOLThrusterPhase phase);

    // Logs one check with its verdict and counts it
    void Check(const TCHAR* label, bool bPassed, const FString& detail);

    TWeakObjectPtr<ASOLNpcVisuals> mVisuals;
    TWeakObjectPtr<ASOLOrbitLineVisuals> mOrbitLines;
    TWeakObjectPtr<USOLNpcSubsystem> mNpcs;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<USOLBodyRegistrySubsystem> mRegistry;
    TWeakObjectPtr<USOLAnchorSubsystem> mAnchor;
    ESOLThrusterPhase mPhase = ESOLThrusterPhase::WaitPopulation;
    double mPhaseTimeS = 0.0;
    double mTotalTimeS = 0.0;
    int32 mPhaseFrames = 0;
    bool mIsProfile = false;                // -SOLSmokeThrusterProfile (-game only)
    int32 mLane = INDEX_NONE;               // The Earth-Mars lane
    TArray<int32> mLaneShips;               // Its rail indices

    // The ride-along
    int32 mTarget = INDEX_NONE;             // The NPC ridden along with (rail index)
    double mRideDistanceM = 0.0;
    FVector3d mRideOffsetDir = FVector3d::ZeroVector;   // Unit ecliptic offset from the target (the lane's up)
    FVector3d mRideUpDir = FVector3d::ZeroVector;       // Unit ecliptic screen up (the lane's right)
    FVector3d mTargetPrevM = FVector3d::ZeroVector;     // The target's position and rail time at the last pin
    double mTargetPrevRailS = 0.0;
    bool mHasTargetPrev = false;

    // P1-P4
    FScan mScan;
    bool mOffReadable = false;              // P4: the burning ship's floats readable with sol.NpcPlumes 0...
    float mOffBrightness = 0.0f;            // ...and their b
    int32 mBurnTarget = INDEX_NONE;         // P4: the burning ship (rail index)
    bool mHasBurnTarget = false;            // The burning ship was a CPU ship when the plumes went back on
    float mOnBrightness = 0.0f;             // ...and its b then
    float mOnPhaseError = 0.0f;             // ...and its pushed phase's error from BurstPhase(its NPC index)
    int32 mBurstsOffHulls = 0;              // P6d: hull ship-frames scanned with sol.ThrusterBursts 0...
    int32 mBurstsOffNonZero = 0;            // ...with a burst command or a pushed jet float not 0
    int32 mBurstsOnBefore = 0;              // Hull ships with a pushed puff in the frame the switch went to 0

    // P8 (rotation puffs)
    FRotScan mRot;
    TMap<int32, FRotShadow> mRotShadows;    // Per NPC index (verification only, allocates freely)
    uint32 mRotCollect = 0;                 // The last Collect pass scanned (0: none, the next one starts fresh)
    FVector3d mSeedOriginM = FVector3d::ZeroVector;     // P8c sweep: the spawn view's ship position and velocity...
    FVector3d mSeedVelocityMps = FVector3d::ZeroVector;
    FVector3d mSeedOutM = FVector3d::ZeroVector;        // ...the jump out (Unreal axes)...
    double mSeedRailS = 0.0;                            // ...and the rail time they were captured at
    int32 mSeedReturns = 0;                             // Jumps back to the spawn view
    bool mIsSeedOut = false;

    // The profile
    int32 mProfileWindow = 0;               // Window in the current view
    int32 mProfileFrame = 0;                // Frame in the window
    double mSumCollectMs = 0.0;             // Window sums over the measured frames
    double mSumNpcMs = 0.0;
    double mSumGpuMs = 0.0;
    double mSumGameMs = 0.0;
    double mSumFrameMs = 0.0;
    int32 mSumFrames = 0;
    int32 mGpuFrames = 0;                   // Frames in the GPU mean (ProfileGPU frames left out)
    int32 mWindowHulls = 0;                 // Hull-drawn ships and lit plumes at the window's start
    int32 mWindowLit = 0;
    double mSumRibbonMs = 0.0;              // Ribbon mode: the ribbons' tick and trail counts, window sums
    double mSumRibbonPhaseMs[ASOLThrusterRibbons::RIBBON_PHASES] = {};
    double mSumCulledTrails = 0.0;
    double mSumNiagaraTrails = 0.0;
    double mSumPoolTrails = 0.0;
    double mSumLiveTrails = 0.0;

    // The ribbon checks
    TWeakObjectPtr<ASOLThrusterRibbons> mRibbons;
    bool mIsRibbons = false;                // -SOLSmokeThrusterRibbons
    int32 mRunNiagaraPx = -1;               // -SOLSmokeRibbonNiagaraPx= (sol.ThrusterRibbonNiagaraPx of the run)
    bool mIsShotTaken = false;              // The current phase's screenshot was requested
    double mShotHoldS = 0.0;                // Real time left for a requested screenshot to be written
    int32 mPopShot = 0;                     // Shot index and frame in the no-pop sequence
    int32 mPopFrame = 0;
    int32 mAntiAliasingDefault = INDEX_NONE;    // r.AntiAliasingMethod before the sequence
    FVector mPopCameraCm = FVector::ZeroVector; // The first shot's camera, anchor and counts (the invariants)
    FVector3d mPopAnchorCm = FVector3d::ZeroVector;
    int32 mPopLive = 0;
    int32 mPopNiagaraNpc = 0;
    int32 mPopPool = 0;
    bool mIsPopVacuous = true;              // No NPC trail was drawn by Niagara in the first shot
    bool mIsPopStable = true;               // Camera, anchor and live count equal in every shot
    bool mIsPopSwitched = true;             // Every pool shot: no NPC trail in Niagara, the pool grown by the switch

    int32 mChecksRun = 0;
    int32 mChecksPassed = 0;
};
