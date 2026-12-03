/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

#include "Math/Float16Color.h"
#include "TargetZoom/SOLTargetZoomReadback.h"

#if !UE_BUILD_SHIPPING

class AActor;
class ASOLShipPawn;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class USOLAnchorSubsystem;
class USOLShipSubsystem;
class UStaticMesh;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

/**
 * Verification-only precision experiment of the target zoom's two-pass capture (-SOLSmokeTargetZoomPrecision, SDD 56
 * 4.4, part 56c, the go / no-go gate). A dedicated cone hull (the NPC faction 0 mesh and scale, flat emissive) is
 * placed at scripted distances on a line of sight away from the nearest body, the eye and near captures placed with
 * SOLTargetZoom::PlanZoomPasses and ZoomCameraRotation, while the player flies at 10 km/s along the line of sight and
 * so crosses 10 km render-origin rebases. Every frame of a case (after the universe update) the pass that draws the
 * target is captured supersampled (no AA, no temporal AA, scene colour HDR), read back on the game thread and box
 * filtered to the panel's capture side; its centroid and four mean edge crossings are judged against a double
 * precision CPU prediction from universe doubles (the projected hull vertices: exact polygon and a CPU raster at the
 * same sample centres). Sets: static calibration, radial (target and player co-moving along the line of sight: the
 * true picture is constant), tangential (10 km/s across), rotating hull (0.5 rad/s); a planet limb behind the target
 * (flicker at fixed panel pixels of the magnified eye pass); an occluding moon (the rendered limb in an unsplit eye
 * pass, and the analytic disc cut of a split composite against the exact cone). One LogSOL line per case, a SUMMARY
 * line, then quit. The 1000x limb case alone (both sizes, 315 and 840) carries an accepted-limit waiver (float32
 * render placement, depends on rebase timing, SDD 56 4.4): it reports ACCEPTED-LIMIT under one sample's flicker and
 * counts as passed. -SOLZoomPrecisionFrames=<n> shortens the cases, -SOLZoomPrecisionDump=<folder> writes the first
 * recorded coverage image of each case as PNG (delete after use).
 */
class SOLTEST_API FSOLTargetZoomPrecisionSmoke
{
public:

    // Unbinds the hooks if the script is torn down before it finished
    ~FSOLTargetZoomPrecisionSmoke();

    // Caches the subsystems, spawns the rig, builds the case list and binds the per-frame hooks
    void Start(ASOLShipPawn& pawn);

    // Runs from the pawn's tick; returns true once every case has run (the SUMMARY is logged and the game quits)
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // What a case measures
    enum class ESOLPrecisionSet : uint8
    {
        Static,             // No motion: the metric's own floor
        Radial,             // Co-moving along the line of sight: raw changes and residuals
        Tangential,         // 10 km/s across the line of sight: residuals against the prediction
        Rotating,           // Hull spinning at 0.5 rad/s: residuals
        Limb,               // Planet limb behind the target, fixed to the line of sight: flicker
        OccluderEye,        // Moon in front, unsplit eye pass: rendered limb against the projected mesh
        OccluderSplit,      // Moon in front, split: analytic disc cut of the composite against the exact cone
    };

    // One case
    struct FCase
    {
        ESOLPrecisionSet Set = ESOLPrecisionSet::Static;
        FString Label;
        double DistanceM = 0.0;
        int32 Side = 0;
    };

    // One case's accumulated measurements
    struct FCaseStats
    {
        int32 Frames = 0;
        int32 BadFrames = 0;
        int32 Rebases = 0;
        int32 SplitFrames = 0;
        double ZoomMin = TNumericLimits<double>::Max();
        double ZoomMax = 0.0;
        double CentroidStep = 0.0;          // Raw frame-to-frame centroid change (max over axes, px)
        double EdgeStep = 0.0;              // Raw frame-to-frame edge change (max over the four, px)
        double ResidualStep = 0.0;          // Frame-to-frame change of measured minus CPU raster (centroid, edges)
        double ResidualAbs = 0.0;           // Largest |measured minus CPU raster| (the instrument's agreement)
        double CentroidOffset = 0.0;        // Largest |measured centroid minus the exact polygon centroid|
        double ExtentError = 0.0;           // Largest |measured edge minus the exact polygon's edge|
        double Flicker = 0.0;               // Largest frame-to-frame change at a fixed panel pixel / contrast
        double LimbStep = 0.0;              // Largest frame-to-frame change of the limb's mean crossing (eye px)
        double CutError = 0.0;              // Largest occluder cut error (px)
        double DiscError = 0.0;             // Largest OccluderDisc edge minus the exact cone edge (px)
        double CameraAngle = 0.0;           // Largest angle between the requested and the applied capture rotation
        double Tessellation = 0.0;          // Largest projected-mesh limb minus the smooth sphere limb (px, info)
        FString FirstBad;
        FString LastResidual;               // The last frame's signed residuals (diagnostics)
    };

    // The previous frame's metrics (for the frame-to-frame changes)
    struct FFrameMetrics
    {
        bool bValid = false;
        FVector2D Centroid = FVector2D::ZeroVector;
        FSOLZoomEdges Edges;
        FVector2D CentroidResidual = FVector2D::ZeroVector;
        FSOLZoomEdges EdgeResidual;
        TArray<float> LimbValues;
        double LimbX = 0.0;                 // The limb's mean crossing over the middle rows (eye px)
        bool bHasLimb = false;
    };

    // Builds the case list (both capture sides)
    void BuildCases();

    // Fixes the case's line of sight, attitude and capture size; recreates the render targets when the side changes
    void BeginCase();

    // Logs the case line and its verdict
    void EndCase();

    // Sets the player's velocity after the ship step (10 km/s along the line of sight, zero in the static case)
    void HandleShipsStepped(float realDeltaSeconds);

    // Places, captures, reads back and measures one frame once the universe update is final
    void HandleUniverseUpdated();

    // Counts the render-origin rebases of the case
    void HandleRenderOriginShifted(const FVector& shiftCm);

    // Configures a scene capture: absolute transform, show-only list, scene colour HDR, no AA or post effects
    void ConfigureCapture(USceneCaptureComponent2D& capture);

    // Places a capture at an absolute location and rotation and records the angle left between requested and applied
    // (USceneComponent drops a rotation change under 1e-4 degrees, SDD 56 4.4; no detour, the angle is measured)
    void PlaceCapture(USceneCaptureComponent2D& capture, const FVector& locationCm, const FQuat& rotation);

    // Creates a flat emissive instance of the body material (no sunlight, no ambient)
    UMaterialInstanceDynamic* MakeFlatMaterial(const FLinearColor& emissive);

    // Creates a hidden, non-colliding static mesh component on the rig
    UStaticMeshComponent* MakeMeshComponent(UStaticMesh* mesh, UMaterialInstanceDynamic* material);

    // Reads a static mesh's LOD0 vertex positions (cm, local); false if neither the render data nor the mesh
    // description is readable
    static bool ReadMeshVertices(const UStaticMesh& mesh, TArray<FVector3d>& outVertices,
        TArray<uint32>* outIndices = nullptr);

    // Captures one pass and reads back a channel, box-filtered and normalised by its own peak; false when empty
    bool CaptureChannel(USceneCaptureComponent2D& capture, int32 channel, TArray<float>& outCoverage);

    // Projects mesh vertices (local cm, scaled and rotated, at an origin relative to the camera in m) to panel px
    // (kept in mProjected, in vertex order) and returns their convex hull; false if a vertex is behind the camera
    bool ProjectHull(TConstArrayView<FVector3d> verticesCm, const FQuat4d& rotation, const FVector3d& scale,
        const FVector3d& originRelM, double focalPx, TArray<FVector2D>& outHull);

    // The exact smooth-sphere limb crossing on a panel row (bisection of the angle to the sphere centre), from the
    // panel centre toward +x; false if the row misses the limb
    bool ExactLimbX(const FVector3d& sphereRelM, double radiusM, double focalPx, double rowY, double& outX) const;

    // Records a check result in the case stats
    void MarkBad(const FString& reason);

    // Logs the SUMMARY line, destroys the rig, unbinds the hooks and quits
    void Finish(ASOLShipPawn& pawn);

    TWeakObjectPtr<USOLAnchorSubsystem> mAnchor;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<AActor> mRig;
    TWeakObjectPtr<USceneCaptureComponent2D> mEyeCapture;
    TWeakObjectPtr<USceneCaptureComponent2D> mNearCapture;
    TWeakObjectPtr<UTextureRenderTarget2D> mEyeTarget;
    TWeakObjectPtr<UTextureRenderTarget2D> mNearTarget;
    TWeakObjectPtr<UStaticMeshComponent> mHull;
    TWeakObjectPtr<UStaticMeshComponent> mSphere;   // The planet (limb) or the moon (occluder)
    FDelegateHandle mShipsSteppedHandle;
    FDelegateHandle mUniverseUpdatedHandle;
    FDelegateHandle mOriginShiftedHandle;

    TArray<FVector3d> mHullVerticesCm;
    TArray<FVector3d> mSphereVerticesCm;
    TArray<uint32> mHullIndices;            // The hull's LOD0 triangles (the CPU raster reference)
    FVector3d mHullScale = FVector3d::OneVector;
    FVector3d mHullBoundsOriginM = FVector3d::ZeroVector;
    FVector3d mHullBoundsExtentM = FVector3d::ZeroVector;
    double mHullRadiusM = 0.0;

    TArray<FCase> mCases;
    int32 mCaseIndex = INDEX_NONE;
    int32 mCaseFrame = 0;                   // Frames run in the case (warm-up included)
    int32 mFramesPerCase = 120;
    int32 mTargetSide = 0;                  // The render targets' panel side (their size is side x supersample)
    FCaseStats mStats;
    FFrameMetrics mPrev;
    FVector3d mLineOfSight = FVector3d::ForwardVector;  // Unit, Unreal-handed universe, fixed per case
    FVector3d mAcross = FVector3d::RightVector;         // Unit, the tangential direction (camera right at the start)
    FQuat4d mHullRotation0 = FQuat4d::Identity;
    FVector3d mSpinAxis = FVector3d::UpVector;
    FVector3d mCamF = FVector3d::ForwardVector;         // This frame's capture camera axes (Unreal-handed)
    FVector3d mCamR = FVector3d::RightVector;
    FVector3d mCamU = FVector3d::UpVector;
    int32 mFrameSide = 0;                               // This frame's panel capture side (px)
    FString mDumpFolder;
    bool mIsDumped = false;                 // The case's first recorded coverage image was written
    bool mIsDone = false;
    bool mIsFinished = false;
    int32 mCasesPassed = 0;
    int32 mCasesAccepted = 0;               // Passed under the documented accepted-limit waiver (counted in passed)
    int32 mCasesFailed = 0;
    FString mFailedCases;
    double mTotalTimeS = 0.0;

    // Read-back scratch (reused, smoke only)
    TArray<FFloat16Color> mPixels;
    TArray<float> mChannel;
    TArray<float> mCoverage;
    TArray<float> mPredicted;
    TArray<FVector2D> mPoints;
    TArray<FVector2D> mProjected;
    TArray<uint8> mSampleMask;
    TArray<FVector2D> mHullPx;
    TArray<FVector2D> mSpherePx;
};

#endif
