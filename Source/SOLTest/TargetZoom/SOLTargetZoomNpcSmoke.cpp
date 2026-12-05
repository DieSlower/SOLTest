/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomNpcSmoke.h"

#include "Npc/SOLNpcRail.h"
#include "Npc/SOLNpcScaleMath.h"
#include "Npc/SOLNpcSubsystem.h"
#include "SOLConstants.h"
#include "Universe/SOLRenderPlacement.h"

//////////////////////////////////////////////////////////////////////////
// Points the targetable at an NPC ship
void USOLZoomNpcSmokeTarget::Bind(USOLNpcSubsystem* npcs, const int32 npcIndex)
{
    mNpcs = npcs;
    mNpcIndex = npcIndex;
}

//////////////////////////////////////////////////////////////////////////
// Returns the ship's snapshot: its position this frame (Unreal-handed), no velocity, the placeholder hull's radius
FSOLTargetInfo USOLZoomNpcSmokeTarget::GetTargetInfo() const
{
    FSOLTargetInfo info;
    info.Name = FName(*FString::Printf(TEXT("NPC %d"), mNpcIndex));
    info.RadiusM = 0.5 * SOL::NPC_HULL_BOUNDING_DIAMETER_M;
    FVector3d positionM;
    if (mNpcs.IsValid() && mNpcs->GetShipPositionM(mNpcIndex, positionM))
    {
        info.PositionM = SOLRender::EclipticToUnreal(positionM);
    }
    return info;
}

//////////////////////////////////////////////////////////////////////////
// Returns true while the ship has a position
bool USOLZoomNpcSmokeTarget::IsTargetAlive() const
{
    FVector3d positionM;
    return mNpcs.IsValid() && mNpcs->GetShipPositionM(mNpcIndex, positionM);
}

//////////////////////////////////////////////////////////////////////////
// Returns {Ship, NpcIndex}
FSOLObjectRef USOLZoomNpcSmokeTarget::GetTargetObjectRef() const
{
    FSOLObjectRef object;
    if (mNpcIndex != INDEX_NONE)
    {
        object.Kind = ESOLObjectKind::Ship;
        object.Index = mNpcIndex;
    }
    return object;
}

#if !UE_BUILD_SHIPPING

#include "Game/SOLGameMode.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLTest.h"
#include "TargetZoom/SOLTargetZoomCapture.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "Universe/SOLAnchorSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    constexpr double ZOOMNPC_PANEL_SIDE_PX = 315.0;     // The 1920x1080 panel side (SDD 56 4.2)
    constexpr int32 ZOOMNPC_BATTLE_SHIPS = 500;         // One battle (plan 56f step 3)
    constexpr int32 ZOOMNPC_MESH_BUDGET = 32;
    constexpr int32 ZOOMNPC_SETTLE_FRAMES = 10;         // Frames after a selection or a jump before checking
    constexpr int32 ZOOMNPC_BATTLE_FRAMES = 90;
    constexpr int32 ZOOMNPC_RIDE_FRAMES = 150;
    constexpr int32 ZOOMNPC_GATE_FRAMES = 12;           // Hide, show again and clear
    constexpr int32 ZOOMNPC_RELEASE_FRAMES = 5;         // A hide lands after the request's one-frame grace, the
                                                        // capture's late tick and the next NPC update
    constexpr int32 ZOOMNPC_WAIT_FRAMES_MAX = 3000;
    constexpr double ZOOMNPC_ANCHOR_OFFSET_M = 100.0;   // Beside the battle's central ship
    constexpr double ZOOMNPC_RIDE_17_M = 17.0e3;        // Plan 56f step 3 distances
    constexpr double ZOOMNPC_RIDE_172_M = 172.0e3;
    constexpr double ZOOMNPC_RIDE_FAR_M = 197481.0e3;
    constexpr double ZOOMNPC_RIDE_1E7_M = 1.0e10;       // Beyond 1,000,000 km: the pool mesh pulled in like a body
    constexpr double ZOOMNPC_RIDE_1E8_M = 1.0e11;       // Beyond UE's world (about 43,980,465 km) at true render cm
    constexpr double ZOOMNPC_PLACE_TOLERANCE_CM = 300.0; // Plain hull bounds centre to the ship point (true cm)
    constexpr double ZOOMNPC_HULL_RADIUS_M[2] = { 17.2337, 16.9865 }; // Plain hull half diagonals (SDD 56 4.6: the
                                                        // 12 x 12 x 30 m cone, the 30 x 15 x 5.4 m box)
    constexpr double ZOOMNPC_RADIUS_TOLERANCE_M = 1.0e-3; // Resolved radius against the plain hull's half diagonal
    constexpr double ZOOMNPC_AIM_MAX_PX = 0.5;          // Render centre direction against the true direction
    constexpr double ZOOMNPC_SCALE_TOLERANCE = 1.0e-9;  // Resolver RenderScale against the visuals' (relative)
    constexpr double ZOOMNPC_COVERED_MIN_PX = 3.0;      // A target this wide (capture px) must cover the centre
    constexpr int32 ZOOMNPC_CENTRE_HALF_PX = 2;         // Near pass coverage window (5 x 5 at the panel centre)
    constexpr int32 ZOOMNPC_AB_BLOCK_FRAMES = 30;
    constexpr int32 ZOOMNPC_AB_SKIP_FRAMES = 3;         // Transition frames left out of each block
    constexpr int32 ZOOMNPC_AB_BLOCKS = 120;
    constexpr int32 ZOOMNPC_AB_PHASES = 6;              // Evaluate, budget, Select, Mid, Full AI, Collect (stats)
    const TCHAR* const ZOOMNPC_AB_PHASE_NAMES[ZOOMNPC_AB_PHASES] = { TEXT("evaluate"), TEXT("budget"), TEXT("select"),
        TEXT("mid"), TEXT("fullAi"), TEXT("collect") };
    constexpr double ZOOMNPC_AB_MAX_DELTA_MS = 0.01;    // Plan 56f step 3
    constexpr double ZOOMNPC_FAR_MIN_M = 2.5e6;         // A Far target for the A/B: beyond the 2,000 km Mid radius
    constexpr double ZOOMNPC_TIMEOUT_S = 900.0;
}

//////////////////////////////////////////////////////////////////////////
// Out of line (the strong pointer's type is complete here)
FSOLTargetZoomNpcSmoke::FSOLTargetZoomNpcSmoke() = default;

//////////////////////////////////////////////////////////////////////////
// Unregisters the targetable and frees the slot if the script is torn down early
FSOLTargetZoomNpcSmoke::~FSOLTargetZoomNpcSmoke()
{
    FWorldDelegates::OnWorldPostActorTick.Remove(mPostTickHandle);
    if (mTargeting.IsValid() && mTargetable.IsValid())
    {
        mTargeting->UnregisterTargetable(TScriptInterface<ISOLTargetable>(mTargetable.Get()));
    }
    if (mNpcs.IsValid())
    {
        mNpcs->SetZoomTargetNpc(INDEX_NONE);
    }
}

//////////////////////////////////////////////////////////////////////////
// Remembers the world; the set-up waits for the first update
void FSOLTargetZoomNpcSmoke::Start(ASOLShipPawn& pawn)
{
    mWorld = pawn.GetWorld();
    mIsAb = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_NPC_AB);
    mIsAbControl = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_NPC_AB_CONTROL);
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script; true once the SUMMARY is logged
bool FSOLTargetZoomNpcSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    mTotalTimeS += realDeltaSeconds;
    if (!mIsSetUp)
    {
        // Subsystems, the capture actor and the population: one battle without combat (or the 1M default for A/B)
        mIsSetUp = true;
        UWorld* world = mWorld.Get();
        const ASOLGameMode* gameMode = world != nullptr ? world->GetAuthGameMode<ASOLGameMode>() : nullptr;
        mCapture = gameMode != nullptr ? gameMode->GetTargetZoomCapture() : nullptr;
        mNpcs = world != nullptr ? world->GetSubsystem<USOLNpcSubsystem>() : nullptr;
        mAnchor = world != nullptr ? world->GetSubsystem<USOLAnchorSubsystem>() : nullptr;
        mShips = world != nullptr ? world->GetSubsystem<USOLShipSubsystem>() : nullptr;
        mTargeting = world != nullptr ? world->GetSubsystem<USOLTargetingSubsystem>() : nullptr;
        if (!mCapture.IsValid() || !mNpcs.IsValid() || !mAnchor.IsValid() || !mShips.IsValid()
            || !mTargeting.IsValid())
        {
            Check(false, TEXT("set-up"), TEXT("capture actor or subsystems missing"));
            Finish(pawn);
            return true;
        }
        SOLNpcScale::FDemoOptions options;
        options.bNpcCombat = false;
        options.bShowStats = true;
        if (!mIsAb)
        {
            options.NpcCount = ZOOMNPC_BATTLE_SHIPS;
            options.BattleShipCount = ZOOMNPC_BATTLE_SHIPS;
            options.BattleCount = 1;
            options.MeshBudget = ZOOMNPC_MESH_BUDGET;
            options.RenderHysteresis = 0.0;     // The budgeted mesh radius then holds exactly the budget (no band)
        }
        mNpcs->StartDemo(options, mNpcs->GetCombatModel(), false);
        mTargetable.Reset(NewObject<USOLZoomNpcSmokeTarget>(GetTransientPackage()));
        mPostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FSOLTargetZoomNpcSmoke::OnPostActorTick);
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc: started (%s, %d ships)"), mIsAb ? TEXT("A/B") : TEXT("checks"),
            options.NpcCount);
        EnterStep(EStep::WaitPopulation);
        return false;
    }
    if (mIsFinished)
    {
        return true;
    }
    if (!mCapture.IsValid() || !mNpcs.IsValid() || mTotalTimeS > ZOOMNPC_TIMEOUT_S)
    {
        Check(false, TEXT("finished in time"), FString::Printf(TEXT("%.0f s, step %d"), mTotalTimeS,
            static_cast<int32>(mStep)));
        Finish(pawn);
        return true;
    }
    ++mStepFrame;
    if (mIsPanelRequested)
    {
        mCapture->RequestPanel(ZOOMNPC_PANEL_SIDE_PX);
    }
    if (mRideShip != INDEX_NONE)
    {
        PinRide();
    }

    switch (mStep)
    {
    case EStep::WaitPopulation:
    {
        // The population is spawned and the battle's ships are CPU-tier around the player
        const int32 requested = mNpcs->GetRequestedCount();
        const bool bSpawned = requested > 0 && mNpcs->GetStats().Total == requested && mStepFrame > 60;
        if (bSpawned && mIsAb)
        {
            EnterStep(EStep::AbWait);
            break;
        }
        if (bSpawned && !mNpcs->GetCpuShips().IsEmpty())
        {
            FVector3d sumM = FVector3d::ZeroVector;
            int32 count = 0;
            for (const FSOLNpcCpuShip& ship : mNpcs->GetCpuShips())
            {
                sumM += ship.PositionM;
                ++count;
            }
            mBattleCentreM = sumM / FMath::Max(count, 1);
            mAnchorShip = PickBattleShip(mBattleCentreM, true, INDEX_NONE, 0);
            Check(mAnchorShip != INDEX_NONE, TEXT("battle spawned"), FString::Printf(TEXT("%d CPU ships, anchor %d"),
                count, mAnchorShip));
            EnterStep(mAnchorShip != INDEX_NONE ? EStep::Baseline : EStep::Done);
        }
        else if (mStepFrame > ZOOMNPC_WAIT_FRAMES_MAX)
        {
            Check(false, TEXT("battle spawned"), FString::Printf(TEXT("total %d of %d"), mNpcs->GetStats().Total,
                requested));
            EnterStep(EStep::Done);
        }
        break;
    }

    case EStep::Baseline:
        // No target: the mesh pool budget binds at the battle centre and the 32 nearest are meshes
        if (mStepFrame >= ZOOMNPC_BATTLE_FRAMES)
        {
            const int32 meshes = CountOtherMeshes(INDEX_NONE);
            Check(meshes == ZOOMNPC_MESH_BUDGET && mNpcs->GetStats().bMeshBudgetBound
                && !mNpcs->GetStats().bZoomSlotReserved, TEXT("battle, no target: the budget binds at 32"),
                FString::Printf(TEXT("meshes %d bound %d zoom %d"), meshes, mNpcs->GetStats().bMeshBudgetBound,
                mNpcs->GetStats().bZoomSlotReserved));
            EnterStep(EStep::BattleFar);
        }
        break;

    case EStep::BattleFar:
    case EStep::BattleNear:
    case EStep::Ride17:
    case EStep::Ride172:
    case EStep::RideFar:
    case EStep::Ride1e7:
    case EStep::Ride1e8:
    {
        CheckHeldFrame();
        const int32 frames = mStep == EStep::BattleFar || mStep == EStep::BattleNear ? ZOOMNPC_BATTLE_FRAMES
            : ZOOMNPC_RIDE_FRAMES;
        if (mStepFrame >= frames)
        {
            JudgeHeldStep();
            EnterStep(static_cast<EStep>(static_cast<uint8>(mStep) + 1));
        }
        break;
    }

    case EStep::HidePanel:
    case EStep::Clear:
        // Hiding the panel (the capture releases) or clearing the target frees the reserved slot
        if (mStepFrame >= ZOOMNPC_RELEASE_FRAMES && mStepFrame < ZOOMNPC_GATE_FRAMES)
        {
            mFramesChecked++;
            mFramesPlaced += mNpcs->GetZoomTargetPlacedNpc() == INDEX_NONE && mNpcs->GetZoomTargetNpc() == INDEX_NONE
                && mNpcs->GetZoomTargetPoolComponent() == nullptr && !mNpcs->GetStats().bZoomSlotReserved ? 1 : 0;
        }
        if (mStepFrame >= ZOOMNPC_GATE_FRAMES)
        {
            Check(mFramesChecked > 0 && mFramesPlaced == mFramesChecked, mStep == EStep::HidePanel
                ? TEXT("release on panel hide") : TEXT("release on clear"),
                FString::Printf(TEXT("%d of %d frames free"), mFramesPlaced, mFramesChecked));
            EnterStep(mStep == EStep::HidePanel ? EStep::ShowAgain : EStep::Done);
        }
        break;

    case EStep::ShowAgain:
        // The panel back with the same selection: the slot is held again
        if (mStepFrame >= ZOOMNPC_RELEASE_FRAMES && mStepFrame < ZOOMNPC_GATE_FRAMES)
        {
            mFramesChecked++;
            mFramesPlaced += mNpcs->GetZoomTargetPlacedNpc() == mTarget ? 1 : 0;
        }
        if (mStepFrame >= ZOOMNPC_GATE_FRAMES)
        {
            Check(mFramesChecked > 0 && mFramesPlaced == mFramesChecked, TEXT("held again when shown"),
                FString::Printf(TEXT("%d of %d frames placed"), mFramesPlaced, mFramesChecked));
            EnterStep(EStep::Clear);
        }
        break;

    case EStep::AbWait:
    {
        // A Far ship (beyond the Mid radius) for the A/B: scanned from the last index down (lane and cluster ships)
        const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
        const FVector3d viewpointM = mAnchor->GetViewpointM();
        for (int32 npc = rails.Num() - 1; npc >= 0 && mTarget == INDEX_NONE; --npc)
        {
            FVector3d positionM;
            if (mNpcs->GetShipPositionM(npc, positionM) && (positionM - viewpointM).Size() > ZOOMNPC_FAR_MIN_M)
            {
                mTarget = npc;
            }
        }
        Check(mTarget != INDEX_NONE, TEXT("A/B: a Far target"), FString::Printf(TEXT("NPC %d"), mTarget));
        if (mTarget != INDEX_NONE)
        {
            // The Far target's per-frame game-thread work, timed in isolation: the rail point and the rail motion
            constexpr int32 calls = 1000;
            const FSOLNpcRail& rail = rails[mTarget];
            const FSOLNpcRailFrame& frame = mNpcs->GetRailFrame();
            FVector3d sinkM = FVector3d::ZeroVector;
            const double t0 = FPlatformTime::Seconds();
            for (int32 call = 0; call < calls; ++call)
            {
                sinkM += SOLNpcRail::EvaluateM(rail, frame);
            }
            const double t1 = FPlatformTime::Seconds();
            for (int32 call = 0; call < calls; ++call)
            {
                sinkM += SOLNpcRail::HullUpHint(SOLNpcRail::Motion(rail, frame, mTarget), FVector3d::UnitZ());
            }
            const double t2 = FPlatformTime::Seconds();
            for (int32 call = 0; call < calls; ++call)
            {
                FVector3d positionM;
                mNpcs->GetShipPositionM(mTarget, positionM);
                sinkM += positionM;
            }
            const double t3 = FPlatformTime::Seconds();
            UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc AB timing per call: EvaluateM %.3f us, Motion %.3f us, "
                "GetShipPositionM (entity lookup + rail) %.3f us, kind %d (%.0f)"), (t1 - t0) * 1.0e6 / calls,
                (t2 - t1) * 1.0e6 / calls, (t3 - t2) * 1.0e6 / calls, rail.Kind, sinkM.X * 0.0);
        }
        mIsPanelRequested = false;
        EnterStep(mTarget != INDEX_NONE ? EStep::AbRun : EStep::Done);
        break;
    }

    case EStep::AbRun:
    {
        // Alternating blocks: even blocks hold the Far target (set directly, the panel is not requested, so no
        // capture renders), odd blocks hold none; the NPC update time of the previous frame is attributed to the mode
        // that frame ran with, leaving out each block's first frames
        const int32 block = (mStepFrame - 1) / ZOOMNPC_AB_BLOCK_FRAMES;
        const int32 inBlock = (mStepFrame - 1) % ZOOMNPC_AB_BLOCK_FRAMES;
        const int32 mode = block % 2;
        if (inBlock >= ZOOMNPC_AB_SKIP_FRAMES)
        {
            mAbSumMs[mode] += mNpcs->GetStats().TotalMs;
            ++mAbFrames[mode];
            mAbSamplesMs[mode].Add(mNpcs->GetStats().TotalMs);
            const FSOLNpcStats& stats = mNpcs->GetStats();
            const double phases[ZOOMNPC_AB_PHASES] = { stats.EvaluateMs, stats.BudgetMs, stats.SelectMs, stats.MidMs,
                stats.FullAiMs, stats.CollectMs };
            for (int32 phase = 0; phase < ZOOMNPC_AB_PHASES; ++phase)
            {
                mAbPhaseSumMs[mode][phase] += phases[phase];
            }
        }
        // -SOLZoomNpcABControl: an A/A run (no target in either mode) measures the noise of the comparison
        mNpcs->SetZoomTargetNpc(mode == 0 && !mIsAbControl ? mTarget : INDEX_NONE);
        if (block >= ZOOMNPC_AB_BLOCKS)
        {
            mNpcs->SetZoomTargetNpc(INDEX_NONE);
            const double heldMs = mAbFrames[0] > 0 ? mAbSumMs[0] / mAbFrames[0] : 0.0;
            const double freeMs = mAbFrames[1] > 0 ? mAbSumMs[1] / mAbFrames[1] : 0.0;
            // Returns the median of one mode's samples
            const auto median = [](TArray<double>& samples)
            {
                samples.Sort();
                return samples.IsEmpty() ? 0.0 : samples[samples.Num() / 2];
            };
            const double heldMedianMs = median(mAbSamplesMs[0]);
            const double freeMedianMs = median(mAbSamplesMs[1]);
            UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc AB%s: held mean %.4f median %.4f ms (%d frames), none mean "
                "%.4f median %.4f ms (%d frames), delta mean %.4f median %.4f ms, npcs %d, candidates %d"),
                mIsAbControl ? TEXT(" CONTROL (no target in either mode)") : TEXT(""), heldMs, heldMedianMs,
                mAbFrames[0], freeMs, freeMedianMs, mAbFrames[1], heldMs - freeMs, heldMedianMs - freeMedianMs,
                mNpcs->GetStats().Total, mNpcs->GetStats().Candidates);
            FString phaseText;
            for (int32 phase = 0; phase < ZOOMNPC_AB_PHASES; ++phase)
            {
                phaseText += FString::Printf(TEXT(" %s %+.4f"), ZOOMNPC_AB_PHASE_NAMES[phase],
                    mAbPhaseSumMs[0][phase] / FMath::Max(mAbFrames[0], 1)
                    - mAbPhaseSumMs[1][phase] / FMath::Max(mAbFrames[1], 1));
            }
            UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc AB phase deltas (mean ms):%s"), *phaseText);
            Check(heldMedianMs - freeMedianMs <= ZOOMNPC_AB_MAX_DELTA_MS,
                TEXT("A/B: NPC update delta (median) with a forced Far target"),
                FString::Printf(TEXT("%.4f ms"), heldMedianMs - freeMedianMs));
            EnterStep(EStep::Done);
        }
        break;
    }

    case EStep::Done:
    default:
        Finish(pawn);
        return true;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the step holds a target (the battle and ride steps)
bool FSOLTargetZoomNpcSmoke::IsHeldStep() const
{
    return mStep == EStep::BattleFar || mStep == EStep::BattleNear || mStep == EStep::Ride17
        || mStep == EStep::Ride172 || mStep == EStep::RideFar || mStep == EStep::Ride1e7 || mStep == EStep::Ride1e8;
}

//////////////////////////////////////////////////////////////////////////
// After every actor tick (same render origin as the placement): the target's pool mesh is drawn where it was placed
void FSOLTargetZoomNpcSmoke::OnPostActorTick(UWorld* world, ELevelTick /*tickType*/, float /*deltaSeconds*/)
{
    // The plain hull's bounds centre (what the resolver aims at) against the ship point through the bodies' placement
    // (UniverseToRenderCm within 1,000,000 km, pulled in beyond), the error in true cm (over the render scale)
    if (world != mWorld.Get() || mIsFinished || !IsHeldStep() || mStepFrame < ZOOMNPC_SETTLE_FRAMES
        || mTarget == INDEX_NONE || !mNpcs.IsValid() || !mAnchor.IsValid())
    {
        return;
    }
    ++mPlaceFrames;
    const FSOLNpcCpuShip* ship = mNpcs->GetZoomTargetShip();
    const UStaticMeshComponent* pool = mNpcs->GetZoomTargetPoolComponent();
    if (ship != nullptr && ship->NpcIndex == mTarget && pool != nullptr && pool->IsVisible()
        && mNpcs->GetZoomTargetPlacedNpc() == mTarget && pool->GetStaticMesh() != nullptr
        && ship->RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Mesh))
    {
        const double renderScale = mNpcs->GetZoomTargetRenderScale();
        const FVector3d centreCm = pool->GetComponentTransform().TransformPosition(
            mNpcs->GetZoomTargetPlainHullBoundsCm().Origin);
        const double errorCm = (centreCm - FVector3d(mAnchor->ComputePointRenderLocationCm(ship->PositionM))).Size()
            / renderScale;
        mPlaceErrorMaxCm = FMath::Max(mPlaceErrorMaxCm, errorCm);

        // The capture's tick this frame (same render origin): the render centre's direction from the capture's eye
        // (the observer) against the true direction, in capture px at the panel's field; this checks that the
        // placement and the resolver agree, the rendered proof is the near pass coverage
        const FSOLZoomCaptureState& state = mCapture.IsValid() ? mCapture->GetState() : FSOLZoomCaptureState();
        if (state.bHasTarget && state.Target.Object.Kind == ESOLObjectKind::Ship
            && state.Target.Object.Index == mTarget)
        {
            const FVector3d viewpointM = mAnchor->GetObserverPositionM();
            const FVector3d renderDir = (state.Target.RenderCentreCm
                - FVector3d(mAnchor->UniverseToRenderCm(viewpointM))).GetSafeNormal();
            const FVector3d trueDir = (state.Target.PositionM - SOLRender::EclipticToUnreal(viewpointM))
                .GetSafeNormal();
            const double aimRad = FMath::Atan2(FVector3d::CrossProduct(renderDir, trueDir).Size(),
                FVector3d::DotProduct(renderDir, trueDir));
            const double pxPerRad = state.CaptureSidePx
                / FMath::Max(2.0 * state.View.HalfFovRad, UE_DOUBLE_SMALL_NUMBER);
            mAimErrorMaxPx = FMath::Max(mAimErrorMaxPx, aimRad * pxPerRad);
            ++mAimFrames;
        }
        mWorldMaxCm = FMath::Max(mWorldMaxCm, centreCm.GetAbsMax());
        mRenderScaleMin = FMath::Min(mRenderScaleMin, renderScale);
        mFramesPlaced += errorCm <= ZOOMNPC_PLACE_TOLERANCE_CM ? 1 : 0;
        mAiTierSeen = ship->AiTier;
    }
}

//////////////////////////////////////////////////////////////////////////
// Starts a step: picks and selects its target and its ride, resets the step's counters
void FSOLTargetZoomNpcSmoke::EnterStep(const EStep step)
{
    mStep = step;
    mStepFrame = 0;
    mFramesChecked = 0;
    mFramesPlaced = 0;
    mPlaceFrames = 0;
    mExpectedRadiusM = 0.0;
    mFramesOthersOk = 0;
    mOthersMin = MAX_int32;
    mOthersMax = 0;
    mExpectedOthers = INDEX_NONE;
    mPlaceErrorMaxCm = 0.0;
    mAiTierSeen = 255;
    mHasResolved = false;
    mResolvedRadiusM = 0.0;
    mHasNearCoverage = false;
    mNearCoverage = -1.0;
    mWasNearDrawn = false;
    mDrawnExtentM = 0.0;
    mRenderScaleMin = 1.0;
    mScaleMismatchMax = 0.0;
    mWorldMaxCm = 0.0;
    mAimErrorMaxPx = 0.0;
    mAimFrames = 0;
    mTargetPxMax = 0.0;

    // Rides the battle's central ship (battle steps), the target at a distance, or nothing
    const auto ride = [this](const int32 ship, const double distanceM)
    {
        mRideShip = ship;
        mRideDistanceM = distanceM;
        mRideOffsetDir = FVector3d(0.6, -0.8, 0.0);
        mRideUpDir = FVector3d::UnitZ();
        PinRide();
    };
    switch (step)
    {
    case EStep::Baseline:
        ride(mAnchorShip, ZOOMNPC_ANCHOR_OFFSET_M);
        break;
    case EStep::BattleFar:
        // The farthest faction 0 battle ship from the player: beyond the mesh radius, so it is forced to the mesh tier
        ride(mAnchorShip, ZOOMNPC_ANCHOR_OFFSET_M);
        SelectNpc(PickBattleShip(mAnchor->GetViewpointM(), false, mAnchorShip, 0));
        mExpectedOthers = ZOOMNPC_MESH_BUDGET - 1;
        break;
    case EStep::BattleNear:
        // A faction 1 ship inside the mesh radius: its distance is out of the budget list, so the others still hold 31
        SelectNpc(PickBattleShip(mAnchor->GetViewpointM(), true, mAnchorShip, 1));
        mExpectedOthers = ZOOMNPC_MESH_BUDGET - 1;
        break;
    case EStep::Ride17:
        ride(mTarget, ZOOMNPC_RIDE_17_M);
        break;
    case EStep::Ride172:
        ride(mTarget, ZOOMNPC_RIDE_172_M);
        break;
    case EStep::RideFar:
        ride(mTarget, ZOOMNPC_RIDE_FAR_M);
        break;
    case EStep::Ride1e7:
        ride(mTarget, ZOOMNPC_RIDE_1E7_M);
        break;
    case EStep::Ride1e8:
        ride(mTarget, ZOOMNPC_RIDE_1E8_M);
        break;
    case EStep::HidePanel:
        mIsPanelRequested = false;
        break;
    case EStep::ShowAgain:
        mIsPanelRequested = true;
        break;
    case EStep::Clear:
        SelectNpc(INDEX_NONE);
        break;
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Checks one frame of a held target: the others' meshes, the resolver's framing, aim and primitive, the near pass
void FSOLTargetZoomNpcSmoke::CheckHeldFrame()
{
    if (mStepFrame < ZOOMNPC_SETTLE_FRAMES || mTarget == INDEX_NONE)
    {
        return;
    }
    ++mFramesChecked;
    const UStaticMeshComponent* pool = mNpcs->GetZoomTargetPoolComponent();

    // The others' meshes (the budget minus the reserved slot)
    const int32 others = CountOtherMeshes(mTarget);
    mOthersMin = FMath::Min(mOthersMin, others);
    mOthersMax = FMath::Max(mOthersMax, others);
    const bool bOthersOk = mExpectedOthers == INDEX_NONE ? others <= ZOOMNPC_MESH_BUDGET - 1
        : others == mExpectedOthers;
    mFramesOthersOk += bOthersOk ? 1 : 0;
    if (!bOthersOk)
    {
        const FSOLNpcStats& stats = mNpcs->GetStats();
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc frame %d: others %d, stats mesh %d radius %.1f m bound %d "
            "zoom %d, target CPU index %d, placed %d"), mStepFrame, others, stats.Mesh, stats.MeshRadiusM,
            stats.bMeshBudgetBound, stats.bZoomSlotReserved, mNpcs->GetZoomTargetCpuIndex(),
            mNpcs->GetZoomTargetPlacedNpc());
    }

    // The capture's last tick: the target resolved with its pool mesh as the only primitive
    const FSOLZoomCaptureState& state = mCapture->GetState();
    const FSOLZoomTarget& target = state.Target;
    if (state.bHasTarget && target.Object.Kind == ESOLObjectKind::Ship && target.Object.Index == mTarget
        && target.bHasVisual && target.NumPrimitives == 1 && target.Primitives[0].Get() == pool)
    {
        // Framed by the plain hull of its faction (fixed values, not derived from the meshes), aimed along the true
        // direction from the eye, at the render scale the visuals placed it with
        mHasResolved = true;
        mResolvedRadiusM = target.BoundingRadiusM;
        mDrawnExtentM = target.DrawnExtentRadiusM;
        const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
        mExpectedRadiusM = rails.IsValidIndex(mTarget) ? ZOOMNPC_HULL_RADIUS_M[rails[mTarget].Faction & 1] : 0.0;
        const double visualScale = mNpcs->GetZoomTargetRenderScale();
        mScaleMismatchMax = FMath::Max(mScaleMismatchMax, FMath::Abs(target.RenderScale - visualScale) / visualScale);
        mTargetPxMax = FMath::Max(mTargetPxMax, state.View.TargetFraction * state.CaptureSidePx);
    }

    // A split capture rendered at the end of the last frame: the near pass covers the panel centre (1 - alpha)
    UTextureRenderTarget2D* nearTarget = mCapture->GetNearTarget();
    if (state.bCapturedThisFrame && state.bNearDrawn && nearTarget != nullptr)
    {
        mWasNearDrawn = true;
        TArray<FFloat16Color> pixels;
        FTextureRenderTargetResource* resource = nearTarget->GameThread_GetRenderTargetResource();
        const int32 side = nearTarget->SizeX;
        if (resource != nullptr && resource->ReadFloat16Pixels(pixels) && pixels.Num() == side * nearTarget->SizeY)
        {
            const int32 c = side / 2;
            double coverage = 0.0;
            for (int32 y = c - ZOOMNPC_CENTRE_HALF_PX; y <= c + ZOOMNPC_CENTRE_HALF_PX; ++y)
            {
                for (int32 x = c - ZOOMNPC_CENTRE_HALF_PX; x <= c + ZOOMNPC_CENTRE_HALF_PX; ++x)
                {
                    coverage = FMath::Max(coverage, 1.0 - FMath::Clamp(static_cast<double>(
                        pixels[y * side + x].A.GetFloat()), 0.0, 1.0));
                }
            }
            mNearCoverage = FMath::Max(mNearCoverage, coverage);
            mHasNearCoverage |= coverage > 0.5;
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Judges the finished held-target step from its frame counters
void FSOLTargetZoomNpcSmoke::JudgeHeldStep()
{
    static const TCHAR* const STEP_NAMES[] = { TEXT(""), TEXT(""), TEXT("battle, target outside the mesh radius"),
        TEXT("battle, target inside the mesh radius"), TEXT("17 km"), TEXT("172 km"), TEXT("197,481 km"),
        TEXT("10,000,000 km"), TEXT("100,000,000 km") };
    const FString name = STEP_NAMES[FMath::Clamp(static_cast<int32>(mStep), 0, UE_ARRAY_COUNT(STEP_NAMES) - 1)];
    Check(mPlaceFrames > 0 && mFramesPlaced == mPlaceFrames, name + TEXT(": pool mesh every frame"),
        FString::Printf(TEXT("NPC %d, %d of %d frames, centre error max %.3f cm, AI tier %d"), mTarget,
        mFramesPlaced, mPlaceFrames, mPlaceErrorMaxCm, mAiTierSeen));
    Check(mFramesOthersOk == mFramesChecked, name + (mExpectedOthers == INDEX_NONE
        ? TEXT(": others within 31 meshes") : TEXT(": others hold 31 meshes")),
        FString::Printf(TEXT("others %d..%d over %d frames"), mOthersMin, mOthersMax, mFramesChecked));
    Check(mHasResolved && FMath::Abs(mResolvedRadiusM - mExpectedRadiusM) <= ZOOMNPC_RADIUS_TOLERANCE_M,
        name + TEXT(": resolved with its pool mesh, framed by its plain hull"),
        FString::Printf(TEXT("resolved %d radius %.4f m, plain hull %.4f m, drawn extent %.4f m"), mHasResolved,
        mResolvedRadiusM, mExpectedRadiusM, mDrawnExtentM));
    const bool bRide = mStep == EStep::Ride17 || mStep == EStep::Ride172 || mStep == EStep::RideFar
        || mStep == EStep::Ride1e7 || mStep == EStep::Ride1e8;
    if (mStep == EStep::Ride17 || mStep == EStep::Ride172 || mStep == EStep::RideFar)
    {
        Check(mWasNearDrawn && mHasNearCoverage, name + TEXT(": near pass covers the panel centre"),
            FString::Printf(TEXT("split capture %d, centre coverage %.3f"), mWasNearDrawn, mNearCoverage));
    }
    if (mStep == EStep::Ride1e7 || mStep == EStep::Ride1e8)
    {
        // At the zoom cap the hull is a few capture px at 1e7 km and under one at 1e8 km: the near pass is drawn from
        // 1 px (Q10) and must cover the centre from ZOOMNPC_COVERED_MIN_PX
        const bool bExpectDrawn = mTargetPxMax >= 1.0;
        Check(mWasNearDrawn == bExpectDrawn && (mTargetPxMax < ZOOMNPC_COVERED_MIN_PX || mHasNearCoverage),
            name + TEXT(": near pass drawn from 1 capture px, covering the centre when wide enough"),
            FString::Printf(TEXT("target %.2f px, split capture %d, centre coverage %.3f"), mTargetPxMax,
            mWasNearDrawn, mNearCoverage));
        Check(mRenderScaleMin < 1.0 && mScaleMismatchMax <= ZOOMNPC_SCALE_TOLERANCE && mWorldMaxCm > 0.0
            && mWorldMaxCm < UE_LARGE_HALF_WORLD_MAX, name + TEXT(": pulled in like a body, inside UE's world"),
            FString::Printf(TEXT("render scale %.3e, resolver mismatch %.2e, |centre| max %.4e cm (limit %.4e)"),
            mRenderScaleMin, mScaleMismatchMax, mWorldMaxCm, UE_LARGE_HALF_WORLD_MAX));
    }
    if (bRide)
    {
        Check(mAimFrames > 0 && mAimErrorMaxPx <= ZOOMNPC_AIM_MAX_PX, name + TEXT(": aimed from the capture eye (placement and resolver agree)"),
            FString::Printf(TEXT("aim error max %.4f capture px over %d frames"), mAimErrorMaxPx, mAimFrames));
    }
    if (mStep == EStep::RideFar || mStep == EStep::Ride1e7 || mStep == EStep::Ride1e8)
    {
        Check(mAiTierSeen == static_cast<uint8>(SOLNpcScale::EAiTier::Far) && mNpcs->GetZoomTargetCpuIndex()
            == INDEX_NONE, name + TEXT(": the target stays Far (rail-placed)"),
            FString::Printf(TEXT("AI tier %d, CPU index %d"), mAiTierSeen, mNpcs->GetZoomTargetCpuIndex()));
    }
}

//////////////////////////////////////////////////////////////////////////
// Selects an NPC ship through the smoke targetable (INDEX_NONE clears the selection)
void FSOLTargetZoomNpcSmoke::SelectNpc(const int32 npcIndex)
{
    mTarget = npcIndex;
    if (npcIndex == INDEX_NONE)
    {
        mTargeting->ClearTarget();
        return;
    }
    mTargetable->Bind(mNpcs.Get(), npcIndex);
    if (mTargeting->FindTargetableCandidate(mTargetable.Get()) == INDEX_NONE)
    {
        mTargeting->RegisterTargetable(TScriptInterface<ISOLTargetable>(mTargetable.Get()));
    }
    mTargeting->RefreshCandidates();
    Check(mTargeting->SelectCandidate(mTargeting->FindTargetableCandidate(mTargetable.Get())),
        FString::Printf(TEXT("select NPC %d"), npcIndex), TEXT("smoke targetable {Ship, NpcIndex}"));
}

//////////////////////////////////////////////////////////////////////////
// Pins the player at the ride's offset from its ship, at that ship's rail velocity, facing it
void FSOLTargetZoomNpcSmoke::PinRide()
{
    FVector3d shipM;
    if (!mNpcs->GetShipPositionM(mRideShip, shipM) || !mNpcs->GetRails().IsValidIndex(mRideShip))
    {
        return;
    }
    const FVector3d playerM = shipM + mRideOffsetDir * mRideDistanceM;
    FSOLShipState state = mShips->GetState();
    state.PositionM = SOLRender::EclipticToUnreal(playerM);
    state.VelocityMps = mShips->GetReferenceVelocityMps() + SOLRender::EclipticToUnreal(
        SOLNpcRail::VelocityMps(mNpcs->GetRails()[mRideShip], mNpcs->GetRailFrame()));
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    state.Orientation = UE::Math::TRotationMatrix<double>::MakeFromXZ(SOLRender::EclipticToUnreal(shipM - playerM),
        SOLRender::EclipticToUnreal(mRideUpDir)).ToQuat();
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Returns the live battle CPU ship of a faction nearest to (bNearest) or farthest from a point; INDEX_NONE if none
int32 FSOLTargetZoomNpcSmoke::PickBattleShip(const FVector3d& pointM, const bool bNearest, const int32 excluded,
    const int32 faction) const
{
    const TConstArrayView<FSOLNpcRail> rails = mNpcs->GetRails();
    const uint8 battle = static_cast<uint8>(SOLNpcScale::EPlacementKind::Battle);
    int32 best = INDEX_NONE;
    double bestKey = TNumericLimits<double>::Max();
    for (const FSOLNpcCpuShip& ship : mNpcs->GetCpuShips())
    {
        if (ship.bHidden != 0 || ship.NpcIndex == excluded || !rails.IsValidIndex(ship.NpcIndex)
            || rails[ship.NpcIndex].Kind != battle || (ship.Faction & 1) != faction)
        {
            continue;
        }
        const double distanceM = (ship.PositionM - pointM).Size();
        const double key = bNearest ? distanceM : -distanceM;
        if (key < bestKey)
        {
            bestKey = key;
            best = ship.NpcIndex;
        }
    }
    return best;
}

//////////////////////////////////////////////////////////////////////////
// Counts the live Mesh-tier CPU ships other than the target
int32 FSOLTargetZoomNpcSmoke::CountOtherMeshes(const int32 target) const
{
    int32 count = 0;
    for (const FSOLNpcCpuShip& ship : mNpcs->GetCpuShips())
    {
        count += ship.bHidden == 0 && ship.NpcIndex != target
            && ship.RenderTier == static_cast<uint8>(SOLNpcScale::ERenderTier::Mesh) ? 1 : 0;
    }
    return count;
}

//////////////////////////////////////////////////////////////////////////
// Logs one check and counts it
void FSOLTargetZoomNpcSmoke::Check(const bool bPassed, const FString& label, const FString& detail)
{
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc CHECK %s: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *label,
        *detail);
    if (bPassed)
    {
        ++mChecksPassed;
        return;
    }
    ++mChecksFailed;
    mFailed += TEXT(" [") + label + TEXT("]");
}

//////////////////////////////////////////////////////////////////////////
// Logs the SUMMARY line, frees the slot, unregisters the targetable and quits
void FSOLTargetZoomNpcSmoke::Finish(ASOLShipPawn& pawn)
{
    mIsFinished = true;
    FWorldDelegates::OnWorldPostActorTick.Remove(mPostTickHandle);
    mPostTickHandle.Reset();
    mRideShip = INDEX_NONE;
    if (mTargeting.IsValid())
    {
        mTargeting->ClearTarget();
        if (mTargetable.IsValid())
        {
            mTargeting->UnregisterTargetable(TScriptInterface<ISOLTargetable>(mTargetable.Get()));
        }
    }
    mTargetable.Reset();
    if (mNpcs.IsValid())
    {
        mNpcs->SetZoomTargetNpc(INDEX_NONE);
    }
    const FString failures = mChecksFailed > 0 ? TEXT(" (FAILURES:") + mFailed + TEXT(")")
        : (mChecksPassed == 0 ? FString(TEXT(" (FAILURES: no checks ran)")) : FString());
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomNpc SUMMARY: %d of %d checks passed after %.1f s%s"), mChecksPassed,
        mChecksPassed + mChecksFailed, mTotalTimeS, *failures);
    if (APlayerController* controller = pawn.GetWorld()->GetFirstPlayerController())
    {
        controller->ConsoleCommand(TEXT("quit"));
    }
}

#endif
