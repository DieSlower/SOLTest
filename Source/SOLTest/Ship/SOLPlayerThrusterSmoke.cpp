/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Ship/SOLPlayerThrusterSmoke.h"

#include "Flight/SOLFlightMode.h"
#include "Flight/SOLShipState.h"
#include "Game/SOLGameMode.h"
#include "OrbitLines/SOLOrbitLineVisuals.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Visuals/SOLThrusterMath.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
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
    // State durations (real seconds) and frame counts
    constexpr double PTSMOKE_SETTLE_S = 3.0;                 // The world, camera swing and manual mode settle
    constexpr double PTSMOKE_STATE_S = 1.5;                  // Each thrust state settles this long before its checks
    constexpr double PTSMOKE_BOOST_S = 0.7;                  // Boost is short (9 G blacks the pilot out in seconds)
    constexpr double PTSMOKE_SWITCH_S = 0.3;                 // Override and cvar states
    constexpr double PTSMOKE_CAMERA_S = 0.8;                 // The camera eases back behind the ship (lag 8/s)
    constexpr double PTSMOKE_WAR_TIMEOUT_S = 30.0;           // A War power state waits at most this for its pulse
    constexpr int32 PTSMOKE_MIN_FRAMES = 5;
    constexpr double PTSMOKE_SHOT_HOLD_S = 0.4;              // A state's inputs hold this long after its screenshot

    // Script values
    constexpr double PTSMOKE_NORMAL_THRUST = 1.0 / 3.0;      // Manual forward input for about 1 G (3 G at full)
    constexpr double PTSMOKE_SWING_YAW_PX = 500.0;           // Free-look swing: 100 degrees to the side...
    constexpr double PTSMOKE_SWING_PITCH_PX = -60.0;         // ...and 12 degrees down onto the ship
    constexpr double PTSMOKE_WAR_PULSE_G = 6.0;              // War power: a pulse reads above this...
    constexpr double PTSMOKE_WAR_RECOVER_LOW_G = 1.0;        // ...a recovery between these
    constexpr double PTSMOKE_WAR_RECOVER_HIGH_G = 2.0;
    constexpr float PTSMOKE_FLOAT_TOLERANCE = 1.0e-4f;       // Q1: pushed against computed floats
    constexpr double PTSMOKE_PLUME_TOLERANCE = 1.0e-3;       // Q2: c and b against SOLThruster of the step's G
    constexpr double PTSMOKE_LENGTH_TOLERANCE = 1.0e-2;      // Q2: plume length (m)
    constexpr double PTSMOKE_LIGHT_TOLERANCE = 1.0e-2;       // Q3: light intensity (cd)
    constexpr float PTSMOKE_COLOUR_TOLERANCE = 0.01f;        // Q3: light colour (the engine stores it as an 8-bit sRGB
                                                             // FColor, so about 1/255 off the linear ramp)
    constexpr int32 PTSMOKE_LOW_PRESET = 0;                  // QualityPreset Low

    // Gas bursts (SDD 55, parts 55h / 55i)
    constexpr double PTSMOKE_BURST_STATE_S = 0.5;            // A translation burst state holds its thrust this long
    constexpr double PTSMOKE_TURN_START_S = 0.35;            // A turn's start is checked during the stick hold
    constexpr double PTSMOKE_TURN_STEADY_S = 0.6;            // A steady spin is checked this long after the release
    constexpr double PTSMOKE_TURN_STOP_CHECK_S = 0.2;        // A stop is checked while it brakes...
    constexpr double PTSMOKE_TURN_STOP_S = 1.5;              // ...and held until the spin is at rest and quiet
    constexpr double PTSMOKE_STICK_PX = 4000.0;              // Mouse delta per frame: past the stick's radius (full)
    constexpr double PTSMOKE_TELEPORT_ROLL_RADPS = 0.5;      // Roll spin a teleport adds (a false puff without a seed)
    constexpr float PTSMOKE_PACK_TOLERANCE = 1.0e-3f;        // B1: 12-bit packing against the pawn's bursts
    constexpr float PTSMOKE_MIN_PUFF = 0.5f;                 // B2: an expected burst is at least this strong
    constexpr double PTSMOKE_ACCEL_LOW = 0.7;                // B2: a turn's start, smoothed alpha / reference, from...
    constexpr double PTSMOKE_ACCEL_HIGH = 1.05;              // ...to
    constexpr double PTSMOKE_MIN_SPIN_RADPS = 0.3;           // A steady spin turns at least this fast

    // Translation smoothing (look-check fix 2026-11-29: tau 0.1 s like the NPCs'). B6: the first non-zero sample of
    // the commanded axis is a ramp, not a pop: a 2 G step from rest gives (2 x (1 - exp(-dt / 0.1)) - 0.05) / 1.45 =
    // 0.177 at 60 fps and 0.508 at 20 fps (unsmoothed it would be 1.0 at once); steps from the opposite sign start
    // lower
    constexpr float PTSMOKE_RAMP_FIRST_MAX = 0.6f;
    // B6 steady value after the 0.5 s hold (one frame read late, so at least 0.45 s of smoothing): a 2 G side or
    // vertical burn reaches 2 - 4 exp(-4.5) = 1.956 G even from -2 G, past the 1.5 G reference, so exactly 1.0; the
    // reverse burn starts from the +3 G forward seed of the CvarOff hand-over, (1.5 - 4.5 exp(-4.5) - 0.05) / 1.45 =
    // 0.966, so at least 0.95
    constexpr float PTSMOKE_STEADY_REVERSE_MIN = 0.95f;
    constexpr float PTSMOKE_STEADY_SIDE = 1.0f;

    // The profile
    constexpr int32 PTSMOKE_PROFILE_PAIRS = 4;               // A/B pairs, ordered A B B A A B B A
    constexpr int32 PTSMOKE_PROFILE_SETTLE_FRAMES = 60;      // After each switch
    constexpr int32 PTSMOKE_PROFILE_FRAMES = 300;            // Measured frames per window
    constexpr double PTSMOKE_PROFILE_WAR_S = 8.0;            // The War power order flies this long before the windows
    constexpr double PTSMOKE_MANOEUVRE_LEG_S = 0.5;          // Manoeuvre profile: each leg's length...
    constexpr int32 PTSMOKE_MANOEUVRE_LEGS = 11;             // ...and the legs in one cycle
    constexpr float PTSMOKE_PROFILE_MAX_WINDOW_PX = 16384.0f;    // Lifted window size limit

    //////////////////////////////////////////////////////////////////////////
    // Sets an integer console variable, logging a name that does not exist
    void PlayerThrusterSmokeSetCvar(const TCHAR* name, const int32 value)
    {
        if (IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name))
        {
            cvar->Set(value, ECVF_SetByCode);
            return;
        }
        UE_LOG(LogSOL, Warning, TEXT("SmokePlayerThruster: console variable %s not found"), name);
    }

    //////////////////////////////////////////////////////////////////////////
    // Sets the -ResX / -ResY view past the desktop size with r.SetRes (as the NPC plume profile does); nothing without
    // both
    void PlayerThrusterSmokeApplyCommandLineView(UWorld* world)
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
        window->SetSizeLimits(FWindowSizeLimits().SetMaxWidth(PTSMOKE_PROFILE_MAX_WINDOW_PX)
            .SetMaxHeight(PTSMOKE_PROFILE_MAX_WINDOW_PX));
        GEngine->Exec(world, *FString::Printf(TEXT("r.SetRes %dx%dw"), width, height));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a burst instance's field by axis (0-5 = Reverse, Lateral, Vertical, Roll, Pitch, Yaw); 0 out of range
    float PlayerThrusterSmokeBurstField(const FSOLBurstInstance& bursts, const int32 axis)
    {
        const float fields[] = { bursts.Reverse, bursts.Lateral, bursts.Vertical, bursts.Roll, bursts.Pitch,
            bursts.Yaw };
        return axis >= 0 && axis < static_cast<int32>(UE_ARRAY_COUNT(fields)) ? fields[axis] : 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the bit mask of the jets a burst instance fires (MixJets above zero), bit i = jet i
    uint32 PlayerThrusterSmokeJetMask(const FSOLBurstInstance& bursts)
    {
        float jets[SOL::Thruster::BURST_JET_COUNT];
        SOLThruster::MixJets(bursts, static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE), MakeArrayView(jets));
        uint32 mask = 0;
        for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
        {
            mask |= jets[jet] > 0.0f ? 1u << jet : 0u;
        }
        return mask;
    }
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems, sets up the overrides and the camera, and starts the first state
void FSOLPlayerThrusterSmoke::Start(ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    const ASOLGameMode* gameMode = world->GetAuthGameMode<ASOLGameMode>();
    mOrbitLines = gameMode != nullptr ? gameMode->GetOrbitLineVisuals() : nullptr;
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    mMarsIndex = mRegistry.IsValid() ? mRegistry->GetRegistry().FindByName(FName(SOL::BodyNames::MARS)) : INDEX_NONE;
    mIsProfile = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_PLAYER_THRUSTER_PROFILE) && !GIsEditor;
    mIsManoeuvre = mIsProfile && FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_PLAYER_THRUSTER_MANOEUVRE);
    UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster: starting (Mars index %d, profile %s, manoeuvre %s)"), mMarsIndex,
        mIsProfile ? TEXT("on") : TEXT("off"), mIsManoeuvre ? TEXT("on") : TEXT("off"));

    // Overrides in memory only: no space dust, no orbit lines, the player plume on
    if (mOrbitLines.IsValid())
    {
        mOrbitLines->BeginVerificationOverride();
        mOrbitLines->SetLinesEnabled(false);
    }
    PlayerThrusterSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, 0);
    PlayerThrusterSmokeSetCvar(SOL::PLAYER_PLUME_CVAR, 1);
    mPhase = ESOLPlayerThrusterPhase::Settle;
    EnterPhase(pawn, mPhase);
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script; returns true once it has finished
bool FSOLPlayerThrusterSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    if (mPhase == ESOLPlayerThrusterPhase::Done)
    {
        return true;
    }
    if (!mShips.IsValid() || !mRegistry.IsValid() || mMarsIndex == INDEX_NONE)
    {
        UE_LOG(LogSOL, Error, TEXT("SmokePlayerThruster: subsystems or Mars missing; aborting"));
        mPhase = ESOLPlayerThrusterPhase::Done;
        Finish(pawn);
        return true;
    }
    mPhaseTimeS += realDeltaSeconds;
    mTotalTimeS += realDeltaSeconds;
    ++mPhaseFrames;

    // Held inputs are applied every frame (the pawn composes its control from them): forward thrust, a burst state's
    // translation, a turn's stick or roll (full while a turn starts, centred after)
    const bool bThrusting = mPhase >= ESOLPlayerThrusterPhase::Normal && mPhase <= ESOLPlayerThrusterPhase::CvarOff;
    FVector3d thrust(bThrusting ? (mPhase == ESOLPlayerThrusterPhase::Normal ? PTSMOKE_NORMAL_THRUST : 1.0) : 0.0, 0.0,
        0.0);
    int32 rampAxis = INDEX_NONE;                            // A translation burst state's axis (B6)...
    float rampSign = 0.0f;                                  // ...and its sign
    switch (mPhase)
    {
    case ESOLPlayerThrusterPhase::Reverse:
    case ESOLPlayerThrusterPhase::BurstsOff:
        thrust = FVector3d(-1.0, 0.0, 0.0);
        rampAxis = mPhase == ESOLPlayerThrusterPhase::Reverse ? 0 : INDEX_NONE;
        rampSign = 1.0f;
        break;
    case ESOLPlayerThrusterPhase::StrafeLeft:
        thrust = FVector3d(0.0, -1.0, 0.0);
        rampAxis = 1;
        rampSign = -1.0f;
        break;
    case ESOLPlayerThrusterPhase::StrafeRight:
        thrust = FVector3d(0.0, 1.0, 0.0);
        rampAxis = 1;
        rampSign = 1.0f;
        break;
    case ESOLPlayerThrusterPhase::Up:
        thrust = FVector3d(0.0, 0.0, 1.0);
        rampAxis = 2;
        rampSign = 1.0f;
        break;
    case ESOLPlayerThrusterPhase::Down:
        thrust = FVector3d(0.0, 0.0, -1.0);
        rampAxis = 2;
        rampSign = -1.0f;
        break;
    default:
        break;
    }
    // The manoeuvre profile: a repeating cycle of legs, reverse, strafe left / right, up, down (thrust), then a pitch
    // and a yaw stick each followed by a stopped spin, and a roll and its stop
    const int32 leg = static_cast<int32>(mPhaseTimeS / PTSMOKE_MANOEUVRE_LEG_S) % PTSMOKE_MANOEUVRE_LEGS;
    const bool bManoeuvre = mIsManoeuvre && mPhase == ESOLPlayerThrusterPhase::Profile;
    if (bManoeuvre)
    {
        thrust = leg == 0 ? FVector3d(-1.0, 0.0, 0.0) : leg == 1 ? FVector3d(0.0, -1.0, 0.0)
            : leg == 2 ? FVector3d(0.0, 1.0, 0.0) : leg == 3 ? FVector3d(0.0, 0.0, 1.0)
            : leg == 4 ? FVector3d(0.0, 0.0, -1.0) : FVector3d::ZeroVector;
    }
    pawn.HandleThrust(thrust);
    if (bManoeuvre)
    {
        if (leg == 5 || leg == 7)
        {
            pawn.HandleMouseDelta(leg == 5 ? FVector2d(0.0, PTSMOKE_STICK_PX) : FVector2d(PTSMOKE_STICK_PX, 0.0));
        }
        else
        {
            pawn.HandleRecenterStick();
        }
        pawn.HandleRoll(leg == 9 ? 1.0 : 0.0);
        pawn.HandleStopSpin(leg == 6 || leg == 8 || leg == 10);
    }
    const FSOLBurstInstance frameBursts = pawn.GetPlayerBursts();
    mIsFramePuffing = frameBursts.Reverse != 0.0f || frameBursts.Lateral != 0.0f || frameBursts.Vertical != 0.0f
        || frameBursts.Roll != 0.0f || frameBursts.Pitch != 0.0f || frameBursts.Yaw != 0.0f;

    // B6's ramp sample: the first non-zero value of the state's axis in its sign. The pawn's bursts read here come from
    // the previous frame's universe update, so from the state's second frame on (its first frame's update already
    // flew the new input)
    if (rampAxis != INDEX_NONE && !mIsRampSampled && mPhaseFrames >= 2)
    {
        const float value = PlayerThrusterSmokeBurstField(pawn.GetPlayerBursts(), rampAxis);
        if (value * rampSign > 0.0f)
        {
            mRampFirstValue = value;
            mIsRampSampled = true;
        }
    }

    // sol.ThrusterBursts returns in PitchStart's second frame, a whole frame after the reverse input of BurstsOff was
    // released, so the translation smoother seeds at rest rather than on the reverse burn (a 1.5 G residue takes
    // 0.1 x ln(1.5 / 0.05) = 0.34 s to fall under BURST_MIN_G, about the turn start's 0.35 s check)
    if (mPhase == ESOLPlayerThrusterPhase::PitchStart && mPhaseFrames == 2)
    {
        PlayerThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 1);
    }
    if (mPhase >= ESOLPlayerThrusterPhase::PitchStart && mPhase <= ESOLPlayerThrusterPhase::RollStop)
    {
        if (mPhase == ESOLPlayerThrusterPhase::PitchStart || mPhase == ESOLPlayerThrusterPhase::YawStart)
        {
            pawn.HandleMouseDelta(mPhase == ESOLPlayerThrusterPhase::PitchStart ? FVector2d(0.0, PTSMOKE_STICK_PX)
                : FVector2d(PTSMOKE_STICK_PX, 0.0));
        }
        else
        {
            pawn.HandleRecenterStick();
        }
        pawn.HandleRoll(mPhase == ESOLPlayerThrusterPhase::RollStart ? 1.0 : 0.0);
    }

    // A stop's braking check, mid-state (the state then holds the stop spin until the ship is at rest and quiet)
    if (!mIsMidCheckDone && mPhaseTimeS >= PTSMOKE_TURN_STOP_CHECK_S && (mPhase == ESOLPlayerThrusterPhase::PitchStop
        || mPhase == ESOLPlayerThrusterPhase::YawStop || mPhase == ESOLPlayerThrusterPhase::RollStop))
    {
        mIsMidCheckDone = true;
        const int32 axis = mPhase == ESOLPlayerThrusterPhase::PitchStop ? 4
            : (mPhase == ESOLPlayerThrusterPhase::YawStop ? 5 : 3);
        const double rate = mShips->GetState().AngularVelocityRadPerS[axis - 3];
        CheckBursts(pawn, mPhase == ESOLPlayerThrusterPhase::PitchStop ? TEXT("pitch-stop")
            : (mPhase == ESOLPlayerThrusterPhase::YawStop ? TEXT("yaw-stop") : TEXT("roll-stop")), axis,
            rate > 0.0 ? -1.0f : 1.0f);
    }

    // A screenshot was requested: the state's inputs hold until it is written, then the next state starts
    if (mShotHoldS > 0.0)
    {
        mShotHoldS -= realDeltaSeconds;
        if (mShotHoldS > 0.0)
        {
            return false;
        }
    }
    else
    {
        if (mPhase == ESOLPlayerThrusterPhase::Profile)
        {
            if (!TickProfile(pawn.GetWorld(), realDeltaSeconds))
            {
                return false;
            }
        }
        else if (!IsPhaseDone(mPhase))
        {
            return false;
        }
        ExitPhase(pawn, mPhase);
        if (mShotHoldS > 0.0)
        {
            return false;
        }
    }

    if (mPhase == ESOLPlayerThrusterPhase::Settle && mIsProfile)
    {
        mPhase = ESOLPlayerThrusterPhase::Profile;
    }
    else if (mPhase == ESOLPlayerThrusterPhase::WarRecover || mPhase == ESOLPlayerThrusterPhase::Profile)
    {
        mPhase = ESOLPlayerThrusterPhase::Done;
    }
    else
    {
        mPhase = static_cast<ESOLPlayerThrusterPhase>(static_cast<uint8>(mPhase) + 1);
    }
    mPhaseTimeS = 0.0;
    mPhaseFrames = 0;
    if (mPhase == ESOLPlayerThrusterPhase::Done)
    {
        Finish(pawn);
        return true;
    }
    EnterPhase(pawn, mPhase);
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a state may end now: its time and frames, and for War power the pulse or recovery it waits for
bool FSOLPlayerThrusterSmoke::IsPhaseDone(const ESOLPlayerThrusterPhase phase) const
{
    // The teleport's check is the first sample after it; every other state runs a few frames at least
    if (phase == ESOLPlayerThrusterPhase::TeleportSeed)
    {
        return mPhaseFrames >= 1;
    }
    if (mPhaseFrames < PTSMOKE_MIN_FRAMES)
    {
        return false;
    }
    const double gForward = mShips->GetThrustLocalG().X;
    switch (phase)
    {
    case ESOLPlayerThrusterPhase::Settle:
        return mPhaseTimeS >= PTSMOKE_SETTLE_S;
    case ESOLPlayerThrusterPhase::Boost:
        return mPhaseTimeS >= PTSMOKE_BOOST_S;
    case ESOLPlayerThrusterPhase::LowQuality:
        return mPhaseTimeS >= PTSMOKE_CAMERA_S;
    case ESOLPlayerThrusterPhase::VrLow:
    case ESOLPlayerThrusterPhase::CvarOff:
        return mPhaseTimeS >= PTSMOKE_SWITCH_S;
    case ESOLPlayerThrusterPhase::WarPower:
        return (mPhaseTimeS >= PTSMOKE_STATE_S && gForward > PTSMOKE_WAR_PULSE_G)
            || mPhaseTimeS >= PTSMOKE_WAR_TIMEOUT_S;
    case ESOLPlayerThrusterPhase::WarRecover:
        return (gForward > PTSMOKE_WAR_RECOVER_LOW_G && gForward < PTSMOKE_WAR_RECOVER_HIGH_G)
            || mPhaseTimeS >= PTSMOKE_WAR_TIMEOUT_S;
    case ESOLPlayerThrusterPhase::Reverse:
    case ESOLPlayerThrusterPhase::StrafeLeft:
    case ESOLPlayerThrusterPhase::StrafeRight:
    case ESOLPlayerThrusterPhase::Up:
    case ESOLPlayerThrusterPhase::Down:
    case ESOLPlayerThrusterPhase::BurstsOff:
        return mPhaseTimeS >= PTSMOKE_BURST_STATE_S;
    case ESOLPlayerThrusterPhase::PitchStart:
    case ESOLPlayerThrusterPhase::YawStart:
    case ESOLPlayerThrusterPhase::RollStart:
        return mPhaseTimeS >= PTSMOKE_TURN_START_S;
    case ESOLPlayerThrusterPhase::PitchSteady:
    case ESOLPlayerThrusterPhase::YawSteady:
    case ESOLPlayerThrusterPhase::RollSteady:
        return mPhaseTimeS >= PTSMOKE_TURN_STEADY_S;
    case ESOLPlayerThrusterPhase::PitchStop:
    case ESOLPlayerThrusterPhase::YawStop:
    case ESOLPlayerThrusterPhase::RollStop:
        return mPhaseTimeS >= PTSMOKE_TURN_STOP_S;
    default:
        return mPhaseTimeS >= PTSMOKE_STATE_S;
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs a state's start: manual mode and the camera swing, boost, the overrides, the cvar, the War power order
void FSOLPlayerThrusterSmoke::EnterPhase(ASOLShipPawn& pawn, const ESOLPlayerThrusterPhase phase)
{
    UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster: state %d after %.1f s"), static_cast<int32>(phase), mTotalTimeS);
    mRateAtPhaseStart = mShips->GetState().AngularVelocityRadPerS;
    mIsMidCheckDone = false;
    mRampFirstValue = 0.0f;
    mIsRampSampled = false;
    switch (phase)
    {
    case ESOLPlayerThrusterPhase::BurstsOff:
        PlayerThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 0);
        break;
    case ESOLPlayerThrusterPhase::PitchStart:
        // The stick moves only while mouse steering is on (free-look is off since the chase states)
        if (!pawn.IsSteering())
        {
            pawn.HandleToggleSteer();
            mIsSteerToggled = true;
        }
        break;
    case ESOLPlayerThrusterPhase::PitchStop:
    case ESOLPlayerThrusterPhase::YawStop:
    case ESOLPlayerThrusterPhase::RollStop:
        pawn.HandleStopSpin(true);
        break;
    case ESOLPlayerThrusterPhase::TeleportSeed:
    {
        // A teleport onto the same place with more roll spin: without the re-seed the next sample would puff
        FSOLShipState state = mShips->GetState();
        state.AngularVelocityRadPerS.X += PTSMOKE_TELEPORT_ROLL_RADPS;
        mShips->SetState(state);
        break;
    }
    case ESOLPlayerThrusterPhase::Settle:
        if (mShips->GetFlightMode() != ESOLFlightMode::Manual)
        {
            pawn.HandleToggleAssist();
        }
        pawn.HandleFreeLook(true);
        pawn.HandleMouseDelta(FVector2d(PTSMOKE_SWING_YAW_PX, PTSMOKE_SWING_PITCH_PX));
        break;
    case ESOLPlayerThrusterPhase::Boost:
        pawn.HandleToggleBoost();
        break;
    case ESOLPlayerThrusterPhase::LowQuality:
        pawn.HandleToggleBoost();                           // Boost off again: 3 G
        pawn.HandleFreeLook(false);                         // The chase camera sees the aft faces the light reaches
        pawn.SetPlumeLightOverride(PTSMOKE_LOW_PRESET, false);
        break;
    case ESOLPlayerThrusterPhase::VrLow:
        pawn.SetPlumeLightOverride(PTSMOKE_LOW_PRESET, true);
        break;
    case ESOLPlayerThrusterPhase::CvarOff:
        pawn.SetPlumeLightOverride(INDEX_NONE, false);
        PlayerThrusterSmokeSetCvar(SOL::PLAYER_PLUME_CVAR, 0);
        break;
    case ESOLPlayerThrusterPhase::WarPower:
    case ESOLPlayerThrusterPhase::Profile:
        if (phase == ESOLPlayerThrusterPhase::Profile)
        {
            PlayerThrusterSmokeApplyCommandLineView(pawn.GetWorld());   // The window exists by now
        }
        if (phase == ESOLPlayerThrusterPhase::WarPower)
        {
            pawn.HandleFreeLook(true);
            pawn.HandleMouseDelta(FVector2d(PTSMOKE_SWING_YAW_PX, PTSMOKE_SWING_PITCH_PX));
        }
        if (phase == ESOLPlayerThrusterPhase::Profile && mIsManoeuvre)
        {
            // The manoeuvre flies by hand: the stick moves only while mouse steering is on
            if (!pawn.IsSteering())
            {
                pawn.HandleToggleSteer();
                mIsSteerToggled = true;
            }
        }
        else if (phase == ESOLPlayerThrusterPhase::Profile || !mShips->IsAutopilotWarPower())
        {
            const bool bEngaged = mShips->EngageAutopilot(mMarsIndex, true);
            UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster: War power order to Mars %s"),
                bEngaged ? TEXT("engaged") : TEXT("refused"));
        }
        break;
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs a state's checks (Q1-Q3 and its own band) and its screenshot
void FSOLPlayerThrusterSmoke::ExitPhase(ASOLShipPawn& pawn, const ESOLPlayerThrusterPhase phase)
{
    UWorld* world = pawn.GetWorld();
    const double c3 = SOLThruster::PlumeColourScalar(3.0, false);
    switch (phase)
    {
    case ESOLPlayerThrusterPhase::Idle:
        CheckPlume(pawn, TEXT("idle"), 0.0, SOL::Thruster::PLUME_MIN_G, 0.0, 0.0, false, false);
        CheckBursts(pawn, TEXT("idle"), INDEX_NONE, 0.0f);
        CheckBurstMaterials(pawn);
        TakeShot(world, TEXT("idle"));
        break;
    case ESOLPlayerThrusterPhase::Normal:
        CheckPlume(pawn, TEXT("normal"), 0.8, 1.2, 0.0, 0.0, true, false);
        CheckBursts(pawn, TEXT("normal"), INDEX_NONE, 0.0f);
        TakeShot(world, TEXT("normal"));
        break;
    case ESOLPlayerThrusterPhase::Full:
        CheckPlume(pawn, TEXT("full"), 2.9, 3.1, c3 - 0.05, c3 + 0.05, true, false);
        CheckBursts(pawn, TEXT("full"), INDEX_NONE, 0.0f);
        TakeShot(world, TEXT("full"));
        break;
    case ESOLPlayerThrusterPhase::Boost:
        CheckPlume(pawn, TEXT("boost"), SOL::Thruster::G_REF, 9.1, 1.0, 1.0, true, false);
        CheckBursts(pawn, TEXT("boost"), INDEX_NONE, 0.0f);
        TakeShot(world, TEXT("boost"));
        break;
    case ESOLPlayerThrusterPhase::Reverse:
        CheckBursts(pawn, TEXT("reverse"), 0, 1.0f);
        CheckTranslationRamp(pawn, TEXT("reverse"), 0, 1.0f);
        break;
    case ESOLPlayerThrusterPhase::StrafeLeft:
        CheckBursts(pawn, TEXT("strafe-left"), 1, -1.0f);
        CheckTranslationRamp(pawn, TEXT("strafe-left"), 1, -1.0f);
        break;
    case ESOLPlayerThrusterPhase::StrafeRight:
        CheckBursts(pawn, TEXT("strafe-right"), 1, 1.0f);
        CheckTranslationRamp(pawn, TEXT("strafe-right"), 1, 1.0f);
        break;
    case ESOLPlayerThrusterPhase::Up:
        CheckBursts(pawn, TEXT("up"), 2, 1.0f);
        CheckTranslationRamp(pawn, TEXT("up"), 2, 1.0f);
        break;
    case ESOLPlayerThrusterPhase::Down:
        CheckBursts(pawn, TEXT("down"), 2, -1.0f);
        CheckTranslationRamp(pawn, TEXT("down"), 2, -1.0f);
        break;
    case ESOLPlayerThrusterPhase::BurstsOff:
        CheckBursts(pawn, TEXT("bursts-cvar-off"), INDEX_NONE, 0.0f);   // On again in PitchStart's second frame
        break;
    case ESOLPlayerThrusterPhase::PitchStart:
    case ESOLPlayerThrusterPhase::YawStart:
    case ESOLPlayerThrusterPhase::RollStart:
    {
        // The couple of the turned axis, in the sign of the ship's own angular acceleration over the hold, and the
        // smoothed acceleration near the axis's Q16 reference (the full stick or roll input)
        const int32 rateIndex = phase == ESOLPlayerThrusterPhase::RollStart ? 0
            : (phase == ESOLPlayerThrusterPhase::PitchStart ? 1 : 2);
        const double rateChange = mShips->GetState().AngularVelocityRadPerS[rateIndex] - mRateAtPhaseStart[rateIndex];
        const double reference = rateIndex == 0 ? SOL::Thruster::BURST_ROT_REF_ROLL_RADPS2
            : (rateIndex == 1 ? SOL::Thruster::BURST_ROT_REF_PITCH_RADPS2 : SOL::Thruster::BURST_ROT_REF_YAW_RADPS2);
        const double fraction = FMath::Abs(pawn.GetBurstAngularAccel()[rateIndex]) / reference;
        const TCHAR* name = rateIndex == 0 ? TEXT("roll-start") : (rateIndex == 1 ? TEXT("pitch-start")
            : TEXT("yaw-start"));
        Check(*FString::Printf(TEXT("B3-accel-%s"), name), fraction >= PTSMOKE_ACCEL_LOW
            && fraction <= PTSMOKE_ACCEL_HIGH && FMath::Abs(rateChange) > 0.0, FString::Printf(TEXT("smoothed alpha "
            "%.3f rad/s^2 = %.3f of the %.1f reference (band %.2f-%.2f), rate change %.3f rad/s over %.2f s"),
            pawn.GetBurstAngularAccel()[rateIndex], fraction, reference, PTSMOKE_ACCEL_LOW, PTSMOKE_ACCEL_HIGH,
            rateChange, mPhaseTimeS));
        CheckBursts(pawn, name, 3 + rateIndex, rateChange > 0.0 ? 1.0f : -1.0f);
        break;
    }
    case ESOLPlayerThrusterPhase::PitchSteady:
    case ESOLPlayerThrusterPhase::YawSteady:
    case ESOLPlayerThrusterPhase::RollSteady:
    {
        // A steady spin: turning, no puff
        const int32 rateIndex = phase == ESOLPlayerThrusterPhase::RollSteady ? 0
            : (phase == ESOLPlayerThrusterPhase::PitchSteady ? 1 : 2);
        const double rate = mShips->GetState().AngularVelocityRadPerS[rateIndex];
        const TCHAR* name = rateIndex == 0 ? TEXT("roll-steady") : (rateIndex == 1 ? TEXT("pitch-steady")
            : TEXT("yaw-steady"));
        Check(*FString::Printf(TEXT("B3-spin-%s"), name), FMath::Abs(rate) >= PTSMOKE_MIN_SPIN_RADPS,
            FString::Printf(TEXT("rate %.3f rad/s (at least %.2f)"), rate, PTSMOKE_MIN_SPIN_RADPS));
        CheckBursts(pawn, name, INDEX_NONE, 0.0f);
        break;
    }
    case ESOLPlayerThrusterPhase::TeleportSeed:
    {
        const FVector3f accel = pawn.GetBurstAngularAccel();
        Check(TEXT("B4-teleport-seed"), accel.IsZero(), FString::Printf(TEXT("first sample after a teleport adding "
            "%.2f rad/s of roll: smoothed alpha (%.4f, %.4f, %.4f) rad/s^2 (want exactly 0)"),
            PTSMOKE_TELEPORT_ROLL_RADPS, accel.X, accel.Y, accel.Z));
        CheckBursts(pawn, TEXT("teleport-seed"), INDEX_NONE, 0.0f);
        break;
    }
    case ESOLPlayerThrusterPhase::PitchStop:
    case ESOLPlayerThrusterPhase::YawStop:
        pawn.HandleStopSpin(false);
        break;
    case ESOLPlayerThrusterPhase::RollStop:
        pawn.HandleStopSpin(false);
        if (mIsSteerToggled)
        {
            pawn.HandleToggleSteer();
            mIsSteerToggled = false;
        }
        break;
    case ESOLPlayerThrusterPhase::LowQuality:
        CheckPlume(pawn, TEXT("low-quality"), 2.9, 3.1, c3 - 0.05, c3 + 0.05, false, false);
        TakeShot(world, TEXT("chase-lightoff"));
        break;
    case ESOLPlayerThrusterPhase::VrLow:
        CheckPlume(pawn, TEXT("vr-low"), 2.9, 3.1, c3 - 0.05, c3 + 0.05, true, false);
        TakeShot(world, TEXT("chase-lighton"));
        break;
    case ESOLPlayerThrusterPhase::CvarOff:
    {
        const UStaticMeshComponent* mesh = pawn.GetThrusterMesh();
        const UPointLightComponent* light = pawn.GetPlumeLight();
        Check(TEXT("Q4-cvar-off"), mesh != nullptr && light != nullptr && !mesh->IsVisible() && !light->IsVisible(),
            FString::Printf(TEXT("sol.PlayerPlume 0: mesh %s, light %s"), mesh != nullptr && mesh->IsVisible()
            ? TEXT("visible") : TEXT("hidden"), light != nullptr && light->IsVisible() ? TEXT("visible")
            : TEXT("hidden")));
        PlayerThrusterSmokeSetCvar(SOL::PLAYER_PLUME_CVAR, 1);
        break;
    }
    case ESOLPlayerThrusterPhase::WarPower:
        CheckPlume(pawn, TEXT("war-pulse"), PTSMOKE_WAR_PULSE_G, 9.1, 1.0, 1.0, true, true);
        TakeShot(world, TEXT("warpower"));
        break;
    case ESOLPlayerThrusterPhase::WarRecover:
        CheckPlume(pawn, TEXT("war-recover"), PTSMOKE_WAR_RECOVER_LOW_G, PTSMOKE_WAR_RECOVER_HIGH_G, 1.0, 1.0, true,
            true);
        TakeShot(world, TEXT("warrecover"));
        break;
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Checks Q1 (pushed floats equal the pawn's plume), Q2 (the plume against SOLThruster of the step's forward G), Q3
// (the hull light) and the state's own band of forward G and colour and its light expectation
void FSOLPlayerThrusterSmoke::CheckPlume(ASOLShipPawn& pawn, const TCHAR* state, const double minG, const double maxG,
    const double minC, const double maxC, const bool bExpectLight, const bool bWarPower)
{
    const FSOLPlayerPlume& plume = pawn.GetPlayerPlume();
    const FVector3f thrustG = pawn.GetPlumeThrustG();
    const UStaticMeshComponent* mesh = pawn.GetThrusterMesh();
    const UPointLightComponent* light = pawn.GetPlumeLight();
    const bool bWarFlag = mShips->IsAutopilotWarPower();

    // Q1: the six floats on the mesh against ThrusterCustomData of the pawn's plume, its bursts and the player phase
    namespace P = SOL::ThrusterMaterialParams;
    bool bFloats = mesh != nullptr && mesh->IsVisible();
    float pushed[P::CUSTOM_DATA_FLOATS] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
    float expected[P::CUSTOM_DATA_FLOATS];
    SOLThruster::ThrusterCustomData(plume.Plume, pawn.GetPlayerBursts(),
        static_cast<float>(SOL::Thruster::PLAYER_BURST_PHASE), MakeArrayView(expected));
    if (mesh != nullptr)
    {
        const TArray<float>& data = mesh->GetCustomPrimitiveData().Data;
        for (int32 index = 0; index < P::CUSTOM_DATA_FLOATS; ++index)
        {
            pushed[index] = data.IsValidIndex(index) ? data[index] : 0.0f;
            bFloats &= FMath::IsNearlyEqual(pushed[index], expected[index], PTSMOKE_FLOAT_TOLERANCE);
        }
    }
    Check(*FString::Printf(TEXT("Q1-floats-%s"), state), bFloats, FString::Printf(TEXT("pushed c %.4f b %.4f phase "
        "%.3f jets %.0f %.0f %.0f, computed c %.4f b %.4f phase %.3f jets %.0f %.0f %.0f"), pushed[0], pushed[1],
        pushed[2], pushed[3], pushed[4], pushed[5], expected[0], expected[1], expected[2], expected[3], expected[4],
        expected[5]));

    // Q2: SOLThruster of the step's forward G, and the state's band
    const double g = thrustG.X;
    const double c = SOLThruster::PlumeColourScalar(g, bWarFlag);
    const double b = SOLThruster::PlumeBrightness(g);
    const double lengthM = SOLThruster::PlumeLengthM(SOL::Thruster::PLAYER_HULL_LENGTH_M, g);
    const bool bMatch = FMath::Abs(plume.Plume.Colour - c) <= PTSMOKE_PLUME_TOLERANCE
        && FMath::Abs(plume.Plume.Brightness - b) <= PTSMOKE_PLUME_TOLERANCE
        && FMath::Abs(plume.Plume.LengthM - lengthM) <= PTSMOKE_LENGTH_TOLERANCE;
    const bool bBand = g >= minG && g <= maxG && plume.Plume.Colour >= minC - PTSMOKE_PLUME_TOLERANCE
        && plume.Plume.Colour <= maxC + PTSMOKE_PLUME_TOLERANCE && bWarFlag == bWarPower;
    Check(*FString::Printf(TEXT("Q2-plume-%s"), state), bMatch && bBand, FString::Printf(TEXT("thrust (%.3f, %.3f, "
        "%.3f) G (band %.2f-%.2f), War power %s: c %.4f (expected %.4f, band %.3f-%.3f), b %.4f (%.4f), L %.3f m "
        "(%.3f m)"), thrustG.X, thrustG.Y, thrustG.Z, minG, maxG, bWarFlag ? TEXT("on") : TEXT("off"),
        plume.Plume.Colour, c, minC, maxC, plume.Plume.Brightness, b, plume.Plume.LengthM, lengthM));

    // Q3: the hull light
    const FLinearColor rim = SOLThruster::PlumeLightColour(c);
    const double intensity = bExpectLight ? b * SOL::Thruster::PLAYER_LIGHT_MAX_INTENSITY_CD : 0.0;
    const bool bLightOn = light != nullptr && light->IsVisible();
    const bool bLight = light != nullptr && bLightOn == (bExpectLight && b > 0.0) && (!bLightOn
        || (FMath::Abs(light->Intensity - intensity) <= PTSMOKE_LIGHT_TOLERANCE
        && light->GetLightColor().Equals(rim, PTSMOKE_COLOUR_TOLERANCE)));
    Check(*FString::Printf(TEXT("Q3-light-%s"), state), bLight, FString::Printf(TEXT("light %s (expected %s), %.3f cd "
        "(expected %.3f), colour (%.3f, %.3f, %.3f) (expected (%.3f, %.3f, %.3f)); G vision blend %.3f"),
        bLightOn ? TEXT("on") : TEXT("off"), bExpectLight && b > 0.0 ? TEXT("on") : TEXT("off"),
        light != nullptr ? light->Intensity : 0.0f, intensity, light != nullptr ? light->GetLightColor().R : 0.0f,
        light != nullptr ? light->GetLightColor().G : 0.0f, light != nullptr ? light->GetLightColor().B : 0.0f, rim.R,
        rim.G, rim.B, pawn.GetGVisionBlendWeight()));
}

//////////////////////////////////////////////////////////////////////////
// Checks B1 (the pushed phase and packed jet pairs against the pawn's bursts) and B2 (the expected burst: the axis's
// strength and sign, the other five fields 0, the fired jets equal to the jet table's for that command alone; with no
// axis, every field 0 and no jet). The translation smoother (tau 0.1 s) lets the previous state's command decay under
// BURST_MIN_G within 0.1 x ln(2 / 0.05) = 0.37 s, inside each 0.5 s hold, so the command is alone at the check; the
// ramp itself is B6's (CheckTranslationRamp)
void FSOLPlayerThrusterSmoke::CheckBursts(ASOLShipPawn& pawn, const TCHAR* state, const int32 axis, const float sign)
{
    namespace P = SOL::ThrusterMaterialParams;
    const FSOLBurstInstance& bursts = pawn.GetPlayerBursts();
    const UStaticMeshComponent* mesh = pawn.GetThrusterMesh();

    // B1: the floats on the mesh, unpacked, against the pawn's bursts (12-bit packing)
    FSOLBurstInstance pushed;
    float phase = -1.0f;
    if (mesh != nullptr && mesh->GetCustomPrimitiveData().Data.Num() >= P::CUSTOM_DATA_FLOATS)
    {
        const TArray<float>& data = mesh->GetCustomPrimitiveData().Data;
        const FVector2f x = SOLThruster::UnpackJetPair(data[P::CUSTOM_JETS_X]);
        const FVector2f y = SOLThruster::UnpackJetPair(data[P::CUSTOM_JETS_Y]);
        const FVector2f z = SOLThruster::UnpackJetPair(data[P::CUSTOM_JETS_Z]);
        pushed.Reverse = x.X;
        pushed.Roll = x.Y;
        pushed.Lateral = y.X;
        pushed.Pitch = y.Y;
        pushed.Vertical = z.X;
        pushed.Yaw = z.Y;
        phase = data[P::CUSTOM_BURST_PHASE];
    }
    bool bPacked = phase == static_cast<float>(SOL::Thruster::PLAYER_BURST_PHASE);
    for (int32 field = 0; field < 6; ++field)
    {
        bPacked &= FMath::Abs(PlayerThrusterSmokeBurstField(pushed, field) - PlayerThrusterSmokeBurstField(bursts,
            field)) <= PTSMOKE_PACK_TOLERANCE;
    }
    Check(*FString::Printf(TEXT("B1-pushed-%s"), state), bPacked, FString::Printf(TEXT("phase %.3f (want %.3f); "
        "pushed (R %.3f L %.3f V %.3f | roll %.3f pitch %.3f yaw %.3f), pawn (R %.3f L %.3f V %.3f | roll %.3f pitch "
        "%.3f yaw %.3f)"), phase, SOL::Thruster::PLAYER_BURST_PHASE, pushed.Reverse, pushed.Lateral, pushed.Vertical,
        pushed.Roll, pushed.Pitch, pushed.Yaw, bursts.Reverse, bursts.Lateral, bursts.Vertical, bursts.Roll,
        bursts.Pitch, bursts.Yaw));

    // B2: the command alone on the expected axis, and the jets it fires from the jet table
    FSOLBurstInstance ideal;
    const float fields[] = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f,
        axis == 3 ? sign : 0.0f, axis == 4 ? sign : 0.0f, axis == 5 ? sign : 0.0f };
    ideal.Reverse = fields[0];
    ideal.Lateral = fields[1];
    ideal.Vertical = fields[2];
    ideal.Roll = fields[3];
    ideal.Pitch = fields[4];
    ideal.Yaw = fields[5];
    bool bAxis = true;
    for (int32 field = 0; field < 6; ++field)
    {
        const float value = PlayerThrusterSmokeBurstField(pushed, field);
        bAxis &= field == axis ? value * sign >= PTSMOKE_MIN_PUFF : value == 0.0f;
    }
    const uint32 jets = PlayerThrusterSmokeJetMask(pushed);
    const uint32 wantJets = PlayerThrusterSmokeJetMask(ideal);
    Check(*FString::Printf(TEXT("B2-jets-%s"), state), bAxis && jets == wantJets && (axis == INDEX_NONE) == (jets == 0),
        FString::Printf(TEXT("axis %d sign %+.0f: fired jets 0x%04x (want 0x%04x), step thrust (%.3f, %.3f, %.3f) G, "
        "smoothed alpha (%.3f, %.3f, %.3f) rad/s^2"), axis, sign, jets, wantJets, pawn.GetPlumeThrustG().X,
        pawn.GetPlumeThrustG().Y, pawn.GetPlumeThrustG().Z, pawn.GetBurstAngularAccel().X,
        pawn.GetBurstAngularAccel().Y, pawn.GetBurstAngularAccel().Z));
}

//////////////////////////////////////////////////////////////////////////
// Checks B6 for a translation state: the first non-zero sample of its axis was a smoothed ramp (above 0, under
// PTSMOKE_RAMP_FIRST_MAX) and after the hold the axis is at its steady value (PTSMOKE_STEADY_SIDE for a side or
// vertical burn, at least PTSMOKE_STEADY_REVERSE_MIN for the reverse burn)
void FSOLPlayerThrusterSmoke::CheckTranslationRamp(ASOLShipPawn& pawn, const TCHAR* state, const int32 axis,
    const float sign)
{
    const float first = mRampFirstValue * sign;
    const float steady = PlayerThrusterSmokeBurstField(pawn.GetPlayerBursts(), axis) * sign;
    const bool bRamp = mIsRampSampled && first > 0.0f && first < PTSMOKE_RAMP_FIRST_MAX;
    const bool bSteady = axis == 0 ? steady >= PTSMOKE_STEADY_REVERSE_MIN && steady <= 1.0f
        : FMath::Abs(steady - PTSMOKE_STEADY_SIDE) <= PTSMOKE_PACK_TOLERANCE;
    const FVector3f smoothed = pawn.GetBurstThrustG();
    const FVector3f raw = pawn.GetPlumeThrustG();
    const FString want = axis == 0 ? FString::Printf(TEXT("%.2f-1"), PTSMOKE_STEADY_REVERSE_MIN)
        : FString::Printf(TEXT("%.1f"), PTSMOKE_STEADY_SIDE);
    Check(*FString::Printf(TEXT("B6-ramp-%s"), state), bRamp && bSteady, FString::Printf(TEXT("axis %d sign %+.0f: "
        "first non-zero sample %.4f %s(want above 0 and under %.2f), after %.2f s %.4f (want %s), smoothed thrust "
        "(%.3f, %.3f, %.3f) G, step thrust (%.3f, %.3f, %.3f) G"), axis, sign, first, mIsRampSampled ? TEXT("")
        : TEXT("never seen "), PTSMOKE_RAMP_FIRST_MAX, mPhaseTimeS, steady, *want, smoothed.X, smoothed.Y, smoothed.Z,
        raw.X, raw.Y, raw.Z));
}

//////////////////////////////////////////////////////////////////////////
// Checks that the thruster mesh's Burst and Glow slots hold the pawn's own instances and that those carry
// BurstShapeVector(k) / GlowFadeVector(k) of the applied preset's quality factor (SDD 55 4.6, Q5, Q6)
void FSOLPlayerThrusterSmoke::CheckBurstMaterials(ASOLShipPawn& pawn)
{
    namespace P = SOL::ThrusterMaterialParams;
    const UStaticMeshComponent* mesh = pawn.GetThrusterMesh();
    const UMaterialInstanceDynamic* burst = pawn.GetThrusterBurstMaterial();
    const UMaterialInstanceDynamic* glow = pawn.GetThrusterGlowMaterial();
    const int32 burstSlot = mesh != nullptr ? mesh->GetMaterialIndex(FName(P::SLOT_BURST)) : INDEX_NONE;
    const int32 glowSlot = mesh != nullptr ? mesh->GetMaterialIndex(FName(P::SLOT_GLOW)) : INDEX_NONE;
    const bool bSlots = burst != nullptr && glow != nullptr && burstSlot != INDEX_NONE && glowSlot != INDEX_NONE
        && mesh->GetMaterial(burstSlot) == burst && mesh->GetMaterial(glowSlot) == glow;
    const double k = pawn.GetThrusterQualityScale();
    FLinearColor shape = FLinearColor::Black;
    FLinearColor fade = FLinearColor::Black;
    const bool bRead = burst != nullptr && glow != nullptr
        && burst->GetVectorParameterValue(FHashedMaterialParameterInfo(P::BURST_SHAPE), shape)
        && glow->GetVectorParameterValue(FHashedMaterialParameterInfo(P::GLOW_FADE), fade);
    const FVector4f wantShape = SOLThruster::BurstShapeVector(k);
    const FVector4f wantFade = SOLThruster::GlowFadeVector(k);
    const bool bEdges = bRead && k > 0.0 && shape.B == wantShape.Z && shape.A == wantShape.W && fade.R == wantFade.X
        && fade.G == wantFade.Y;
    Check(TEXT("B5-scaled-materials"), bSlots && bEdges, FString::Printf(TEXT("slots %d / %d on the pawn's instances "
        "%s; at k %.2f burst edges %.2f / %.2f px (want %.2f / %.2f), glow edges %.2f / %.2f px (want %.2f / %.2f)"),
        burstSlot, glowSlot, bSlots ? TEXT("yes") : TEXT("no"), k, shape.B, shape.A, wantShape.Z, wantShape.W, fade.R,
        fade.G, wantFade.X, wantFade.Y));
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the interleaved profile (A = sol.PlayerPlume 1, B = 0, ordered A B B A per pair of pairs) after
// the War power order has flown a while: the switch, a settle, then the window means; true once done
bool FSOLPlayerThrusterSmoke::TickProfile(UWorld* world, const float realDeltaSeconds)
{
    constexpr int32 windows = 2 * PTSMOKE_PROFILE_PAIRS;
    if (mPhaseTimeS < PTSMOKE_PROFILE_WAR_S)
    {
        return false;
    }
    if (mProfileWindow >= windows)
    {
        return true;
    }
    const bool bPlume = (mProfileWindow % 4 == 0) || (mProfileWindow % 4 == 3);
    constexpr int32 start = PTSMOKE_PROFILE_SETTLE_FRAMES;
    constexpr int32 end = start + PTSMOKE_PROFILE_FRAMES;
    if (mProfileFrame == 0)
    {
        PlayerThrusterSmokeSetCvar(SOL::PLAYER_PLUME_CVAR, bPlume ? 1 : 0);
        mSumGpuMs = mSumGameMs = mSumFrameMs = mSumThrustG = 0.0;
        mSumFrames = 0;
        mLitFrames = 0;
        mPuffFrames = 0;
    }
    if (mProfileFrame > start && mProfileFrame <= end)
    {
        const double g = mShips->GetThrustLocalG().X;
        mSumGpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
        mSumGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
        mSumFrameMs += realDeltaSeconds * 1000.0;
        mSumThrustG += g;
        mLitFrames += SOLThruster::PlumeBrightness(g) > 0.0 ? 1 : 0;
        mPuffFrames += mIsFramePuffing ? 1 : 0;
        ++mSumFrames;
    }
    if (mProfileFrame == end)
    {
        FVector2D size(0.0, 0.0);
        if (world->GetGameViewport() != nullptr)
        {
            world->GetGameViewport()->GetViewportSize(size);
        }
        const double frames = FMath::Max(mSumFrames, 1);
        UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster PROFILE window %d %s: viewport %.0fx%.0f gpuMs=%.4f gameMs=%.4f "
            "frameMs=%.3f meanG=%.2f litFrames=%d puffFrames=%d frames=%d"), mProfileWindow,
            bPlume ? TEXT("A") : TEXT("B"), size.X, size.Y, mSumGpuMs / frames, mSumGameMs / frames,
            mSumFrameMs / frames, mSumThrustG / frames, mLitFrames, mPuffFrames, mSumFrames);
        ++mProfileWindow;
        mProfileFrame = 0;
        return mProfileWindow >= windows;
    }
    ++mProfileFrame;
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Logs the SUMMARY line, restores the overrides and takes the closing screenshot (which quits)
void FSOLPlayerThrusterSmoke::Finish(ASOLShipPawn& pawn)
{
    pawn.HandleThrust(FVector3d::ZeroVector);
    pawn.HandleFreeLook(false);
    pawn.HandleRoll(0.0);
    pawn.HandleStopSpin(false);
    if (mIsSteerToggled)
    {
        pawn.HandleToggleSteer();
        mIsSteerToggled = false;
    }
    PlayerThrusterSmokeSetCvar(SOL::THRUSTER_BURSTS_CVAR, 1);
    pawn.SetPlumeLightOverride(INDEX_NONE, false);
    if (mShips.IsValid())
    {
        mShips->DisengageAutopilot();
    }
    PlayerThrusterSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, 1);
    PlayerThrusterSmokeSetCvar(SOL::PLAYER_PLUME_CVAR, 1);
    UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster SUMMARY: complete after %.1f s, %d/%d checks run passed%s"),
        mTotalTimeS, mChecksPassed, mChecksRun, mChecksPassed == mChecksRun && (mChecksRun > 0 || mIsProfile)
        ? TEXT("") : TEXT(" (FAILURES)"));
    if (ASOLGameMode* gameMode = pawn.GetWorld()->GetAuthGameMode<ASOLGameMode>())
    {
        gameMode->TakeSmokeScreenshot();
    }
}

//////////////////////////////////////////////////////////////////////////
// Requests a screenshot with the HUD named PlayerThruster_<width>x<height>_<name>.png
void FSOLPlayerThrusterSmoke::TakeShot(UWorld* world, const TCHAR* name)
{
    FVector2D size(0.0, 0.0);
    if (world->GetGameViewport() != nullptr)
    {
        world->GetGameViewport()->GetViewportSize(size);
    }
    const FString path = FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(
        TEXT("PlayerThruster_%dx%d_%s.png"), FMath::RoundToInt32(size.X), FMath::RoundToInt32(size.Y), name));
    FScreenshotRequest::RequestScreenshot(path, true, false);
    UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster: screenshot %s"), *path);
    mShotHoldS = PTSMOKE_SHOT_HOLD_S;
}

//////////////////////////////////////////////////////////////////////////
// Logs one check with its verdict and counts it
void FSOLPlayerThrusterSmoke::Check(const TCHAR* label, const bool bPassed, const FString& detail)
{
    ++mChecksRun;
    mChecksPassed += bPassed ? 1 : 0;
    UE_LOG(LogSOL, Log, TEXT("SmokePlayerThruster CHECK %-22s %s: %s"), label, bPassed ? TEXT("PASS") : TEXT("FAIL"),
        *detail);
}
