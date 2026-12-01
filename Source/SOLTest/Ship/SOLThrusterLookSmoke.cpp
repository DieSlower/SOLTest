/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Ship/SOLThrusterLookSmoke.h"

#include "Flight/SOLFlightMode.h"
#include "Flight/SOLShipState.h"
#include "Game/SOLGameMode.h"
#include "Menu/SOLSettingsSubsystem.h"
#include "Npc/SOLNpcRail.h"
#include "Npc/SOLNpcScaleMath.h"
#include "Npc/SOLNpcSubsystem.h"
#include "Npc/SOLNpcTierProcessor.h"
#include "OrbitLines/SOLOrbitLineVisuals.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "Traffic/SOLLaneNetworkMath.h"
#include "Traffic/SOLLaneTrafficMath.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"
#include "Visuals/SOLBodyVisuals.h"
#include "Visuals/SOLThrusterMath.h"

#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/MeshComponent.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
    constexpr double LOOK_START_SETTLE_S = 4.0;          // The battles settle after the population is built
    constexpr double LOOK_WAIT_TIMEOUT_S = 120.0;        // The start waits at most this for the population
    constexpr int32 LOOK_NPC_COUNT = 1000000;            // NPC sections: the population (SDD 51 section 4.12)
    constexpr float LOOK_PICK_MIN_PUFF = 0.3f;           // NPC rides: the summed burst commands of a puffing ship
    constexpr double LOOK_STICK_PX = 4000.0;             // Mouse delta per frame: past the stick's radius (full)
    constexpr double LOOK_UMBRA_DEPTH_M = 3.0e7;         // Eclipse: this far behind Earth's centre, inside the umbra
    constexpr double LOOK_NOSE_M = 15.0;                 // NPC hull half length (the 30 m placeholder hull)
    constexpr double LOOK_PLAYER_NOSE_M = 10.0;          // Player hull half length
    constexpr double LOOK_VERTICAL_COS = 0.9;            // A camera offset this vertical takes the nose as its up hint
    constexpr double LOOK_MAX_PICK_M = 20000.0;          // NPC pick: nearest ship within this
    constexpr double LOOK_FOCAL_REF_PX = 960.0;          // Reference focal length at 1080p (SDD 55 4.6)
    constexpr double LOOK_TOP_MARKER_M = 8.0;            // LOOKPOSE: the top marker this far above the hull centre
    constexpr double LOOK_GAS_TIP_M = 4.0;               // LOOKPOSE: a fired jet's gas tip this far along its gas
    constexpr float LOOK_JET_LOG_MIN = 0.05f;            // LOOKPOSE: jets logged from this intensity
    constexpr double LOOK_UTURN_LEAD_MIN_S = 1.5;        // U-turn pick: the turn starts at least this far ahead...
    constexpr double LOOK_UTURN_LEAD_MAX_S = 4.0;        // ...and at most this far
    constexpr double LOOK_UTURN_LEAD_STEP_S = 0.5;       // ...sampled at this step

    //////////////////////////////////////////////////////////////////////////
    // Sets an integer console variable by code; logs a missing one
    void LookSetCvar(const TCHAR* name, const int32 value)
    {
        if (IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name))
        {
            cvar->Set(value, ECVF_SetByCode);
            return;
        }
        UE_LOG(LogSOL, Warning, TEXT("SmokeThrusterLook: console variable %s not found"), name);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns an integer console variable's value, or INDEX_NONE for a missing one
    int32 LookGetCvar(const TCHAR* name)
    {
        const IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name);
        return cvar != nullptr ? cvar->GetInt() : INDEX_NONE;
    }
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems, applies the in-memory overrides and builds the section's scenes
void FSOLThrusterLookSmoke::Start(ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    mNpcs = world->GetSubsystem<USOLNpcSubsystem>();
    mAnchor = world->GetSubsystem<USOLAnchorSubsystem>();
    mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_THRUSTER_LOOK_DIR, mDir);
    FString part(TEXT("player"));
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_THRUSTER_LOOK_PART, part);

    // The quality preset in memory only: this flag runs on the smoke slot, so the shutdown writes never reach the
    // player's settings or GameUserSettings
    USOLSettingsSubsystem* settings = USOLSettingsSubsystem::Get(world);
    int32 preset = INDEX_NONE;
    if (settings != nullptr
        && FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_THRUSTER_LOOK_QUALITY, preset))
    {
        SOLSettingsModel::FSettingsValues values = settings->GetLiveValues();
        values.QualityPreset = preset;
        settings->SetPendingValues(values);
        settings->ApplyPending();
    }
    mQualityPreset = settings != nullptr ? settings->GetSavedValues().QualityPreset : INDEX_NONE;
    mQualityScale = SOLLaneNetwork::LaneTunnelQualityScale(mQualityPreset);

    // Overrides in memory only: no space dust, no orbit lines, the plumes and bursts on
    const ASOLGameMode* gameMode = world->GetAuthGameMode<ASOLGameMode>();
    mOrbitLines = gameMode != nullptr ? gameMode->GetOrbitLineVisuals() : nullptr;
    if (mOrbitLines.IsValid())
    {
        mOrbitLines->BeginVerificationOverride();
        mOrbitLines->SetLinesEnabled(false);
    }
    LookSetCvar(SOL::SpaceDust::CVAR_ENABLED, 0);
    LookSetCvar(SOL::PLAYER_PLUME_CVAR, 1);
    LookSetCvar(SOL::THRUSTER_BURSTS_CVAR, 1);
    if (part == TEXT("switch"))
    {
        // A dark background for the glow: no lane lines or tunnels behind the dolly target (restored at Finish)
        mLaneCvarBefore = LookGetCvar(SOL::NPC_LANE_CVAR);
        mTunnelCvarBefore = LookGetCvar(SOL::NPC_TUNNEL_CVAR);
        LookSetCvar(SOL::NPC_LANE_CVAR, 0);
        LookSetCvar(SOL::NPC_TUNNEL_CVAR, 0);
    }

    // Manual mode (no assist braking) and mouse steering (the stick turns the ship)
    if (mShips.IsValid() && mShips->GetFlightMode() != ESOLFlightMode::Manual)
    {
        pawn.HandleToggleAssist();
    }
    if (!pawn.IsSteering())
    {
        pawn.HandleToggleSteer();
        mIsSteerToggled = true;
    }
    // The NPC sections need the population (1M, as the NPC thruster smoke; session-only, never saved)
    if (part != TEXT("player") && part != TEXT("eclipse") && part != TEXT("spot") && mNpcs.IsValid()
        && mNpcs->GetRequestedCount() == 0)
    {
        mNpcs->RequestNpcCount(LOOK_NPC_COUNT);
    }
    if (part == TEXT("player") || part == TEXT("eclipse") || part == TEXT("spot"))
    {
        mPopulatedAtS = 0.0;                                // The player sections do not wait for NPCs
    }
    BuildScenes(part);
    UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: part %s, %d scenes, folder %s, preset %d (k %.3g)"), *part,
        mScenes.Num(), *mDir, mQualityPreset, mQualityScale);
}

//////////////////////////////////////////////////////////////////////////
// Builds the scenes of the -SOLThrusterLookPart= section
void FSOLThrusterLookSmoke::BuildScenes(const FString& part)
{
    // Adds one player thrust scene
    auto thrust = [this](const TCHAR* name, const FVector3d& cameraM, const FVector3d& command, const bool bEclipse)
    {
        FSOLLookScene& scene = mScenes.AddDefaulted_GetRef();
        scene.Name = name;
        scene.Action = ESOLLookAction::Thrust;
        scene.CameraOffsetM = cameraM;
        scene.Command = command;
        scene.bEclipse = bEclipse;
        scene.PreS = bEclipse ? 3.0 : 0.8;
    };
    // Adds one player turn scene (start, steady spin, stop)
    auto turn = [this](const TCHAR* name, const FVector3d& cameraM, const FVector3d& stick, const bool bRoll)
    {
        FSOLLookScene& scene = mScenes.AddDefaulted_GetRef();
        scene.Name = name;
        scene.Action = bRoll ? ESOLLookAction::TurnRoll : ESOLLookAction::TurnStick;
        scene.CameraOffsetM = cameraM;
        scene.Command = stick;
        scene.HoldS = 0.35;
        scene.SteadyS = 0.5;
        scene.TailS = 1.2;
    };
    // Adds one NPC ride scene
    auto ride = [this](const TCHAR* name, const int32 faction, const double rideM, const double endM, const uint8 rig,
        const double holdS, const int32 stride) -> FSOLLookScene&
    {
        FSOLLookScene& scene = mScenes.AddDefaulted_GetRef();
        scene.Name = name;
        scene.Action = rideM == endM ? ESOLLookAction::NpcRide : ESOLLookAction::NpcDolly;
        scene.Faction = faction;
        scene.RideM = rideM;
        scene.RideEndM = endM;
        scene.Rig = rig;
        scene.PreS = 1.0;
        scene.HoldS = holdS;
        scene.TailS = 0.0;
        scene.Stride = stride;
        return scene;
    };

    if (part == TEXT("player"))
    {
        thrust(TEXT("chase_reverse"), FVector3d::ZeroVector, FVector3d(-1.0, 0.0, 0.0), false);
        thrust(TEXT("reverse"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), false);
        thrust(TEXT("strafe_left"), FVector3d(14.0, 0.0, 30.0), FVector3d(0.0, -1.0, 0.0), false);
        thrust(TEXT("strafe_right"), FVector3d(14.0, 0.0, 30.0), FVector3d(0.0, 1.0, 0.0), false);
        thrust(TEXT("up"), FVector3d(0.0, -30.0, 2.0), FVector3d(0.0, 0.0, 1.0), false);
        thrust(TEXT("down"), FVector3d(0.0, -30.0, 2.0), FVector3d(0.0, 0.0, -1.0), false);
        thrust(TEXT("wingroot_strafe"), FVector3d(4.0, -16.0, 6.0), FVector3d(0.0, 1.0, 0.0), false);
        turn(TEXT("pitch"), FVector3d(0.0, -32.0, 4.0), FVector3d(0.0, 1.0, 0.0), false);
        turn(TEXT("yaw"), FVector3d(6.0, 0.0, 32.0), FVector3d(1.0, 0.0, 0.0), false);
        turn(TEXT("roll"), FVector3d(32.0, 0.0, 4.0), FVector3d::ZeroVector, true);
    }
    else if (part == TEXT("spot"))
    {
        thrust(TEXT("reverse"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), false);
        thrust(TEXT("strafe_right"), FVector3d(14.0, 0.0, 30.0), FVector3d(0.0, 1.0, 0.0), false);
    }
    else if (part == TEXT("eclipse"))
    {
        // The lit reference, then the same reverse puff in the umbra at three ambient floors (one teleport, the same
        // spot and exposure history), then the default floor again
        thrust(TEXT("lit_reverse"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), false);
        mScenes.Last().Ambient = static_cast<float>(SOL::Thruster::BURST_AMBIENT_FLOOR);
        thrust(TEXT("lit_strafe"), FVector3d(14.0, 0.0, 30.0), FVector3d(0.0, 1.0, 0.0), false);
        thrust(TEXT("shadow_reverse_a010"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), true);
        mScenes.Last().Ambient = 0.1f;
        thrust(TEXT("shadow_reverse_a025"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), false);
        mScenes.Last().Ambient = 0.25f;
        thrust(TEXT("shadow_reverse_a040"), FVector3d(22.0, -22.0, 8.0), FVector3d(-1.0, 0.0, 0.0), false);
        mScenes.Last().Ambient = 0.4f;
        thrust(TEXT("shadow_strafe"), FVector3d(14.0, 0.0, 30.0), FVector3d(0.0, 1.0, 0.0), false);
        mScenes.Last().Ambient = static_cast<float>(SOL::Thruster::BURST_AMBIENT_FLOOR);
    }
    else if (part == TEXT("npc"))
    {
        // The rotation sense on screen: a yaw from above, a pitch from the side, a roll from ahead (the box shows roll)
        ride(TEXT("npc_cone_above"), 0, 110.0, 110.0, 0, 5.0, 2);
        ride(TEXT("npc_cone_side"), 0, 110.0, 110.0, 2, 4.0, 2);
        ride(TEXT("npc_box_close"), 1, 75.0, 75.0, 1, 3.0, 2);
        ride(TEXT("npc_box_above"), 1, 90.0, 90.0, 0, 4.0, 2);
        ride(TEXT("npc_box_nose"), 1, 90.0, 90.0, 3, 4.0, 2);
    }
    else if (part == TEXT("uturn"))
    {
        FSOLLookScene& scene = ride(TEXT("uturn"), 0, 150.0, 150.0, 0, 9.0, 3);
        scene.bUTurn = true;
        scene.PreS = 1.5;
    }
    else if (part == TEXT("switch"))
    {
        // The hull switch at f 960 px: the 30 m hull at 4 k px; the dolly runs from 0.7 to 1.4 times that distance,
        // every frame shot so the tier change is caught
        const double switchM = LOOK_FOCAL_REF_PX * 2.0 * LOOK_NOSE_M / (4.0 * mQualityScale);
        ride(TEXT("switch_dolly"), 0, 0.7 * switchM, 1.4 * switchM, 1, 5.0, 1);
    }
    else
    {
        FSOLLookScene& scene = mScenes.AddDefaulted_GetRef();
        scene.Name = TEXT("battle");
        scene.Action = ESOLLookAction::Still;
        scene.PreS = 2.0;
        scene.HoldS = 0.4;
        scene.TailS = 0.0;
        scene.Stride = 6;
        ride(TEXT("battle_inside"), 0, 260.0, 260.0, 1, 1.5, 6);
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script; returns true once it has finished
bool FSOLThrusterLookSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    if (mIsDone)
    {
        return true;
    }
    mTotalTimeS += realDeltaSeconds;
    if (mScene == INDEX_NONE)
    {
        // The start settle: the population built (the battles exist), then a few seconds more for them to fight
        pawn.HandleRecenterStick();
        const bool bPopulated = mNpcs.IsValid() && mNpcs->GetRails().Num() >= FMath::Max(mNpcs->GetRequestedCount(), 1)
            && mNpcs->GetGroups().LaneCount > 0;
        if (bPopulated && mPopulatedAtS < 0.0)
        {
            mPopulatedAtS = mTotalTimeS;
        }
        if ((mPopulatedAtS < 0.0 || mTotalTimeS < mPopulatedAtS + LOOK_START_SETTLE_S)
            && mTotalTimeS < LOOK_WAIT_TIMEOUT_S)
        {
            return false;
        }
        mScene = 0;
        EnterScene(pawn);
    }
    if (!mScenes.IsValidIndex(mScene) || !mShips.IsValid())
    {
        Finish(pawn);
        return true;
    }
    mSceneTimeS += realDeltaSeconds;
    ++mSceneFrames;
    ApplyInputs(pawn);

    // Capture from the hold's start to the scene's end, every Stride frames, one request at a time
    const FSOLLookScene& scene = mScenes[mScene];
    const double captureStartS = scene.PreS;
    const double endS = scene.PreS + scene.HoldS + scene.SteadyS + scene.TailS;
    bool bShot = false;
    if (mSceneTimeS >= captureStartS - 0.1 && mSceneFrames % FMath::Max(1, scene.Stride) == 0
        && !FScreenshotRequest::IsScreenshotRequested())
    {
        TakeShot(pawn);
        bShot = true;
    }
    // The rides log the target's pose every frame of the capture window (the rotation sense and the glow switch)
    if ((scene.Action == ESOLLookAction::NpcRide || scene.Action == ESOLLookAction::NpcDolly)
        && mSceneTimeS >= captureStartS - 0.1)
    {
        LogPose(pawn, bShot);
    }
    if (mSceneTimeS < endS)
    {
        return false;
    }

    // The next scene: release everything first
    pawn.HandleThrust(FVector3d::ZeroVector);
    pawn.HandleRoll(0.0);
    pawn.HandleStopSpin(false);
    pawn.HandleRecenterStick();
    ++mScene;
    if (!mScenes.IsValidIndex(mScene))
    {
        Finish(pawn);
        return true;
    }
    EnterScene(pawn);
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Starts a scene: the camera rig, the NPC pick, the eclipse teleport
void FSOLThrusterLookSmoke::EnterScene(ASOLShipPawn& pawn)
{
    const FSOLLookScene& scene = mScenes[mScene];
    mSceneTimeS = 0.0;
    mSceneFrames = 0;
    mShotIndex = 0;
    const bool bNpc = scene.Action == ESOLLookAction::NpcRide || scene.Action == ESOLLookAction::NpcDolly;
    pawn.SetActorHiddenInGame(bNpc);

    // Eclipse: behind Earth's centre, away from the Sun, keeping the ship's velocity and attitude
    if (scene.bEclipse && mRegistry.IsValid())
    {
        const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
        const int32 earth = registry.FindByName(FName(SOL::BodyNames::EARTH));
        const int32 sun = registry.FindByName(FName(SOL::BodyNames::SUN));
        if (earth != INDEX_NONE && sun != INDEX_NONE)
        {
            const FVector3d earthM = registry.GetPositionM(earth);
            const FVector3d toSun = (registry.GetPositionM(sun) - earthM).GetSafeNormal();
            FSOLShipState state = mShips->GetState();
            state.PositionM = SOLRender::EclipticToUnreal(earthM - toSun * LOOK_UMBRA_DEPTH_M);
            state.AngularVelocityRadPerS = FVector3d::ZeroVector;
            mShips->SetState(state);
        }
    }

    if (scene.Ambient >= 0.0f)
    {
        mAmbientReadBack = ApplyAmbient(pawn, scene.Ambient);
    }

    if (bNpc)
    {
        // The nearest Full AI hull of the faction (or a lane ship entering a U-turn); the camera direction and up are
        // fixed for the whole scene
        mHasTargetPrev = false;
        if (scene.bUTurn)
        {
            mTargetNpc = PickUTurn();
            AimRide(INDEX_NONE);
        }
        else
        {
            const int32 cpu = PickNpc(scene.Faction);
            int32 tiers[3] = { 0, 0, 0 };
            for (const FSOLNpcCpuShip& ship : mNpcs->GetCpuShips())
            {
                tiers[FMath::Min<int32>(ship.AiTier, 2)] += ship.bFlameData
                    && ship.RenderTier != static_cast<uint8>(SOLNpcScale::ERenderTier::Point) ? 1 : 0;
            }
            UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: %d CPU ships, hull ships with flame data per AI tier %d / %d "
                "/ %d, pick %d"), mNpcs->GetCpuShips().Num(), tiers[0], tiers[1], tiers[2], cpu);
            mTargetNpc = cpu != INDEX_NONE ? mNpcs->GetCpuShips()[cpu].NpcIndex : INDEX_NONE;
            AimRide(cpu);
        }
        SetCameraRig(pawn, FVector3d(0.0, 0.0, 0.0001));
        PinRide(scene.RideM);
    }
    else if (scene.Action != ESOLLookAction::Still)
    {
        SetCameraRig(pawn, scene.CameraOffsetM);
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: scene %s at %.1f s (target NPC %d)"), *scene.Name, mTotalTimeS,
        mTargetNpc);
}

//////////////////////////////////////////////////////////////////////////
// Applies the scene's held inputs for this frame
void FSOLThrusterLookSmoke::ApplyInputs(ASOLShipPawn& pawn)
{
    const FSOLLookScene& scene = mScenes[mScene];
    const double t = mSceneTimeS - scene.PreS;
    const bool bHold = t >= 0.0 && t < scene.HoldS;
    const bool bTail = t >= scene.HoldS + scene.SteadyS;
    switch (scene.Action)
    {
    case ESOLLookAction::Thrust:
        pawn.HandleThrust(bHold ? scene.Command : FVector3d::ZeroVector);
        pawn.HandleRecenterStick();
        break;
    case ESOLLookAction::TurnStick:
        pawn.HandleThrust(FVector3d::ZeroVector);
        if (bHold)
        {
            pawn.HandleMouseDelta(FVector2d(scene.Command.X, scene.Command.Y) * LOOK_STICK_PX);
        }
        else
        {
            pawn.HandleRecenterStick();
        }
        pawn.HandleStopSpin(bTail);
        break;
    case ESOLLookAction::TurnRoll:
        pawn.HandleThrust(FVector3d::ZeroVector);
        pawn.HandleRecenterStick();
        pawn.HandleRoll(bHold ? 1.0 : 0.0);
        pawn.HandleStopSpin(bTail);
        break;
    case ESOLLookAction::NpcRide:
    case ESOLLookAction::NpcDolly:
    {
        pawn.HandleThrust(FVector3d::ZeroVector);
        pawn.HandleRecenterStick();

        // A battle target that died (hidden) or left the CPU set is replaced by the nearest puffing one
        const int32 cpu = FindCpuShip(mTargetNpc);
        if (!scene.bUTurn && (cpu == INDEX_NONE || mNpcs->GetCpuShips()[cpu].bHidden != 0))
        {
            const int32 lost = mTargetNpc;
            mTargetNpc = INDEX_NONE;
            const int32 pick = PickNpc(scene.Faction);
            if (pick != INDEX_NONE)
            {
                mTargetNpc = mNpcs->GetCpuShips()[pick].NpcIndex;
                mHasTargetPrev = false;
                AimRide(pick);
                ++mRepicks;
                UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: target %d hidden or lost at %.2f s, re-picked %d"), lost,
                    t, mTargetNpc);
            }
            else
            {
                mTargetNpc = lost;
            }
        }
        const double alpha = scene.HoldS > 0.0 ? FMath::Clamp(t / scene.HoldS, 0.0, 1.0) : 0.0;
        PinRide(FMath::Lerp(scene.RideM, scene.RideEndM, alpha));
        break;
    }
    default:
        pawn.HandleThrust(FVector3d::ZeroVector);
        pawn.HandleRecenterStick();
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Pins the player ship beside the ride target (fixed orientation, the target's velocity)
void FSOLThrusterLookSmoke::PinRide(const double distanceM)
{
    // A ship not yet in the CPU set (the U-turn target before the teleport) is placed from its rail
    const int32 cpu = FindCpuShip(mTargetNpc);
    const TConstArrayView<FSOLNpcRail> rails = mNpcs.IsValid() ? mNpcs->GetRails() : TConstArrayView<FSOLNpcRail>();
    if ((cpu == INDEX_NONE && !rails.IsValidIndex(mTargetNpc)) || !mShips.IsValid())
    {
        return;
    }
    const FVector3d targetM = cpu != INDEX_NONE ? mNpcs->GetCpuShips()[cpu].PositionM
        : SOLNpcRail::EvaluateM(rails[mTargetNpc], mNpcs->GetRailFrame());
    // The target's velocity over the rail time it actually moved (the frame times differ while screenshots are
    // taken, so this frame's delta would misjudge last frame's step); the step after this pin moves both by it
    const double railS = mNpcs->GetRailFrame().RailTimeS;
    FSOLShipState state = mShips->GetState();
    if (mHasTargetPrev && railS > mTargetPrevRailS)
    {
        state.VelocityMps = SOLRender::EclipticToUnreal((targetM - mTargetPrevM) / (railS - mTargetPrevRailS));
    }
    else if (!mHasTargetPrev && rails.IsValidIndex(mTargetNpc))
    {
        state.VelocityMps = mShips->GetReferenceVelocityMps() + SOLRender::EclipticToUnreal(
            SOLNpcRail::VelocityMps(rails[mTargetNpc], mNpcs->GetRailFrame()));
    }
    if (!mHasTargetPrev || railS > mTargetPrevRailS)
    {
        mTargetPrevM = targetM;
        mTargetPrevRailS = railS;
        mHasTargetPrev = true;
    }
    state.PositionM = SOLRender::EclipticToUnreal(targetM + mRideDir * distanceM);
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    state.Orientation = UE::Math::TRotationMatrix<double>::MakeFromXZ(SOLRender::EclipticToUnreal(-mRideDir),
        SOLRender::EclipticToUnreal(mRideUp)).ToQuat();
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Places the camera in the arm frame (folded arm) looking at the ship's centre; the default chase rig when zero
void FSOLThrusterLookSmoke::SetCameraRig(ASOLShipPawn& pawn, const FVector3d& offsetM) const
{
    USpringArmComponent* arm = pawn.FindComponentByClass<USpringArmComponent>();
    UCameraComponent* camera = pawn.FindComponentByClass<UCameraComponent>();
    if (arm == nullptr || camera == nullptr)
    {
        return;
    }
    if (offsetM.IsZero())
    {
        arm->TargetArmLength = SOL::SHIP_CAMERA_ARM_LENGTH_CM;
        arm->SocketOffset = FVector(0.0, 0.0, SOL::SHIP_CAMERA_HEIGHT_CM);
        camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
        return;
    }
    arm->TargetArmLength = 0.0f;
    arm->SocketOffset = FVector::ZeroVector;
    const FVector offsetCm = FVector(offsetM * SOL::METERS_TO_CM);
    if (offsetM.Size() < 1.0)
    {
        // The NPC rides: at the ship's centre, looking along the ship (the hidden ship faces the target)
        camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
        return;
    }
    const FVector look = (-offsetCm).GetSafeNormal();
    const FVector upHint = FMath::Abs(look.Z) > LOOK_VERTICAL_COS ? FVector::ForwardVector : FVector::UpVector;
    camera->SetRelativeLocationAndRotation(offsetCm, FRotationMatrix::MakeFromXZ(look, upHint).Rotator());
}

//////////////////////////////////////////////////////////////////////////
// Requests one HUD-free screenshot into the look folder and logs its LOOKSHOT line
void FSOLThrusterLookSmoke::TakeShot(ASOLShipPawn& pawn)
{
    const FSOLLookScene& scene = mScenes[mScene];
    if (mDir.IsEmpty())
    {
        return;
    }
    const FString path = FPaths::ConvertRelativePathToFull(mDir / FString::Printf(TEXT("%s_%03d.png"), *scene.Name,
        mShotIndex));
    FScreenshotRequest::RequestScreenshot(path, false, false);
    ++mShotIndex;
    ++mShotsTaken;

    // Ground truth for the crops: the bursts and the target's centre, nose and tail on screen
    FSOLBurstInstance bursts = pawn.GetPlayerBursts();
    FVector2D centrePx(-1.0, -1.0);
    FVector2D nosePx(-1.0, -1.0);
    FVector2D tailPx(-1.0, -1.0);
    int32 renderTier = -1;
    int32 aiTier = -1;
    const int32 cpu = FindCpuShip(mTargetNpc);
    const bool bNpc = scene.Action == ESOLLookAction::NpcRide || scene.Action == ESOLLookAction::NpcDolly;
    double distanceM = 0.0;
    if (bNpc && cpu != INDEX_NONE)
    {
        const FSOLNpcCpuShip& ship = mNpcs->GetCpuShips()[cpu];
        bursts = ship.BurstCommands;
        renderTier = ship.RenderTier;
        aiTier = ship.AiTier;
        const FVector3d heading = FVector3d(ship.HeadingDirection);
        Project(pawn, ship.PositionM, centrePx);
        Project(pawn, ship.PositionM + heading * LOOK_NOSE_M, nosePx);
        Project(pawn, ship.PositionM - heading * LOOK_NOSE_M, tailPx);
        distanceM = (ship.PositionM - mAnchor->GetViewpointM()).Size();
    }
    else
    {
        const FVector shipCm = pawn.GetActorLocation();
        const FVector noseCm = pawn.GetActorForwardVector() * (LOOK_PLAYER_NOSE_M * SOL::METERS_TO_CM);
        ProjectRender(pawn, shipCm, centrePx);
        ProjectRender(pawn, shipCm + noseCm, nosePx);
        ProjectRender(pawn, shipCm - noseCm, tailPx);
    }
    // The hull-drawn NPCs puffing this frame (the battle's overdraw)
    int32 puffing = 0;
    if (mNpcs.IsValid())
    {
        const float minImpulse = static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE);
        for (const FSOLNpcCpuShip& ship : mNpcs->GetCpuShips())
        {
            puffing += ship.bHidden == 0 && ship.RenderTier != static_cast<uint8>(SOLNpcScale::ERenderTier::Point)
                && SOLThruster::MaxJetIntensity(ship.BurstCommands, minImpulse) > 0.0f ? 1 : 0;
        }
    }
    UE_LOG(LogSOL, Log, TEXT("LOOKSHOT %s scene=%s i=%d t=%.3f world=%.3f dt=%.4f bursts=%.3f,%.3f,%.3f,%.3f,%.3f,%.3f "
        "centre=%.1f,%.1f nose=%.1f,%.1f tail=%.1f,%.1f tier=%d ai=%d dist=%.1f k=%.3g preset=%d sun=%.3f amb=%.3f "
        "puffing=%d"),
        *FPaths::GetCleanFilename(path), *scene.Name, mShotIndex - 1, mSceneTimeS - scene.PreS,
        pawn.GetWorld()->GetTimeSeconds(), FApp::GetDeltaTime(), bursts.Reverse, bursts.Lateral, bursts.Vertical,
        bursts.Roll, bursts.Pitch, bursts.Yaw, centrePx.X, centrePx.Y, nosePx.X, nosePx.Y, tailPx.X, tailPx.Y,
        renderTier, aiTier, distanceM, mQualityScale, mQualityPreset, SunTransmittance(pawn), mAmbientReadBack,
        puffing);
}

//////////////////////////////////////////////////////////////////////////
// Returns the nearest live hull-drawn Full AI ship of a faction with flame data, or INDEX_NONE (CPU ship index)
int32 FSOLThrusterLookSmoke::PickNpc(const int32 faction) const
{
    if (!mNpcs.IsValid() || !mAnchor.IsValid())
    {
        return INDEX_NONE;
    }
    const TConstArrayView<FSOLNpcCpuShip> ships = mNpcs->GetCpuShips();
    const FVector3d viewpointM = mAnchor->GetViewpointM();
    int32 best = INDEX_NONE;
    double bestM = LOOK_MAX_PICK_M;
    for (int32 index = 0; index < ships.Num(); ++index)
    {
        // A ride wants a hull-drawn ship that puffs now; the dolly any Full AI ship (on Low the battles start as dots)
        const FSOLNpcCpuShip& ship = ships[index];
        const bool bDolly = mScenes.IsValidIndex(mScene) && mScenes[mScene].Action == ESOLLookAction::NpcDolly;
        const FSOLBurstInstance& b = ship.BurstCommands;
        const bool bPuffs = FMath::Abs(b.Reverse) + FMath::Abs(b.Lateral) + FMath::Abs(b.Vertical) + FMath::Abs(b.Roll)
            + FMath::Abs(b.Pitch) + FMath::Abs(b.Yaw) > LOOK_PICK_MIN_PUFF;
        if (ship.bHidden || ship.Faction != faction || ship.AiTier != static_cast<uint8>(SOLNpcScale::EAiTier::Full)
            || ship.NpcIndex == mTargetNpc || (!bDolly && (!ship.bFlameData || !bPuffs
            || ship.RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Point))))
        {
            continue;
        }
        // The dolly prefers a ship burning its main engine (a glow to watch through the switch)
        double distanceM = (ship.PositionM - viewpointM).Size();
        if (bDolly && !(ship.bFlameData != 0 && ship.ThrustLocalG.X > LOOK_PICK_MIN_PUFF))
        {
            distanceM += 0.5 * LOOK_MAX_PICK_M;
        }
        if (distanceM < bestM)
        {
            bestM = distanceM;
            best = index;
        }
    }
    return best;
}

//////////////////////////////////////////////////////////////////////////
// Returns the CPU ship index of an NPC this frame, or INDEX_NONE
int32 FSOLThrusterLookSmoke::FindCpuShip(const int32 npcIndex) const
{
    if (npcIndex == INDEX_NONE || !mNpcs.IsValid())
    {
        return INDEX_NONE;
    }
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
// Returns a lane ship (rail index) whose U-turn starts a little ahead, else one in a U-turn now, or INDEX_NONE
int32 FSOLThrusterLookSmoke::PickUTurn() const
{
    if (!mNpcs.IsValid())
    {
        return INDEX_NONE;
    }
    const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    const uint8 laneKind = static_cast<uint8>(SOLNpcScale::EPlacementKind::Lane);
    const auto isTurn = [](const ESOLLaneSegment segment)
    {
        return segment == ESOLLaneSegment::TurnAtA || segment == ESOLLaneSegment::TurnAtB;
    };
    int32 best = INDEX_NONE;
    double bestLeadS = TNumericLimits<double>::Max();
    double bestAccelMps2 = -1.0;
    int32 fallback = INDEX_NONE;
    double fallbackAccelMps2 = -1.0;
    for (int32 index = 0; index < rails.Num(); ++index)
    {
        // Lane rails with a valid frame and profile only
        const FSOLNpcRail& rail = rails[index];
        if (rail.Kind != laneKind || !frame.LaneFrame.IsValidIndex(rail.Group) || !frame.LaneFrame[rail.Group].bValid
            || !frame.LaneProfile.IsValidIndex(rail.Group))
        {
            continue;
        }
        const FSOLLaneShip laneShip = SOLNpcRail::LaneShipFromRail(rail);
        const auto at = [&](const double aheadS)
        {
            return SOLLaneTraffic::LaneThrustAt(frame.LaneProfile[rail.Group], frame.LaneFrame[rail.Group], laneShip,
                static_cast<uint32>(index), frame.RailTimeS + aheadS);
        };
        const FSOLLaneThrustState now = at(0.0);
        if (isTurn(now.Segment))
        {
            if (now.AccelMps2 > fallbackAccelMps2)
            {
                fallbackAccelMps2 = now.AccelMps2;
                fallback = index;
            }
            continue;
        }
        // The earliest turn start in the lead window; ties go to the hardest-thrusting turn
        for (double leadS = LOOK_UTURN_LEAD_MIN_S; leadS <= LOOK_UTURN_LEAD_MAX_S; leadS += LOOK_UTURN_LEAD_STEP_S)
        {
            const FSOLLaneThrustState ahead = at(leadS);
            if (!isTurn(ahead.Segment))
            {
                continue;
            }
            if (leadS < bestLeadS || (leadS == bestLeadS && ahead.AccelMps2 > bestAccelMps2))
            {
                bestLeadS = leadS;
                bestAccelMps2 = ahead.AccelMps2;
                best = index;
            }
            break;
        }
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: U-turn pick %d (turn in %.1f s, %.3f m/s2), fallback %d"), best,
        best != INDEX_NONE ? bestLeadS : -1.0, bestAccelMps2, fallback);
    return best != INDEX_NONE ? best : fallback;
}

//////////////////////////////////////////////////////////////////////////
// Sets the ride direction and the picture's up from the target's hull (the scene's rig) or its lane frame
void FSOLThrusterLookSmoke::AimRide(const int32 cpu)
{
    const FSOLLookScene& scene = mScenes[mScene];
    if (scene.bUTurn)
    {
        // From the lane's top, the lane's right up the picture (the turn swings in the lane plane)
        const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
        const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
        if (rails.IsValidIndex(mTargetNpc) && frame.LaneFrame.IsValidIndex(rails[mTargetNpc].Group))
        {
            mRideDir = FVector3d(frame.LaneFrame[rails[mTargetNpc].Group].Up).GetSafeNormal();
            mRideUp = FVector3d(frame.LaneFrame[rails[mTargetNpc].Group].Right).GetSafeNormal();
        }
        return;
    }
    if (cpu == INDEX_NONE)
    {
        return;
    }
    const FSOLNpcCpuShip& ship = mNpcs->GetCpuShips()[cpu];
    const FVector3d heading = FVector3d(ship.HeadingDirection).GetSafeNormal();
    const FVector3d top = (FVector3d(ship.HeadingTop) - heading * (FVector3d(ship.HeadingTop) | heading))
        .GetSafeNormal();
    const FVector3d side = FVector3d::CrossProduct(top, heading).GetSafeNormal();
    switch (scene.Rig)
    {
    case 0:     // Above: a yaw swings the nose in the picture
        mRideDir = top;
        mRideUp = heading;
        break;
    case 2:     // Side: a pitch swings the nose in the picture
        mRideDir = side;
        mRideUp = top;
        break;
    case 3:     // Ahead of the nose: a roll turns the top in the picture
        mRideDir = heading;
        mRideUp = top;
        break;
    default:    // Three-quarter
        mRideDir = (side * 0.8 + top * 0.45 + heading * 0.4).GetSafeNormal();
        mRideUp = (top - mRideDir * (top | mRideDir)).GetSafeNormal();
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Projects a point given in the target hull's frame (metres, X nose, Y right, Z top, Unreal axes); false behind
bool FSOLThrusterLookSmoke::ProjectHull(const ASOLShipPawn& pawn, const FSOLNpcCpuShip& ship, const FVector3d& hullM,
    FVector2D& outPx) const
{
    // The drawn hull frame in Unreal axes: X the nose, Z the top made orthogonal, Y = Z x X (MakeFromXZ)
    const FVector3d forward = SOLRender::EclipticToUnreal(FVector3d(ship.HeadingDirection)).GetSafeNormal();
    FVector3d up = SOLRender::EclipticToUnreal(FVector3d(ship.HeadingTop));
    up = (up - forward * (up | forward)).GetSafeNormal();
    const FVector3d right = FVector3d::CrossProduct(up, forward);
    const FVector3d offsetM = forward * hullM.X + right * hullM.Y + up * hullM.Z;
    return mAnchor.IsValid() && ProjectRender(pawn, pawn.GetActorLocation() + FVector((SOLRender::EclipticToUnreal(
        ship.PositionM - mAnchor->GetViewpointM()) + offsetM) * SOL::METERS_TO_CM), outPx);
}

//////////////////////////////////////////////////////////////////////////
// Logs this frame's LOOKPOSE line for the ride target
void FSOLThrusterLookSmoke::LogPose(const ASOLShipPawn& pawn, const bool bShot) const
{
    const int32 cpu = FindCpuShip(mTargetNpc);
    const FSOLLookScene& scene = mScenes[mScene];
    if (cpu == INDEX_NONE)
    {
        UE_LOG(LogSOL, Log, TEXT("LOOKPOSE scene=%s f=%d t=%.3f npc=%d none"), *scene.Name, mSceneFrames,
            mSceneTimeS - scene.PreS, mTargetNpc);
        return;
    }
    const FSOLNpcCpuShip& ship = mNpcs->GetCpuShips()[cpu];
    FVector2D centrePx(-1.0, -1.0);
    FVector2D nosePx(-1.0, -1.0);
    FVector2D topPx(-1.0, -1.0);
    FVector2D sunPx(-1.0, -1.0);
    ProjectHull(pawn, ship, FVector3d::ZeroVector, centrePx);
    ProjectHull(pawn, ship, FVector3d(LOOK_NOSE_M, 0.0, 0.0), nosePx);
    ProjectHull(pawn, ship, FVector3d(0.0, 0.0, LOOK_TOP_MARKER_M), topPx);

    // The Sun's direction from the ship, as a point 10 m toward it (the lit side of the hull and the puffs)
    if (mRegistry.IsValid())
    {
        const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
        const int32 sun = registry.FindByName(FName(SOL::BodyNames::SUN));
        if (sun != INDEX_NONE)
        {
            Project(pawn, ship.PositionM + (registry.GetPositionM(sun) - ship.PositionM).GetSafeNormal() * 10.0,
                sunPx);
        }
    }

    // The fired jets: intensity, port and gas tip on screen
    const float minImpulse = static_cast<float>(SOL::Thruster::BURST_MIN_IMPULSE);
    const ESOLBurstHull hull = ship.Faction == 0 ? ESOLBurstHull::NpcCone : ESOLBurstHull::NpcBox;
    FString jets;
    for (int32 jet = 0; jet < SOL::Thruster::BURST_JET_COUNT; ++jet)
    {
        const float intensity = SOLThruster::JetIntensity(jet, ship.BurstCommands, minImpulse);
        if (intensity < LOOK_JET_LOG_MIN)
        {
            continue;
        }
        const FVector3d port = SOLThruster::BurstJetPortM(hull, jet);
        FVector2D portPx(-1.0, -1.0);
        FVector2D tipPx(-1.0, -1.0);
        ProjectHull(pawn, ship, port, portPx);
        ProjectHull(pawn, ship, port + FVector3d(SOLThruster::BurstJetGasDir(jet)) * LOOK_GAS_TIP_M, tipPx);
        jets += FString::Printf(TEXT("%d:%.2f:%.1f,%.1f>%.1f,%.1f;"), jet, intensity, portPx.X, portPx.Y, tipPx.X,
            tipPx.Y);
    }

    // The glow as the renderer computes it this frame (recomputed here with the same inputs, not read back)
    const UCameraComponent* camera = pawn.FindComponentByClass<UCameraComponent>();
    FVector2D viewportPx(1920.0, 1080.0);
    if (pawn.GetWorld()->GetGameViewport() != nullptr)
    {
        pawn.GetWorld()->GetGameViewport()->GetViewportSize(viewportPx);
    }
    const double fovDeg = camera != nullptr ? camera->FieldOfView : 90.0;
    const double focalRefPx = SOLThruster::FocalRefPx(fovDeg, viewportPx.X / FMath::Max(1.0, viewportPx.Y));
    const double distanceM = mAnchor.IsValid() ? (ship.PositionM - mAnchor->GetViewpointM()).Size() : 0.0;
    const FSOLPlumeInstance plume = SOLThruster::PlumeInstance(ship.ThrustLocalG.X, false,
        SOL::Thruster::NPC_HULL_LENGTH_M, SOL::Thruster::NPC_NOZZLE_RADIUS_M, distanceM, focalRefPx, mQualityScale);
    const double hullRefPx = distanceM > 0.0 ? SOL::Thruster::NPC_HULL_LENGTH_M * focalRefPx / distanceM : 0.0;
    const FSOLBurstInstance& b = ship.BurstCommands;
    UE_LOG(LogSOL, Log, TEXT("LOOKPOSE scene=%s f=%d t=%.3f shot=%d npc=%d tier=%d ai=%d hidden=%d "
        "head=%.4f,%.4f,%.4f top=%.4f,%.4f,%.4f bursts=%.3f,%.3f,%.3f,%.3f,%.3f,%.3f thrustG=%.3f,%.3f,%.3f "
        "c=%.1f,%.1f nose=%.1f,%.1f topm=%.1f,%.1f sunp=%.1f,%.1f dist=%.1f hullRefPx=%.2f glowB=%.3f glowC=%.3f "
        "jetmax=%.3f jets=%s"),
        *scene.Name, mSceneFrames, mSceneTimeS - scene.PreS, bShot ? mShotIndex - 1 : -1, ship.NpcIndex,
        ship.RenderTier, ship.AiTier, ship.bHidden, ship.HeadingDirection.X, ship.HeadingDirection.Y,
        ship.HeadingDirection.Z, ship.HeadingTop.X, ship.HeadingTop.Y, ship.HeadingTop.Z, b.Reverse, b.Lateral,
        b.Vertical, b.Roll, b.Pitch, b.Yaw, ship.ThrustLocalG.X, ship.ThrustLocalG.Y, ship.ThrustLocalG.Z,
        centrePx.X, centrePx.Y, nosePx.X, nosePx.Y, topPx.X, topPx.Y, sunPx.X, sunPx.Y, distanceM, hullRefPx,
        plume.Brightness, plume.Colour, SOLThruster::MaxJetIntensity(b, minImpulse), *jets);
}

//////////////////////////////////////////////////////////////////////////
// Sets the burst material's ambient floor on the pawn's material instances (in memory); returns the read-back
float FSOLThrusterLookSmoke::ApplyAmbient(ASOLShipPawn& pawn, const float ambient) const
{
    const FName name(SOL::ThrusterMaterialParams::BURST_AMBIENT);
    float readBack = -1.0f;
    int32 set = 0;
    TInlineComponentArray<UMeshComponent*> meshes(&pawn);
    for (UMeshComponent* mesh : meshes)
    {
        for (int32 slot = 0; slot < mesh->GetNumMaterials(); ++slot)
        {
            UMaterialInstanceDynamic* mid = Cast<UMaterialInstanceDynamic>(mesh->GetMaterial(slot));
            float current = 0.0f;
            if (mid == nullptr || !mid->GetScalarParameterValue(FHashedMaterialParameterInfo(name), current))
            {
                continue;
            }
            mid->SetScalarParameterValue(name, ambient);
            mid->GetScalarParameterValue(FHashedMaterialParameterInfo(name), readBack);
            ++set;
        }
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook: ambient floor %.3f set on %d material instances, read back %.3f"),
        ambient, set, readBack);
    return readBack;
}

//////////////////////////////////////////////////////////////////////////
// Projects a universe position (ecliptic m) through the pawn's camera; false behind it
bool FSOLThrusterLookSmoke::Project(const ASOLShipPawn& pawn, const FVector3d& positionM, FVector2D& outPx) const
{
    if (!mAnchor.IsValid())
    {
        return false;
    }
    return ProjectRender(pawn, pawn.GetActorLocation() + FVector(SOLRender::EclipticToUnreal(positionM
        - mAnchor->GetViewpointM()) * SOL::METERS_TO_CM), outPx);
}

//////////////////////////////////////////////////////////////////////////
// Projects a render-space location (cm) through the pawn's camera; false behind it
bool FSOLThrusterLookSmoke::ProjectRender(const ASOLShipPawn& pawn, const FVector& locationCm, FVector2D& outPx) const
{
    const UCameraComponent* camera = pawn.FindComponentByClass<UCameraComponent>();
    FVector2D size(0.0, 0.0);
    if (pawn.GetWorld()->GetGameViewport() != nullptr)
    {
        pawn.GetWorld()->GetGameViewport()->GetViewportSize(size);
    }
    if (camera == nullptr || !(size.X > 0.0))
    {
        return false;
    }
    const FVector local = camera->GetComponentRotation().UnrotateVector(locationCm - camera->GetComponentLocation());
    if (!(local.X > 0.0))
    {
        return false;
    }
    const double halfWidthPx = 0.5 * size.X;
    const double scale = halfWidthPx / FMath::Tan(FMath::DegreesToRadians(0.5 * camera->FieldOfView));
    outPx = FVector2D(halfWidthPx + scale * local.Y / local.X, 0.5 * size.Y - scale * local.Z / local.X);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Returns the sun transmittance at the player ship (1 without the body visuals)
double FSOLThrusterLookSmoke::SunTransmittance(const ASOLShipPawn& pawn) const
{
    for (TActorIterator<ASOLBodyVisuals> it(pawn.GetWorld()); it; ++it)
    {
        return it->GetShipSunTransmittance();
    }
    return 1.0;
}

//////////////////////////////////////////////////////////////////////////
// Logs the SUMMARY line, restores the in-memory overrides and quits
void FSOLThrusterLookSmoke::Finish(ASOLShipPawn& pawn)
{
    mIsDone = true;
    pawn.HandleThrust(FVector3d::ZeroVector);
    pawn.HandleRoll(0.0);
    pawn.HandleStopSpin(false);
    if (mIsSteerToggled)
    {
        pawn.HandleToggleSteer();
    }
    pawn.SetActorHiddenInGame(false);
    SetCameraRig(pawn, FVector3d::ZeroVector);
    LookSetCvar(SOL::SpaceDust::CVAR_ENABLED, 1);
    // The switch part's lane and tunnel switches back, and the orbit lines reattached to the player's settings
    if (mLaneCvarBefore != INDEX_NONE)
    {
        LookSetCvar(SOL::NPC_LANE_CVAR, mLaneCvarBefore);
    }
    if (mTunnelCvarBefore != INDEX_NONE)
    {
        LookSetCvar(SOL::NPC_TUNNEL_CVAR, mTunnelCvarBefore);
    }
    if (mOrbitLines.IsValid())
    {
        mOrbitLines->EndVerificationOverride();
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeThrusterLook SUMMARY: %d shots in %d scenes after %.1f s, %d re-picks%s"),
        mShotsTaken, mScenes.Num(), mTotalTimeS, mRepicks, mShotsTaken > 0 ? TEXT("") : TEXT(" (no shots: FAILURES)"));
    if (APlayerController* controller = pawn.GetWorld()->GetFirstPlayerController())
    {
        controller->ConsoleCommand(TEXT("quit"));
    }
}
