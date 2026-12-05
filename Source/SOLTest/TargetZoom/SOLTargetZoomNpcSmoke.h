/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "Targeting/SOLTargetable.h"

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Engine/EngineBaseTypes.h"
#include "UObject/StrongObjectPtr.h"

#include "SOLTargetZoomNpcSmoke.generated.h"

class USOLNpcSubsystem;

/**
 * Verification-only targetable of the target zoom NPC smoke (SDD 56 Q1, part 56f): one NPC ship as a targeting
 * candidate, {Ship, NpcIndex}, so the NPC path of the zoom runs before the ship targeting of issue #40 exists. Its
 * snapshot is the ship's position this frame (USOLNpcSubsystem::GetShipPositionM) and the placeholder hull's bounding
 * radius. Registered only by FSOLTargetZoomNpcSmoke (not in Shipping); declared outside the guard for the reflection
 * tool.
 */
UCLASS()
class SOLTEST_API USOLZoomNpcSmokeTarget : public UObject, public ISOLTargetable
{
    GENERATED_BODY()

public:

    // Points the targetable at an NPC ship
    void Bind(USOLNpcSubsystem* npcs, int32 npcIndex);

    // Returns the ship's snapshot (Unreal-handed universe frame): its position this frame, no velocity, the hull radius
    virtual FSOLTargetInfo GetTargetInfo() const override;

    // Returns true while the ship has a position (a valid index of the population)
    virtual bool IsTargetAlive() const override;

    // Returns {Ship, NpcIndex}
    virtual FSOLObjectRef GetTargetObjectRef() const override;

private:

    TWeakObjectPtr<USOLNpcSubsystem> mNpcs;
    int32 mNpcIndex = INDEX_NONE;
};

#if !UE_BUILD_SHIPPING

class ASOLShipPawn;
class ASOLTargetZoomCapture;
class USOLAnchorSubsystem;
class USOLShipSubsystem;
class USOLTargetingSubsystem;

/**
 * Verification-only smoke of the target zoom's NPC ship path (-SOLSmokeTargetZoom -SOLZoomNpc, SDD 56 4.7, part
 * 56f). Spawns one 500-ship battle (combat off, MeshBudget 32), requests the panel as the HUD will and selects ships
 * through USOLZoomNpcSmokeTarget: at the battle centre without a target the mesh tier holds 32; with a target outside
 * and inside the mesh radius the target is a mesh on its reserved pool slot and the others hold 31; riding the
 * target at 17 km, 172 km and 197,481 km (Full, Mid, Far rail-placed) its pool mesh is drawn every frame where the
 * subsystem placed it, the resolver frames it by its hull and the near pass covers the panel centre; hiding the panel
 * and clearing the target free the slot. -SOLZoomNpcAB instead spawns the default 1M population and logs the NPC
 * update time with and without a forced Far target, alternating blocks. One CHECK line per check, a SUMMARY line,
 * then quit.
 */
class SOLTEST_API FSOLTargetZoomNpcSmoke
{
public:

    // Out of line, like the destructor
    FSOLTargetZoomNpcSmoke();

    // Restores the options and unregisters the targetable if the script is torn down before it finished
    ~FSOLTargetZoomNpcSmoke();

    // Remembers the world (the set-up runs on the first update, once the game mode spawned the capture actor)
    void Start(ASOLShipPawn& pawn);

    // Runs from the pawn's tick (before the NPC update and the capture actor's tick); true once the SUMMARY is logged
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // The script's steps, in order
    enum class EStep : uint8
    {
        WaitPopulation, Baseline, BattleFar, BattleNear, Ride17, Ride172, RideFar, Ride1e7, Ride1e8, HidePanel,
        ShowAgain, Clear,
        AbWait, AbRun, Done
    };

    // Starts a step: picks and selects its target, resets the step's counters
    void EnterStep(EStep step);

    // Checks one frame of a held target (the others' mesh count, the resolver, the near pass)
    void CheckHeldFrame();

    // Checks the target's pool mesh placement after every actor tick (same render origin as its placement)
    void OnPostActorTick(UWorld* world, ELevelTick tickType, float deltaSeconds);

    // Judges the finished held-target step from its frame counters
    void JudgeHeldStep();

    // Selects an NPC ship through the smoke targetable (INDEX_NONE clears the selection)
    void SelectNpc(int32 npcIndex);

    // Pins the player at an offset from a ship (its velocity, facing it) every frame of a ride
    void PinRide();

    // Returns the live battle CPU ship of a faction nearest to (bNearest) or farthest from a point; INDEX_NONE if none
    int32 PickBattleShip(const FVector3d& pointM, bool bNearest, int32 excluded, int32 faction) const;

    // Returns whether the step holds a target (the battle and ride steps)
    bool IsHeldStep() const;

    // Counts the live Mesh-tier CPU ships other than the target
    int32 CountOtherMeshes(int32 target) const;

    // Logs one check and counts it
    void Check(bool bPassed, const FString& label, const FString& detail);

    // Logs the SUMMARY line, restores the options and quits
    void Finish(ASOLShipPawn& pawn);

    TWeakObjectPtr<UWorld> mWorld;
    TWeakObjectPtr<ASOLTargetZoomCapture> mCapture;
    TWeakObjectPtr<USOLNpcSubsystem> mNpcs;
    TWeakObjectPtr<USOLAnchorSubsystem> mAnchor;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<USOLTargetingSubsystem> mTargeting;
    TStrongObjectPtr<USOLZoomNpcSmokeTarget> mTargetable;

    EStep mStep = EStep::WaitPopulation;
    int32 mStepFrame = 0;
    int32 mTarget = INDEX_NONE;             // Selected NPC
    int32 mAnchorShip = INDEX_NONE;         // The battle ship the battle steps ride beside
    int32 mRideShip = INDEX_NONE;           // Ship the player is pinned to
    double mRideDistanceM = 0.0;
    FVector3d mRideOffsetDir = FVector3d::UnitX();
    FVector3d mRideUpDir = FVector3d::UnitZ();
    FVector3d mBattleCentreM = FVector3d::ZeroVector;
    bool mIsPanelRequested = true;
    bool mIsAb = false;

    // Held-target step counters
    int32 mFramesChecked = 0;
    int32 mFramesPlaced = 0;                // Pool mesh drawn for the target where the subsystem placed it
    int32 mPlaceFrames = 0;                 // Frames the placement was checked (after the actor ticks)
    double mExpectedRadiusM = 0.0;          // The plain hull's half diagonal of the target's faction (SDD 56 4.6)
    int32 mFramesOthersOk = 0;              // Others' mesh count at the expected value
    int32 mOthersMin = MAX_int32;
    int32 mOthersMax = 0;
    int32 mExpectedOthers = INDEX_NONE;     // INDEX_NONE: not checked
    double mPlaceErrorMaxCm = 0.0;
    uint8 mAiTierSeen = 255;
    bool mHasResolved = false;              // The capture resolved the target with its pool mesh
    double mResolvedRadiusM = 0.0;
    bool mHasNearCoverage = false;          // A split capture's near pass covered the panel centre
    double mNearCoverage = -1.0;
    bool mWasNearDrawn = false;
    double mDrawnExtentM = 0.0;             // The resolver's drawn extent (covers the plume mesh)
    double mRenderScaleMin = 1.0;           // The pool mesh's render scale (below 1 beyond 1,000,000 km)
    double mScaleMismatchMax = 0.0;         // Resolver RenderScale against the visuals' scale
    double mWorldMaxCm = 0.0;               // Largest |render centre| (cm): inside UE's world
    double mAimErrorMaxPx = 0.0;            // Render centre direction against the true direction, capture px
    int32 mAimFrames = 0;                   // Frames the aim was measured (after the capture's tick)
    double mTargetPxMax = 0.0;              // The target's diameter in capture px (TargetFraction x side)

    // A/B (NPC update ms with and without a forced Far target, alternating blocks)
    double mAbSumMs[2] = {};
    int32 mAbFrames[2] = {};
    double mAbPhaseSumMs[2][6] = {};        // Per mode, the NPC update phases' sums (FSOLNpcStats)
    TArray<double> mAbSamplesMs[2];         // Per-frame samples (smoke only), for the medians
    bool mIsAbControl = false;              // -SOLZoomNpcABControl: no target in either mode (the noise floor)

    int32 mChecksPassed = 0;
    int32 mChecksFailed = 0;
    FString mFailed;
    double mTotalTimeS = 0.0;
    bool mIsSetUp = false;
    bool mIsFinished = false;
    FDelegateHandle mPostTickHandle;        // FWorldDelegates::OnWorldPostActorTick (placement checks)
};

#endif
