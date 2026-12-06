/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLRenderPlacement.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "StaticMeshResources.h"
#if WITH_EDITORONLY_DATA
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#endif

namespace
{
    constexpr int32 PRECISION_SUPERSAMPLE = 4;          // Capture samples per panel px per axis (16 per px)
    constexpr int32 PRECISION_WARMUP_FRAMES = 4;        // Frames placed and captured before a case records
    constexpr double PRECISION_STEP_S = 1.0 / 60.0;     // Scripted time per frame of the relative motion
    constexpr double PRECISION_SPEED_MPS = 10000.0;     // Player speed along the line of sight, tangential speed
    constexpr double PRECISION_SPIN_RAD_PER_S = 0.5;    // Rotating hull
    constexpr double PRECISION_TIMEOUT_S = 3600.0;      // Whole-run safety cap
    constexpr double PRECISION_STEP_LIMIT_PX = 0.1;     // Pass criteria (SDD 56 4.4)
    constexpr double PRECISION_CENTROID_LIMIT_PX = 0.5;
    constexpr double PRECISION_EXTENT_LIMIT_PX = 1.0;
    constexpr double PRECISION_FLICKER_LIMIT = 0.02;
    // Accepted limit (SDD 56 4.4, user decision): the 1000x limb case, at both panel sizes (315 and 840), whose
    // flicker is an engine float32 limit, not a zoom error. Its sphere channel has no AA, and float32 rounding of the
    // camera and the planet in render space (about 0.1 cm at about 58 km, varying with the camera's offset from the
    // render origin) moves the limb by about 1e-3 supersample px, which flips a few binary limb samples. Which samples
    // flip depends on rebase timing, so either size can pass or flicker from run to run. One flipped sample is 1/16 of
    // a coverage px (0.0625 before the panel's bilinear magnification), above the 0.02 limit, so the case is waived up
    // to one sample's worth. No other case or limit is waived.
    const TCHAR* const PRECISION_ACCEPTED_LIMB_LABEL = TEXT("1000x");
    constexpr double PRECISION_ACCEPTED_FLICKER_LIMIT = 0.07;
    constexpr double PRECISION_CUT_LIMIT_PX = 0.5;
    constexpr double PRECISION_LIMB_DISTANCE = 3.0;     // Planet distance over the target distance...
    constexpr double PRECISION_LIMB_SIN = 0.2;          // ...and its radius over its distance
    constexpr double PRECISION_MOON_DISTANCE = 0.5;     // Moon distance over the target distance...
    constexpr double PRECISION_MOON_SIN = 0.05;         // ...its radius over its distance...
    constexpr double PRECISION_MOON_EDGE = -0.08;       // ...and its edge right of the panel centre over the side
                                                        // (left: the hull's wide base, the moon still to the right)
    constexpr double PRECISION_CUT_BAND = 0.03;         // Rows within this fraction of the side of the centre
    constexpr double PRECISION_MAX_MARGIN = 1.0 + 5.0e-6; // The MAX case just beyond the fill boundary
    const FLinearColor PRECISION_HULL_COLOR(0.5f, 0.0f, 0.0f);
    const FLinearColor PRECISION_SPHERE_COLOR(0.0f, 0.5f, 0.0f);
    const FVector3d PRECISION_HULL_SHAPE(0.4, 0.4, 1.0);   // The NPC faction 0 hull's shape scale (SOLNpcVisuals)
    constexpr double PRECISION_BASIC_SHAPE_CM = 100.0;

    //////////////////////////////////////////////////////////////////////////
    // Sets a console variable from a string
    void PrecisionSetCvar(const TCHAR* name, const TCHAR* value)
    {
        if (IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name))
        {
            cvar->Set(value, ECVF_SetByCode);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // The largest absolute difference of the four edges
    double EdgeDelta(const FSOLZoomEdges& a, const FSOLZoomEdges& b)
    {
        return FMath::Max(FMath::Max(FMath::Abs(a.Left - b.Left), FMath::Abs(a.Right - b.Right)),
            FMath::Max(FMath::Abs(a.Top - b.Top), FMath::Abs(a.Bottom - b.Bottom)));
    }

    //////////////////////////////////////////////////////////////////////////
    // The four edges of a minus b
    FSOLZoomEdges EdgeDifference(const FSOLZoomEdges& a, const FSOLZoomEdges& b)
    {
        FSOLZoomEdges d;
        d.bValid = a.bValid && b.bValid;
        d.Left = a.Left - b.Left;
        d.Right = a.Right - b.Right;
        d.Top = a.Top - b.Top;
        d.Bottom = a.Bottom - b.Bottom;
        return d;
    }

    //////////////////////////////////////////////////////////////////////////
    // The largest absolute component of a 2D vector
    double MaxAbs(const FVector2D& v)
    {
        return FMath::Max(FMath::Abs(v.X), FMath::Abs(v.Y));
    }

    //////////////////////////////////////////////////////////////////////////
    // The name of a case set
    const TCHAR* SetName(int32 set)
    {
        static const TCHAR* NAMES[] = { TEXT("static"), TEXT("radial"), TEXT("tangential"), TEXT("rotating"),
            TEXT("limb"), TEXT("occluder-eye"), TEXT("occluder-split") };
        return set >= 0 && set < static_cast<int32>(UE_ARRAY_COUNT(NAMES)) ? NAMES[set] : TEXT("?");
    }
}

//////////////////////////////////////////////////////////////////////////
// Unbinds the hooks if the script is torn down before it finished (the pawn's EndPlay)
FSOLTargetZoomPrecisionSmoke::~FSOLTargetZoomPrecisionSmoke()
{
    if (mShips.IsValid())
    {
        mShips->OnShipsStepped().Remove(mShipsSteppedHandle);
    }
    if (mAnchor.IsValid())
    {
        mAnchor->OnUniverseUpdated().Remove(mUniverseUpdatedHandle);
        mAnchor->OnRenderOriginShifted().Remove(mOriginShiftedHandle);
    }
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems, spawns the rig, builds the case list and binds the per-frame hooks
void FSOLTargetZoomPrecisionSmoke::Start(ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    mAnchor = world->GetSubsystem<USOLAnchorSubsystem>();
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_PRECISION_FRAMES, mFramesPerCase);
    mFramesPerCase = FMath::Max(mFramesPerCase, 3);
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_PRECISION_DUMP, mDumpFolder);
    PrecisionSetCvar(SOL::SpaceDust::CVAR_ENABLED, TEXT("0"));

    // The rig: two captures, the hull and a sphere (planet or moon), drawn only by scene captures
    FActorSpawnParameters params;
    params.ObjectFlags |= RF_Transient;
    AActor* rig = world->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, params);
    USceneComponent* root = NewObject<USceneComponent>(rig);
    rig->SetRootComponent(root);
    root->RegisterComponent();
    mRig = rig;
    UStaticMesh* hullMesh = LoadObject<UStaticMesh>(nullptr, SOL::Paths::NPC_HULL_MESH_FACTION_0);
    UStaticMesh* sphereMesh = LoadObject<UStaticMesh>(nullptr, SOL::Paths::BODY_MESH);
    if (mAnchor == nullptr || mShips == nullptr || hullMesh == nullptr || sphereMesh == nullptr
        || !ReadMeshVertices(*hullMesh, mHullVerticesCm, &mHullIndices)
        || !ReadMeshVertices(*sphereMesh, mSphereVerticesCm))
    {
        UE_LOG(LogSOL, Error, TEXT("SmokeTargetZoomPrecision: rig setup failed (subsystems, meshes or vertices)"));
        mIsDone = true;
        return;
    }
    mHull = MakeMeshComponent(hullMesh, MakeFlatMaterial(PRECISION_HULL_COLOR));
    mSphere = MakeMeshComponent(sphereMesh, MakeFlatMaterial(PRECISION_SPHERE_COLOR));
    for (int32 i = 0; i < 2; ++i)
    {
        USceneCaptureComponent2D* capture = NewObject<USceneCaptureComponent2D>(rig);
        capture->SetupAttachment(root);
        ConfigureCapture(*capture);
        capture->RegisterComponent();
        (i == 0 ? mEyeCapture : mNearCapture) = capture;
    }

    // The hull: the NPC scale of the cone, its local bounds in metres and its bounding sphere (SDD 56 4.6)
    mHullScale = PRECISION_HULL_SHAPE * (SOL::NPC_HULL_LENGTH_M * SOL::METERS_TO_CM / PRECISION_BASIC_SHAPE_CM);
    const FBoxSphereBounds meshBounds = hullMesh->GetBounds();
    mHullBoundsOriginM = FVector3d(meshBounds.Origin) / SOL::METERS_TO_CM;
    mHullBoundsExtentM = FVector3d(meshBounds.BoxExtent) / SOL::METERS_TO_CM;
    mHullRadiusM = SOLTargetZoom::HullBounds(FVector3d::ZeroVector, FQuat4d::Identity, mHullScale,
        mHullBoundsOriginM, mHullBoundsExtentM).RadiusM;
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomPrecision: hull %d vertices, bounds origin %s m extent %s m, radius "
        "%.7f m, %d triangles; sphere %d vertices; %d frames per case, supersample %d"), mHullVerticesCm.Num(),
        *mHullBoundsOriginM.ToString(), *mHullBoundsExtentM.ToString(), mHullRadiusM, mHullIndices.Num() / 3,
        mSphereVerticesCm.Num(), mFramesPerCase, PRECISION_SUPERSAMPLE);

    BuildCases();
    mShipsSteppedHandle = mShips->OnShipsStepped().AddRaw(this, &FSOLTargetZoomPrecisionSmoke::HandleShipsStepped);
    mUniverseUpdatedHandle = mAnchor->OnUniverseUpdated().AddRaw(this,
        &FSOLTargetZoomPrecisionSmoke::HandleUniverseUpdated);
    mOriginShiftedHandle = mAnchor->OnRenderOriginShifted().AddRaw(this,
        &FSOLTargetZoomPrecisionSmoke::HandleRenderOriginShifted);
    mCaseIndex = 0;
    BeginCase();
}

//////////////////////////////////////////////////////////////////////////
// Runs from the pawn's tick; returns true once every case has run
bool FSOLTargetZoomPrecisionSmoke::Update(ASOLShipPawn& pawn, float realDeltaSeconds)
{
    mTotalTimeS += realDeltaSeconds;
    if (!mIsDone && mTotalTimeS > PRECISION_TIMEOUT_S)
    {
        mFailedCases += TEXT(" timeout");
        ++mCasesFailed;
        mIsDone = true;
    }
    if (mIsDone && !mIsFinished)
    {
        Finish(pawn);
    }
    return mIsFinished;
}

//////////////////////////////////////////////////////////////////////////
// Builds the case list (both capture sides)
void FSOLTargetZoomPrecisionSmoke::BuildCases()
{
    const double r = mHullRadiusM;
    const double minHalf = 0.5 * FMath::DegreesToRadians(SOL::TargetZoom::MIN_FOV_DEG);

    // Returns the distance at which the bounding sphere fills a zoom
    auto zoomDistance = [r](double zoom) { return r * FMath::Sqrt(zoom * zoom + 1.0); };
    struct FDistance
    {
        const TCHAR* Label;
        double DistanceM;
    };
    const FDistance distances[] = {
        { TEXT("1x"), r * UE_DOUBLE_SQRT_2 * 1.01 },
        { TEXT("100x"), zoomDistance(100.0) },
        { TEXT("200x"), zoomDistance(200.0) },
        { TEXT("500x"), zoomDistance(500.0) },
        { TEXT("1000x"), zoomDistance(1000.0) },
        { TEXT("10000x"), zoomDistance(10000.0) },
        { TEXT("6Mx"), zoomDistance(6.0e6) },
        { TEXT("MAX"), r / FMath::Sin(minHalf) * PRECISION_MAX_MARGIN },
        { TEXT("400000km"), 4.0e8 },
    };
    // 315 px is the 1080p panel; 840 px is a stress bound only: at the automatic UI scale (height / 720, SDD 8
    // Amendment 4) the 4K panel is 630 px, while an 8K panel (1260 px) is past what this gate covers
    for (const int32 side : { 315, 840 })
    {
        mCases.Add({ ESOLPrecisionSet::Static, TEXT("10000x"), zoomDistance(10000.0), side });
        for (const ESOLPrecisionSet set : { ESOLPrecisionSet::Radial, ESOLPrecisionSet::Tangential,
            ESOLPrecisionSet::Rotating })
        {
            for (const FDistance& d : distances)
            {
                mCases.Add({ set, d.Label, d.DistanceM, side });
            }
        }
        mCases.Add({ ESOLPrecisionSet::Limb, TEXT("1000x"), zoomDistance(1000.0), side });
        mCases.Add({ ESOLPrecisionSet::Limb, TEXT("MAX"), distances[7].DistanceM, side });
        mCases.Add({ ESOLPrecisionSet::OccluderEye, TEXT("100x"), zoomDistance(100.0), side });
        mCases.Add({ ESOLPrecisionSet::OccluderSplit, TEXT("1000x"), zoomDistance(1000.0), side });
        mCases.Add({ ESOLPrecisionSet::OccluderSplit, TEXT("MAX"), distances[7].DistanceM, side });
    }
}

//////////////////////////////////////////////////////////////////////////
// Fixes the case's line of sight, attitude and capture size; recreates the render targets when the side changes
void FSOLTargetZoomPrecisionSmoke::BeginCase()
{
    const FCase& c = mCases[mCaseIndex];
    mStats = FCaseStats();
    mPrev = FFrameMetrics();
    mCaseFrame = 0;
    mIsDumped = false;

    // Render targets sized side x supersample, linear FP16
    if (c.Side != mTargetSide)
    {
        mTargetSide = c.Side;
        const int32 size = c.Side * PRECISION_SUPERSAMPLE;
        for (int32 i = 0; i < 2; ++i)
        {
            UTextureRenderTarget2D* target = NewObject<UTextureRenderTarget2D>(mRig.Get());
            target->ClearColor = FLinearColor::Black;
            target->InitCustomFormat(size, size, PF_FloatRGBA, true);
            target->UpdateResourceImmediate(true);
            (i == 0 ? mEyeTarget : mNearTarget) = target;
            (i == 0 ? mEyeCapture : mNearCapture)->TextureTarget = target;
        }
    }

    // Line of sight away from the anchor body (the player flies along it), camera basis and hull attitude
    const FVector3d away = SOLRender::EclipticToUnreal(mAnchor->GetObserverPositionM() - mAnchor->GetAnchorPositionM());
    mLineOfSight = away.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector3d::ForwardVector);
    const FQuat4d camera = SOLTargetZoom::ZoomCameraRotation(mLineOfSight, FVector3d::UpVector,
        FVector3d::RightVector);
    const FVector3d f0 = camera.GetAxisX();
    const FVector3d r0 = camera.GetAxisY();
    const FVector3d u0 = camera.GetAxisZ();
    mAcross = r0;
    const FVector3d hullAxis = (r0 + 0.35 * f0 + 0.18 * u0).GetSafeNormal();
    mHullRotation0 = UE::Math::TRotationMatrix<double>::MakeFromZX(hullAxis, f0).ToQuat();
    mSpinAxis = (u0 + 0.3 * f0).GetSafeNormal();

    // Show-only lists: the near pass draws the hull; the eye pass the hull, the moon or the planet
    mEyeCapture->ClearShowOnlyComponents();
    mNearCapture->ClearShowOnlyComponents();
    mNearCapture->ShowOnlyComponent(mHull.Get());
    if (c.Set == ESOLPrecisionSet::Limb)
    {
        mEyeCapture->ShowOnlyComponent(mSphere.Get());
    }
    else
    {
        mEyeCapture->ShowOnlyComponent(mHull.Get());
        if (c.Set == ESOLPrecisionSet::OccluderEye)
        {
            mEyeCapture->ShowOnlyComponent(mSphere.Get());
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Logs the case line and its verdict
void FSOLTargetZoomPrecisionSmoke::EndCase()
{
    const FCase& c = mCases[mCaseIndex];
    const FCaseStats& s = mStats;
    const bool bTargetSet = c.Set == ESOLPrecisionSet::Static || c.Set == ESOLPrecisionSet::Radial
        || c.Set == ESOLPrecisionSet::Tangential || c.Set == ESOLPrecisionSet::Rotating;
    const bool bRawJudged = c.Set == ESOLPrecisionSet::Static || c.Set == ESOLPrecisionSet::Radial;
    const bool bNeedsRebase = c.Set != ESOLPrecisionSet::Static;
    TArray<FString> failures;
    if (s.BadFrames > 0)
    {
        failures.Add(FString::Printf(TEXT("%d bad frames (%s)"), s.BadFrames, *s.FirstBad));
    }
    if (bNeedsRebase && s.Rebases == 0)
    {
        failures.Add(TEXT("no rebase"));
    }
    if (bTargetSet)
    {
        if (bRawJudged && (s.CentroidStep > PRECISION_STEP_LIMIT_PX || s.EdgeStep > PRECISION_STEP_LIMIT_PX))
        {
            failures.Add(TEXT("raw step"));
        }
        if (s.ResidualStep > PRECISION_STEP_LIMIT_PX)
        {
            failures.Add(TEXT("residual step"));
        }
        if (s.CentroidOffset > PRECISION_CENTROID_LIMIT_PX)
        {
            failures.Add(TEXT("centroid offset"));
        }
        if (s.ExtentError > PRECISION_EXTENT_LIMIT_PX)
        {
            failures.Add(TEXT("extent"));
        }
    }
    // The limb flicker, with the accepted-limit waiver for the 1000x limb case at both sizes (up to one flipped sample)
    const FString name = FString::Printf(TEXT("%s/%s/%d"), SetName(static_cast<int32>(c.Set)), *c.Label, c.Side);
    const bool bWaived = c.Set == ESOLPrecisionSet::Limb && c.Label == PRECISION_ACCEPTED_LIMB_LABEL;
    const double flickerLimit = bWaived ? PRECISION_ACCEPTED_FLICKER_LIMIT : PRECISION_FLICKER_LIMIT;
    if (c.Set == ESOLPrecisionSet::Limb && s.Flicker > flickerLimit)
    {
        failures.Add(TEXT("limb flicker"));
    }
    if ((c.Set == ESOLPrecisionSet::OccluderEye || c.Set == ESOLPrecisionSet::OccluderSplit)
        && (s.CutError > PRECISION_CUT_LIMIT_PX || s.DiscError > PRECISION_CUT_LIMIT_PX))
    {
        failures.Add(TEXT("occluder cut"));
    }
    const bool bPassed = failures.Num() == 0;
    const bool bAccepted = bPassed && bWaived && s.Flicker > PRECISION_FLICKER_LIMIT;
    const TCHAR* verdict = !bPassed ? TEXT("FAIL") : bAccepted ? TEXT("ACCEPTED-LIMIT") : TEXT("PASS");
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomPrecision CASE %s: %s | D %.6g m, frames %d, rebases %d, split %d, "
        "zoom %.6g..%.6g | centroid step %.5f, edge step %.5f, residual step %.5f, |residual| %.5f, centroid offset "
        "%.5f, extent error %.5f px | flicker %.5f, limb step %.5f eye px | cut %.5f, disc %.2e, tessellation %.4f "
        "px | camera angle %.2e rad | last residual %s%s%s"),
        *name, verdict, c.DistanceM, s.Frames, s.Rebases, s.SplitFrames, s.ZoomMin,
        s.ZoomMax, s.CentroidStep, s.EdgeStep, s.ResidualStep, s.ResidualAbs, s.CentroidOffset, s.ExtentError,
        s.Flicker, s.LimbStep, s.CutError, s.DiscError, s.Tessellation, s.CameraAngle, *s.LastResidual,
        (bPassed && !bAccepted) ? TEXT("") : TEXT(" | "),
        bAccepted ? *FString::Printf(TEXT("accepted limit: engine float32 render placement, flicker %.5f under one "
            "sample (%.2f), SDD 56 4.4"), s.Flicker, PRECISION_ACCEPTED_FLICKER_LIMIT)
            : *FString::Join(failures, TEXT(", ")));
    if (bPassed)
    {
        ++mCasesPassed;
        mCasesAccepted += bAccepted ? 1 : 0;
    }
    else
    {
        ++mCasesFailed;
        mFailedCases += TEXT(" ") + name;
    }
}

//////////////////////////////////////////////////////////////////////////
// Sets the player's velocity after the ship step (10 km/s along the line of sight, zero in the static case)
void FSOLTargetZoomPrecisionSmoke::HandleShipsStepped(float /*realDeltaSeconds*/)
{
    if (mIsDone || !mCases.IsValidIndex(mCaseIndex) || !mShips.IsValid())
    {
        return;
    }
    const bool bStatic = mCases[mCaseIndex].Set == ESOLPrecisionSet::Static;
    mShips->SetVelocityMps(bStatic ? FVector3d::ZeroVector : mLineOfSight * PRECISION_SPEED_MPS);
}

//////////////////////////////////////////////////////////////////////////
// Counts the render-origin rebases of the case (recorded frames only)
void FSOLTargetZoomPrecisionSmoke::HandleRenderOriginShifted(const FVector& /*shiftCm*/)
{
    if (mCaseFrame >= PRECISION_WARMUP_FRAMES)
    {
        ++mStats.Rebases;
    }
}

//////////////////////////////////////////////////////////////////////////
// Places, captures, reads back and measures one frame once the universe update is final
void FSOLTargetZoomPrecisionSmoke::HandleUniverseUpdated()
{
    if (mIsDone || !mCases.IsValidIndex(mCaseIndex) || !mRig.IsValid() || !mAnchor.IsValid())
    {
        return;
    }
    using namespace SOLTargetZoom;
    using namespace SOLTargetZoomReadback;
    const FCase& c = mCases[mCaseIndex];
    const int32 side = c.Side;
    const double timeS = mCaseFrame * PRECISION_STEP_S;
    const bool bRecord = mCaseFrame >= PRECISION_WARMUP_FRAMES;

    // Target geometry relative to the observer (Unreal-handed universe, m, doubles): the bounds centre on the line of
    // sight, plus the tangential motion; the hull origin from its rotated bounds offset
    FQuat4d hullRotation = mHullRotation0;
    if (c.Set == ESOLPrecisionSet::Rotating)
    {
        hullRotation = FQuat4d(mSpinAxis, PRECISION_SPIN_RAD_PER_S * timeS) * mHullRotation0;
    }
    const FSOLZoomBounds bounds = HullBounds(FVector3d::ZeroVector, hullRotation, mHullScale, mHullBoundsOriginM,
        mHullBoundsExtentM);
    FVector3d centreRel = mLineOfSight * c.DistanceM;
    if (c.Set == ESOLPrecisionSet::Tangential)
    {
        centreRel += mAcross * (PRECISION_SPEED_MPS * timeS);
    }
    const FVector3d hullOriginRel = centreRel - bounds.CentreM;
    const double distanceM = centreRel.Size();
    const FSOLZoomView view = ComputeZoomView(bounds.RadiusM, distanceM, SOL::TargetZoom::MIN_FOV_DEG);
    const FSOLZoomPassPlan plan = PlanZoomPasses(distanceM, view.HalfFovRad, bounds.RadiusM, bounds.RadiusM,
        SOL::TargetZoom::NEAR_PASS_FOV_DEG, SOL::TargetZoom::NEAR_CLIP_RADII, SOL::TargetZoom::NEAR_CLIP_MIN_M);
    const FQuat4d cameraRotation = ZoomCameraRotation(centreRel, FVector3d::UpVector, FVector3d::RightVector);
    mCamF = cameraRotation.GetAxisX();
    mCamR = cameraRotation.GetAxisY();
    mCamU = cameraRotation.GetAxisZ();
    mFrameSide = side;

    // Which pass is measured: the eye pass for the limb and the unsplit cases, else the near pass
    const bool bEyePass = c.Set == ESOLPrecisionSet::Limb || c.Set == ESOLPrecisionSet::OccluderEye || !plan.bSplit;
    const FVector3d cameraRel = bEyePass ? FVector3d::ZeroVector : centreRel - mCamF * plan.NearStandOffM;
    const double captureHalf = bEyePass ? plan.EyeHalfFovRad : plan.NearHalfFovRad;
    const float fovDeg = static_cast<float>(FMath::RadiansToDegrees(2.0 * captureHalf));
    const double focalPx = 0.5 * side / FMath::Tan(0.5 * FMath::DegreesToRadians(static_cast<double>(fovDeg)));
    const double panelFocalPx = 0.5 * side / FMath::Tan(view.HalfFovRad);

    // Places a universe point given relative to the observer in render space (the game's own conversion)
    const FVector3d observerM = mAnchor->GetObserverPositionM();
    auto toRender = [this, &observerM](const FVector3d& relUnreal)
    {
        return mAnchor->UniverseToRenderCm(observerM + SOLRender::EclipticToUnreal(relUnreal));
    };
    mHull->SetWorldTransform(FTransform(FQuat(hullRotation), toRender(hullOriginRel), FVector(mHullScale)));

    // The sphere: a planet behind the target with its limb on the line of sight, or a moon in front with its edge
    // PRECISION_MOON_EDGE x side right of the panel centre (negative: left)
    const double sphereMeshRadiusCm = mSphere->GetStaticMesh()->GetBounds().BoxExtent.X;
    FVector3d sphereRel = FVector3d::ZeroVector;
    double sphereRadiusM = 0.0;
    if (c.Set == ESOLPrecisionSet::Limb || c.Set == ESOLPrecisionSet::OccluderEye
        || c.Set == ESOLPrecisionSet::OccluderSplit)
    {
        const bool bLimb = c.Set == ESOLPrecisionSet::Limb;
        const double sphereDistanceM = distanceM * (bLimb ? PRECISION_LIMB_DISTANCE : PRECISION_MOON_DISTANCE);
        const double sinCone = bLimb ? PRECISION_LIMB_SIN : PRECISION_MOON_SIN;
        sphereRadiusM = sphereDistanceM * sinCone;
        const double offAxis = FMath::Asin(sinCone) + (bLimb ? 0.0
            : FMath::Atan(PRECISION_MOON_EDGE * side / panelFocalPx));
        sphereRel = (mCamF * FMath::Cos(offAxis) + mCamR * FMath::Sin(offAxis)) * sphereDistanceM;
        mSphere->SetWorldTransform(FTransform(FQuat::Identity, toRender(sphereRel),
            FVector(sphereRadiusM * SOL::METERS_TO_CM / sphereMeshRadiusCm)));
    }

    // The capture camera: absolute transform, FOV, near clip (near pass only)
    USceneCaptureComponent2D& capture = bEyePass ? *mEyeCapture : *mNearCapture;
    PlaceCapture(capture, toRender(cameraRel), FQuat(cameraRotation));
    capture.FOVAngle = fovDeg;
    capture.bOverride_CustomNearClippingPlane = !bEyePass;
    capture.CustomNearClippingPlane = static_cast<float>(plan.NearClipM * SOL::METERS_TO_CM);

    // Capture and read back the pass's channel (red: hull, green: sphere)
    const bool bSphereChannel = c.Set == ESOLPrecisionSet::Limb || c.Set == ESOLPrecisionSet::OccluderEye;
    if (!CaptureChannel(capture, bSphereChannel ? 1 : 0, mCoverage))
    {
        if (bRecord)
        {
            MarkBad(TEXT("empty capture"));
        }
    }
    else if (bRecord)
    {
        ++mStats.Frames;
        mStats.SplitFrames += plan.bSplit ? 1 : 0;
        mStats.ZoomMin = FMath::Min(mStats.ZoomMin, view.Zoom);
        mStats.ZoomMax = FMath::Max(mStats.ZoomMax, view.Zoom);

        // The first recorded coverage image of the case, for a look (smoke diagnostics)
        if (!mDumpFolder.IsEmpty() && !mIsDumped)
        {
            mIsDumped = true;
            TArray<FColor> grey;
            grey.SetNumUninitialized(side * side);
            for (int32 i = 0; i < side * side; ++i)
            {
                const uint8 v = static_cast<uint8>(FMath::Clamp(mCoverage[i], 0.0f, 1.0f) * 255.0f + 0.5f);
                grey[i] = FColor(v, v, v, 255);
            }
            const FString path = FPaths::Combine(mDumpFolder, FString::Printf(TEXT("zoom_%02d_%s_%s_%d.png"),
                mCaseIndex, SetName(static_cast<int32>(c.Set)), *c.Label, side));
            FImageUtils::SaveImageByExtension(*path, FImageView(grey.GetData(), side, side));
        }

        if (c.Set == ESOLPrecisionSet::Limb)
        {
            // Every panel pixel, sampled from the eye pass magnified by m about the centre
            FFrameMetrics now;
            now.LimbValues.SetNumUninitialized(side * side);
            const double half = 0.5 * side;
            for (int32 y = 0; y < side; ++y)
            {
                const double qy = half + (y + 0.5 - half) / plan.Magnification;
                for (int32 x = 0; x < side; ++x)
                {
                    const double qx = half + (x + 0.5 - half) / plan.Magnification;
                    now.LimbValues[y * side + x] = static_cast<float>(SampleBilinear(mCoverage, side, qx, qy));
                }
            }
            if (mPrev.LimbValues.Num() == now.LimbValues.Num())
            {
                for (int32 i = 0; i < now.LimbValues.Num(); ++i)
                {
                    mStats.Flicker = FMath::Max(mStats.Flicker,
                        static_cast<double>(FMath::Abs(now.LimbValues[i] - mPrev.LimbValues[i])));
                }
            }
            mPrev.LimbValues = MoveTemp(now.LimbValues);

            // The limb's position: the mean rising crossing over the middle half of the rows (the planet is right)
            double sumX = 0.0;
            int32 rows = 0;
            for (int32 row = side / 4; row < side - side / 4; ++row)
            {
                double x = 0.0;
                if (RowCrossing(mCoverage, side, row, true, x))
                {
                    sumX += x;
                    ++rows;
                }
            }
            if (rows < side / 4)
            {
                MarkBad(TEXT("no limb"));
            }
            else
            {
                const double limbX = sumX / rows;
                if (mPrev.bHasLimb)
                {
                    mStats.LimbStep = FMath::Max(mStats.LimbStep, FMath::Abs(limbX - mPrev.LimbX));
                }
                mPrev.LimbX = limbX;
                mPrev.bHasLimb = true;
            }
        }
        else if (c.Set == ESOLPrecisionSet::OccluderEye || c.Set == ESOLPrecisionSet::OccluderSplit)
        {
            // The occluder disc (panel px about the centre) and the rows near the centre
            const FSOLZoomOccluder disc = OccluderDisc(sphereRel, sphereRadiusM, distanceM, mCamF, mCamR, mCamU,
                panelFocalPx);
            if (c.Set == ESOLPrecisionSet::OccluderEye && !ProjectHull(mSphereVerticesCm, FQuat4d::Identity,
                FVector3d(sphereRadiusM * SOL::METERS_TO_CM / sphereMeshRadiusCm), sphereRel, focalPx, mSpherePx))
            {
                MarkBad(TEXT("moon behind the camera"));
            }
            if (c.Set == ESOLPrecisionSet::OccluderSplit)
            {
                // The CPU composite: the near pass's hull coverage cut by the disc with a 1 px ramp
                mPredicted.SetNumUninitialized(side * side);
                for (int32 y = 0; y < side; ++y)
                {
                    for (int32 x = 0; x < side; ++x)
                    {
                        const double sd = OccluderSignedDistancePx(disc, FVector2D(x + 0.5 - 0.5 * side,
                            y + 0.5 - 0.5 * side));
                        mPredicted[y * side + x] = mCoverage[y * side + x]
                            * static_cast<float>(FMath::Clamp(sd + 0.5, 0.0, 1.0));
                    }
                }
            }
            const int32 band = FMath::Max(1, FMath::RoundToInt32(PRECISION_CUT_BAND * side));
            const int32 centreRow = side / 2;
            for (int32 row = centreRow - band; row <= centreRow + band; ++row)
            {
                const double y = row + 0.5;
                double exactX = 0.0;
                double measuredX = 0.0;
                if (!disc.bOccludes || !ExactLimbX(sphereRel, sphereRadiusM, panelFocalPx, y, exactX))
                {
                    MarkBad(TEXT("no limb on a row"));
                    break;
                }

                // The disc's own crossing of the row
                const FVector2D centre = FVector2D(0.5 * side, 0.5 * side) + disc.DirectionPx * disc.CentreDistancePx;
                const double dy = y - centre.Y;
                if (disc.RadiusPx * disc.RadiusPx > dy * dy)
                {
                    const double discX = centre.X - FMath::Sqrt(disc.RadiusPx * disc.RadiusPx - dy * dy);
                    mStats.DiscError = FMath::Max(mStats.DiscError, FMath::Abs(discX - exactX));
                }
                if (c.Set == ESOLPrecisionSet::OccluderEye)
                {
                    // The rendered moon's edge against its projected mesh (and the mesh's limb against the sphere's)
                    double meshMin = 0.0;
                    double meshMax = 0.0;
                    if (!RowCrossing(mCoverage, side, row, true, measuredX)
                        || !ConvexSpan(mSpherePx, y, true, meshMin, meshMax))
                    {
                        MarkBad(TEXT("no moon edge"));
                        break;
                    }
                    mStats.CutError = FMath::Max(mStats.CutError, FMath::Abs(measuredX - meshMin));
                    mStats.Tessellation = FMath::Max(mStats.Tessellation, FMath::Abs(meshMin - exactX));
                }
                else
                {
                    // The composite's cut against the exact cone; the hull must cover both sides of it
                    const int32 cutPx = FMath::FloorToInt32(exactX);
                    if (cutPx < 3 || cutPx >= side - 3 || mCoverage[row * side + cutPx - 2] < 0.99f
                        || mCoverage[row * side + cutPx + 2] < 0.99f
                        || !RowCrossing(mPredicted, side, row, false, measuredX))
                    {
                        MarkBad(TEXT("cut outside the hull"));
                        break;
                    }
                    mStats.CutError = FMath::Max(mStats.CutError, FMath::Abs(measuredX - exactX));
                }
            }
        }
        else if (!ProjectHull(mHullVerticesCm, hullRotation, mHullScale, hullOriginRel - cameraRel, focalPx, mHullPx))
        {
            MarkBad(TEXT("hull behind the camera"));
        }
        else
        {
            // Measured, the CPU raster of the mesh's triangles at the same sample centres, and the exact convex hull of
            // the projected vertices, over the same bands
            RasterizeTriangleCoverage(mProjected, mHullIndices, side, PRECISION_SUPERSAMPLE, mSampleMask, mPredicted);
            const FSOLZoomEdgeBands bands = MiddleBands(mHullPx, side);
            FFrameMetrics now;
            FVector2D rasterCentroid;
            FVector2D exactCentroid;
            double sum = 0.0;
            double area = 0.0;
            now.Edges = MeanEdgeCrossings(mCoverage, side, bands);
            const FSOLZoomEdges rasterEdges = MeanEdgeCrossings(mPredicted, side, bands);
            const FSOLZoomEdges exactEdges = ExactEdgeCrossings(mHullPx, bands);
            if (!CoverageCentroid(mCoverage, side, now.Centroid, sum) || !CoverageCentroid(mPredicted, side,
                rasterCentroid, sum) || !PolygonCentroid(mHullPx, exactCentroid, area) || !now.Edges.bValid
                || !rasterEdges.bValid || !exactEdges.bValid)
            {
                MarkBad(TEXT("metric invalid"));
            }
            else
            {
                now.bValid = true;
                now.CentroidResidual = now.Centroid - rasterCentroid;
                now.EdgeResidual = EdgeDifference(now.Edges, rasterEdges);
                mStats.LastResidual = FString::Printf(TEXT("c %+.4f %+.4f, l %+.4f r %+.4f t %+.4f b %+.4f, exact c "
                    "%+.4f %+.4f"), now.CentroidResidual.X, now.CentroidResidual.Y, now.EdgeResidual.Left,
                    now.EdgeResidual.Right, now.EdgeResidual.Top, now.EdgeResidual.Bottom,
                    now.Centroid.X - exactCentroid.X, now.Centroid.Y - exactCentroid.Y);
                FSOLZoomEdges zero;
                mStats.ResidualAbs = FMath::Max(mStats.ResidualAbs, FMath::Max(MaxAbs(now.CentroidResidual),
                    EdgeDelta(now.EdgeResidual, zero)));
                mStats.CentroidOffset = FMath::Max(mStats.CentroidOffset, (now.Centroid - exactCentroid).Size());
                mStats.ExtentError = FMath::Max(mStats.ExtentError, EdgeDelta(now.Edges, exactEdges));
                if (mPrev.bValid)
                {
                    mStats.CentroidStep = FMath::Max(mStats.CentroidStep, MaxAbs(now.Centroid - mPrev.Centroid));
                    mStats.EdgeStep = FMath::Max(mStats.EdgeStep, EdgeDelta(now.Edges, mPrev.Edges));
                    mStats.ResidualStep = FMath::Max(mStats.ResidualStep, FMath::Max(
                        MaxAbs(now.CentroidResidual - mPrev.CentroidResidual),
                        EdgeDelta(now.EdgeResidual, mPrev.EdgeResidual)));
                }
                mPrev = MoveTemp(now);
            }
        }
    }

    // Next frame, or the next case
    ++mCaseFrame;
    // A moving case records on (up to five times its length) until the player has crossed a rebase
    const bool bAwaitRebase = c.Set != ESOLPrecisionSet::Static && mStats.Rebases == 0
        && mCaseFrame < PRECISION_WARMUP_FRAMES + 5 * mFramesPerCase;
    if (mCaseFrame >= PRECISION_WARMUP_FRAMES + mFramesPerCase && !bAwaitRebase)
    {
        EndCase();
        ++mCaseIndex;
        if (mCases.IsValidIndex(mCaseIndex))
        {
            BeginCase();
        }
        else
        {
            mIsDone = true;
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Configures a scene capture: absolute transform, show-only list, scene colour HDR, no AA or post effects
void FSOLTargetZoomPrecisionSmoke::ConfigureCapture(USceneCaptureComponent2D& capture)
{
    capture.SetUsingAbsoluteLocation(true);
    capture.SetUsingAbsoluteRotation(true);
    capture.SetUsingAbsoluteScale(true);
    capture.bCaptureEveryFrame = false;
    capture.bCaptureOnMovement = false;
    capture.bAlwaysPersistRenderingState = false;
    capture.CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
    capture.PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    capture.ProjectionType = ECameraProjectionMode::Perspective;
    capture.ShowFlags.SetAntiAliasing(false);
    capture.ShowFlags.SetTemporalAA(false);
    capture.ShowFlags.SetMotionBlur(false);
    capture.ShowFlags.SetBloom(false);
    capture.ShowFlags.SetEyeAdaptation(false);
    capture.ShowFlags.SetAmbientOcclusion(false);
    capture.ShowFlags.SetScreenSpaceReflections(false);
    capture.ShowFlags.SetDepthOfField(false);
    capture.ShowFlags.SetGrain(false);
    capture.ShowFlags.SetVignette(false);
    capture.ShowFlags.SetAtmosphere(false);
    capture.ShowFlags.SetFog(false);
    capture.ShowFlags.SetVolumetricFog(false);
    capture.ShowFlags.SetLumenGlobalIllumination(false);
    capture.ShowFlags.SetLumenReflections(false);
}

//////////////////////////////////////////////////////////////////////////
// Places a capture at an absolute location and rotation; records the angle left between the requested and applied
void FSOLTargetZoomPrecisionSmoke::PlaceCapture(USceneCaptureComponent2D& capture, const FVector& locationCm,
    const FQuat& rotation)
{
    capture.SetWorldLocationAndRotation(locationCm, rotation);
    if (mCaseFrame >= PRECISION_WARMUP_FRAMES)
    {
        mStats.CameraAngle = FMath::Max(mStats.CameraAngle, capture.GetComponentQuat().AngularDistance(rotation));
    }
}

//////////////////////////////////////////////////////////////////////////
// Creates a flat emissive instance of the body material (no sunlight, no ambient)
UMaterialInstanceDynamic* FSOLTargetZoomPrecisionSmoke::MakeFlatMaterial(const FLinearColor& emissive)
{
    UMaterialInterface* base = LoadObject<UMaterialInterface>(nullptr, SOL::Paths::BODY_MATERIAL);
    if (base == nullptr)
    {
        return nullptr;
    }
    UMaterialInstanceDynamic* material = UMaterialInstanceDynamic::Create(base, mRig.Get());
    material->SetVectorParameterValue(TEXT("ColorA"), FLinearColor::Black);
    material->SetVectorParameterValue(TEXT("ColorB"), FLinearColor::Black);
    material->SetVectorParameterValue(TEXT("PolarColor"), FLinearColor::Black);
    material->SetVectorParameterValue(TEXT("EmissiveColor"), emissive);
    material->SetScalarParameterValue(TEXT("SunIlluminance"), 0.0f);
    material->SetScalarParameterValue(TEXT("AmbientLight"), 0.0f);
    return material;
}

//////////////////////////////////////////////////////////////////////////
// Creates a non-colliding static mesh component on the rig, drawn only by scene captures
UStaticMeshComponent* FSOLTargetZoomPrecisionSmoke::MakeMeshComponent(UStaticMesh* mesh,
    UMaterialInstanceDynamic* material)
{
    UStaticMeshComponent* component = NewObject<UStaticMeshComponent>(mRig.Get());
    component->SetupAttachment(mRig->GetRootComponent());
    component->SetUsingAbsoluteLocation(true);
    component->SetUsingAbsoluteRotation(true);
    component->SetUsingAbsoluteScale(true);
    component->SetMobility(EComponentMobility::Movable);
    component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    component->SetCastShadow(false);
    component->SetVisibleInSceneCaptureOnly(true);
    component->SetStaticMesh(mesh);
    component->SetMaterial(0, material);
    component->RegisterComponent();
    return component;
}

//////////////////////////////////////////////////////////////////////////
// Reads a static mesh's LOD0 vertex positions (cm, local) from the render data or the mesh description
bool FSOLTargetZoomPrecisionSmoke::ReadMeshVertices(const UStaticMesh& mesh, TArray<FVector3d>& outVertices,
    TArray<uint32>* outIndices)
{
    outVertices.Reset();
    const FStaticMeshRenderData* renderData = mesh.GetRenderData();
    if (renderData != nullptr && renderData->LODResources.Num() > 0)
    {
        const FPositionVertexBuffer& positions = renderData->LODResources[0].VertexBuffers.PositionVertexBuffer;
        if (positions.GetVertexData() != nullptr && positions.GetNumVertices() > 0)
        {
            outVertices.Reserve(positions.GetNumVertices());
            for (uint32 i = 0; i < positions.GetNumVertices(); ++i)
            {
                outVertices.Add(FVector3d(positions.VertexPosition(i)));
            }
            if (outIndices != nullptr)
            {
                renderData->LODResources[0].IndexBuffer.GetCopy(*outIndices);
                return outIndices->Num() >= 3;
            }
            return true;
        }
    }
#if WITH_EDITORONLY_DATA
    if (const FMeshDescription* description = mesh.GetMeshDescription(0))
    {
        const FStaticMeshConstAttributes attributes(*description);
        const TVertexAttributesConstRef<FVector3f> positions = attributes.GetVertexPositions();
        for (const FVertexID vertex : description->Vertices().GetElementIDs())
        {
            outVertices.Add(FVector3d(positions[vertex]));
        }
        return outVertices.Num() > 0;
    }
#endif
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Captures one pass and reads back a channel, box-filtered and normalised by its own peak; false when empty
bool FSOLTargetZoomPrecisionSmoke::CaptureChannel(USceneCaptureComponent2D& capture, int32 channel,
    TArray<float>& outCoverage)
{
    capture.CaptureScene();
    FTextureRenderTargetResource* resource = capture.TextureTarget != nullptr
        ? capture.TextureTarget->GameThread_GetRenderTargetResource() : nullptr;
    const int32 size = mFrameSide * PRECISION_SUPERSAMPLE;
    if (resource == nullptr || !resource->ReadFloat16Pixels(mPixels) || mPixels.Num() != size * size)
    {
        return false;
    }
    mChannel.SetNumUninitialized(size * size);
    float peak = 0.0f;
    for (int32 i = 0; i < size * size; ++i)
    {
        const FFloat16Color& p = mPixels[i];
        const float v = FMath::Max(0.0f, (channel == 0 ? p.R : p.G).GetFloat());
        mChannel[i] = v;
        peak = FMath::Max(peak, v);
    }
    if (peak <= UE_KINDA_SMALL_NUMBER)
    {
        return false;
    }
    SOLTargetZoomReadback::BoxDownsample(mChannel, mFrameSide, PRECISION_SUPERSAMPLE, peak, outCoverage);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Projects mesh vertices to panel px through this frame's camera and returns their convex hull
bool FSOLTargetZoomPrecisionSmoke::ProjectHull(TConstArrayView<FVector3d> verticesCm, const FQuat4d& rotation,
    const FVector3d& scale, const FVector3d& originRelM, double focalPx, TArray<FVector2D>& outHull)
{
    mProjected.Reset(verticesCm.Num());
    const double half = 0.5 * mFrameSide;
    for (const FVector3d& v : verticesCm)
    {
        const FVector3d p = originRelM + rotation.RotateVector(v * scale) / SOL::METERS_TO_CM;
        const double depth = FVector3d::DotProduct(p, mCamF);
        if (depth <= 0.0)
        {
            return false;
        }
        mProjected.Add(FVector2D(half + focalPx * FVector3d::DotProduct(p, mCamR) / depth,
            half - focalPx * FVector3d::DotProduct(p, mCamU) / depth));
    }
    mPoints = mProjected;
    SOLTargetZoomReadback::ConvexHull(mPoints, outHull);
    return outHull.Num() >= 3;
}

//////////////////////////////////////////////////////////////////////////
// The exact smooth-sphere limb crossing on a panel row, from the panel centre toward the sphere (+x)
bool FSOLTargetZoomPrecisionSmoke::ExactLimbX(const FVector3d& sphereRelM, double radiusM, double focalPx,
    double rowY, double& outX) const
{
    const double distance = sphereRelM.Size();
    if (distance <= radiusM)
    {
        return false;
    }
    const double cone = FMath::Asin(radiusM / distance);
    const double half = 0.5 * mFrameSide;

    // Returns the angle between a panel pixel's ray and the sphere centre minus the cone (positive outside)
    auto outside = [&](double x)
    {
        const FVector3d ray = mCamF + mCamR * ((x - half) / focalPx) - mCamU * ((rowY - half) / focalPx);
        const double angle = FMath::Atan2(FVector3d::CrossProduct(ray, sphereRelM).Size(),
            FVector3d::DotProduct(ray, sphereRelM));
        return angle - cone;
    };

    // Bisection between a point left of the panel and the sphere centre's projection
    double lo = half - 2.0 * mFrameSide;
    double hi = half + focalPx * FVector3d::DotProduct(sphereRelM, mCamR) / FVector3d::DotProduct(sphereRelM, mCamF);
    if (outside(lo) <= 0.0 || outside(hi) >= 0.0)
    {
        return false;
    }
    for (int32 i = 0; i < 200 && hi - lo > 1.0e-9; ++i)
    {
        const double mid = 0.5 * (lo + hi);
        (outside(mid) > 0.0 ? lo : hi) = mid;
    }
    outX = 0.5 * (lo + hi);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Records a bad frame in the case stats
void FSOLTargetZoomPrecisionSmoke::MarkBad(const FString& reason)
{
    if (mStats.BadFrames == 0)
    {
        mStats.FirstBad = FString::Printf(TEXT("frame %d: %s"), mCaseFrame, *reason);
    }
    ++mStats.BadFrames;
}

//////////////////////////////////////////////////////////////////////////
// Logs the SUMMARY line, destroys the rig, unbinds the hooks and quits
void FSOLTargetZoomPrecisionSmoke::Finish(ASOLShipPawn& pawn)
{
    mIsFinished = true;
    if (mShips.IsValid())
    {
        mShips->OnShipsStepped().Remove(mShipsSteppedHandle);
        mShips->SetVelocityMps(FVector3d::ZeroVector);
    }
    if (mAnchor.IsValid())
    {
        mAnchor->OnUniverseUpdated().Remove(mUniverseUpdatedHandle);
        mAnchor->OnRenderOriginShifted().Remove(mOriginShiftedHandle);
    }
    if (mRig.IsValid())
    {
        mRig->Destroy();
    }
    PrecisionSetCvar(SOL::SpaceDust::CVAR_ENABLED, TEXT("1"));
    const bool bAllRan = mCases.Num() > 0 && mCasesPassed + mCasesFailed == mCases.Num();
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomPrecision SUMMARY: %d of %d cases passed (%d PASS, %d ACCEPTED-LIMIT) "
        "after %.1f s%s%s"), mCasesPassed, mCases.Num(), mCasesPassed - mCasesAccepted, mCasesAccepted, mTotalTimeS,
        (mCasesFailed > 0 || !bAllRan) ? TEXT(" (FAILURES:") : TEXT(""),
        (mCasesFailed > 0 || !bAllRan) ? *(mFailedCases + TEXT(")")) : TEXT(""));
    if (APlayerController* controller = pawn.GetWorld()->GetFirstPlayerController())
    {
        controller->ConsoleCommand(TEXT("quit"));
    }
}

#endif
