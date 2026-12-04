/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Interaction/SOLDroppedTargetTargetable.h"

#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16Color.h"
#include "UObject/StrongObjectPtr.h"

class ASOLShipPawn;
class ASOLTargetZoomCapture;
class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLCombatSubsystem;
class USOLShipSubsystem;
class USOLTargetingSubsystem;
class UStaticMeshComponent;

/**
 * Verification-only smoke of the target zoom's capture and panel composite (-SOLSmokeTargetZoom, SDD 56 4.5, part 56e).
 * Runs the real ASOLTargetZoomCapture (requesting the panel as the HUD will) and reads its passes and the composite
 * back: nothing captures without a target or without a request; a grey flat emissive read through both passes (near
 * alpha polarity, exposure parity, first capture and steady state); a synthetic composite (flat textures, two occluder
 * discs) against SOLTargetZoom::OccluderSignedDistancePx per pixel, the display curve's grey anchor and the scanlines;
 * Mars and the Sun (split), Earth unsplit (stars behind it), a dropped target at 172 km on a line of sight 0.05 degrees
 * from render +Z and -Z (the exact placement's applied angle); the capture size and rate per quality preset. One CHECK
 * line per check, a SUMMARY line, then quit. Also: no unbound volume overrides the film curve, the tonemapper or (but
 * the pawn's G vision) the saturation and tint; the captures stay ungraded at full G vision while the panel greys and
 * dims both layers alike; the linear output mode is the decode of the display mode. -SOLZoomPanelDump=<folder>
 * writes the panels as PNG (delete after use) and adds the drops-rule comparison (SDD 56 4.5.6): a cluster of drops
 * around the selected one, each rule at magnifications about 1.5, 3, 20 and 150, one PNG per tile.
 */
class SOLTEST_API FSOLTargetZoomPanelSmoke
{
public:

    // Out of line, like the destructor
    FSOLTargetZoomPanelSmoke();

    // Restores the overrides and unregisters the proxy if the script is torn down before it finished
    ~FSOLTargetZoomPanelSmoke();

    // Remembers the world (the set-up runs on the first update, once the game mode spawned the capture actor)
    void Start(ASOLShipPawn& pawn);

    // Runs from the pawn's tick (before the capture actor's tick); returns true once the SUMMARY is logged
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // The script's steps, in order
    enum class EStep : uint8
    {
        Settle, NoRequest, NoTarget, Parity, Synthetic, Mars, MarsVision, Sun, Earth, ParityLit, ParityVision, MakeDrop,
        DropPlusZ, DropMinusZ, DropCluster, DropCompare, Presets, Done
    };

    // Caches the subsystems and the capture actor, builds the scratch targets and the flat sphere, finishes shaders
    void SetUp();

    // Starts a step: teleports, selects and resets the step's counters
    void EnterStep(EStep step);

    // Runs one frame of a capture case (request, wait for a capture, read back and judge); true when it is finished
    bool RunCaptureCase();

    // Reads the capture's passes and the composite back and judges them for the current case
    void JudgeCaptureCase();

    // The parity of a grey flat emissive through both passes (near alpha polarity, exposure); label names the scene
    void RunParity(const TCHAR* label);

    // The synthetic composite: flat textures, two discs, against the C++ signed distance; display anchor; scanlines;
    // the G vision grade on both layers alike; the linear output mode
    void RunSynthetic();

    // Judges the panel at full G vision against the Mars case (grey and dimmed)
    void JudgeVisionCase();

    // Logs the volumes' overrides the panel relies on (film curve, tonemapper, saturation and tint) as checks
    void CheckVolumes();

    // Sets the pawn's G vision weight override (negative clears it)
    void SetVisionOverride(float weight);

    // One frame of the drops cluster: drops one more until all are placed; true when done
    bool RunDropCluster();

    // One frame of the drops-rule comparison: teleports per magnification, captures and dumps each rule; true when done
    bool RunDropCompare();

    // One frame of the preset sweep; true when every preset ran
    bool RunPresets();

    // Teleports the player to an ecliptic position with a body's velocity (zero relative motion), facing lookBody
    // (INDEX_NONE: the attitude is kept)
    void TeleportCoMoving(const FVector3d& positionEclipticM, int32 velocityBody, int32 lookBody = INDEX_NONE);

    // Selects a body as the target
    bool SelectBody(int32 bodyIndex);

    // Draws a panel material into the panel scratch target and reads it back (display values); false on failure
    bool DrawPanel(UMaterialInstanceDynamic& material, int32 sidePx, TArray<FFloat16Color>& outPixels);

    // Reads a render target back; false on failure
    static bool ReadTarget(UTextureRenderTarget2D* target, TArray<FFloat16Color>& outPixels);

    // Counts the non-finite channels of a read-back image
    static int32 CountNonFinite(TConstArrayView<FFloat16Color> pixels);

    // Writes display values as a PNG into the dump folder (when -SOLZoomPanelDump is given)
    void Dump(const FString& name, TConstArrayView<FFloat16Color> pixels, int32 sidePx) const;

    // Logs one check and counts it
    void Check(bool bPassed, const FString& label, const FString& detail);

    // Logs the SUMMARY line, restores the overrides and quits
    void Finish(ASOLShipPawn& pawn);

    TWeakObjectPtr<UWorld> mWorld;
    TWeakObjectPtr<ASOLTargetZoomCapture> mCapture;
    TWeakObjectPtr<USOLAnchorSubsystem> mAnchor;
    TWeakObjectPtr<USOLBodyRegistrySubsystem> mRegistry;
    TWeakObjectPtr<USOLTargetingSubsystem> mTargeting;
    TWeakObjectPtr<USOLCombatSubsystem> mCombat;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TStrongObjectPtr<USOLDroppedTargetTargetable> mDropProxy;
    TStrongObjectPtr<UTextureRenderTarget2D> mPanelTarget;      // The composite drawn by the smoke (FP16)
    TStrongObjectPtr<UTextureRenderTarget2D> mFlatEye;          // Synthetic eye pass (grey)
    TStrongObjectPtr<UTextureRenderTarget2D> mFlatNear;         // Synthetic near pass (grey, transmittance 0)
    TStrongObjectPtr<UTextureRenderTarget2D> mParityEye;        // Parity read-back targets
    TStrongObjectPtr<UTextureRenderTarget2D> mParityNear;
    TStrongObjectPtr<UTextureRenderTarget2D> mStarTarget;       // Wide eye capture (stars)
    TStrongObjectPtr<UMaterialInstanceDynamic> mSyntheticPanel; // The panel material with flat inputs
    TStrongObjectPtr<UMaterialInstanceDynamic> mFlatMaterial;   // Grey flat emissive (parity)
    TStrongObjectPtr<AActor> mRig;                              // Holds the parity sphere
    TWeakObjectPtr<UStaticMeshComponent> mSphere;
    TStrongObjectPtr<AActor> mBiasVolume;                       // The second parity run's exposure bias volume

    EStep mStep = EStep::Settle;
    int32 mStepFrame = 0;
    int32 mMars = INDEX_NONE;
    int32 mSun = INDEX_NONE;
    int32 mEarth = INDEX_NONE;
    int32 mDropSlot = INDEX_NONE;
    int32 mDropCountBefore = 0;
    int32 mPresetIndex = 0;
    int64 mPresetCaptures0 = 0;
    double mPresetTime0 = 0.0;
    int32 mJudgeFrame = 0;                  // Frame of the case's judged capture
    FString mDustCvarBefore;                // The space dust cvar's value before the smoke (restored)
    double mMarsCentreMean = 0.0;           // Mars case (G vision 0): panel centre
    double mDropBoundingRadiusM = 0.0;      // The selected drop's bounding radius (the comparison's cluster unit)
    FVector3d mCompareLineOfSight = FVector3d::ZeroVector;   // Comparison line of sight (combat frame)
    int32 mClusterPlaced = 0;
    int32 mCompareTile = 0;                 // Magnification index x rules + rule index
    int32 mCompareFrame = 0;
    double mCaseMaxAngleRad = 0.0;
    double mTotalTimeS = 0.0;
    bool mIsCaseJudged = false;
    bool mIsSetUp = false;
    bool mIsDone = false;
    bool mIsFinished = false;
    int32 mChecksPassed = 0;
    int32 mChecksFailed = 0;
    FString mFailed;
    FString mDumpFolder;
    FString mCaseName;

    // Read-back scratch (reused, smoke only)
    TArray<FFloat16Color> mEyePixels;
    TArray<FFloat16Color> mNearPixels;
    TArray<FFloat16Color> mPanelPixels;
    TArray<FFloat16Color> mStarPixels;
};

#endif
