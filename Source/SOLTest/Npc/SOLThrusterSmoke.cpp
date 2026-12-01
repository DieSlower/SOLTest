/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Npc/SOLThrusterSmoke.h"

#include "Game/SOLGameMode.h"
#include "Npc/SOLNpcRail.h"
#include "Npc/SOLNpcScaleMath.h"
#include "Npc/SOLNpcSubsystem.h"
#include "Npc/SOLNpcTierProcessor.h"
#include "Npc/SOLNpcVisuals.h"
#include "OrbitLines/SOLOrbitLineVisuals.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "Traffic/SOLLaneNetworkMath.h"
#include "Traffic/SOLLaneTrafficMath.h"
#include "UI/SOLUiProfileCapture.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"
#include "Universe/SOLSimClockSubsystem.h"
#include "Visuals/SOLThrusterMath.h"
#include "Visuals/SOLThrusterRibbons.h"

#include "Camera/PlayerCameraManager.h"
#include "DynamicRHI.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace
{
    // Phase durations (real seconds) and frame counts
    constexpr double THRSMOKE_WAIT_TIMEOUT_S = 240.0;        // Population spawn and upload (1M ships)
    constexpr double THRSMOKE_SETTLE_S = 3.0;                // Anchor, rebase and tiers settle after a ride starts
    constexpr int32 THRSMOKE_SCAN_FRAMES = 90;               // Frames scanned per window
    constexpr int32 THRSMOKE_SWITCH_FRAMES = 10;             // Frames with sol.NpcPlumes 0, then 1 again (>= 2 redraws)
    constexpr double THRSMOKE_SHOT_S = 0.8;                  // The screenshot is written before the next move
    constexpr int32 THRSMOKE_MIN_PHASE_FRAMES = 5;

    // Script values
    constexpr int32 THRSMOKE_SHIPS = 1000000;                // Population (SDD 51 section 4.12: 1M NPCs)
    constexpr double THRSMOKE_BURN_HOLD_S = 30.0;            // The burning target keeps its state this long
    constexpr double THRSMOKE_COAST_HOLD_S = 20.0;           // The coasting target likewise
    constexpr double THRSMOKE_PROFILE_HOLD_S = 120.0;        // The profile's braking target likewise
    constexpr double THRSMOKE_BURN_FRACTION = 0.02;          // Ties between equally hard burns go to the one nearest
                                                             // this fraction of the lane from Earth...
    constexpr double THRSMOKE_COAST_FRACTION = 0.5;          // ...and the coasting target is the one nearest this
    constexpr double THRSMOKE_BURN_VIEW_M = 120.0;           // Ride distance from the burning target (the screenshot)
    constexpr double THRSMOKE_PROFILE_VIEW_M = 1500.0;       // Ride distance in the profile's lane view
    constexpr double THRSMOKE_AIM_DROP = 0.35;               // The aim point this far (x distance) below the target, so
                                                             // it sits above the player hull on screen
    constexpr double THRSMOKE_COAST_VIEW_FRACTION = 0.5;     // P2: the coast ride at half the hull radius / plume gate
    constexpr double THRSMOKE_STATE_STEP_S = 0.05;           // A ship whose thrust state changes within this is skipped
    constexpr double THRSMOKE_MIN_PX = 1.0;                  // P1: the rail G's plume at least this long (ref px)
    constexpr double THRSMOKE_MID_TOLERANCE = 0.02;          // P1: b against the rail G's brightness, Mid ships...
    constexpr double THRSMOKE_FULL_TOLERANCE = 0.10;         // ...and Full ships (their AI acceleration added)
    constexpr double THRSMOKE_EDGE_BAND = 0.1;               // P5: ships within 10 % of the 0.5 px cut are skipped
    constexpr float THRSMOKE_FLOAT_TOLERANCE = 1.0e-4f;      // P5: pushed c and b against the expected floats (the
                                                             // phase and packed jets must match exactly)
    constexpr int32 THRSMOKE_BURSTS_SETTLE_FRAMES = 2;       // P6d: frames after sol.ThrusterBursts 0 before scanning
    constexpr double THRSMOKE_HANDOVER_PUFF_ALPHA = 0.17;    // P7: a full puff's alpha at the hull promotion at most
                                                             // this on every preset (SDD 55 4.6: 0.16)
    constexpr double THRSMOKE_HANDOVER_SPREAD = 1.0e-6;      // ...and the same on every preset within this
    constexpr double THRSMOKE_HANDOVER_ANCHOR_REL = 0.01;    // P7: the switch distance against the live hull radius
    constexpr double THRSMOKE_TIME_JUMP_S = 60.0;            // P8f: the clock set's step (sim seconds)
    constexpr int32 THRSMOKE_TIME_JUMP_AT_FRAME = 10;        // P8f: the TimeJump phase frame that sets the clock...
    constexpr int32 THRSMOKE_TIME_JUMP_FRAMES = 40;          // ...and the phase's frames (30 scanned after the set)
    constexpr double THRSMOKE_ROT_WARM_S = 1.0;              // P8b: a late-seeded shadow is compared after this (10
                                                             // tau: its seed error decays to e^-10)
    constexpr float THRSMOKE_ROT_TOLERANCE = 0.02f;          // P8b: rotation commands against the oracle's
    constexpr int32 THRSMOKE_ROT_STEADY_FRAMES = 30;         // P8e: a rate held this many frames...
    constexpr double THRSMOKE_ROT_STEADY_S = 0.5;            // ...and this long, summed real deltas, not frames x the
                                                             // current delta (5 tau: a class's largest angular
                                                             // acceleration, 8 rad/s^2, decays to 0.054, under 5 % of
                                                             // the reference)...
    constexpr double THRSMOKE_ROT_STEADY_FRACTION = 0.25;    // ...changing under this fraction of the 5 % puff
                                                             // threshold per second is a steady turn
    constexpr double THRSMOKE_ROT_TURNING_RADPS = 0.02;      // P8e: the rate counted as turning
    constexpr int32 THRSMOKE_MIN_SHIP_FRAMES = 10;           // P6b, P8a: fewer ship-frames than this fail
    constexpr int32 THRSMOKE_MIN_SEEDS = 3;                  // P8c: fewer first samples than this fail
    constexpr int32 THRSMOKE_MIN_PAIRS = 2;                  // P8d: fewer opposite-sign couple pairs than this fail
    constexpr double THRSMOKE_SEED_OUT_S = 0.5;              // P8c sweep: each cycle beyond the flame reach this
                                                             // long...
    constexpr double THRSMOKE_SEED_IN_S = 1.5;               // ...then back at the spawn view this long (over P8e's
                                                             // 0.5 s steady hold, so P8e also covers steady turns soon
                                                             // after the smoothers re-seed on re-entry)...
    constexpr int32 THRSMOKE_SEED_CYCLES = 3;                // ...this many times
    constexpr double THRSMOKE_SEED_OUT_REACH = 2.0;          // The jump out: this many times the farthest of the flame
                                                             // reach, the glow gate and the hull radius
    constexpr double THRSMOKE_FLIP_LEAD_MIN_S = 3.5;         // P8g: the Flip window opens this long after the pick at
    constexpr double THRSMOKE_FLIP_LEAD_MAX_S = 5.5;         // the earliest (after the settle) and the latest
    constexpr double THRSMOKE_FLIP_SCAN_S = 6.0;             // ...and is scanned this long from the settle's end

    //////////////////////////////////////////////////////////////////////////
    // Returns whether any of a ship's six burst values is not 0
    bool ThrusterSmokeHasBurst(const FSOLBurstInstance& bursts)
    {
        return bursts.Reverse != 0.0f || bursts.Lateral != 0.0f || bursts.Vertical != 0.0f || bursts.Roll != 0.0f
            || bursts.Pitch != 0.0f || bursts.Yaw != 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether any of a ship's three translation burst values is not 0 (P6b judges translation only)
    bool ThrusterSmokeHasTranslationBurst(const FSOLBurstInstance& bursts)
    {
        return bursts.Reverse != 0.0f || bursts.Lateral != 0.0f || bursts.Vertical != 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a ship's rotation commands (Roll, Pitch, Yaw) as a vector
    FVector3f ThrusterSmokeRotation(const FSOLBurstInstance& bursts)
    {
        return FVector3f(bursts.Roll, bursts.Pitch, bursts.Yaw);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the DRAWN hull's orientation (Unreal axes, local Y right) from its ecliptic heading and top: the basis
    // the renderer draws (SOLLaneTraffic::HullRotation of the EclipticToUnreal vectors, y = z x x), not the AI's own
    // right-handed ecliptic frame, which is its mirror image (H1)
    FQuat4d ThrusterSmokeHullOrientation(const FVector3f& heading, const FVector3f& top)
    {
        return FQuat4d(SOLLaneTraffic::HullRotation(SOLRender::EclipticToUnreal(FVector3d(heading)),
            SOLRender::EclipticToUnreal(FVector3d(top)))).GetNormalized();
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the drawn hull-frame angular rate (SDD 2 signs, X roll, Y pitch, Z yaw) that turns one drawn hull
    // orientation into the next over dt: the inverse of SOLNewtonian::StepNewtonian's (-roll, -pitch, +yaw) rotation
    // vector in Unreal axes (the player's convention, which the jet table's couples follow)
    FVector3d ThrusterSmokeDerivedRate(const FQuat4d& previous, const FQuat4d& current, const double dtS)
    {
        FQuat4d delta = previous.Inverse() * current;
        if (delta.W < 0.0)
        {
            delta = FQuat4d(-delta.X, -delta.Y, -delta.Z, -delta.W);
        }
        const FVector3d rotation = delta.ToRotationVector();
        return FVector3d(-rotation.X, -rotation.Y, rotation.Z) / dtS;
    }

    // The profile
    constexpr int32 THRSMOKE_PROFILE_PAIRS = 4;              // A/B pairs per view, ordered A B B A A B B A
    constexpr double THRSMOKE_BATTLE_RIDE_M = 260.0;         // Profile battle view: the ride's distance above its ship
    constexpr int32 THRSMOKE_PROFILE_SETTLE_FRAMES = 60;     // After each switch (mesh change hitch)
    constexpr int32 THRSMOKE_PROFILE_FRAMES = 240;           // The stat dumpave window
    constexpr int32 THRSMOKE_PROFILE_TAIL_FRAMES = 30;       // Frames left for the dump to print
    constexpr int32 THRSMOKE_PROFILE_GPU_FRAMES[] = { 40, 120, 200 };  // ProfileGPU frames inside the window
    constexpr int32 THRSMOKE_PROFILE_GPU_GUARD = 3;          // Frames around a ProfileGPU left out of the GPU mean
    const TCHAR* const THRSMOKE_PROFILE_ROOT = TEXT("STAT_SOL_NpcRedraw");
    constexpr float THRSMOKE_PROFILE_MAX_WINDOW_PX = 16384.0f;   // Lifted window size limit
    const TCHAR* const THRSMOKE_COMBAT_CVAR = TEXT("sol.Npc.Combat");
    // The ProfileGPU table settings the offline parser reads (as FSOLUiProfileCapture pins them)
    const TCHAR* const THRSMOKE_GPU_SETUP_CMDS[] = {
        TEXT("r.ProfileGPU.ShowUI 0"), TEXT("r.ProfileGPU.TableFormatting 1"), TEXT("r.ProfileGPU.UnicodeOutput 1"),
        TEXT("r.ProfileGPU.ShowStats 1"), TEXT("r.ProfileGPU.ShowPercentColumn 1"),
        TEXT("r.ProfileGPU.ShowInclusive 1"), TEXT("r.ProfileGPU.ShowExclusive 1"),
        TEXT("r.ProfileGPU.ThresholdPercent 0"), TEXT("r.ProfileGPU.Root *") };

    // The ribbon checks (-SOLSmokeThrusterRibbons)
    constexpr int32 THRSMOKE_RIBBON_PROFILE_PAIRS = 8;       // A/B pairs per view in the ribbon profile
    constexpr double THRSMOKE_RIBBON_SPAWN_S = 5.0;          // The spawn view settles (histories fill: 1 s each)
    constexpr double THRSMOKE_RIBBON_PLAYER_S = 2.5;         // The player thrusts while turning this long
    constexpr double THRSMOKE_RIBBON_RIDE_S = 4.0;           // A ride settles (the target's ribbon fills)
    constexpr double THRSMOKE_RIBBON_SHOT_HOLD_S = 0.6;      // Real time for a requested screenshot to be written
    constexpr double THRSMOKE_RIBBON_TURN_HOLD_S = 6.0;      // The U-turn target stays in its turn this long
    constexpr double THRSMOKE_RIBBON_TURN_VIEW_M = 400.0;    // Ride distance from the U-turn target
    constexpr double THRSMOKE_RIBBON_FAR_VIEW_M = 22000.0;   // Ride distance from the far burning target
    constexpr double THRSMOKE_RIBBON_FAR_LOG_M = 20000.0;    // Trails at least this far are logged
    constexpr double THRSMOKE_RIBBON_PLAYER_THRUST = 1.0;    // Forward input (3 G)...
    constexpr double THRSMOKE_RIBBON_PLAYER_YAW_RADPS = 0.8; // ...while yawing at this rate
    constexpr double THRSMOKE_RIBBON_SWING_YAW_PX = 500.0;   // Free-look swing onto the ship's side (as the 51d smoke)
    constexpr double THRSMOKE_RIBBON_SWING_PITCH_PX = -60.0;
    constexpr int32 THRSMOKE_RIBBON_LOG_TRAILS = 10;         // Longest pool / far trails logged per label
    constexpr float THRSMOKE_FROZEN_DILATION = 0.0001f;      // The world settings' minimum time dilation
    constexpr double THRSMOKE_POP_RELATIVE_TOL_CM = 1.0;   // Camera to the ridden ship across the pop shots
    constexpr int32 THRSMOKE_POOL_PX = 1000000000;           // sol.ThrusterRibbonNiagaraPx: every NPC ribbon to the pool
    constexpr int32 THRSMOKE_PRESET_PX = -1;                 // ...the preset's threshold
    constexpr int32 THRSMOKE_POP_SETTLE_FRAMES = 30;         // Frames after a switch (the pool's 3 upload buffers)...
    constexpr int32 THRSMOKE_POP_TSR_SETTLE_FRAMES = 90;     // ...and after a switch back to temporal AA
    const TCHAR* const THRSMOKE_AA_CVAR = TEXT("r.AntiAliasingMethod");

    // One shot of the no-pop sequence: anti-aliasing off (0) or the default (-1), the Niagara threshold, the ribbons
    struct FThrusterPopShot
    {
        const TCHAR* Name;
        int32 AntiAliasing;
        int32 NiagaraPx;
        int32 Ribbons;
    };
    // N = the preset's split, P = every NPC ribbon in the pool, twice each (the same-renderer baseline); last the ribbons
    // off (the mask; switching them off drops the histories, so it comes last)
    const FThrusterPopShot THRSMOKE_POP_SHOTS[] = {
        { TEXT("pop_aaoff_N1"), 0, THRSMOKE_PRESET_PX, 1 }, { TEXT("pop_aaoff_N2"), 0, THRSMOKE_PRESET_PX, 1 },
        { TEXT("pop_aaoff_P1"), 0, THRSMOKE_POOL_PX, 1 }, { TEXT("pop_aaoff_P2"), 0, THRSMOKE_POOL_PX, 1 },
        { TEXT("pop_tsr_N1"), -1, THRSMOKE_PRESET_PX, 1 }, { TEXT("pop_tsr_N2"), -1, THRSMOKE_PRESET_PX, 1 },
        { TEXT("pop_tsr_P1"), -1, THRSMOKE_POOL_PX, 1 }, { TEXT("pop_tsr_P2"), -1, THRSMOKE_POOL_PX, 1 },
        { TEXT("pop_aaoff_R0"), 0, THRSMOKE_PRESET_PX, 0 } };

    //////////////////////////////////////////////////////////////////////////
    // Sets an integer console variable, logging a name that does not exist
    void ThrusterSmokeSetCvar(const TCHAR* name, const int32 value)
    {
        if (IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name))
        {
            cvar->Set(value, ECVF_SetByCode);
            return;
        }
        UE_LOG(LogSOL, Warning, TEXT("SmokeThruster: console variable %s not found"), name);
    }

    //////////////////////////////////////////////////////////////////////////
    // Runs a console command in the world, logged
    void ThrusterSmokeRunCommand(const TCHAR* command, UWorld* world)
    {
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: console command '%s'"), command);
        FSOLUiProfileCapture::RunCommand(command, world);
    }

    //////////////////////////////////////////////////////////////////////////
    // Sets the -ResX / -ResY view past the desktop size with r.SetRes (as the tunnel profile does); nothing without
    // both
    void ThrusterSmokeApplyCommandLineView(UWorld* world)
    {
        int32 width = 0;
        int32 height = 0;
        const TSharedPtr<SWindow> window = GEngine != nullptr && GEngine->GameViewport != nullptr
            ? GEngine->GameViewport->GetWindow() : nullptr;
        if (!FParse::Value(FCommandLine::Get(), TEXT("ResX="), width) || !FParse::Value(FCommandLine::Get(),
            TEXT("ResY="), height) || width <= 0 || height <= 0 || !window.IsValid())
        {
            return;
        }
        window->SetSizeLimits(FWindowSizeLimits().SetMaxWidth(THRSMOKE_PROFILE_MAX_WINDOW_PX)
            .SetMaxHeight(THRSMOKE_PROFILE_MAX_WINDOW_PX));
        GEngine->Exec(world, *FString::Printf(TEXT("r.SetRes %dx%dw"), width, height));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a lane thrust is a burn (Accelerate or Brake)
    bool ThrusterSmokeIsBurn(const ESOLLaneThrust thrust)
    {
        return thrust == ESOLLaneThrust::Accelerate || thrust == ESOLLaneThrust::Brake;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a lane segment is a U-turn
    bool ThrusterSmokeIsTurn(const ESOLLaneSegment segment)
    {
        return segment == ESOLLaneSegment::TurnAtA || segment == ESOLLaneSegment::TurnAtB;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a rail is a lane rail with a valid lane frame and profile in this rail frame
    bool ThrusterSmokeHasLane(const FSOLNpcRail& rail, const FSOLNpcRailFrame& frame)
    {
        return rail.Kind == static_cast<uint8>(SOLNpcScale::EPlacementKind::Lane)
            && frame.LaneFrame.IsValidIndex(rail.Group) && frame.LaneFrame[rail.Group].bValid
            && frame.LaneProfile.IsValidIndex(rail.Group);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a lane rail's thrust state at a rail time
    FSOLLaneThrustState ThrusterSmokeThrust(const FSOLNpcRail& rail, const FSOLNpcRailFrame& frame,
        const int32 npcIndex, const double railTimeS)
    {
        return SOLLaneTraffic::LaneThrustAt(frame.LaneProfile[rail.Group], frame.LaneFrame[rail.Group],
            SOLNpcRail::LaneShipFromRail(rail), static_cast<uint32>(npcIndex), railTimeS);
    }
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems and actors, sets up the overrides and the population, and starts the first phase
void FSOLThrusterSmoke::Start(ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    const ASOLGameMode* gameMode = world->GetAuthGameMode<ASOLGameMode>();
    mVisuals = gameMode != nullptr ? gameMode->GetNpcVisuals() : nullptr;
    mOrbitLines = gameMode != nullptr ? gameMode->GetOrbitLineVisuals() : nullptr;
    mNpcs = world->GetSubsystem<USOLNpcSubsystem>();
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    mAnchor = world->GetSubsystem<USOLAnchorSubsystem>();

    // The cost captures need a standalone -game process (in the editor ProfileGPU opens its visualizer)
    mIsProfile = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_THRUSTER_PROFILE) && !GIsEditor;
    mIsRibbons = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_THRUSTER_RIBBONS);
    mRunNiagaraPx = THRSMOKE_PRESET_PX;
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_RIBBON_NIAGARA_PX, mRunNiagaraPx);
    mRibbons = gameMode != nullptr ? gameMode->GetThrusterRibbons() : nullptr;
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster: starting (NPC visuals %s, profile %s, ribbons %s)"),
        mVisuals.IsValid() ? *mVisuals->GetName() : TEXT("none"), mIsProfile ? TEXT("on") : TEXT("off"),
        mIsRibbons ? (mRibbons.IsValid() ? TEXT("on") : TEXT("on, actor missing")) : TEXT("off"));

    // Overrides in memory only: lanes, tunnels and orbit lines detached from the player's settings and hidden, no
    // space dust, no NPC combat, the plumes on
    if (mVisuals.IsValid())
    {
        mVisuals->SetLaneVerificationOverride(false);
        mVisuals->SetTunnelVerificationOverride(false, false);
    }
    if (mOrbitLines.IsValid())
    {
        mOrbitLines->BeginVerificationOverride();
        mOrbitLines->SetLinesEnabled(false);
    }
    ThrusterSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, 0);
    if (!mIsProfile && !mIsRibbons)
    {
        ThrusterSmokeSetCvar(THRSMOKE_COMBAT_CVAR, 0);      // The profile and the ribbons keep the default (combat on)
    }
    ThrusterSmokeSetCvar(SOL::NPC_PLUME_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBONS_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBON_NIAGARA_PX_CVAR, mRunNiagaraPx);
    if (mNpcs.IsValid() && mNpcs->GetRequestedCount() == 0)
    {
        mNpcs->RequestNpcCount(THRSMOKE_SHIPS);
    }
    mPhase = ESOLThrusterPhase::WaitPopulation;
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script; returns true once it has finished
bool FSOLThrusterSmoke::Update(ASOLShipPawn& pawn, const float deltaSeconds)
{
    // The ribbon checks freeze the game (the pawn's delta is dilated), so they time by the engine's real delta
    const float realDeltaSeconds = mIsRibbons ? static_cast<float>(FApp::GetDeltaTime()) : deltaSeconds;
    if (mPhase == ESOLThrusterPhase::Done)
    {
        return true;
    }
    if (!mVisuals.IsValid() || !mNpcs.IsValid() || !mShips.IsValid() || !mRegistry.IsValid() || !mAnchor.IsValid()
        || (mIsRibbons && !mRibbons.IsValid()))
    {
        UE_LOG(LogSOL, Error, TEXT("SmokeThruster: NPC visuals or subsystems missing; aborting"));
        mPhase = ESOLThrusterPhase::Done;
        Finish(pawn);
        return true;
    }
    mPhaseTimeS += realDeltaSeconds;
    mTotalTimeS += realDeltaSeconds;
    ++mPhaseFrames;

    // The battle ride re-picks a target that died (hidden) or left the CPU set (logged), so the view stays inside it
    if ((mPhase == ESOLThrusterPhase::ProfileBattleSettle || mPhase == ESOLThrusterPhase::ProfileBattle)
        && mTarget != INDEX_NONE)
    {
        const int32 cpu = FindCpuShip(mTarget);
        if (cpu == INDEX_NONE || mNpcs->GetCpuShips()[cpu].bHidden != 0)
        {
            StartBattleRide();
        }
    }

    // The ride-along is pinned every frame once it started; the scans run every frame of their phase
    if (mTarget != INDEX_NONE)
    {
        PinRide();
    }
    else if (mPhase == ESOLThrusterPhase::SeedSweep)
    {
        PinSeedSweep();
    }
    if (mPhase == ESOLThrusterPhase::SpawnScan || mPhase == ESOLThrusterPhase::BurnScan
        || mPhase == ESOLThrusterPhase::CoastScan || mPhase == ESOLThrusterPhase::MidScan)
    {
        ScanFrame();
    }
    else if (mPhase == ESOLThrusterPhase::BurstsOff && mPhaseFrames > THRSMOKE_BURSTS_SETTLE_FRAMES)
    {
        ScanBurstsOff();
    }
    if (mPhase == ESOLThrusterPhase::TimeJump && mPhaseFrames == THRSMOKE_TIME_JUMP_AT_FRAME)
    {
        // P8f: a clock set (a time jump) a little ahead, once the shadows track again after the bursts-off phase; the
        // next Collect pass re-seeds every rotation smoother
        if (USOLSimClockSubsystem* clock = pawn.GetWorld()->GetSubsystem<USOLSimClockSubsystem>())
        {
            clock->SetJulianDate(FSOLSimClock::J2000JulianDate + (clock->GetClock().GetSecondsSinceJ2000()
                + THRSMOKE_TIME_JUMP_S) / SOL::SECONDS_PER_DAY);
        }
    }
    if (!mIsRibbons && !mIsProfile)
    {
        // The settles too: the ride moves the viewpoint, so ships are promoted or enter the plume gate (P8c seeds)
        ScanRotation(mPhase == ESOLThrusterPhase::SpawnScan || mPhase == ESOLThrusterPhase::TimeJump
            || mPhase == ESOLThrusterPhase::SeedSweep || mPhase == ESOLThrusterPhase::BurnSettle
            || mPhase == ESOLThrusterPhase::BurnScan || mPhase == ESOLThrusterPhase::CoastSettle
            || mPhase == ESOLThrusterPhase::CoastScan || mPhase == ESOLThrusterPhase::FlipSettle
            || mPhase == ESOLThrusterPhase::FlipScan || mPhase == ESOLThrusterPhase::MidSettle
            || mPhase == ESOLThrusterPhase::MidScan);
    }

    // The player's held inputs (thrust forward while yawing) every frame of its phase, the screenshot hold included
    if (mPhase == ESOLThrusterPhase::RibbonPlayer)
    {
        if (mPhaseFrames == 1)
        {
            // Manual flight (no assist fighting the yaw) and the free-look swing onto the ship's side
            if (mShips->GetFlightMode() != ESOLFlightMode::Manual)
            {
                pawn.HandleToggleAssist();
            }
            pawn.HandleFreeLook(true);
            pawn.HandleMouseDelta(FVector2d(THRSMOKE_RIBBON_SWING_YAW_PX, THRSMOKE_RIBBON_SWING_PITCH_PX));
        }
        pawn.HandleThrust(FVector3d(THRSMOKE_RIBBON_PLAYER_THRUST, 0.0, 0.0));
        FSOLShipState state = mShips->GetState();
        state.AngularVelocityRadPerS = FVector3d(0.0, 0.0, THRSMOKE_RIBBON_PLAYER_YAW_RADPS);
        mShips->SetState(state);
    }
    else if (mPhase == ESOLThrusterPhase::RibbonTurnSettle && mPhaseFrames == 1)
    {
        pawn.HandleThrust(FVector3d::ZeroVector);           // The rides pin the ship; the camera back behind it
        pawn.HandleFreeLook(false);
    }

    // A requested screenshot holds the phase until it is written
    if (mShotHoldS > 0.0)
    {
        mShotHoldS -= realDeltaSeconds;
        if (mShotHoldS > 0.0)
        {
            return false;
        }
    }

    // Phase end: the population once ready; the profiles once every window is done; the rest by time and frames
    if (mPhase == ESOLThrusterPhase::WaitPopulation)
    {
        const int32 wanted = FMath::Max(mNpcs->GetRequestedCount(), 1);
        const bool bReady = mNpcs->GetRails().Num() >= wanted && mNpcs->GetGroups().LaneCount > 0
            && mPhaseTimeS > THRSMOKE_SETTLE_S;
        if (!bReady && mPhaseTimeS < THRSMOKE_WAIT_TIMEOUT_S)
        {
            return false;
        }
    }
    else if (mPhase == ESOLThrusterPhase::ProfileSpawn || mPhase == ESOLThrusterPhase::ProfileBattle
        || mPhase == ESOLThrusterPhase::ProfileLane)
    {
        const TCHAR* view = mPhase == ESOLThrusterPhase::ProfileSpawn ? TEXT("spawn")
            : mPhase == ESOLThrusterPhase::ProfileBattle ? TEXT("battle") : TEXT("lane");
        if (!TickProfile(view, pawn.GetWorld(), realDeltaSeconds))
        {
            return false;
        }
    }
    else if (mPhase == ESOLThrusterPhase::RibbonPop)
    {
        if (!TickPop(pawn.GetWorld()))
        {
            return false;
        }
    }
    else if (mPhaseTimeS < GetPhaseDuration(mPhase) || mPhaseFrames < FMath::Max(GetPhaseFrames(mPhase),
        THRSMOKE_MIN_PHASE_FRAMES))
    {
        return false;
    }

    // A ribbon shot phase ends with its screenshot, once written
    if (IsRibbonShotPhase(mPhase) && !mIsShotTaken)
    {
        const bool bFar = mPhase == ESOLThrusterPhase::RibbonFarSettle;
        const TCHAR* name = mPhase == ESOLThrusterPhase::RibbonSpawn ? TEXT("ribbon_spawn")
            : mPhase == ESOLThrusterPhase::RibbonPlayer ? TEXT("ribbon_player")
            : mPhase == ESOLThrusterPhase::RibbonTurnSettle ? TEXT("ribbon_turn") : TEXT("ribbon_far");
        LogRibbons(name, THRSMOKE_RIBBON_FAR_LOG_M);
        if (mPhase == ESOLThrusterPhase::RibbonTurnSettle)
        {
            // P6c in the ribbon run (reported): the U-turn ship's burst commands and pushed jet floats
            const int32 cpu = FindCpuShip(mTarget);
            float pushed[SOL::ThrusterMaterialParams::CUSTOM_DATA_FLOATS] = {};
            const bool bPushed = cpu != INDEX_NONE && mVisuals->GetPushedThrusterFloats(cpu, MakeArrayView(pushed));
            const FSOLBurstInstance commands = cpu != INDEX_NONE ? mNpcs->GetCpuShips()[cpu].BurstCommands
                : FSOLBurstInstance();
            UE_LOG(LogSOL, Log, TEXT("SmokeThruster P6c (reported): U-turn ship %d commands reverse %.3f lateral %.3f "
                "vertical %.3f; pushed jets %s (%.0f, %.0f, %.0f)"), mTarget, commands.Reverse, commands.Lateral,
                commands.Vertical, bPushed ? TEXT("read") : TEXT("not read"),
                pushed[SOL::ThrusterMaterialParams::CUSTOM_JETS_X], pushed[SOL::ThrusterMaterialParams::CUSTOM_JETS_Y],
                pushed[SOL::ThrusterMaterialParams::CUSTOM_JETS_Z]);
        }
        TakeShot(name, !bFar);
        mIsShotTaken = true;
        mShotHoldS = THRSMOKE_RIBBON_SHOT_HOLD_S;
        return false;
    }

    ExitPhase(mPhase);
    mPhase = NextPhase(mPhase);
    mPhaseTimeS = 0.0;
    mPhaseFrames = 0;
    mIsShotTaken = false;
    if (mPhase == ESOLThrusterPhase::Done)
    {
        Finish(pawn);
        return true;
    }
    EnterPhase(mPhase);
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Returns the phase after this one (the profile flag skips the checks; no lane ends the script)
FSOLThrusterSmoke::ESOLThrusterPhase FSOLThrusterSmoke::NextPhase(const ESOLThrusterPhase phase) const
{
    if (phase == ESOLThrusterPhase::WaitPopulation)
    {
        if (mIsProfile)
        {
            return ESOLThrusterPhase::ProfileSpawn;
        }
        return mIsRibbons ? ESOLThrusterPhase::RibbonSpawn : ESOLThrusterPhase::SpawnScan;
    }
    if (phase == ESOLThrusterPhase::RibbonPlayer && mLane == INDEX_NONE)
    {
        return ESOLThrusterPhase::Done;
    }
    if (phase == ESOLThrusterPhase::BurstsOff && mLane == INDEX_NONE)
    {
        return ESOLThrusterPhase::Done;
    }
    if (phase == ESOLThrusterPhase::MidScan || phase == ESOLThrusterPhase::ProfileLane)
    {
        return ESOLThrusterPhase::Done;
    }
    if (phase == ESOLThrusterPhase::ProfileBattle && mLane == INDEX_NONE)
    {
        return ESOLThrusterPhase::Done;
    }
    return static_cast<ESOLThrusterPhase>(static_cast<uint8>(phase) + 1);
}

//////////////////////////////////////////////////////////////////////////
// Returns the minimum real duration of a phase in seconds
double FSOLThrusterSmoke::GetPhaseDuration(const ESOLThrusterPhase phase)
{
    switch (phase)
    {
    case ESOLThrusterPhase::BurnSettle:
    case ESOLThrusterPhase::CoastSettle:
    case ESOLThrusterPhase::FlipSettle:
    case ESOLThrusterPhase::MidRespawn:
    case ESOLThrusterPhase::MidSettle:
    case ESOLThrusterPhase::ProfileBattleSettle:
    case ESOLThrusterPhase::ProfileLaneSettle:
        return THRSMOKE_SETTLE_S;
    case ESOLThrusterPhase::SeedSweep:
        return THRSMOKE_SEED_CYCLES * (THRSMOKE_SEED_OUT_S + THRSMOKE_SEED_IN_S);
    case ESOLThrusterPhase::FlipScan:
        return THRSMOKE_FLIP_SCAN_S;
    case ESOLThrusterPhase::Shot:
        return THRSMOKE_SHOT_S;
    case ESOLThrusterPhase::RibbonSpawn:
        return THRSMOKE_RIBBON_SPAWN_S;
    case ESOLThrusterPhase::RibbonPlayer:
        return THRSMOKE_RIBBON_PLAYER_S;
    case ESOLThrusterPhase::RibbonTurnSettle:
    case ESOLThrusterPhase::RibbonFarSettle:
        return THRSMOKE_RIBBON_RIDE_S;
    default:
        return 0.0;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a phase ends with a ribbon screenshot
bool FSOLThrusterSmoke::IsRibbonShotPhase(const ESOLThrusterPhase phase)
{
    return phase == ESOLThrusterPhase::RibbonSpawn || phase == ESOLThrusterPhase::RibbonPlayer
        || phase == ESOLThrusterPhase::RibbonTurnSettle || phase == ESOLThrusterPhase::RibbonFarSettle;
}

//////////////////////////////////////////////////////////////////////////
// Returns the minimum frame count of a phase
int32 FSOLThrusterSmoke::GetPhaseFrames(const ESOLThrusterPhase phase)
{
    switch (phase)
    {
    case ESOLThrusterPhase::SpawnScan:
    case ESOLThrusterPhase::BurnScan:
    case ESOLThrusterPhase::CoastScan:
    case ESOLThrusterPhase::MidScan:
        return THRSMOKE_SCAN_FRAMES;
    case ESOLThrusterPhase::PlumesOff:
    case ESOLThrusterPhase::PlumesOn:
    case ESOLThrusterPhase::BurstsOff:
        return THRSMOKE_SWITCH_FRAMES;
    case ESOLThrusterPhase::TimeJump:
        return THRSMOKE_TIME_JUMP_FRAMES;
    default:
        return 0;
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs the actions of a phase's start
void FSOLThrusterSmoke::EnterPhase(const ESOLThrusterPhase phase)
{
    switch (phase)
    {
    case ESOLThrusterPhase::BurnSettle:
    {
        const int32 target = PickTarget(true, false, THRSMOKE_BURN_HOLD_S, THRSMOKE_BURN_FRACTION);
        if (target == INDEX_NONE)
        {
            Check(TEXT("burn-target"), false, TEXT("no Earth-Mars lane ship holds Accelerate or Brake"));
            break;
        }
        StartRide(target, THRSMOKE_BURN_VIEW_M);
        break;
    }
    case ESOLThrusterPhase::PlumesOff:
        ThrusterSmokeSetCvar(SOL::NPC_PLUME_CVAR, 0);
        break;
    case ESOLThrusterPhase::PlumesOn:
        ThrusterSmokeSetCvar(SOL::NPC_PLUME_CVAR, 1);
        break;
    case ESOLThrusterPhase::BurstsOff:
        mBurstsOnBefore = CountPushedPuffs();
        ThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 0);
        break;
    case ESOLThrusterPhase::Shot:
        TakeShot(TEXT("lane"));
        break;
    case ESOLThrusterPhase::CoastSettle:
    {
        // A hull-drawn distance inside the glow's plume-float gate (at the default radii the Full radius lies beyond
        // both, so every hull checked here is a Full ship)
        const int32 target = PickTarget(false, false, THRSMOKE_COAST_HOLD_S, THRSMOKE_COAST_FRACTION);
        if (target == INDEX_NONE)
        {
            Check(TEXT("coast-target"), false, TEXT("no Earth-Mars lane ship holds Coast or Flip"));
            break;
        }
        StartRide(target, GetHullRideDistanceM());
        break;
    }
    case ESOLThrusterPhase::SeedSweep:
    {
        // P8c: the jump out reaches beyond the flame reach, the glow gate and the hull radius of every ship near the
        // spawn view (out of the ecliptic), so each return samples their Full hulls with flame data for the first time
        const FSOLNpcStats& stats = mNpcs->GetStats();
        const double glowGateM = SOLThruster::PlumeMaxDistanceM(SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII
            * SOL::Thruster::NPC_NOZZLE_RADIUS_M, mVisuals->GetPlumeFocalRefPx(),
            SOL::Thruster::GLOW_FADE_LOW_PX * mVisuals->GetThrusterQualityScale());
        const double reachM = FMath::Max3(mNpcs->ViewPlumeGateM(), glowGateM, stats.InstancedRadiusM);
        const FSOLShipState state = mShips->GetState();
        mSeedOriginM = state.PositionM;
        mSeedVelocityMps = state.VelocityMps;
        mSeedRailS = mNpcs->GetRailFrame().RailTimeS;
        mSeedOutM = SOLRender::EclipticToUnreal(FVector3d(0.0, 0.0, THRSMOKE_SEED_OUT_REACH * reachM));
        mSeedReturns = 0;
        mIsSeedOut = false;
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: seed sweep, %d jumps of %.0f m out and back (flame reach %.0f m, glow "
            "gate %.0f m, hull radius %.0f m)"), THRSMOKE_SEED_CYCLES, THRSMOKE_SEED_OUT_REACH * reachM,
            mNpcs->ViewPlumeGateM(), glowGateM, stats.InstancedRadiusM);
        break;
    }
    case ESOLThrusterPhase::FlipSettle:
    {
        // P8g: a ship whose Flip window opens after the settle, ridden at the coast distance (a Full hull)
        const int32 target = PickFlipTarget(THRSMOKE_FLIP_LEAD_MIN_S, THRSMOKE_FLIP_LEAD_MAX_S);
        mTarget = INDEX_NONE;
        if (target == INDEX_NONE)
        {
            UE_LOG(LogSOL, Warning, TEXT("SmokeThruster: no Earth-Mars lane ship opens its Flip window within "
                "%.1f-%.1f s; P8g not sampled"), THRSMOKE_FLIP_LEAD_MIN_S, THRSMOKE_FLIP_LEAD_MAX_S);
            break;
        }
        StartRide(target, GetHullRideDistanceM());
        break;
    }
    case ESOLThrusterPhase::MidRespawn:
    {
        // Every hull-drawn ship Mid: the Full AI budget 0 in memory only (a Mid hull otherwise needs the Full radius,
        // 5 km at its smallest, inside the about 6 km glow gate); never written to a setting, never set back (the
        // option respawns the population; the script ends after the Mid scan)
        mTarget = INDEX_NONE;
        mNpcs->SetOptionValue(SOLNpcScale::EDemoOption::FullAiBudget, 0.0);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: Full AI budget %d in memory (respawn)"),
            mNpcs->GetOptions().FullAiBudget);
        break;
    }
    case ESOLThrusterPhase::MidSettle:
    {
        const FSOLNpcStats& stats = mNpcs->GetStats();
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: Mid view, Full radius %.0f m, %d Full and %d Mid ships"),
            stats.FullRadiusM, stats.Full, stats.Mid);
        const int32 target = PickTarget(true, false, THRSMOKE_BURN_HOLD_S, THRSMOKE_BURN_FRACTION);
        if (target == INDEX_NONE)
        {
            Check(TEXT("mid-target"), false, TEXT("no Earth-Mars lane ship holds Accelerate or Brake"));
            break;
        }
        StartRide(target, THRSMOKE_BURN_VIEW_M);
        break;
    }
    case ESOLThrusterPhase::ProfileSpawn:
    case ESOLThrusterPhase::ProfileBattle:
    case ESOLThrusterPhase::ProfileLane:
        mProfileWindow = 0;
        mProfileFrame = 0;
        break;
    case ESOLThrusterPhase::RibbonPop:
    {
        const IConsoleVariable* aa = IConsoleManager::Get().FindConsoleVariable(THRSMOKE_AA_CVAR);
        mAntiAliasingDefault = aa != nullptr ? aa->GetInt() : INDEX_NONE;
        mPopShot = 0;
        mPopFrame = 0;
        ThrusterSmokeSetCvar(THRSMOKE_COMBAT_CVAR, 0);      // No bolts moving between the frozen shots
        SetFrozen(mVisuals->GetWorld(), true);
        break;
    }
    case ESOLThrusterPhase::RibbonTurnSettle:
    {
        const int32 target = PickTurnTarget(THRSMOKE_RIBBON_TURN_HOLD_S);
        if (target != INDEX_NONE)
        {
            StartRide(target, THRSMOKE_RIBBON_TURN_VIEW_M);
        }
        else
        {
            UE_LOG(LogSOL, Warning, TEXT("SmokeThruster RIBBON: no Earth-Mars lane ship in a U-turn; not ridden"));
        }
        break;
    }
    case ESOLThrusterPhase::RibbonFarSettle:
    {
        const int32 target = PickTarget(true, false, THRSMOKE_BURN_HOLD_S, THRSMOKE_BURN_FRACTION);
        if (target != INDEX_NONE)
        {
            StartRide(target, THRSMOKE_RIBBON_FAR_VIEW_M);
        }
        else
        {
            Check(TEXT("far-target"), false, TEXT("no Earth-Mars lane ship holds Accelerate or Brake"));
        }
        break;
    }
    case ESOLThrusterPhase::ProfileBattleSettle:
        StartBattleRide();
        break;
    case ESOLThrusterPhase::ProfileLaneSettle:
    {
        const int32 target = PickTarget(true, true, THRSMOKE_PROFILE_HOLD_S, THRSMOKE_BURN_FRACTION);
        if (target != INDEX_NONE)
        {
            StartRide(target, THRSMOKE_PROFILE_VIEW_M);
        }
        else
        {
            UE_LOG(LogSOL, Warning, TEXT("SmokeThruster PROFILE: no braking lane ship found; lane view not ridden"));
        }
        break;
    }
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs a phase's end checks
void FSOLThrusterSmoke::ExitPhase(const ESOLThrusterPhase phase)
{
    switch (phase)
    {
    case ESOLThrusterPhase::WaitPopulation:
        if (!BuildLane())
        {
            Check(TEXT("population"), false, FString::Printf(TEXT("%d rails after %.0f s, Earth-Mars lane not found"),
                mNpcs->GetRails().Num(), mPhaseTimeS));
        }
        if (mIsProfile)
        {
            UWorld* world = mVisuals->GetWorld();
            ThrusterSmokeRunCommand(TEXT("r.VSync 0"), world);
            ThrusterSmokeApplyCommandLineView(world);
            for (const TCHAR* command : THRSMOKE_GPU_SETUP_CMDS)
            {
                ThrusterSmokeRunCommand(command, world);
            }
        }
        break;
    case ESOLThrusterPhase::PlumesOff:
    {
        // P4, first half: what the burning ship's component holds with the plain meshes
        FSOLPlumeInstance plume;
        const int32 cpu = FindCpuShip(mTarget);
        mOffReadable = cpu != INDEX_NONE && mVisuals->GetPushedPlume(cpu, plume);
        mOffBrightness = mOffReadable ? plume.Brightness : 0.0f;
        break;
    }
    case ESOLThrusterPhase::RibbonPop:
    {
        SetFrozen(mVisuals->GetWorld(), false);
        ThrusterSmokeSetCvar(THRSMOKE_COMBAT_CVAR, 1);
        ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBONS_CVAR, 1);
        ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBON_NIAGARA_PX_CVAR, mRunNiagaraPx);
        if (mAntiAliasingDefault != INDEX_NONE)
        {
            ThrusterSmokeSetCvar(THRSMOKE_AA_CVAR, mAntiAliasingDefault);
        }
        Check(TEXT("pop-not-vacuous"), !mIsPopVacuous, FString::Printf(TEXT("%d NPC trails drawn by Niagara, %d by the "
            "pool and %d live in the first shot"), mPopNiagaraNpc, mPopPool, mPopLive));
        Check(TEXT("pop-frozen"), mIsPopStable,
            TEXT("the ridden ship drawn and the camera fixed relative to it in every shot"));
        Check(TEXT("pop-switched"), mIsPopSwitched, TEXT("in every pool shot no NPC trail in Niagara and the pool "
            "holding the first shot's Niagara and pool trails"));
        break;
    }
    case ESOLThrusterPhase::PlumesOn:
    {
        FSOLPlumeInstance plume;
        const int32 cpu = FindCpuShip(mTarget);
        mBurnTarget = mTarget;
        mHasBurnTarget = cpu != INDEX_NONE && mVisuals->GetPushedPlume(cpu, plume);
        mOnBrightness = mHasBurnTarget ? plume.Brightness : 0.0f;

        // Float 2 is the ship's flicker phase since issue #55 (it held the plume length before)
        float pushed[SOL::ThrusterMaterialParams::CUSTOM_DATA_FLOATS];
        mOnPhaseError = mHasBurnTarget && mVisuals->GetPushedThrusterFloats(cpu, MakeArrayView(pushed))
            ? FMath::Abs(pushed[SOL::ThrusterMaterialParams::CUSTOM_BURST_PHASE]
                - SOLThruster::BurstPhase(mNpcs->GetCpuShips()[cpu].NpcIndex)) : 1.0f;
        break;
    }
    case ESOLThrusterPhase::SeedSweep:
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: seed sweep done, %d returns, %d first samples on a hull so far"),
            mSeedReturns, mRot.Seeds);
        break;
    case ESOLThrusterPhase::FlipScan:
        mTarget = INDEX_NONE;
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: flip ride done, %d Full hull lane ship-frames in the Flip window so "
            "far"), mRot.FlipSeen);
        break;
    case ESOLThrusterPhase::MidRespawn:
        // The respawned population's rails (the lane's indices are found again)
        if (!BuildLane())
        {
            Check(TEXT("mid-population"), false, FString::Printf(TEXT("%d rails after the respawn, Earth-Mars lane not "
                "found"), mNpcs->GetRails().Num()));
        }
        break;
    case ESOLThrusterPhase::BurstsOff:
        ThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 1);
        Check(TEXT("P6d-bursts-off"), mBurstsOnBefore > 0 && mBurstsOffHulls > 0 && mBurstsOffNonZero == 0,
            FString::Printf(TEXT("sol.%s 0: "
            "%d hull ship-frames scanned, %d with a burst command or a pushed jet float not 0 (%d hulls held a puff "
            "when it was switched off)"), TEXT("ThrusterBursts"), mBurstsOffHulls, mBurstsOffNonZero,
            mBurstsOnBefore));
        break;
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Logs the verdicts and the SUMMARY line, restores the cvars and takes the closing screenshot (which quits)
void FSOLThrusterSmoke::Finish(ASOLShipPawn& pawn)
{
    if (!mIsProfile && mScan.Frames > 0)
    {
        const FScan& s = mScan;
        const int32 burnSeen = s.BurnSeen[0] + s.BurnSeen[1];
        const int32 burnLit = s.BurnLit[0] + s.BurnLit[1];
        Check(TEXT("P1-burn-lit"), burnSeen > 0 && burnLit == burnSeen && s.BurnClose[0] + s.BurnClose[1] > 0
            && s.BurnClose[1] == s.BurnSeen[1], FString::Printf(TEXT("%d burning ship-frames (%d ships) checked over "
            "%d frames: Full %d (%d lit, %d within %.2f, worst b error %.4f), Mid %d (%d lit, %d within %.2f, worst b "
            "error %.4f); skipped %d in U-turns, %d at a state change, %d under %.0f px, %d unreadable"), burnSeen,
            s.BurnShips.Num(), s.Frames, s.BurnSeen[0], s.BurnLit[0], s.BurnClose[0], THRSMOKE_FULL_TOLERANCE,
            s.BurnWorstErr[0], s.BurnSeen[1], s.BurnLit[1], s.BurnClose[1], THRSMOKE_MID_TOLERANCE, s.BurnWorstErr[1],
            s.Turns, s.Transitions, s.Small, THRSMOKE_MIN_PX, s.Unreadable));
        const int32 coastSeen = s.CoastSeen[0] + s.CoastSeen[1];
        const int32 coastDark = coastSeen - s.CoastLit[0] - s.CoastLit[1];
        // No Mid half: a Mid hull inside the glow gate needs the Full radius inside the hull radius and the gate (about
        // 6-8 km), and the default 50 km is far beyond both (SDD 54 54f2 note); a Mid ship counted here still fails
        Check(TEXT("P2-coast-dark"), coastDark > 0 && s.CoastLit[1] == 0, FString::Printf(TEXT("%d coasting / "
            "flipping ship-frames (%d ships), %d dark: Full %d (%d with b > 0, max b %.4f; a Full ship adds its AI's "
            "acceleration), Mid %d (%d with b > 0)"), coastSeen, s.CoastShips.Num(), coastDark, s.CoastSeen[0],
            s.CoastLit[0], s.CoastMaxB[0], s.CoastSeen[1], s.CoastLit[1]));
        // Only the thrust half can fail: a dot's pushed plume floats are never written (only the hull-drawn pass
        // writes them), so that count is reported, not checked
        Check(TEXT("P3-dot-thrust-gated"), s.Dots > 0 && s.DotThrustNoData == 0, FString::Printf(TEXT("%d dot-drawn "
            "ship-frames, %d with a plume thrust but no flame data, %d burning with flame data (flames fed); %d with "
            "pushed plume floats (none by construction, reported); %d hull-drawn ship-frames"), s.Dots,
            s.DotThrustNoData, s.DotBurning, s.DotGlows, s.Hulls));
        Check(TEXT("P5-pushed-floats"), s.FloatChecked[1] > 0 && s.FloatLit[1] > 0 && s.FloatMismatch[0] == 0
            && s.FloatMismatch[1] == 0, FString::Printf(TEXT("hull ship-frames against ThrusterCustomData of their "
            "own thrust, bursts and phase at k %.2f: pool %d (%d lit, %d mismatched), instanced %d (%d lit, %d "
            "mismatched), %d of the mismatches in a jet float or the phase; worst b error %.6f; %d near the glow cut "
            "and %d near the puff cut skipped"), mVisuals->GetThrusterQualityScale(), s.FloatChecked[0], s.FloatLit[0],
            s.FloatMismatch[0], s.FloatChecked[1], s.FloatLit[1], s.FloatMismatch[1], s.FloatPackedMismatch,
            s.FloatWorstB, s.FloatEdge, s.BurstEdge));
        Check(TEXT("P4-mesh-switch"), mHasBurnTarget && mOnBrightness > 0.0f && mOnPhaseError == 0.0f,
            FString::Printf(TEXT("burning ship %d: sol.NpcPlumes 0 floats %s (b %.4f); back on after %d frames b %.4f, "
            "phase error %.6f"), mBurnTarget, mOffReadable ? TEXT("readable") : TEXT("not readable"), mOffBrightness,
            THRSMOKE_SWITCH_FRAMES, mOnBrightness, mOnPhaseError));

        // P6 (issue #55 gas bursts): uploads of burst-only ships, a phase per ship, none on dots (P6a); none on a
        // braking or accelerating lane ship inside the burst gate (P6b, the hull faces its thrust; a Full ship's AI
        // acceleration is reported); the U-turn ships' side puffs inside the burst gate (P6c, reported, never
        // asserted: a Full ship that really thrusts sideways during a turn shows them, user 2026-11-29); every hull
        // past the burst gate without commands (P6f)
        Check(TEXT("P6a-burst-upload"), s.BurstOnly[1] > 0 && s.DotBursts == 0 && s.MidNonLanePuff == 0
            && s.FloatPackedMismatch == 0 && s.PuffShips.Num() > 1 && s.PuffPhaseKeys.Num() == s.PuffShips.Num(),
            FString::Printf(TEXT("%d hull ship-frames with a puff, burst-only (b 0) and uploaded: pool %d, instanced "
            "%d; %d distinct puff ships with %d distinct phases; %d dot ship-frames with burst commands; %d hull Mid "
            "ship-frames off a lane, %d with burst commands"), s.BurstLit, s.BurstOnly[0], s.BurstOnly[1],
            s.PuffShips.Num(), s.PuffPhaseKeys.Num(), s.DotBursts, s.MidNonLaneSeen, s.MidNonLanePuff));
        CheckThrusterMaterials();
        Check(TEXT("P6b-no-burn-puff"), s.BurnPuffSeen[1] >= THRSMOKE_MIN_SHIP_FRAMES && s.BurnPuff[1] == 0,
            FString::Printf(TEXT("Accelerate / Brake lane ship-frames inside the burst gate with a puff: Full %d of %d "
            "(their AI's acceleration, reported), Mid %d of %d (at least %d)"), s.BurnPuff[0], s.BurnPuffSeen[0],
            s.BurnPuff[1], s.BurnPuffSeen[1], THRSMOKE_MIN_SHIP_FRAMES));
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster P6c (reported, not asserted; a Mid lane U-turn shows rotation puffs "
            "only, a Full ship thrusting sideways in the turn side puffs, user 2026-11-28 / 29): %d U-turn hull "
            "ship-frames inside the plume and burst gates, %d with a side (lateral or vertical) puff"), s.TurnSeen,
            s.TurnSidePuff);
        Check(TEXT("P6f-burst-gate"), s.GatePast > 0 && s.GatePastCommanded == 0 && s.GateInsideCommanded > 0,
            FString::Printf(TEXT("hull ship-frames past the burst gate %d, %d with a burst command; inside it %d, %d "
            "with a burst command (at least one past-gate sample and one in-gate commanded sample)"), s.GatePast,
            s.GatePastCommanded, s.GateInside, s.GateInsideCommanded));

        // P8 (part 55g rotation puffs, SDD 55 4.4): against the hull-turn oracle over the scanned Collect passes; each
        // check fails on too few samples (the counts are printed), so none passes vacuously
        const FRotScan& r = mRot;
        Check(TEXT("P8a-mid-no-rotation"), r.MidHulls >= THRSMOKE_MIN_SHIP_FRAMES && r.MidRotation == 0,
            FString::Printf(TEXT("%d Mid hull ship-frames (at least %d), %d with a rotation command"), r.MidHulls,
            THRSMOKE_MIN_SHIP_FRAMES, r.MidRotation));
        Check(TEXT("P8b-rotation-oracle"), r.ComparedPuffs > 0 && r.Mismatch == 0, FString::Printf(TEXT("%d passes, "
            "%d Full hull ship-frames (%d past the burst gate), %d compared (%d with a rotation puff), %d off by more "
            "than %.2f (worst %.6f)"), r.Frames, r.FullHulls, r.GatedHulls, r.Compared, r.ComparedPuffs, r.Mismatch,
            THRSMOKE_ROT_TOLERANCE, r.WorstError));
        Check(TEXT("P8c-seed-no-puff"), r.Seeds >= THRSMOKE_MIN_SEEDS && r.SeedPuffs == 0, FString::Printf(TEXT("%d "
            "first samples on a hull inside the burst gate (at least %d), %d with a rotation command"), r.Seeds,
            THRSMOKE_MIN_SEEDS, r.SeedPuffs));
        Check(TEXT("P8d-paired-couples"), r.Pairs[0] + r.Pairs[1] + r.Pairs[2] >= THRSMOKE_MIN_PAIRS,
            FString::Printf(TEXT("opposite-sign pairs roll %d pitch %d yaw %d (at least %d in all); puff ship-frames "
            "roll %d pitch %d yaw %d"), r.Pairs[0], r.Pairs[1], r.Pairs[2], THRSMOKE_MIN_PAIRS, r.PuffFrames[0],
            r.PuffFrames[1], r.PuffFrames[2]));
        Check(TEXT("P8e-steady-turn-quiet"), r.Steady[0] + r.Steady[1] + r.Steady[2] > 0
            && r.SteadyPuffs[0] + r.SteadyPuffs[1] + r.SteadyPuffs[2] == 0, FString::Printf(TEXT("steady in-gate "
            "ship-frames roll %d pitch %d yaw %d, with a puff on that axis %d / %d / %d"), r.Steady[0], r.Steady[1],
            r.Steady[2], r.SteadyPuffs[0], r.SteadyPuffs[1], r.SteadyPuffs[2]));
        Check(TEXT("P8f-time-jump-no-puff"), r.JumpFrames > 0 && r.JumpHulls > 0 && r.JumpPuffs == 0,
            FString::Printf(TEXT("%d re-seeding passes, %d in-gate Full hull ship-frames, %d with a rotation command"),
            r.JumpFrames, r.JumpHulls, r.JumpPuffs));
        // P8g (plan 55g step 3), reported, not asserted: the flip ride holds a Full hull lane ship in its Flip window,
        // but a window opening within the scan is rare (a 60 s window per leg of days), so the ride usually sees the
        // window's middle, where the smoothstep hull turn is steady; its start /
        // stop couples are covered by P8b (the drawn-basis oracle) and P8d on the other turns
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster P8g (reported): %d Full hull lane ship-frames in the Flip window (%d "
            "ships), %d with a rotation command"), r.FlipSeen, r.FlipShips.Num(), r.FlipPuffs);
    }
    CheckHandOver();
    ThrusterSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, 1);
    ThrusterSmokeSetCvar(THRSMOKE_COMBAT_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::NPC_PLUME_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBONS_CVAR, 1);
    ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBON_NIAGARA_PX_CVAR, THRSMOKE_PRESET_PX);
    if (mIsRibbons && mRibbons.IsValid())
    {
        SetFrozen(pawn.GetWorld(), false);
    }
    if (mIsProfile)
    {
        ThrusterSmokeRunCommand(TEXT("r.ProfileGPU.ShowUI 1"), pawn.GetWorld());
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster SUMMARY: complete after %.1f s, %d/%d checks run passed%s"), mTotalTimeS,
        mChecksPassed, mChecksRun, mChecksPassed == mChecksRun && (mChecksRun > 0 || mIsProfile) ? TEXT("")
        : TEXT(" (FAILURES)"));
    if (ASOLGameMode* gameMode = pawn.GetWorld()->GetAuthGameMode<ASOLGameMode>())
    {
        gameMode->TakeSmokeScreenshot();
    }
}

//////////////////////////////////////////////////////////////////////////
// Finds the Earth-Mars lane and its rail indices
bool FSOLThrusterSmoke::BuildLane()
{
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    const FSOLNpcGroupTable& groups = mNpcs->GetGroups();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    const int32 earth = registry.FindByName(FName(SOL::BodyNames::EARTH));
    const int32 mars = registry.FindByName(FName(SOL::BodyNames::MARS));
    mLane = INDEX_NONE;
    for (int32 lane = 0; lane < groups.LaneCount; ++lane)
    {
        if (groups.LaneBodyA.IsValidIndex(lane) && groups.LaneBodyB.IsValidIndex(lane)
            && groups.LaneBodyA[lane] == earth && groups.LaneBodyB[lane] == mars)
        {
            mLane = lane;
        }
    }
    mLaneShips.Reset();
    const uint8 laneKind = static_cast<uint8>(SOLNpcScale::EPlacementKind::Lane);
    for (int32 index = 0; index < rails.Num(); ++index)
    {
        if (rails[index].Kind == laneKind && rails[index].Group == mLane)
        {
            mLaneShips.Add(index);
        }
    }
    const FSOLNpcStats& stats = mNpcs->GetStats();
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster: %d rails, Earth-Mars lane %d with %d ships; Full %.0f m, Mid %.0f m, mesh "
        "%.0f m, hull %.0f m radii"), rails.Num(), mLane, mLaneShips.Num(), stats.FullRadiusM, stats.MidRadiusM,
        stats.MeshRadiusM, stats.InstancedRadiusM);
    if (mLane == INDEX_NONE || mLaneShips.IsEmpty() || !mNpcs->GetRailFrame().LaneFrame.IsValidIndex(mLane)
        || !mNpcs->GetRailFrame().LaneFrame[mLane].bValid)
    {
        mLane = INDEX_NONE;
        return false;
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Picks an Earth-Mars lane ship holding a wanted thrust state now and holdS later, off the U-turns: of the burns the
// hardest, else (and on ties) the one nearest to a fraction of the lane from Earth
int32 FSOLThrusterSmoke::PickTarget(const bool bBurn, const bool bBrakeOnly, const double holdS,
    const double laneFraction) const
{
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    if (mLane == INDEX_NONE || !frame.LaneFrame.IsValidIndex(mLane))
    {
        return INDEX_NONE;
    }
    const FSOLLaneFrame& laneFrame = frame.LaneFrame[mLane];
    const double lengthM = (laneFrame.BM - laneFrame.AM).Size();
    const double timeS = frame.RailTimeS;

    // Returns whether a thrust state is one of the wanted ones
    const auto wanted = [bBurn, bBrakeOnly](const FSOLLaneThrustState& state)
    {
        if (ThrusterSmokeIsTurn(state.Segment))
        {
            return false;
        }
        if (bBurn)
        {
            return bBrakeOnly ? state.Thrust == ESOLLaneThrust::Brake : ThrusterSmokeIsBurn(state.Thrust);
        }
        return state.Thrust == ESOLLaneThrust::Coast || state.Thrust == ESOLLaneThrust::Flip;
    };
    int32 best = INDEX_NONE;
    double bestOffset = TNumericLimits<double>::Max();
    double bestAccelMps2 = 0.0;
    for (const int32 index : mLaneShips)
    {
        const FSOLNpcRail& rail = rails[index];
        const FSOLLaneThrustState now = ThrusterSmokeThrust(rail, frame, index, timeS);
        const FSOLLaneThrustState later = ThrusterSmokeThrust(rail, frame, index, timeS + holdS);
        if (!wanted(now) || !wanted(later) || now.Thrust != later.Thrust || now.Segment != later.Segment)
        {
            continue;
        }
        // A burn: the hardest one (the clearest plume), ties by the fraction; else the nearest to the fraction
        const double fraction = lengthM > 0.0 ? ((SOLNpcRail::EvaluateM(rail, frame) - laneFrame.AM) | laneFrame.Axis)
            / lengthM : 0.0;
        const double offset = FMath::Abs(fraction - laneFraction);
        const double accelMps2 = bBurn ? now.AccelMps2 : 0.0;
        if (accelMps2 > bestAccelMps2 || (accelMps2 == bestAccelMps2 && offset < bestOffset))
        {
            bestAccelMps2 = accelMps2;
            bestOffset = offset;
            best = index;
        }
    }
    if (best != INDEX_NONE)
    {
        const FSOLLaneThrustState state = ThrusterSmokeThrust(rails[best], frame, best, timeS);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: target ship %d, thrust %d at %.3f G, %.4f of the lane from its "
            "fraction %.2f"), best, static_cast<int32>(state.Thrust), state.AccelMps2 / SOL::STANDARD_GRAVITY_MPS2,
            bestOffset, laneFraction);
    }
    return best;
}

//////////////////////////////////////////////////////////////////////////
// Starts riding along with a lane ship at a distance on the lane's up side
void FSOLThrusterSmoke::StartRide(const int32 npcIndex, const double distanceM)
{
    mTarget = npcIndex;
    mRideDistanceM = distanceM;
    mRideOffsetDir = mNpcs->GetRailFrame().LaneFrame[mLane].Up.GetSafeNormal();
    mRideUpDir = mNpcs->GetRailFrame().LaneFrame[mLane].Right.GetSafeNormal();
    mHasTargetPrev = false;
    PinRide();
}

//////////////////////////////////////////////////////////////////////////
// Starts (or re-starts) the battle ride: the live hull-drawn Full ship with flame data that has the most live
// hull-drawn ships within the burst gate around it (never judged by its burst commands, so the bursts-off runs ride
// the same kind of view), ridden at THRSMOKE_BATTLE_RIDE_M above it on the ecliptic up
void FSOLThrusterSmoke::StartBattleRide()
{
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    const double gateM = mNpcs->GetBurstFrame().BurstGateM;
    const double gate2 = gateM * gateM;
    TArray<int32> hulls;                                    // Verification only, once per pick
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        if (ships[index].bHidden == 0
            && ships[index].RenderTier != static_cast<uint8>(SOLNpcScale::ERenderTier::Point))
        {
            hulls.Add(index);
        }
    }
    int32 best = INDEX_NONE;
    int32 bestNear = -1;
    for (const int32 candidate : hulls)
    {
        const FSOLNpcCpuShip& ship = ships[candidate];
        if (ship.AiTier != static_cast<uint8>(SOLNpcScale::EAiTier::Full) || ship.bFlameData == 0
            || ship.NpcIndex == mTarget)
        {
            continue;
        }
        int32 nearCount = 0;
        for (const int32 other : hulls)
        {
            nearCount += FVector3d::DistSquared(ship.PositionM, ships[other].PositionM) < gate2 ? 1 : 0;
        }
        if (nearCount > bestNear)
        {
            bestNear = nearCount;
            best = candidate;
        }
    }
    const int32 lost = mTarget;
    if (best == INDEX_NONE)
    {
        UE_LOG(LogSOL, Warning, TEXT("SmokeThruster PROFILE: no hull-drawn Full battle ship found (target %d)"), lost);
        mTarget = INDEX_NONE;
        return;
    }
    mTarget = ships[best].NpcIndex;
    mRideDistanceM = THRSMOKE_BATTLE_RIDE_M;
    mRideOffsetDir = FVector3d::ZAxisVector;                // Ecliptic up; the screen's up along ecliptic X
    mRideUpDir = FVector3d::XAxisVector;
    mHasTargetPrev = false;
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster PROFILE battle: target %d (was %d), %d hulls within the %.0f m burst gate "
        "of it, %d hulls drawn"), mTarget, lost, bestNear, gateM, hulls.Num());
    PinRide();
}

//////////////////////////////////////////////////////////////////////////
// Pins the ship at the ride's offset from the target, at the target's velocity (the last frame's step; the rail
// velocity plus the reference velocity at the start), facing it with the target above the player hull
void FSOLThrusterSmoke::PinRide()
{
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    if (!rails.IsValidIndex(mTarget))
    {
        return;
    }
    const int32 cpu = FindCpuShip(mTarget);
    const FVector3d targetM = cpu != INDEX_NONE ? mNpcs->GetCpuShips()[cpu].PositionM
        : SOLNpcRail::EvaluateM(rails[mTarget], frame);
    FVector3d velocityUnrealMps = mShips->GetReferenceVelocityMps()
        + SOLRender::EclipticToUnreal(SOLNpcRail::VelocityMps(rails[mTarget], frame));
    if (mHasTargetPrev && frame.RailTimeS > mTargetPrevRailS)
    {
        velocityUnrealMps = SOLRender::EclipticToUnreal((targetM - mTargetPrevM) / (frame.RailTimeS
            - mTargetPrevRailS));
    }
    if (!mHasTargetPrev || frame.RailTimeS > mTargetPrevRailS)
    {
        mTargetPrevM = targetM;
        mTargetPrevRailS = frame.RailTimeS;
        mHasTargetPrev = true;
    }

    // Facing the target, the aim dropped below it so it shows above the player hull
    const FVector3d shipM = targetM + mRideOffsetDir * mRideDistanceM;
    // (the screen's up is the lane's right, so a leg ship's plume, along the lane axis, lies across the view)
    const FVector3d toTarget = SOLRender::EclipticToUnreal(targetM - shipM);
    const FVector3d cameraUp = SOLRender::EclipticToUnreal(mRideUpDir);
    const FVector3d aim = toTarget - cameraUp * (THRSMOKE_AIM_DROP * mRideDistanceM);
    FSOLShipState state = mShips->GetState();
    state.PositionM = SOLRender::EclipticToUnreal(shipM);
    state.VelocityMps = velocityUnrealMps;
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    state.Orientation = UE::Math::TRotationMatrix<double>::MakeFromXZ(aim, cameraUp).ToQuat();
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Returns the CPU ship index of an NPC this frame, or INDEX_NONE
int32 FSOLThrusterSmoke::FindCpuShip(const int32 npcIndex) const
{
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        if (ships[index].NpcIndex == npcIndex)
        {
            return index;
        }
    }
    return INDEX_NONE;
}

//////////////////////////////////////////////////////////////////////////
// Scans every CPU ship this frame: dot-drawn ships carry no glow floats, and plume thrust only with flame data (P3);
// hull-drawn lane ships inside the plume gate, off the U-turns and away from a state change, against their rail thrust
// (P1 burning, P2 coasting or flipping)
void FSOLThrusterSmoke::ScanFrame()
{
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    const FVector3d viewpointM = mAnchor->GetViewpointM();
    const double focalPx = mVisuals->GetPlumeFocalRefPx();
    const double qualityScale = mVisuals->GetThrusterQualityScale();     // The glow gate is quality-scaled (SDD 55 Q6)
    const double gateM = SOLThruster::PlumeMaxDistanceM(SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII
        * SOL::Thruster::NPC_NOZZLE_RADIUS_M, focalPx, SOL::Thruster::GLOW_FADE_LOW_PX * qualityScale);
    const double timeS = frame.RailTimeS;
    const USOLNpcSubsystem::FBurstFrame& burst = mNpcs->GetBurstFrame();
    FScan& s = mScan;
    ++s.Frames;
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        const FSOLNpcCpuShip& ship = ships[index];
        if (ship.bHidden != 0)
        {
            continue;
        }
        FSOLPlumeInstance plume;
        if (ship.RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Point))
        {
            ++s.Dots;
            s.DotGlows += mVisuals->GetPushedPlume(index, plume) ? 1 : 0;
            s.DotThrustNoData += ship.bFlameData == 0 && !ship.ThrustLocalG.IsZero() ? 1 : 0;
            s.DotBurning += ship.bFlameData != 0 && ship.ThrustLocalG.X > 0.0f ? 1 : 0;
            s.DotBursts += ThrusterSmokeHasBurst(ship.BurstCommands) ? 1 : 0;
            continue;
        }
        ++s.Hulls;

        // P6f: Collect's own burst gate predicate on its own viewpoint; past the gate all six commands are 0
        const bool bInBurstGate = SOLThruster::NpcHasBurstCommands(true, FVector3d::DistSquared(ship.PositionM,
            burst.ViewpointM), burst.BurstGateM);
        const bool bCommanded = ThrusterSmokeHasBurst(ship.BurstCommands);
        s.GatePast += bInBurstGate ? 0 : 1;
        s.GatePastCommanded += !bInBurstGate && bCommanded ? 1 : 0;
        s.GateInside += bInBurstGate ? 1 : 0;
        s.GateInsideCommanded += bInBurstGate && bCommanded ? 1 : 0;

        // P5 and P6a, every hull-drawn ship (battles included): the six pushed floats are ThrusterCustomData of the
        // quality-scaled PlumeInstance of its own plume thrust, BurstFloats of its own burst commands and its own
        // phase, away from the scaled glow and puff cuts (the renderer judges them at the placed distance); an idle
        // ship's phase is not compared (an instance outside the upload range holds zeros)
        namespace P = SOL::ThrusterMaterialParams;
        const double shipDistanceM = (ship.PositionM - viewpointM).Size();
        const double edgePx = SOLThruster::PixelLength(SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII
            * SOL::Thruster::NPC_NOZZLE_RADIUS_M, shipDistanceM, focalPx);
        const double glowLowPx = SOL::Thruster::GLOW_FADE_LOW_PX * qualityScale;
        const double puffPx = SOLThruster::PixelLength(SOLThruster::BurstLengthM(SOL::Thruster::NPC_HULL_LENGTH_M,
            SOLThruster::MaxJetIntensity(ship.BurstCommands, static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE))),
            shipDistanceM, focalPx);
        const double puffLowPx = SOL::Thruster::CONE_FADE_LOW_PX * qualityScale;
        float pushed[P::CUSTOM_DATA_FLOATS];
        if (FMath::Abs(edgePx - glowLowPx) < THRSMOKE_EDGE_BAND * glowLowPx)
        {
            ++s.FloatEdge;
        }
        else if (puffPx > 0.0 && FMath::Abs(puffPx - puffLowPx) < THRSMOKE_EDGE_BAND * puffLowPx)
        {
            ++s.BurstEdge;
        }
        else if (mVisuals->GetPushedThrusterFloats(index, MakeArrayView(pushed, P::CUSTOM_DATA_FLOATS)))
        {
            const FSOLPlumeInstance expected = SOLThruster::PlumeInstance(ship.ThrustLocalG.X, false,
                SOL::Thruster::NPC_HULL_LENGTH_M, SOL::Thruster::NPC_NOZZLE_RADIUS_M, shipDistanceM, focalPx,
                qualityScale);
            const FSOLBurstInstance bursts = SOLThruster::BurstFloats(ship.BurstCommands,
                SOL::Thruster::NPC_HULL_LENGTH_M, shipDistanceM, focalPx, qualityScale,
                static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE));
            float wanted[P::CUSTOM_DATA_FLOATS];
            SOLThruster::ThrusterCustomData(expected, bursts, SOLThruster::BurstPhase(ship.NpcIndex),
                MakeArrayView(wanted, P::CUSTOM_DATA_FLOATS));
            const bool bActive = SOLThruster::HasThrusterFloats(expected, bursts);
            const bool bPackedMatch = pushed[P::CUSTOM_JETS_X] == wanted[P::CUSTOM_JETS_X]
                && pushed[P::CUSTOM_JETS_Y] == wanted[P::CUSTOM_JETS_Y]
                && pushed[P::CUSTOM_JETS_Z] == wanted[P::CUSTOM_JETS_Z]
                && (!bActive || pushed[P::CUSTOM_BURST_PHASE] == wanted[P::CUSTOM_BURST_PHASE]);
            const bool bMatch = bPackedMatch
                && FMath::Abs(pushed[P::CUSTOM_BRIGHTNESS] - expected.Brightness) <= THRSMOKE_FLOAT_TOLERANCE
                && FMath::Abs(pushed[P::CUSTOM_COLOUR] - expected.Colour) <= THRSMOKE_FLOAT_TOLERANCE;
            const int32 layer = ship.RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Mesh) ? 0 : 1;
            ++s.FloatChecked[layer];
            s.FloatLit[layer] += expected.Brightness > 0.0f ? 1 : 0;
            s.FloatMismatch[layer] += bMatch ? 0 : 1;
            s.FloatPackedMismatch += bPackedMatch ? 0 : 1;
            s.FloatWorstB = FMath::Max(s.FloatWorstB, FMath::Abs(pushed[P::CUSTOM_BRIGHTNESS] - expected.Brightness));
            if (ThrusterSmokeHasBurst(bursts))
            {
                ++s.BurstLit;
                s.BurstOnly[layer] += expected.Brightness <= 0.0f && bPackedMatch ? 1 : 0;
                s.PuffShips.Add(ship.NpcIndex);
                int32 phaseBits = 0;            // The phase's exact bits (nearby phases stay distinct)
                FMemory::Memcpy(&phaseBits, &pushed[P::CUSTOM_BURST_PHASE], sizeof(phaseBits));
                s.PuffPhaseKeys.Add(phaseBits);
            }
        }
        else
        {
            ++s.Unreadable;
        }
        if (!rails.IsValidIndex(ship.NpcIndex) || !ThrusterSmokeHasLane(rails[ship.NpcIndex], frame))
        {
            // A Mid ship off a lane has no thrust model, so no puff by construction (SDD 55 Q1)
            if (ship.AiTier == static_cast<uint8>(SOLNpcScale::EAiTier::Mid))
            {
                ++s.MidNonLaneSeen;
                s.MidNonLanePuff += ThrusterSmokeHasBurst(ship.BurstCommands) ? 1 : 0;
            }
            continue;
        }
        const double distanceM = (ship.PositionM - viewpointM).Size();
        if (distanceM >= gateM)
        {
            continue;
        }
        const FSOLNpcRail& rail = rails[ship.NpcIndex];
        const FSOLLaneThrustState now = ThrusterSmokeThrust(rail, frame, ship.NpcIndex, timeS);
        const double stepS = THRSMOKE_STATE_STEP_S;
        const FSOLLaneThrustState before = ThrusterSmokeThrust(rail, frame, ship.NpcIndex, timeS - stepS);
        const FSOLLaneThrustState after = ThrusterSmokeThrust(rail, frame, ship.NpcIndex, timeS + stepS);
        if (ThrusterSmokeIsTurn(now.Segment) || now.Thrust == ESOLLaneThrust::Turn)
        {
            // P6c (reported, never asserted): a U-turn ship's side puffs inside the burst gate. A Mid hull faces its
            // thrust (none); a Full ship that really thrusts sideways during the turn shows them (accepted by the user
            // 2026-11-29)
            ++s.Turns;
            if (bInBurstGate)
            {
                ++s.TurnSeen;
                s.TurnSidePuff += ship.BurstCommands.Lateral != 0.0f || ship.BurstCommands.Vertical != 0.0f ? 1 : 0;
            }
            continue;
        }
        if (before.Thrust != now.Thrust || after.Thrust != now.Thrust)
        {
            ++s.Transitions;
            continue;
        }
        const bool bBurn = ThrusterSmokeIsBurn(now.Thrust);
        const double railG = now.AccelMps2 / SOL::STANDARD_GRAVITY_MPS2;
        if (bBurn && SOLThruster::PixelLength(SOLThruster::PlumeLengthM(SOL::Thruster::NPC_HULL_LENGTH_M, railG),
            distanceM, focalPx) < THRSMOKE_MIN_PX)
        {
            ++s.Small;
            continue;
        }
        if (!mVisuals->GetPushedPlume(index, plume))
        {
            ++s.Unreadable;
            continue;
        }
        const int32 tier = ship.AiTier == static_cast<uint8>(SOLNpcScale::EAiTier::Mid) ? 1 : 0;
        if (bBurn)
        {
            const double error = FMath::Abs(static_cast<double>(plume.Brightness)
                - SOLThruster::PlumeBrightness(railG));
            ++s.BurnSeen[tier];
            s.BurnLit[tier] += plume.Brightness > 0.0f ? 1 : 0;
            if (bInBurstGate)
            {
                ++s.BurnPuffSeen[tier];
                s.BurnPuff[tier] += ThrusterSmokeHasTranslationBurst(ship.BurstCommands) ? 1 : 0;
            }
            s.BurnClose[tier] += error <= (tier == 1 ? THRSMOKE_MID_TOLERANCE : THRSMOKE_FULL_TOLERANCE) ? 1 : 0;
            s.BurnWorstErr[tier] = FMath::Max(s.BurnWorstErr[tier], error);
            s.BurnShips.Add(ship.NpcIndex);
        }
        else
        {
            ++s.CoastSeen[tier];
            s.CoastLit[tier] += plume.Brightness > 0.0f ? 1 : 0;
            s.CoastMaxB[tier] = FMath::Max(s.CoastMaxB[tier], static_cast<double>(plume.Brightness));
            s.CoastShips.Add(ship.NpcIndex);
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Scans every hull-drawn CPU ship with sol.ThrusterBursts 0 (P6d): no burst command, no pushed jet float
void FSOLThrusterSmoke::ScanBurstsOff()
{
    namespace P = SOL::ThrusterMaterialParams;
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        const FSOLNpcCpuShip& ship = ships[index];
        if (ship.bHidden != 0 || ship.RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Point))
        {
            continue;
        }
        float pushed[P::CUSTOM_DATA_FLOATS];
        const bool bPushedPuff = mVisuals->GetPushedThrusterFloats(index, MakeArrayView(pushed))
            && (pushed[P::CUSTOM_JETS_X] != 0.0f || pushed[P::CUSTOM_JETS_Y] != 0.0f
            || pushed[P::CUSTOM_JETS_Z] != 0.0f);
        ++mBurstsOffHulls;
        mBurstsOffNonZero += bPushedPuff || ThrusterSmokeHasBurst(ship.BurstCommands) ? 1 : 0;
    }
}

//////////////////////////////////////////////////////////////////////////
// Scans a new Collect pass's rotation puffs (P8a-g, SDD 55 4.4): Mid hulls none; each Full ship with flame data
// against an oracle of its drawn hull's turn (the rate that turns last pass's hull basis into this one's, smoothed by a
// shadow of the Collect smoother); first samples, steady turns and the pass after a clock set quiet; couples paired
void FSOLThrusterSmoke::ScanRotation(const bool bScanning)
{
    const USOLNpcSubsystem::FBurstFrame& burst = mNpcs->GetBurstFrame();
    if (!bScanning || !burst.bThrusterBursts || !(burst.RealDeltaS > 0.0))
    {
        // Outside the scan phases, with the bursts off or paused: every shadow is forgotten, the next pass starts over
        mRotShadows.Reset();
        mRotCollect = 0;
        return;
    }
    if (burst.CollectCount == mRotCollect)
    {
        return;                                         // No NPC update since the last scan
    }
    const bool bContinuous = mRotCollect != 0 && burst.CollectCount == mRotCollect + 1;
    if (!bContinuous)
    {
        mRotShadows.Reset();
    }
    mRotCollect = burst.CollectCount;
    FRotScan& r = mRot;
    ++r.Frames;
    r.JumpFrames += burst.bReseedRotation ? 1 : 0;

    namespace T = SOL::Thruster;
    const double dtS = burst.RealDeltaS;
    const double tauS = T::BURST_SMOOTHING_TAU_S;
    const double weight = SOLThruster::BurstSmoothingWeight(dtS, tauS);
    const double references[3] = { T::BURST_ROT_REF_ROLL_RADPS2, T::BURST_ROT_REF_PITCH_RADPS2,
        T::BURST_ROT_REF_YAW_RADPS2 };
    const FVector3f unset(std::numeric_limits<float>::quiet_NaN());
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    for (const FSOLNpcCpuShip& ship : ships)
    {
        if (ship.bHidden != 0)
        {
            continue;
        }
        const bool bHull = ship.RenderTier != static_cast<uint8>(SOLNpcScale::ERenderTier::Point);
        const FVector3f command = ThrusterSmokeRotation(ship.BurstCommands);
        if (ship.AiTier != static_cast<uint8>(SOLNpcScale::EAiTier::Full))
        {
            // P8a: a Mid hull has no angular rate and no rotation puff (Q20)
            if (bHull && ship.AiTier == static_cast<uint8>(SOLNpcScale::EAiTier::Mid))
            {
                ++r.MidHulls;
                r.MidRotation += command.IsZero() ? 0 : 1;
            }
            continue;
        }
        if (ship.bFlameData == 0)
        {
            continue;                                   // Its smoother is unset; its shadow lapses below
        }
        // Collect's own burst gate predicate on its own viewpoint (SDD 55 4.6, 7): a hull past it gets no command, so
        // P8c, P8e and P8f count in-gate hulls only; its shadow keeps stepping, as the real smoother does
        const bool bInBurstGate = SOLThruster::NpcHasBurstCommands(bHull, FVector3d::DistSquared(ship.PositionM,
            burst.ViewpointM), burst.BurstGateM);

        // A ship not seen with flame data in the last pass seeds its smoother now (P8c, from the second pass on)
        const FQuat4d orientation = ThrusterSmokeHullOrientation(ship.HeadingDirection, ship.HeadingTop);
        FRotShadow* const found = mRotShadows.Find(ship.NpcIndex);
        if (found == nullptr || found->LastCollect + 1 != mRotCollect)
        {
            FRotShadow& fresh = mRotShadows.Add(ship.NpcIndex);
            fresh = FRotShadow();
            fresh.Orientation = orientation;
            fresh.Ema = unset;
            fresh.LastCollect = mRotCollect;
            if (bContinuous && bInBurstGate)
            {
                ++r.Seeds;
                r.SeedPuffs += command.IsZero() ? 0 : 1;
            }
            continue;
        }

        // The hull's turn since the last pass, its steady counters and the shadow smoother (exact when the real one
        // re-seeds on this pass, a clock set; else seeded one pass late and compared once warm)
        FRotShadow& shadow = *found;
        const FVector3d rate = ThrusterSmokeDerivedRate(shadow.Orientation, orientation, dtS);
        const bool bFirstRate = !FMath::IsFinite(shadow.Ema.X);
        for (int32 axis = 0; axis < 3; ++axis)
        {
            const double heldLimit = THRSMOKE_ROT_STEADY_FRACTION * T::BURST_ROT_MIN_FRACTION * references[axis];
            const bool bHeld = !bFirstRate && FMath::Abs(rate[axis]) >= THRSMOKE_ROT_TURNING_RADPS
                && FMath::Abs(rate[axis] - shadow.RateRadPerS[axis]) / dtS < heldLimit;
            shadow.SteadyFrames[axis] = bHeld ? shadow.SteadyFrames[axis] + 1 : 0;
            shadow.SteadyS[axis] = bHeld ? shadow.SteadyS[axis] + dtS : 0.0;
        }
        const FSOLAngularAccelStep step = SOLThruster::SmoothAngularAccelByWeight(
            burst.bReseedRotation ? unset : shadow.Ema, FVector3f(rate), dtS, tauS, weight);
        shadow.Ema = step.RateEmaRadPerS;
        if (burst.bReseedRotation || bFirstRate)
        {
            shadow.bExact = burst.bReseedRotation;
            shadow.TrackedS = 0.0;
        }
        else
        {
            shadow.TrackedS += dtS;
        }
        FSOLBurstInstance expectedCommands;
        if (bInBurstGate)
        {
            SOLThruster::SetShipRotationBursts(expectedCommands, step.AccelRadPerS2);
        }
        shadow.RateRadPerS = rate;
        shadow.Orientation = orientation;
        shadow.LastCollect = mRotCollect;
        if (!bHull)
        {
            continue;
        }
        ++r.FullHulls;
        r.GatedHulls += bInBurstGate ? 0 : 1;

        // P8f: no rotation puff on the pass that re-seeded; P8b: the commands equal the oracle's
        if (burst.bReseedRotation && bInBurstGate)
        {
            ++r.JumpHulls;
            r.JumpPuffs += command.IsZero() ? 0 : 1;
        }
        if ((shadow.bExact || shadow.TrackedS >= THRSMOKE_ROT_WARM_S) && (!bFirstRate || burst.bReseedRotation))
        {
            const float error = (command - ThrusterSmokeRotation(expectedCommands)).GetAbsMax();
            ++r.Compared;
            r.ComparedPuffs += command.IsZero() ? 0 : 1;
            r.Mismatch += error > THRSMOKE_ROT_TOLERANCE ? 1 : 0;
            r.WorstError = FMath::Max(r.WorstError, error);
        }

        // P8d / P8e per axis: couples of opposite sign; a steady turn quiet
        for (int32 axis = 0; axis < 3; ++axis)
        {
            if (bInBurstGate && shadow.SteadyFrames[axis] >= THRSMOKE_ROT_STEADY_FRAMES
                && shadow.SteadyS[axis] >= THRSMOKE_ROT_STEADY_S)
            {
                ++r.Steady[axis];
                r.SteadyPuffs[axis] += command[axis] != 0.0f ? 1 : 0;
            }
            if (command[axis] != 0.0f)
            {
                const int8 sign = command[axis] > 0.0f ? 1 : -1;
                ++r.PuffFrames[axis];
                r.Pairs[axis] += shadow.LastSign[axis] == -sign ? 1 : 0;
                shadow.LastSign[axis] = sign;
            }
        }

        // P8g (reported): a lane ship's hull turning over in the Flip window
        if (rails.IsValidIndex(ship.NpcIndex) && ThrusterSmokeHasLane(rails[ship.NpcIndex], frame)
            && ThrusterSmokeThrust(rails[ship.NpcIndex], frame, ship.NpcIndex, frame.RailTimeS).Thrust
                == ESOLLaneThrust::Flip)
        {
            ++r.FlipSeen;
            r.FlipPuffs += command.IsZero() ? 0 : 1;
            r.FlipShips.Add(ship.NpcIndex);
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns how many hull-drawn CPU ships hold a pushed puff (a jet float not 0)
int32 FSOLThrusterSmoke::CountPushedPuffs() const
{
    namespace P = SOL::ThrusterMaterialParams;
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    int32 count = 0;
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        float pushed[P::CUSTOM_DATA_FLOATS];
        count += mVisuals->GetPushedThrusterFloats(index, MakeArrayView(pushed))
            && (pushed[P::CUSTOM_JETS_X] != 0.0f || pushed[P::CUSTOM_JETS_Y] != 0.0f
            || pushed[P::CUSTOM_JETS_Z] != 0.0f) ? 1 : 0;
    }
    return count;
}

//////////////////////////////////////////////////////////////////////////
// Checks the hull-to-dot hand-over on every quality preset in the shipped functions (P7, SDD 55 4.6): a hull is
// promoted at NPC_HULL_DOT_PX x k of its bounding diameter and kept down to that over (1 + the render hysteresis); the
// glow (scaled CPU gate, PlumeInstance with k) is zero at both, and a full puff's alpha under the burst material's
// scaled edges (BurstShapeVector(k)) is the same small value on every preset
void FSOLThrusterSmoke::CheckHandOver()
{
    if (mIsProfile)
    {
        return;
    }
    const double focalPx = mVisuals->GetPlumeFocalRefPx() > 0.0 ? mVisuals->GetPlumeFocalRefPx() : 960.0;
    const double hysteresis = mNpcs->GetOptions().RenderHysteresis;
    const double hullM = SOL::Thruster::NPC_HULL_LENGTH_M;
    const double puffM = SOLThruster::BurstLengthM(hullM, 1.0f);
    bool bGlowZero = true;
    double alphaMin = 1.0;
    double alphaMax = 0.0;
    FString detail;
    for (int32 preset = 0; preset <= 4; ++preset)
    {
        const double k = SOLLaneNetwork::LaneTunnelQualityScale(preset);
        const double promoteM = focalPx * SOL::NPC_HULL_BOUNDING_DIAMETER_M / (SOL::NPC_HULL_DOT_PX * k);
        const double keepM = promoteM * (1.0 + hysteresis);
        double glowB = 0.0;
        for (const double distanceM : { promoteM, keepM })
        {
            glowB = FMath::Max(glowB, static_cast<double>(SOLThruster::PlumeInstance(SOL::Thruster::G_REF, false,
                hullM, SOL::Thruster::NPC_NOZZLE_RADIUS_M, distanceM, focalPx, k).Brightness));
        }
        bGlowZero = bGlowZero && glowB == 0.0;
        const FVector4f shape = SOLThruster::BurstShapeVector(k);
        const double alpha = SOLThruster::LodAlpha(SOLThruster::PixelLength(puffM, promoteM, focalPx), shape.Z,
            shape.W);
        const double fixedAlpha = SOLThruster::LodAlpha(SOLThruster::PixelLength(puffM, promoteM, focalPx),
            SOL::Thruster::CONE_FADE_LOW_PX, SOL::Thruster::CONE_FADE_HIGH_PX);
        alphaMin = FMath::Min(alphaMin, alpha);
        alphaMax = FMath::Max(alphaMax, alpha);
        detail += FString::Printf(TEXT(" [preset %d k %.1f: glow b %.4f, puff alpha %.3f (fixed edges %.3f)]"), preset,
            k, glowB, alpha, fixedAlpha);
    }
    // The switch distance above is anchored on the live hull radius (when no budget shrinks it)
    const FSOLNpcStats& stats = mNpcs->GetStats();
    const double liveK = mVisuals->GetThrusterQualityScale();
    const double livePromoteM = focalPx * SOL::NPC_HULL_BOUNDING_DIAMETER_M / (SOL::NPC_HULL_DOT_PX * liveK);
    const bool bAnchored = stats.bInstancedBudgetBound
        || FMath::Abs(livePromoteM - stats.InstancedRadiusM) <= THRSMOKE_HANDOVER_ANCHOR_REL * livePromoteM;
    Check(TEXT("P7-handover-every-preset"), bAnchored && bGlowZero && alphaMax <= THRSMOKE_HANDOVER_PUFF_ALPHA
        && alphaMax - alphaMin <= THRSMOKE_HANDOVER_SPREAD, FString::Printf(TEXT("live run at k %.2f, switch %.0f m "
        "against the live hull radius %.0f m%s;%s"), liveK, livePromoteM, stats.InstancedRadiusM,
        stats.bInstancedBudgetBound ? TEXT(" (budget-bound, not anchored)") : TEXT(""), *detail));
}

//////////////////////////////////////////////////////////////////////////
// Checks that the hull layers draw their Burst and Glow slots with the visuals' shared instances, which hold the
// live quality factor's edges (P6e, SDD 55 4.6, Q4, Q6)
void FSOLThrusterSmoke::CheckThrusterMaterials()
{
    namespace P = SOL::ThrusterMaterialParams;
    int32 slots = 0;
    int32 wrong = 0;
    mVisuals->CountThrusterMaterialSlots(slots, wrong);
    const double k = mVisuals->GetThrusterQualityScale();
    FLinearColor shape = FLinearColor::Black;
    FLinearColor fade = FLinearColor::Black;
    const bool bRead = mVisuals->GetBurstMaterial() != nullptr && mVisuals->GetGlowMaterial() != nullptr
        && mVisuals->GetBurstMaterial()->GetVectorParameterValue(FHashedMaterialParameterInfo(P::BURST_SHAPE), shape)
        && mVisuals->GetGlowMaterial()->GetVectorParameterValue(FHashedMaterialParameterInfo(P::GLOW_FADE), fade);
    const FVector4f wantShape = SOLThruster::BurstShapeVector(k);
    const FVector4f wantFade = SOLThruster::GlowFadeVector(k);
    const bool bEdges = bRead && shape.B == wantShape.Z && shape.A == wantShape.W && fade.R == wantFade.X
        && fade.G == wantFade.Y;
    Check(TEXT("P6e-scaled-materials"), slots > 0 && wrong == 0 && bEdges, FString::Printf(TEXT("%d Burst / Glow "
        "slots, %d not on the shared instance; at k %.2f burst edges %.2f / %.2f px (want %.2f / %.2f), glow edges "
        "%.2f / %.2f px (want %.2f / %.2f)"), slots, wrong, k, shape.B, shape.A, wantShape.Z, wantShape.W, fade.R,
        fade.G, wantFade.X, wantFade.Y));
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of an interleaved profile (A = sol.NpcPlumes 1, B = 0, ordered A B B A per pair of pairs): the
// switch, a settle, then the stat dumpave window with its ProfileGPU frames and the window means; true once done
bool FSOLThrusterSmoke::TickProfile(const TCHAR* view, UWorld* world, const float realDeltaSeconds)
{
    const int32 windows = 2 * (mIsRibbons ? THRSMOKE_RIBBON_PROFILE_PAIRS : THRSMOKE_PROFILE_PAIRS);
    if (mProfileWindow >= windows)
    {
        return true;
    }
    const bool bPlumes = (mProfileWindow % 4 == 0) || (mProfileWindow % 4 == 3);
    const TCHAR* state = bPlumes ? TEXT("A") : TEXT("B");
    constexpr int32 start = THRSMOKE_PROFILE_SETTLE_FRAMES;
    constexpr int32 end = start + THRSMOKE_PROFILE_FRAMES;
    if (mProfileFrame == 0)
    {
        // The A/B switch: the plumes, or the ribbons (sol.ThrusterRibbons 0 also deactivates the Niagara set, so A - B
        // is its whole cost)
        if (mIsRibbons)
        {
            ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBONS_CVAR, bPlumes ? 1 : 0);
        }
        else
        {
            ThrusterSmokeSetCvar(SOL::NPC_PLUME_CVAR, bPlumes ? 1 : 0);
        }
        mSumCollectMs = mSumNpcMs = mSumGpuMs = mSumGameMs = mSumFrameMs = 0.0;
        mSumRibbonMs = mSumNiagaraTrails = mSumPoolTrails = mSumLiveTrails = mSumCulledTrails = 0.0;
        for (double& phaseMs : mSumRibbonPhaseMs)
        {
            phaseMs = 0.0;
        }
        mSumFrames = 0;
        mGpuFrames = 0;
    }
    if (mProfileFrame == start)
    {
        // The hull-drawn ships and their lit plumes now, then the window
        // Also the hulls with burst commands and those past the burst gate (SDD 55 7, reported)
        mWindowHulls = 0;
        mWindowLit = 0;
        int32 commanded = 0;
        int32 pastGate = 0;
        const USOLNpcSubsystem::FBurstFrame& burst = mNpcs->GetBurstFrame();
        const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
        for (int32 index = 0; index < ships.Num(); ++index)
        {
            FSOLPlumeInstance plume;
            const FSOLNpcCpuShip& ship = ships[index];
            if (ship.bHidden == 0 && ship.RenderTier != static_cast<uint8>(SOLNpcScale::ERenderTier::Point))
            {
                ++mWindowHulls;
                mWindowLit += mVisuals->GetPushedPlume(index, plume) && plume.Brightness > 0.0f ? 1 : 0;
                commanded += ThrusterSmokeHasBurst(ship.BurstCommands) ? 1 : 0;
                pastGate += SOLThruster::NpcHasBurstCommands(true, FVector3d::DistSquared(ship.PositionM,
                    burst.ViewpointM), burst.BurstGateM) ? 0 : 1;
            }
        }
        FVector2D size(0.0, 0.0);
        if (world->GetGameViewport() != nullptr)
        {
            world->GetGameViewport()->GetViewportSize(size);
        }
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster PROFILE %s window %d %s: start (viewport %.0fx%.0f, %d hulls, %d lit, "
            "%d with burst commands, %d past the burst gate of %.0f m)"), view, mProfileWindow, state, size.X, size.Y,
            mWindowHulls, mWindowLit, commanded, pastGate, burst.BurstGateM);
        ThrusterSmokeRunCommand(*FString::Printf(TEXT("stat dumpave -num=%d -ms=0 -root=%s"), THRSMOKE_PROFILE_FRAMES,
            THRSMOKE_PROFILE_ROOT), world);
    }
    if (mProfileFrame > start && mProfileFrame <= end)
    {
        // Window means; the frames around a ProfileGPU are left out of the GPU frame mean
        const int32 windowFrame = mProfileFrame - start;
        bool bNearGpu = false;
        for (const int32 gpuFrame : THRSMOKE_PROFILE_GPU_FRAMES)
        {
            if (mIsRibbons)
            {
                break;                                      // The ribbon profile reads the GPU frame mean only
            }
            if (windowFrame == gpuFrame)
            {
                UE_LOG(LogSOL, Log, TEXT("SmokeThruster PROFILE %s window %d %s: ProfileGPU"), view, mProfileWindow,
                    state);
                ThrusterSmokeRunCommand(TEXT("ProfileGPU"), world);
            }
            bNearGpu |= FMath::Abs(windowFrame - gpuFrame) <= THRSMOKE_PROFILE_GPU_GUARD;
        }
        mSumCollectMs += mNpcs->GetStats().CollectMs;
        mSumNpcMs += mNpcs->GetStats().TotalMs;
        mSumGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
        mSumFrameMs += realDeltaSeconds * 1000.0;
        if (mIsRibbons)
        {
            mSumRibbonMs += mRibbons->GetLastTickMs();
            mSumNiagaraTrails += mRibbons->GetNiagaraTrailCount();
            mSumPoolTrails += mRibbons->GetPoolTrailCount();
            mSumLiveTrails += mRibbons->GetLiveTrailCount();
            mSumCulledTrails += mRibbons->GetCulledTrailCount();
            for (int32 phase = 0; phase < ASOLThrusterRibbons::RIBBON_PHASES; ++phase)
            {
                mSumRibbonPhaseMs[phase] += mRibbons->GetLastPhaseMs(phase);
            }
        }
        ++mSumFrames;
        if (!bNearGpu)
        {
            mSumGpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
            ++mGpuFrames;
        }
    }
    if (mProfileFrame == end + THRSMOKE_PROFILE_TAIL_FRAMES)
    {
        const double frames = FMath::Max(mSumFrames, 1);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster PROFILE %s window %d %s: collectMs=%.4f npcMs=%.4f gpuMs=%.4f "
            "gameMs=%.3f frameMs=%.3f frames=%d gpuFrames=%d hulls=%d lit=%d"), view, mProfileWindow, state,
            mSumCollectMs / frames, mSumNpcMs / frames, mGpuFrames > 0 ? mSumGpuMs / mGpuFrames : 0.0,
            mSumGameMs / frames, mSumFrameMs / frames, mSumFrames, mGpuFrames, mWindowHulls, mWindowLit);
        if (mIsRibbons)
        {
            UE_LOG(LogSOL, Log, TEXT("SmokeThruster PROFILE %s window %d %s: ribbonMs=%.4f niagara=%.1f pool=%.1f "
                "live=%.1f culled=%.1f commitMs=%.4f storeMs=%.4f splitMs=%.4f niagaraMs=%.4f poolMs=%.4f "
                "nArraysMs=%.4f nMoveMs=%.4f setupMs=%.4f fillMs=%.4f nBuildMs=%.4f"), view, mProfileWindow, state,
                mSumRibbonMs / frames, mSumNiagaraTrails / frames, mSumPoolTrails / frames, mSumLiveTrails / frames,
                mSumCulledTrails / frames, mSumRibbonPhaseMs[0] / frames, mSumRibbonPhaseMs[1] / frames,
                mSumRibbonPhaseMs[2] / frames, mSumRibbonPhaseMs[3] / frames, mSumRibbonPhaseMs[4] / frames,
                mSumRibbonPhaseMs[5] / frames, mSumRibbonPhaseMs[6] / frames, mSumRibbonPhaseMs[7] / frames,
                mSumRibbonPhaseMs[8] / frames, mSumRibbonPhaseMs[9] / frames);
        }
        ++mProfileWindow;
        mProfileFrame = 0;
        return mProfileWindow >= windows;
    }
    ++mProfileFrame;
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Requests a screenshot (with or without the HUD) named Thruster_<width>x<height>_<name>.png
void FSOLThrusterSmoke::TakeShot(const TCHAR* name, const bool bShowUi) const
{
    FVector2D size(0.0, 0.0);
    if (mVisuals.IsValid() && mVisuals->GetWorld()->GetGameViewport() != nullptr)
    {
        mVisuals->GetWorld()->GetGameViewport()->GetViewportSize(size);
    }
    const FString path = FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(
        TEXT("Thruster_%dx%d_%s.png"), FMath::RoundToInt32(size.X), FMath::RoundToInt32(size.Y), name));
    FScreenshotRequest::RequestScreenshot(path, bShowUi, false);
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster: screenshot %s"), *path);

    // Where the ridden ship is drawn relative to the player pawn (the camera's cached location is a frame old)
    const int32 cpu = FindCpuShip(mTarget);
    const APlayerController* controller = mVisuals->GetWorld()->GetFirstPlayerController();
    const APawn* pawn = controller != nullptr ? controller->GetPawn() : nullptr;
    if (cpu != INDEX_NONE && pawn != nullptr)
    {
        const FSOLNpcCpuShip& ship = mNpcs->GetCpuShips()[cpu];
        const FVector toTargetCm = mAnchor->UniverseToRenderCm(ship.PositionM) - pawn->GetActorLocation();
        const FVector toTarget = toTargetCm.GetSafeNormal();
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: ridden ship %d (render tier %d, AI tier %d) %.0f m from the pawn, "
            "forward . to-ship %.3f, up . to-ship %.3f, thrust (%.3f, %.3f, %.3f) G"), mTarget, ship.RenderTier,
            ship.AiTier, toTargetCm.Size() / SOL::METERS_TO_CM, pawn->GetActorForwardVector() | toTarget,
            pawn->GetActorUpVector() | toTarget, ship.ThrustLocalG.X, ship.ThrustLocalG.Y, ship.ThrustLocalG.Z);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: ridden ship's nose . screen right %.3f (the plume leaves the stern, on "
            "the other side)"), FVector(SOLRender::EclipticToUnreal(FVector3d(ship.HeadingDirection)))
            | pawn->GetActorRightVector());
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the frozen-frame no-pop shots: each shot's switches, a settle, the invariants, the screenshot
// without the HUD (its write hold is the caller's); true once every shot is written
bool FSOLThrusterSmoke::TickPop(UWorld* world)
{
    constexpr int32 shots = UE_ARRAY_COUNT(THRSMOKE_POP_SHOTS);
    if (mPopShot >= shots)
    {
        return true;
    }
    const FThrusterPopShot& shot = THRSMOKE_POP_SHOTS[mPopShot];
    const bool bToTsr = shot.AntiAliasing != 0 && (mPopShot == 0 || THRSMOKE_POP_SHOTS[mPopShot - 1].AntiAliasing == 0);
    if (mPopFrame == 0)
    {
        const int32 antiAliasing = shot.AntiAliasing >= 0 ? shot.AntiAliasing : mAntiAliasingDefault;
        if (antiAliasing != INDEX_NONE)
        {
            ThrusterSmokeSetCvar(THRSMOKE_AA_CVAR, antiAliasing);
        }
        ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBON_NIAGARA_PX_CVAR, shot.NiagaraPx);
        ThrusterSmokeSetCvar(SOL::THRUSTER_RIBBONS_CVAR, shot.Ribbons);
    }
    if (++mPopFrame < (bToTsr ? THRSMOKE_POP_TSR_SETTLE_FRAMES : THRSMOKE_POP_SETTLE_FRAMES))
    {
        return false;
    }

    // The invariants against the first shot: the camera fixed relative to the ridden ship (the dilated game still
    // moves both a little in render space) and the ridden ship's trail drawn and on screen; a pool shot holds every
    // NPC trail in the pool. The live count is logged only (far ships keep being fed while frozen)
    const APlayerController* controller = world->GetFirstPlayerController();
    const FVector cameraCm = controller != nullptr && controller->PlayerCameraManager != nullptr
        ? controller->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const FVector3d anchorCm = mRibbons->GetLastAnchorCm();
    const int32 live = mRibbons->GetLiveTrailCount();
    const int32 niagaraNpc = LogRibbons(shot.Name, THRSMOKE_RIBBON_FAR_LOG_M);
    const int32 pool = mRibbons->GetPoolTrailCount();
    TArray<FSOLRibbonDrawnTrail> drawn;
    mRibbons->GetDrawnNpcTrails(drawn);
    const FSOLRibbonDrawnTrail* ridden = drawn.FindByPredicate([this](const FSOLRibbonDrawnTrail& trail)
    {
        return trail.Key == mTarget;
    });
    const FVector3d relativeCm = ridden != nullptr ? FVector3d(cameraCm) - ridden->ShipPositionM * SOL::METERS_TO_CM
        : FVector3d(BIG_NUMBER);
    if (mPopShot == 0)
    {
        mPopCameraCm = relativeCm;
        mPopAnchorCm = anchorCm;
        mPopLive = live;
        mPopNiagaraNpc = niagaraNpc;
        mPopPool = pool;
        mIsPopVacuous = niagaraNpc == 0 || ridden == nullptr || !ridden->bNiagara;
    }
    else
    {
        const bool bStable = (shot.Ribbons == 0 || ridden != nullptr)
            && (shot.Ribbons == 0 || relativeCm.Equals(mPopCameraCm, THRSMOKE_POP_RELATIVE_TOL_CM));
        const bool bSwitched = shot.NiagaraPx != THRSMOKE_POOL_PX || (niagaraNpc == 0
            && pool == mPopPool + mPopNiagaraNpc);
        mIsPopStable &= bStable;
        mIsPopSwitched &= bSwitched;
        if (!bStable || !bSwitched)
        {
            UE_LOG(LogSOL, Warning, TEXT("SmokeThruster RIBBON %s: camera moved %.4f cm, anchor moved %.4f cm, live %d "
                "(first %d), NPC Niagara %d, pool %d (first %d + %d)"), shot.Name, (relativeCm - mPopCameraCm).Size(),
                (anchorCm - mPopAnchorCm).Size(), live, mPopLive, niagaraNpc, pool, mPopPool, mPopNiagaraNpc);
        }
    }
    TakeShot(shot.Name, false);
    mShotHoldS = THRSMOKE_RIBBON_SHOT_HOLD_S;
    ++mPopShot;
    mPopFrame = 0;
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Freezes (time dilation at the world settings' minimum, the ribbons' clock fixed at now) or thaws the game
void FSOLThrusterSmoke::SetFrozen(UWorld* world, const bool bFrozen)
{
    UGameplayStatics::SetGlobalTimeDilation(world, bFrozen ? THRSMOKE_FROZEN_DILATION : 1.0f);
    if (mRibbons.IsValid())
    {
        mRibbons->SetVerificationClock(bFrozen ? world->GetTimeSeconds() : -1.0);
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster RIBBON: game %s at %.4f s"), bFrozen ? TEXT("frozen") : TEXT("thawed"),
        world->GetTimeSeconds());
}

//////////////////////////////////////////////////////////////////////////
// Logs the ribbons' counts, camera and anchor under a label, and the drawn NPC trails with their screen places (every
// Niagara one, the longest pool ones, the longest at least farM away); returns the Niagara-drawn NPC trails
int32 FSOLThrusterSmoke::LogRibbons(const TCHAR* label, const double farM) const
{
    TArray<FSOLRibbonDrawnTrail> trails;
    mRibbons->GetDrawnNpcTrails(trails);
    const APlayerController* controller = mVisuals->GetWorld()->GetFirstPlayerController();
    const FVector cameraCm = controller != nullptr && controller->PlayerCameraManager != nullptr
        ? controller->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const FVector3d anchorCm = mRibbons->GetLastAnchorCm();
    int32 niagaraNpc = 0;
    for (const FSOLRibbonDrawnTrail& trail : trails)
    {
        niagaraNpc += trail.bNiagara ? 1 : 0;
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster RIBBON %s: Niagara %d (NPC %d), pool %d, live %d, tick %.4f ms, camera "
        "(%.3f, %.3f, %.3f) cm, anchor (%.0f, %.0f, %.0f) cm, device focal %.2f px"), label,
        mRibbons->GetNiagaraTrailCount(), niagaraNpc, mRibbons->GetPoolTrailCount(), mRibbons->GetLiveTrailCount(),
        mRibbons->GetLastTickMs(), cameraCm.X, cameraCm.Y, cameraCm.Z, anchorCm.X, anchorCm.Y, anchorCm.Z,
        mRibbons->GetLastDeviceFocalPx());

    // Logs one trail with its ship's screen place
    const auto logTrail = [label, controller](const FSOLRibbonDrawnTrail& trail, const TCHAR* group)
    {
        FVector2D screen(-1.0, -1.0);
        const bool bOnScreen = controller != nullptr && controller->ProjectWorldLocationToScreen(
            FVector(trail.ShipPositionM * SOL::METERS_TO_CM), screen, true);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster RIBBON %s %s key=%d px=%.2f d=%.0f screen=%s(%.1f, %.1f)"), label,
            group, trail.Key, trail.RibbonPx, trail.DistanceM, bOnScreen ? TEXT("") : TEXT("off "), screen.X,
            screen.Y);
    };
    TArray<const FSOLRibbonDrawnTrail*> pool;
    TArray<const FSOLRibbonDrawnTrail*> far;
    for (const FSOLRibbonDrawnTrail& trail : trails)
    {
        if (trail.bNiagara)
        {
            logTrail(trail, TEXT("niagara"));
        }
        else
        {
            pool.Add(&trail);
        }
        if (trail.DistanceM >= farM)
        {
            far.Add(&trail);
        }
    }
    // Orders trails by on-screen length, longest first
    const auto longer = [](const FSOLRibbonDrawnTrail& a, const FSOLRibbonDrawnTrail& b)
    {
        return a.RibbonPx > b.RibbonPx;
    };
    pool.Sort(longer);
    far.Sort(longer);
    for (int32 index = 0; index < FMath::Min(pool.Num(), THRSMOKE_RIBBON_LOG_TRAILS); ++index)
    {
        logTrail(*pool[index], TEXT("pool"));
    }
    for (int32 index = 0; index < FMath::Min(far.Num(), THRSMOKE_RIBBON_LOG_TRAILS); ++index)
    {
        logTrail(*far[index], TEXT("far"));
    }
    return niagaraNpc;
}

//////////////////////////////////////////////////////////////////////////
// Picks an Earth-Mars lane ship in a U-turn now and holdS later (the same turn), the hardest-thrusting one
int32 FSOLThrusterSmoke::PickTurnTarget(const double holdS) const
{
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    if (mLane == INDEX_NONE || !frame.LaneFrame.IsValidIndex(mLane))
    {
        return INDEX_NONE;
    }
    int32 best = INDEX_NONE;
    double bestAccelMps2 = -1.0;
    for (const int32 index : mLaneShips)
    {
        const FSOLLaneThrustState now = ThrusterSmokeThrust(rails[index], frame, index, frame.RailTimeS);
        const FSOLLaneThrustState later = ThrusterSmokeThrust(rails[index], frame, index, frame.RailTimeS + holdS);
        if (ThrusterSmokeIsTurn(now.Segment) && now.Segment == later.Segment && now.AccelMps2 > bestAccelMps2)
        {
            bestAccelMps2 = now.AccelMps2;
            best = index;
        }
    }
    if (best != INDEX_NONE)
    {
        const FSOLLaneThrustState state = ThrusterSmokeThrust(rails[best], frame, best, frame.RailTimeS);
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster RIBBON: U-turn target ship %d, segment %d, thrust %d at %.3f G"), best,
            static_cast<int32>(state.Segment), static_cast<int32>(state.Thrust),
            state.AccelMps2 / SOL::STANDARD_GRAVITY_MPS2);
    }
    return best;
}

//////////////////////////////////////////////////////////////////////////
// Picks an Earth-Mars lane ship off the U-turns whose Flip window opens between leadMinS and leadMaxS from now (the
// lowest rail index of them); INDEX_NONE if none
int32 FSOLThrusterSmoke::PickFlipTarget(const double leadMinS, const double leadMaxS) const
{
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    if (mLane == INDEX_NONE || !frame.LaneFrame.IsValidIndex(mLane))
    {
        return INDEX_NONE;
    }
    // A window opening in the scan (its start couple) first, else one open through the settle and the scan
    int32 open = INDEX_NONE;
    const double endS = leadMinS + THRSMOKE_FLIP_SCAN_S;
    for (const int32 index : mLaneShips)
    {
        const FSOLLaneThrustState now = ThrusterSmokeThrust(rails[index], frame, index, frame.RailTimeS);
        const FSOLLaneThrustState early = ThrusterSmokeThrust(rails[index], frame, index, frame.RailTimeS + leadMinS);
        const FSOLLaneThrustState late = ThrusterSmokeThrust(rails[index], frame, index, frame.RailTimeS + leadMaxS);
        if (ThrusterSmokeIsTurn(now.Segment) || now.Segment != late.Segment)
        {
            continue;
        }
        if (now.Thrust != ESOLLaneThrust::Flip && early.Thrust != ESOLLaneThrust::Flip
            && late.Thrust == ESOLLaneThrust::Flip)
        {
            UE_LOG(LogSOL, Log, TEXT("SmokeThruster: Flip target ship %d, thrust %d now, its Flip window opens within "
                "%.1f-%.1f s"), index, static_cast<int32>(now.Thrust), leadMinS, leadMaxS);
            return index;
        }
        if (open == INDEX_NONE && now.Thrust == ESOLLaneThrust::Flip && ThrusterSmokeThrust(rails[index], frame, index,
            frame.RailTimeS + endS).Thrust == ESOLLaneThrust::Flip)
        {
            open = index;
        }
    }
    if (open != INDEX_NONE)
    {
        UE_LOG(LogSOL, Log, TEXT("SmokeThruster: Flip target ship %d, in its Flip window for the next %.1f s (none "
            "opens within %.1f-%.1f s)"), open, endS, leadMinS, leadMaxS);
    }
    return open;
}

//////////////////////////////////////////////////////////////////////////
// Returns the coast ride's distance: half the nearer of the hull radius and the scaled glow gate (SDD 55 Q6)
double FSOLThrusterSmoke::GetHullRideDistanceM() const
{
    const FSOLNpcStats& stats = mNpcs->GetStats();
    const double gateM = SOLThruster::PlumeMaxDistanceM(SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII
        * SOL::Thruster::NPC_NOZZLE_RADIUS_M, mVisuals->GetPlumeFocalRefPx(),
        SOL::Thruster::GLOW_FADE_LOW_PX * mVisuals->GetThrusterQualityScale());
    const double distanceM = THRSMOKE_COAST_VIEW_FRACTION * FMath::Min(stats.InstancedRadiusM, gateM);
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster: hull ride at %.0f m (Full radius %.0f m, hull radius %.0f m, plume gate "
        "%.0f m)"), distanceM, stats.FullRadiusM, stats.InstancedRadiusM, gateM);
    return distanceM;
}

//////////////////////////////////////////////////////////////////////////
// Places the ship for the seed sweep: out of the ecliptic beyond every nearby ship's flame reach in the first part of
// each cycle, else back at the spawn view, both carried along at the spawn view's velocity on the rail clock
void FSOLThrusterSmoke::PinSeedSweep()
{
    const double cycleS = THRSMOKE_SEED_OUT_S + THRSMOKE_SEED_IN_S;
    const bool bOut = FMath::Fmod(mPhaseTimeS, cycleS) < THRSMOKE_SEED_OUT_S
        && mPhaseTimeS < THRSMOKE_SEED_CYCLES * cycleS;
    mSeedReturns += mIsSeedOut && !bOut ? 1 : 0;
    mIsSeedOut = bOut;
    FSOLShipState state = mShips->GetState();
    state.PositionM = mSeedOriginM + mSeedVelocityMps * (mNpcs->GetRailFrame().RailTimeS - mSeedRailS)
        + (bOut ? mSeedOutM : FVector3d::ZeroVector);
    state.VelocityMps = mSeedVelocityMps;
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Logs one check with its verdict and counts it
void FSOLThrusterSmoke::Check(const TCHAR* label, const bool bPassed, const FString& detail)
{
    ++mChecksRun;
    mChecksPassed += bPassed ? 1 : 0;
    UE_LOG(LogSOL, Log, TEXT("SmokeThruster CHECK %-18s %s: %s"), label, bPassed ? TEXT("PASS") : TEXT("FAIL"),
        *detail);
}
