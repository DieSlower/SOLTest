/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomPanelSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Combat/SOLCombatSubsystem.h"
#include "Game/SOLGameMode.h"
#include "Interaction/SOLDroppedTargetTargetable.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "TargetZoom/SOLTargetZoomCapture.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "Targeting/SOLTargetable.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/Interface_PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"

namespace
{
    constexpr double PANEL_SIDE_PX = 315.0;            // The 1920x1080 panel side (SDD 56 4.2)
    constexpr int32 SETTLE_FRAMES = 30;                // Frames before the first step (world and visuals settle)
    constexpr int32 GATE_FRAMES = 12;                  // Frames of the no-capture steps
    constexpr int32 CASE_SETTLE_FRAMES = 20;           // Frames after a teleport or a selection before judging
    constexpr int32 CASE_MAX_FRAMES = 400;             // A case that never captures fails after this
    constexpr int32 PRESET_FRAMES = 90;                // Frames per quality preset (rate measured over them)
    constexpr double TIMEOUT_S = 600.0;
    constexpr double MARS_STANDOFF_M = 2.0e9;          // Sunward of Mars: split, the day side
    constexpr double EARTH_STANDOFF_M = 4.0e7;         // Sunward of Earth: unsplit (half field over 0.5 deg), stars
    constexpr double DROP_DISTANCE_M = 172.0e3;        // The dropped target's distance (plan 56e step 5)
    constexpr double DROP_TILT_DEG = 0.05;             // Line of sight from render +-Z
    constexpr double ANGLE_TOLERANCE_RAD = 1.0e-12;    // Applied capture rotation, double rounding
    constexpr int32 PARITY_CAPTURES = 6;               // Grey emissive captures per pass (first and steady state)
    constexpr double PARITY_SPHERE_RADIUS_M = 100.0;
    constexpr double PARITY_SPHERE_DISTANCE_M = 1000.0;
    constexpr double PARITY_EYE_AHEAD_M = 100.0;       // Captures ahead of the ship (clear of its hull)
    constexpr float PARITY_FOV_DEG = 30.0f;
    constexpr int32 PARITY_SIDE_PX = 64;
    constexpr double PARITY_TOLERANCE = 0.02;          // Steady-state near / eye ratio
    constexpr float PARITY_EXPOSURE_BIAS = -1.5f;      // World exposure bias of the second parity run (x 0.354)
    constexpr float PARITY_BIAS_PRIORITY = 1000.0f;    // Above the body visuals' unbound volume
    constexpr float SYNTHETIC_EYE = 0.18f;             // Middle grey (the film curve's anchor)
    constexpr float SYNTHETIC_NEAR = 0.5f;
    constexpr double DISPLAY_TOLERANCE = 2.0e-3;       // Plateau agreement (FP16 display values)
    constexpr double EDGE_MARGIN_PX = 0.02;            // Signed distance margin of a fully kept or cut pixel
    constexpr double GREY_DISPLAY_EXPECTED = 0.4614;   // sRGB(FilmToneMap(0.18)) = sRGB(0.18), the curve's match point
    constexpr double GREY_DISPLAY_TOLERANCE = 0.01;
    constexpr double SCANLINE_TOLERANCE = 0.005;
    constexpr double EDGE_DARKEN_TOLERANCE = 0.01;
    constexpr double VISIBLE_CONTRAST = 0.05;          // Target over background, display units
    constexpr double STAR_DISPLAY_MIN = 0.03;          // A background pixel counted as a star
    constexpr int32 STAR_MIN_PIXELS = 3;
    constexpr double STAR_LINEAR_MIN = 2.0e-3;         // A star in the wide eye capture (exposed linear)
    constexpr float STAR_FOV_DEG = 60.0f;
    constexpr int32 STAR_SIDE_PX = 256;
    constexpr double COVERAGE_RATIO_MIN = 0.5;         // Near coverage over the predicted disc
    constexpr double COVERAGE_RATIO_MAX = 2.0;
    constexpr double CENTROID_TOLERANCE_PX = 1.5;
    constexpr float SYNTHETIC_COLOUR[3] = { 0.30f, 0.12f, 0.05f };   // A saturated flat layer (the G vision checks)
    constexpr double LUMA_709[3] = { 0.2126, 0.7152, 0.0722 };   // Grey of the coloured layer (AP1 luma, nearly)
    constexpr double VISION_GREY_TOLERANCE = 4.0e-3;   // Channel spread of a desaturated pixel (display)
    constexpr double VISION_EXPECT_TOLERANCE = 6.0e-3; // Full G vision against the tinted grey drawn neutral
    constexpr double VISION_DIM_RATIO_MAX = 0.25;      // Full G vision over clear, display
    constexpr double LINEAR_MODE_TOLERANCE = 1.5e-3;   // Linear output against the decoded display output
    // The drops-rule comparison (dump runs only): the magnifications solved for by distance (the last tile is the
    // 172 km case), the line of sight (ecliptic) and the cluster (panel right, panel up in bounding radii, depth m)
    constexpr double COMPARE_MAGNIFICATIONS[] = { 1.5, 3.0, 20.0 };
    constexpr double COMPARE_FAR_DISTANCE_M = 172.0e3;
    constexpr int32 COMPARE_MAGNIFICATION_COUNT = UE_ARRAY_COUNT(COMPARE_MAGNIFICATIONS) + 1;
    constexpr int32 COMPARE_RULE_COUNT = 3;
    constexpr int32 COMPARE_RULE_FRAMES = 4;          // Frames after a rule change before judging
    const FVector3d COMPARE_LINE_OF_SIGHT(0.8, 0.5, 0.33);
    constexpr double CLUSTER[][3] = { { 1.0, 1.0, 60.0 }, { -1.0, 1.0, 120.0 }, { -1.0, -1.0, 40.0 },
        { 1.0, -1.0, 90.0 }, { 1.05, 0.0, -30.0 } };    // Four corners behind, one in front over the right edge
    constexpr int32 CLUSTER_COUNT = UE_ARRAY_COUNT(CLUSTER);
    const TCHAR* const COMPARE_RULE_NAMES[COMPARE_RULE_COUNT] = { TEXT("always_hide"), TEXT("hide_above_2"),
        TEXT("never_hide") };

    //////////////////////////////////////////////////////////////////////////
    // Sets a G vision grade on a panel material instance
    void PanelSmokeSetGrade(UMaterialInstanceDynamic& material, const FSOLZoomVisionGrade& grade)
    {
        using namespace SOL::TargetZoomPanelParams;
        material.SetScalarParameterValue(VISION_SATURATION, static_cast<float>(grade.Saturation));
        material.SetVectorParameterValue(VISION_TINT, grade.Tint);
        material.SetScalarParameterValue(VISION_VIGNETTE, static_cast<float>(grade.VignetteIntensity));
    }

    //////////////////////////////////////////////////////////////////////////
    // The sRGB decode of a display value
    double PanelSmokeDecode(const double display)
    {
        return display <= 0.04045 ? display / 12.92 : FMath::Pow((display + 0.055) / 1.055, 2.4);
    }

    //////////////////////////////////////////////////////////////////////////
    // The distance at which a target of this bounding radius is magnified by m in a split plan (bisection on the
    // zoom view; the magnification grows with the distance)
    double PanelSmokeDistanceForMagnification(const double boundingRadiusM, const double magnification)
    {
        const double tanNear = FMath::Tan(FMath::DegreesToRadians(0.5 * SOL::TargetZoom::NEAR_PASS_FOV_DEG));
        double lo = 1.01 * boundingRadiusM;
        double hi = 1.0e9;
        for (int32 i = 0; i < 200; ++i)
        {
            const double mid = FMath::Sqrt(lo * hi);
            const FSOLZoomView view = SOLTargetZoom::ComputeZoomView(boundingRadiusM, mid, SOL::TargetZoom::MIN_FOV_DEG);
            if (tanNear / FMath::Tan(view.HalfFovRad) < magnification)
            {
                lo = mid;
            }
            else
            {
                hi = mid;
            }
        }
        return FMath::Sqrt(lo * hi);
    }

    //////////////////////////////////////////////////////////////////////////
    // Sets a console variable by name (absent: nothing)
    void PanelSmokeSetCvar(const TCHAR* name, const TCHAR* value)
    {
        if (IConsoleVariable* cvar = IConsoleManager::Get().FindConsoleVariable(name))
        {
            cvar->Set(value, ECVF_SetByCode);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Mean of the three colour channels of a read-back pixel
    double PanelSmokeLum(const FFloat16Color& pixel)
    {
        return (pixel.R.GetFloat() + pixel.G.GetFloat() + pixel.B.GetFloat()) / 3.0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a synthetic occluder disc (direction, signed edge distance, radius; capture px)
    FSOLZoomOccluder PanelSmokeDisc(const FVector2D& direction, const double edgePx, const double radiusPx)
    {
        FSOLZoomOccluder disc;
        disc.bOccludes = true;
        disc.DirectionPx = direction.GetSafeNormal();
        disc.EdgeDistancePx = edgePx;
        disc.RadiusPx = radiusPx;
        disc.CentreDistancePx = edgePx + radiusPx;
        return disc;
    }

    //////////////////////////////////////////////////////////////////////////
    // Sets a disc on a panel material instance
    void PanelSmokeSetDisc(UMaterialInstanceDynamic& material, const int32 index, const FSOLZoomOccluder& disc)
    {
        material.SetVectorParameterValue(SOL::TargetZoomPanelParams::OCCLUDERS[index],
            FLinearColor(static_cast<float>(disc.DirectionPx.X), static_cast<float>(disc.DirectionPx.Y),
                static_cast<float>(disc.EdgeDistancePx), static_cast<float>(disc.RadiusPx)));
    }
}

//////////////////////////////////////////////////////////////////////////
// Out of line, like the destructor
FSOLTargetZoomPanelSmoke::FSOLTargetZoomPanelSmoke() = default;

//////////////////////////////////////////////////////////////////////////
// Restores the overrides and unregisters the proxy if the script is torn down early
FSOLTargetZoomPanelSmoke::~FSOLTargetZoomPanelSmoke()
{
    if (mCapture.IsValid())
    {
        mCapture->SetQualityPresetOverride(INDEX_NONE);
        mCapture->SetDropsRuleOverride(NullOpt);
    }
    SetVisionOverride(-1.0f);
    if (!mIsFinished && !mDustCvarBefore.IsEmpty())
    {
        PanelSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, *mDustCvarBefore);
    }
    if (mTargeting.IsValid() && mDropProxy.IsValid())
    {
        mTargeting->UnregisterTargetable(TScriptInterface<ISOLTargetable>(mDropProxy.Get()));
    }
    if (mRig.IsValid())
    {
        mRig->Destroy();
    }
    if (mBiasVolume.IsValid())
    {
        mBiasVolume->Destroy();
    }
}

//////////////////////////////////////////////////////////////////////////
// Remembers the world; the set-up waits for the first update (the game mode spawns the capture actor after the pawn
// began play)
void FSOLTargetZoomPanelSmoke::Start(ASOLShipPawn& pawn)
{
    mWorld = pawn.GetWorld();
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems and the capture actor, builds the scratch targets and the flat sphere, finishes shaders
void FSOLTargetZoomPanelSmoke::SetUp()
{
    mIsSetUp = true;
    UWorld* world = mWorld.Get();
    mAnchor = world->GetSubsystem<USOLAnchorSubsystem>();
    mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    mTargeting = world->GetSubsystem<USOLTargetingSubsystem>();
    mCombat = world->GetSubsystem<USOLCombatSubsystem>();
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    const ASOLGameMode* gameMode = world->GetAuthGameMode<ASOLGameMode>();
    mCapture = gameMode != nullptr ? gameMode->GetTargetZoomCapture() : nullptr;
    FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_DUMP, mDumpFolder);
    if (const IConsoleVariable* dust = IConsoleManager::Get().FindConsoleVariable(SOL::SpaceDust::CVAR_ENABLED))
    {
        mDustCvarBefore = dust->GetString();
    }
    PanelSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, TEXT("0"));
    if (!mCapture.IsValid() || !mAnchor.IsValid() || !mRegistry.IsValid() || !mTargeting.IsValid()
        || !mCombat.IsValid() || !mShips.IsValid() || mCapture->GetPanelMaterial() == nullptr)
    {
        Check(false, TEXT("set-up"), FString::Printf(TEXT("capture actor, subsystems or panel material %s missing"),
            SOL::Paths::TARGET_ZOOM_PANEL_MATERIAL));
        mIsDone = true;
        return;
    }
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    mMars = registry.FindByName(FName(SOL::BodyNames::MARS));
    mSun = registry.FindByName(FName(SOL::BodyNames::SUN));
    mEarth = registry.FindByName(FName(SOL::BodyNames::EARTH));

    // Scratch targets: the composite, the synthetic flat passes and the parity read-backs (FP16, clamped)
    const auto makeTarget = [world](const int32 side)
    {
        UTextureRenderTarget2D* target = UKismetRenderingLibrary::CreateRenderTarget2D(world, side, side,
            ETextureRenderTargetFormat::RTF_RGBA16f, FLinearColor::Black, false);
        target->AddressX = TA_Clamp;
        target->AddressY = TA_Clamp;
        target->UpdateResourceImmediate(true);
        return TStrongObjectPtr<UTextureRenderTarget2D>(target);
    };
    const int32 side = static_cast<int32>(PANEL_SIDE_PX);
    mPanelTarget = makeTarget(side);
    mFlatEye = makeTarget(PARITY_SIDE_PX);
    mFlatNear = makeTarget(PARITY_SIDE_PX);
    mParityEye = makeTarget(PARITY_SIDE_PX);
    mParityNear = makeTarget(PARITY_SIDE_PX);
    mStarTarget = makeTarget(STAR_SIDE_PX);
    mSyntheticPanel.Reset(UMaterialInstanceDynamic::Create(mCapture->GetPanelMaterial()->Parent, nullptr));
    CheckVolumes();

    // The parity sphere: the body mesh with a grey flat emissive (no sunlight, no ambient), scene captures only
    FActorSpawnParameters params;
    params.ObjectFlags |= RF_Transient;
    AActor* rig = world->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, params);
    USceneComponent* root = NewObject<USceneComponent>(rig);
    rig->SetRootComponent(root);
    root->RegisterComponent();
    mRig.Reset(rig);
    UStaticMesh* sphereMesh = LoadObject<UStaticMesh>(nullptr, SOL::Paths::BODY_MESH);
    UMaterialInterface* bodyMaterial = LoadObject<UMaterialInterface>(nullptr, SOL::Paths::BODY_MATERIAL);
    if (sphereMesh != nullptr && bodyMaterial != nullptr)
    {
        mFlatMaterial.Reset(UMaterialInstanceDynamic::Create(bodyMaterial, nullptr));
        mFlatMaterial->SetVectorParameterValue(TEXT("ColorA"), FLinearColor::Black);
        mFlatMaterial->SetVectorParameterValue(TEXT("ColorB"), FLinearColor::Black);
        mFlatMaterial->SetVectorParameterValue(TEXT("PolarColor"), FLinearColor::Black);
        mFlatMaterial->SetScalarParameterValue(TEXT("SunIlluminance"), 0.0f);
        mFlatMaterial->SetScalarParameterValue(TEXT("AmbientLight"), 0.0f);
        UStaticMeshComponent* sphere = NewObject<UStaticMeshComponent>(rig);
        sphere->SetupAttachment(root);
        sphere->SetUsingAbsoluteLocation(true);
        sphere->SetUsingAbsoluteRotation(true);
        sphere->SetUsingAbsoluteScale(true);
        sphere->SetMobility(EComponentMobility::Movable);
        sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        sphere->SetCastShadow(false);
        sphere->SetVisibleInSceneCaptureOnly(true);
        sphere->SetStaticMesh(sphereMesh);
        sphere->SetMaterial(0, mFlatMaterial.Get());
        sphere->SetVisibility(false);
        sphere->RegisterComponent();
        mSphere = sphere;
    }
    if (mMars == INDEX_NONE || mSun == INDEX_NONE || mEarth == INDEX_NONE || !mSphere.IsValid()
        || mSyntheticPanel == nullptr)
    {
        Check(false, TEXT("set-up"), TEXT("bodies, parity sphere or synthetic panel missing"));
        mIsDone = true;
        return;
    }

    // The panel material is new to the shader cache: compile it (and anything pending) before any read-back
    if (GShaderCompilingManager != nullptr)
    {
        GShaderCompilingManager->FinishAllCompilation();
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom: started (panel side %.0f px, dump %s)"), PANEL_SIDE_PX,
        mDumpFolder.IsEmpty() ? TEXT("off") : *mDumpFolder);
    EnterStep(EStep::Settle);
}

//////////////////////////////////////////////////////////////////////////
// Runs from the pawn's tick; returns true once the SUMMARY is logged
bool FSOLTargetZoomPanelSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    mTotalTimeS += realDeltaSeconds;
    if (!mIsSetUp && !mIsDone)
    {
        SetUp();
        return false;
    }
    if (!mIsDone && mTotalTimeS > TIMEOUT_S)
    {
        Check(false, TEXT("timeout"), FString::Printf(TEXT("step %d"), static_cast<int32>(mStep)));
        mIsDone = true;
    }
    if (!mIsDone && !mCapture.IsValid())
    {
        Check(false, TEXT("capture actor alive"), TEXT("destroyed"));
        mIsDone = true;
    }
    if (mIsDone)
    {
        if (!mIsFinished)
        {
            Finish(pawn);
        }
        return mIsFinished;
    }
    ++mStepFrame;
    ASOLTargetZoomCapture& capture = *mCapture;
    const FSOLZoomCaptureState& state = capture.GetState();
    switch (mStep)
    {
    case EStep::Settle:
        if (mStepFrame >= SETTLE_FRAMES)
        {
            EnterStep(EStep::NoRequest);
        }
        break;

    case EStep::NoTarget:
        // Requested without a target: shown, nothing resolves, no capture, no render target
        capture.RequestPanel(PANEL_SIDE_PX);
        if (mStepFrame >= GATE_FRAMES)
        {
            Check(state.bShown && !state.bHasTarget && state.CaptureCount == 0 && capture.GetEyeTarget() == nullptr
                && capture.GetNearTarget() == nullptr, TEXT("request without a target captures nothing"),
                FString::Printf(TEXT("shown %d target %d captures %lld eye RT %s"), state.bShown, state.bHasTarget,
                    state.CaptureCount, capture.GetEyeTarget() != nullptr ? TEXT("set") : TEXT("null")));
            EnterStep(EStep::Parity);
        }
        break;

    case EStep::NoRequest:
        // A target without a request: not shown, no capture
        if (mStepFrame >= GATE_FRAMES)
        {
            Check(!state.bShown && state.CaptureCount == 0 && capture.GetEyeTarget() == nullptr
                && mTargeting->GetSelectedIndex() == mMars, TEXT("target without a request captures nothing"),
                FString::Printf(TEXT("shown %d captures %lld selected %d"), state.bShown, state.CaptureCount,
                    mTargeting->GetSelectedIndex()));
            EnterStep(EStep::NoTarget);
        }
        break;

    case EStep::Parity:
        RunParity(TEXT("start"));
        EnterStep(EStep::Synthetic);
        break;

    case EStep::ParityLit:
        // Again under a world exposure away from 1 (a higher-priority unbound volume's bias), so a missing
        // pre-exposure, or a capture that ignores the world's exposure, would show
        if (mStepFrame >= GATE_FRAMES)
        {
            RunParity(TEXT("exposure bias"));
            if (mBiasVolume.IsValid())
            {
                mBiasVolume->Destroy();
            }
            mBiasVolume.Reset();
            EnterStep(EStep::ParityVision);
        }
        break;

    case EStep::ParityVision:
        // Again at full G vision (set when the step began, so the pawn's volume is at weight 1): the captures' own
        // settings must hold the grade off, the eye pass reading the plain exposure
        if (mStepFrame >= GATE_FRAMES)
        {
            RunParity(TEXT("G vision 1"));
            SetVisionOverride(-1.0f);
            EnterStep(EStep::MakeDrop);
        }
        break;

    case EStep::DropCluster:
        if (RunDropCluster())
        {
            EnterStep(EStep::DropCompare);
        }
        break;

    case EStep::DropCompare:
        if (RunDropCompare())
        {
            EnterStep(EStep::Presets);
        }
        break;

    case EStep::Synthetic:
        RunSynthetic();
        EnterStep(EStep::Mars);
        break;

    case EStep::Mars:
    case EStep::MarsVision:
    case EStep::Sun:
    case EStep::Earth:
    case EStep::DropPlusZ:
        if (RunCaptureCase())
        {
            EnterStep(static_cast<EStep>(static_cast<uint8>(mStep) + 1));
        }
        break;

    case EStep::DropMinusZ:
        // The drops-rule comparison runs only when the panels are dumped (it produces pictures, not checks)
        if (RunCaptureCase())
        {
            EnterStep(mDumpFolder.IsEmpty() ? EStep::Presets : EStep::DropCluster);
        }
        break;

    case EStep::MakeDrop:
        // Drop through the normal request (the cooldown may refuse the first frames), then target it via a proxy
        if (mCombat->GetTargetDropCount() == mDropCountBefore)
        {
            mCombat->RequestPlayerTargetDrop();
            if (mStepFrame > CASE_MAX_FRAMES)
            {
                Check(false, TEXT("drop a target"), TEXT("no drop"));
                mIsDone = true;
            }
            break;
        }
        mDropSlot = mCombat->GetLastDroppedTargetSlot();
        if (mDropSlot == INDEX_NONE || !mCombat->GetTargetSpawnSerials().IsValidIndex(mDropSlot))
        {
            Check(false, TEXT("drop a target"), TEXT("no slot"));
            mIsDone = true;
            break;
        }
        mDropProxy.Reset(NewObject<USOLDroppedTargetTargetable>(GetTransientPackage()));
        mDropProxy->Bind(mCombat.Get(), mDropSlot, mCombat->GetTargetSpawnSerials()[mDropSlot],
            FName(TEXT("Zoom smoke drop")));
        mTargeting->RegisterTargetable(TScriptInterface<ISOLTargetable>(mDropProxy.Get()));
        mTargeting->RefreshCandidates();
        Check(mTargeting->SelectCandidate(mTargeting->FindTargetableCandidate(mDropProxy.Get())),
            TEXT("drop a target and select it"), FString::Printf(TEXT("slot %d"), mDropSlot));
        EnterStep(EStep::DropPlusZ);
        break;

    case EStep::Presets:
        if (RunPresets())
        {
            mIsDone = true;
        }
        break;

    case EStep::Done:
        mIsDone = true;
        break;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Starts a step: teleports, selects and resets the step's counters
void FSOLTargetZoomPanelSmoke::EnterStep(const EStep step)
{
    mStep = step;
    mStepFrame = 0;
    mIsCaseJudged = false;
    mCaseMaxAngleRad = 0.0;
    mJudgeFrame = 0;
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    const TConstArrayView<FVector3d> positions = registry.GetPositionsM();
    const auto sunward = [&positions, this](const int32 body, const double standOffM)
    {
        return positions[body] + (positions[mSun] - positions[body]).GetSafeNormal() * standOffM;
    };
    switch (step)
    {
    case EStep::NoTarget:
        mCaseName = TEXT("no target");
        mTargeting->ClearTarget();
        break;
    case EStep::NoRequest:
        mCaseName = TEXT("no request");
        SelectBody(mMars);
        break;
    case EStep::Mars:
        mCaseName = TEXT("Mars");
        TeleportCoMoving(sunward(mMars, MARS_STANDOFF_M), mMars, mMars);
        SelectBody(mMars);
        break;
    case EStep::MarsVision:
        mCaseName = TEXT("Mars G vision");
        SetVisionOverride(1.0f);
        break;
    case EStep::Sun:
        mCaseName = TEXT("Sun");
        SetVisionOverride(-1.0f);
        SelectBody(mSun);
        break;
    case EStep::Earth:
        mCaseName = TEXT("Earth");
        TeleportCoMoving(sunward(mEarth, EARTH_STANDOFF_M), mEarth, mEarth);
        SelectBody(mEarth);
        break;
    case EStep::ParityLit:
    {
        mCaseName = TEXT("exposure bias");
        FActorSpawnParameters params;
        params.ObjectFlags |= RF_Transient;
        APostProcessVolume* volume = mWorld->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(),
            FTransform::Identity, params);
        volume->bUnbound = true;
        volume->Priority = PARITY_BIAS_PRIORITY;
        volume->Settings.bOverride_AutoExposureBias = true;
        volume->Settings.AutoExposureBias = PARITY_EXPOSURE_BIAS;
        mBiasVolume.Reset(volume);
        break;
    }
    case EStep::ParityVision:
        mCaseName = TEXT("G vision 1");
        SetVisionOverride(1.0f);
        break;
    case EStep::DropCluster:
        mCaseName = TEXT("drops cluster");
        mClusterPlaced = 0;
        break;
    case EStep::DropCompare:
        mCaseName = TEXT("drops comparison");
        mCompareTile = 0;
        mCompareFrame = 0;
        mCapture->SetQualityPresetOverride(3);
        break;
    case EStep::MakeDrop:
        mCaseName = TEXT("drop");
        mDropCountBefore = mCombat->GetTargetDropCount();
        break;
    case EStep::DropPlusZ:
    case EStep::DropMinusZ:
    {
        // The player 172 km from the drop, the line of sight 0.05 degrees off render +Z (or -Z); co-moving with the
        // drop's frame body (the drop is at rest there)
        mCaseName = step == EStep::DropPlusZ ? TEXT("drop +Z") : TEXT("drop -Z");
        const double tilt = FMath::DegreesToRadians(DROP_TILT_DEG);
        const double sign = step == EStep::DropPlusZ ? 1.0 : -1.0;
        const FVector3d lineOfSight(FMath::Sin(tilt), 0.0, sign * FMath::Cos(tilt));
        const FVector3d dropUnrealM = mCombat->GetTargetPositionsM()[mDropSlot];
        const int32 frameBody = mCombat->GetTargetFrameBodyIndex(mDropSlot);
        // (combat positions are EclipticToUnreal of the ship state, which TeleportCoMoving applies again: so the
        // combat-frame point goes in as is)
        TeleportCoMoving(dropUnrealM - lineOfSight * DROP_DISTANCE_M, frameBody != INDEX_NONE ? frameBody : mEarth);
        break;
    }
    case EStep::Presets:
        mCaseName = TEXT("presets");
        mPresetIndex = 0;
        mPresetCaptures0 = mCapture->GetState().CaptureCount;
        mPresetTime0 = mTotalTimeS;
        mCapture->SetQualityPresetOverride(0);
        break;
    default:
        break;
    }

    // Capture cases judge after the shaders their scene needs are compiled
    const bool bCaptureCase = step == EStep::Mars || step == EStep::MarsVision || step == EStep::Sun
        || step == EStep::Earth
        || step == EStep::DropPlusZ || step == EStep::DropMinusZ;
    if (bCaptureCase)
    {
        mCapture->SetQualityPresetOverride(3);   // Epic: full size, every frame
        if (GShaderCompilingManager != nullptr)
        {
            GShaderCompilingManager->FinishAllCompilation();
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Teleports the player to an ecliptic position with a body's velocity (zero relative motion), facing a body. The ship
// state is Unreal-handed (SetState), the registry ecliptic: EclipticToUnreal (Y negated) converts both ways
void FSOLTargetZoomPanelSmoke::TeleportCoMoving(const FVector3d& positionEclipticM, const int32 velocityBody,
    const int32 lookBody)
{
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    FSOLShipState state = mShips->GetState();
    state.PositionM = SOLRender::EclipticToUnreal(positionEclipticM);
    state.VelocityMps = SOLRender::EclipticToUnreal(registry.GetVelocityMps(velocityBody));
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    if (lookBody != INDEX_NONE)
    {
        const FVector3d toBody = SOLRender::EclipticToUnreal(registry.GetPositionsM()[lookBody] - positionEclipticM);
        state.Orientation = FRotationMatrix::MakeFromX(toBody.GetSafeNormal()).ToQuat();
    }
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Selects a body as the target
bool FSOLTargetZoomPanelSmoke::SelectBody(const int32 bodyIndex)
{
    return mTargeting->SelectCandidate(bodyIndex);
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of a capture case: request, wait for a capture after the settle, judge, collect the applied angle
bool FSOLTargetZoomPanelSmoke::RunCaptureCase()
{
    ASOLTargetZoomCapture& capture = *mCapture;
    capture.RequestPanel(PANEL_SIDE_PX);
    const FSOLZoomCaptureState& state = capture.GetState();   // The capture actor's last tick (previous frame)
    if (mStepFrame > 2)
    {
        mCaseMaxAngleRad = FMath::Max(mCaseMaxAngleRad, state.AppliedAngleRad);
    }
    if (!mIsCaseJudged && mStepFrame >= CASE_SETTLE_FRAMES && state.bCapturedThisFrame)
    {
        if (mStep == EStep::MarsVision)
        {
            JudgeVisionCase();
        }
        else
        {
            JudgeCaptureCase();
        }
        mIsCaseJudged = true;
        mJudgeFrame = mStepFrame;
    }
    if (mIsCaseJudged && mStepFrame >= mJudgeFrame + 3)
    {
        Check(mCaseMaxAngleRad <= ANGLE_TOLERANCE_RAD, mCaseName + TEXT(": applied capture rotation"),
            FString::Printf(TEXT("max %.3e rad"), mCaseMaxAngleRad));
        return true;
    }
    if (mStepFrame > CASE_MAX_FRAMES)
    {
        Check(false, mCaseName + TEXT(": captured"), FString::Printf(TEXT("shown %d target %d captures %lld"),
            state.bShown, state.bHasTarget, state.CaptureCount));
        return true;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Reads the passes and the composite back and judges them for the current case
void FSOLTargetZoomPanelSmoke::JudgeCaptureCase()
{
    ASOLTargetZoomCapture& capture = *mCapture;
    const FSOLZoomCaptureState& state = capture.GetState();
    const bool bExpectSplit = mStep != EStep::Earth;
    const int32 expectedSide = SOLTargetZoom::CaptureSidePx(PANEL_SIDE_PX, SOLTargetZoom::CaptureScale(3));
    UTextureRenderTarget2D* eye = capture.GetEyeTarget();
    UTextureRenderTarget2D* near = capture.GetNearTarget();
    const int32 side = state.CaptureSidePx;
    Check(state.bHasTarget && state.Plan.bValid, mCaseName + TEXT(": target resolves, plan valid"),
        FString::Printf(TEXT("target %d plan %d"), state.bHasTarget, state.Plan.bValid));
    Check(state.Plan.bSplit == bExpectSplit, mCaseName + TEXT(": split as expected"),
        FString::Printf(TEXT("split %d (expected %d), half field %.6f deg"), state.Plan.bSplit, bExpectSplit,
            FMath::RadiansToDegrees(state.View.HalfFovRad)));
    // The near target is created lazily, on the first capture with the near pass drawn
    const bool bNearOk = !state.bNearDrawn || (near != nullptr && near->SizeX == expectedSide);
    Check(eye != nullptr && bNearOk && eye->SizeX == expectedSide && eye->SizeY == expectedSide
        && side == expectedSide, mCaseName + TEXT(": render target side"),
        FString::Printf(TEXT("eye %d near %d state %d expected %d"), eye != nullptr ? eye->SizeX : -1,
            near != nullptr ? near->SizeX : -1, side, expectedSide));
    if (eye == nullptr || side <= 0 || !ReadTarget(eye, mEyePixels)
        || (state.bNearDrawn && (near == nullptr || !ReadTarget(near, mNearPixels))))
    {
        Check(false, mCaseName + TEXT(": read back the passes"), TEXT("failed"));
        return;
    }

    // The composite as the HUD will draw it, at strength 0 (an unmodified picture)
    UMaterialInstanceDynamic* panel = capture.GetPanelMaterial();
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::EFFECTS_STRENGTH, 0.0f);
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::OPACITY, 1.0f);
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::OUTPUT_LINEAR, 0.0f);   // Read back display values
    if (!DrawPanel(*panel, side, mPanelPixels))
    {
        Check(false, mCaseName + TEXT(": draw the panel"), TEXT("failed"));
        return;
    }
    if (!state.bNearDrawn)
    {
        mNearPixels.Init(FFloat16Color(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)), mEyePixels.Num());   // Empty layer
    }
    const int32 nonFinite = CountNonFinite(mEyePixels) + (state.bNearDrawn ? CountNonFinite(mNearPixels) : 0)
        + CountNonFinite(mPanelPixels);
    Check(nonFinite == 0, mCaseName + TEXT(": no NaN or inf"), FString::Printf(TEXT("%d channels"), nonFinite));

    // Target over background: a centre disc against everything clear of the target
    const double half = 0.5 * side;
    const double targetRadiusPx = 0.5 * state.View.TargetFraction * side;
    const double centreRadiusPx = FMath::Max(1.5, 0.25 * state.View.TargetFraction * side);
    const double backgroundRadiusPx = FMath::Max(1.3 * targetRadiusPx, 0.4 * side);
    double centreSum = 0.0;
    double backgroundSum = 0.0;
    double backgroundMax = 0.0;
    int32 centreCount = 0;
    int32 backgroundCount = 0;
    int32 starCount = 0;
    int32 covered = 0;
    double coverageSum = 0.0;
    FVector2D coverageCentroid = FVector2D::ZeroVector;
    for (int32 y = 0; y < side; ++y)
    {
        for (int32 x = 0; x < side; ++x)
        {
            const int32 i = y * side + x;
            const double r = FVector2D(x + 0.5 - half, y + 0.5 - half).Size();
            const double lum = PanelSmokeLum(mPanelPixels[i]);
            if (r <= centreRadiusPx)
            {
                centreSum += lum;
                ++centreCount;
            }
            else if (r >= backgroundRadiusPx)
            {
                backgroundSum += lum;
                backgroundMax = FMath::Max(backgroundMax, lum);
                ++backgroundCount;
                starCount += lum > STAR_DISPLAY_MIN ? 1 : 0;
            }
            const double nearCover = 1.0 - FMath::Clamp(static_cast<double>(mNearPixels[i].A.GetFloat()), 0.0, 1.0);
            covered += nearCover > 0.5 ? 1 : 0;
            coverageSum += nearCover;
            coverageCentroid += nearCover * FVector2D(x + 0.5, y + 0.5);
        }
    }
    const double centreMean = centreCount > 0 ? centreSum / centreCount : 0.0;
    const double backgroundMean = backgroundCount > 0 ? backgroundSum / backgroundCount : 0.0;
    if (mStep == EStep::Mars)
    {
        mMarsCentreMean = centreMean;
    }
    if (mStep == EStep::DropPlusZ || mStep == EStep::DropMinusZ)
    {
        mDropBoundingRadiusM = state.Target.BoundingRadiusM;
    }
    Check(centreMean > backgroundMean + VISIBLE_CONTRAST, mCaseName + TEXT(": target visible in the panel"),
        FString::Printf(TEXT("centre %.4f background %.4f (max %.4f)"), centreMean, backgroundMean, backgroundMax));
    if (!state.Plan.bSplit)
    {
        // The filled panel leaves only its corners: the stars are judged in one wide eye capture turned 90 degrees
        // from the line of sight (away from the target and the Sun), with the lists the actor set for this plan; the
        // transform and field are put back so the next tick's applied-angle check sees the actor's own
        USceneCaptureComponent2D* eyeCapture = capture.GetEyeCapture();
        const FVector3d location = eyeCapture->GetComponentLocation();
        const FQuat4d rotation = eyeCapture->GetComponentQuat();
        const float fov = eyeCapture->FOVAngle;
        SOLTargetZoomCapture::PlaceExact(*eyeCapture, location, rotation * FQuat4d(FVector3d::UpVector, UE_HALF_PI));
        eyeCapture->FOVAngle = STAR_FOV_DEG;
        eyeCapture->TextureTarget = mStarTarget.Get();
        eyeCapture->CaptureScene();
        const bool bRead = ReadTarget(mStarTarget.Get(), mStarPixels);
        SOLTargetZoomCapture::PlaceExact(*eyeCapture, location, rotation);
        eyeCapture->FOVAngle = fov;
        eyeCapture->TextureTarget = eye;
        int32 stars = 0;
        double starMax = 0.0;
        for (const FFloat16Color& pixel : mStarPixels)
        {
            const double lum = PanelSmokeLum(pixel);
            stars += lum > STAR_LINEAR_MIN ? 1 : 0;
            starMax = FMath::Max(starMax, lum);
        }
        Check(bRead && stars >= STAR_MIN_PIXELS, mCaseName + TEXT(": stars in the unsplit eye pass"),
            FString::Printf(TEXT("%d of %d pixels over %.4f (linear), max %.4f; panel corners: %d over %.2f display"),
                stars, mStarPixels.Num(), STAR_LINEAR_MIN, starMax, starCount, STAR_DISPLAY_MIN));
        if (bRead)
        {
            Dump(TEXT("stars"), mStarPixels, STAR_SIDE_PX);
        }
    }
    if (state.bNearDrawn)
    {
        const double predicted = UE_DOUBLE_PI * targetRadiusPx * targetRadiusPx;
        const double ratio = predicted > 0.0 ? covered / predicted : 0.0;
        const int32 c = static_cast<int32>(half);
        const double centreAlpha = mNearPixels[c * side + c].A.GetFloat();
        const double cornerAlpha = FMath::Min(FMath::Min(mNearPixels[0].A.GetFloat(),
            mNearPixels[side - 1].A.GetFloat()), FMath::Min(mNearPixels[(side - 1) * side].A.GetFloat(),
            mNearPixels[side * side - 1].A.GetFloat()));
        coverageCentroid = coverageSum > 0.0 ? coverageCentroid / coverageSum : FVector2D::ZeroVector;
        const double offsetPx = (coverageCentroid - FVector2D(half, half)).Size();
        Check(ratio >= COVERAGE_RATIO_MIN && ratio <= COVERAGE_RATIO_MAX && centreAlpha < 0.5 && cornerAlpha > 0.99,
            mCaseName + TEXT(": near pass coverage"), FString::Printf(TEXT("%d px covered, predicted disc %.1f px "
                "(ratio %.3f), centre alpha %.4f, corner alpha %.4f"), covered, predicted, ratio, centreAlpha,
                cornerAlpha));
        Check(offsetPx <= CENTROID_TOLERANCE_PX, mCaseName + TEXT(": near coverage centred"),
            FString::Printf(TEXT("centroid offset %.3f px"), offsetPx));
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom CASE %s: distance %.6e m, zoom %.6g, half field %.6e deg, fraction "
        "%.5f, split %d, magnification %.6g, stand-off %.6g m, near clip %.6g m, near drawn %d, occluders %d of %d, "
        "side %d, eye hides %d primitives; panel centre %.4f background %.4f max %.4f stars %d"), *mCaseName,
        state.DistanceM, state.View.Zoom, FMath::RadiansToDegrees(state.View.HalfFovRad), state.View.TargetFraction,
        state.Plan.bSplit, state.Plan.Magnification, state.Plan.NearStandOffM, state.Plan.NearClipM, state.bNearDrawn,
        state.Occluders.Num, state.Occluders.NumReaching, side, capture.GetEyeHiddenBaseCount(), centreMean,
        backgroundMean, backgroundMax, starCount);
    Dump(mCaseName.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("+"), TEXT("p")).Replace(TEXT("-"), TEXT("m")),
        mPanelPixels, side);
}

//////////////////////////////////////////////////////////////////////////
// The parity of a grey flat emissive through both passes: near alpha polarity, exposure (first and steady state)
void FSOLTargetZoomPanelSmoke::RunParity(const TCHAR* label)
{
    ASOLTargetZoomCapture& capture = *mCapture;
    USceneCaptureComponent2D* eyeCapture = capture.GetEyeCapture();
    USceneCaptureComponent2D* nearCapture = capture.GetNearCapture();
    const APlayerController* controller = mWorld->GetFirstPlayerController();
    APawn* pawn = controller != nullptr ? controller->GetPawn() : nullptr;

    // Both captures 100 m ahead of the ship looking at the sphere 1 km further, the pawn hidden
    const FVector3d eyeCm = FVector3d(mAnchor->UniverseToRenderCm(mAnchor->GetObserverPositionM()));
    const FVector3d direction = FVector3d::ForwardVector;
    const FVector3d captureCm = eyeCm + direction * (PARITY_EYE_AHEAD_M * SOL::METERS_TO_CM);
    const FQuat4d rotation = SOLTargetZoom::ZoomCameraRotation(direction, FVector3d::UpVector,
        FVector3d::RightVector);
    UStaticMeshComponent& sphere = *mSphere;
    const double meshRadiusCm = FMath::Max(1.0, static_cast<double>(sphere.GetStaticMesh()->GetBounds().SphereRadius));
    sphere.SetWorldLocation(captureCm + direction * (PARITY_SPHERE_DISTANCE_M * SOL::METERS_TO_CM));
    sphere.SetWorldScale3D(FVector(PARITY_SPHERE_RADIUS_M * SOL::METERS_TO_CM / meshRadiusCm));
    sphere.SetVisibility(true);
    for (USceneCaptureComponent2D* passCapture : { eyeCapture, nearCapture })
    {
        SOLTargetZoomCapture::PlaceExact(*passCapture, captureCm, rotation);
        passCapture->FOVAngle = PARITY_FOV_DEG;
    }
    eyeCapture->TextureTarget = mParityEye.Get();
    eyeCapture->ShowFlags.SetBloom(false);   // Bloom gain is not exposure (measurement only)
    eyeCapture->HiddenActors.Reset();
    if (pawn != nullptr)
    {
        eyeCapture->HiddenActors.Add(pawn);
    }
    nearCapture->TextureTarget = mParityNear.Get();
    nearCapture->ShowOnlyComponents.Reset();
    nearCapture->ShowOnlyComponents.Add(&sphere);
    nearCapture->CustomNearClippingPlane = 10.0f;

    // Captures: an emissive rescaled once into a well-exposed range, then first and steady-state values
    const int32 c = PARITY_SIDE_PX / 2;
    float emissive = 1.0f;
    double eyeFirst = 0.0;
    double nearFirst = 0.0;
    double eyeLast = 0.0;
    double nearLast = 0.0;
    double nearAlpha = 1.0;
    double cornerAlpha = 0.0;
    bool bRead = true;
    for (int32 attempt = 0; attempt < 2 && bRead; ++attempt)
    {
        mFlatMaterial->SetVectorParameterValue(SOL::BodyMaterialParams::EMISSIVE_COLOR, FLinearColor(emissive, emissive, emissive));
        for (int32 k = 0; k < PARITY_CAPTURES && bRead; ++k)
        {
            capture.ApplyPassExposure();   // What every capture of the actor does first
            eyeCapture->CaptureScene();
            nearCapture->CaptureScene();
            bRead = ReadTarget(mParityEye.Get(), mEyePixels) && ReadTarget(mParityNear.Get(), mNearPixels);
            if (!bRead)
            {
                break;
            }
            const double eyeValue = PanelSmokeLum(mEyePixels[c * PARITY_SIDE_PX + c]);
            const double nearValue = PanelSmokeLum(mNearPixels[c * PARITY_SIDE_PX + c]);
            if (k == 0)
            {
                eyeFirst = eyeValue;
                nearFirst = nearValue;
            }
            eyeLast = eyeValue;
            nearLast = nearValue;
            nearAlpha = mNearPixels[c * PARITY_SIDE_PX + c].A.GetFloat();
            cornerAlpha = mNearPixels[0].A.GetFloat();
        }
        if (attempt == 0 && bRead && eyeLast > 0.0 && (eyeLast < 0.05 || eyeLast > 20.0))
        {
            emissive *= static_cast<float>(0.5 / eyeLast);   // Rescale once into a well-exposed range
            continue;
        }
        break;
    }

    // Restore what the capture actor does not rebuild on its next capture
    eyeCapture->ShowFlags.SetBloom(true);
    eyeCapture->HiddenActors.Reset();
    eyeCapture->TextureTarget = capture.GetEyeTarget();
    nearCapture->TextureTarget = capture.GetNearTarget();
    nearCapture->ShowOnlyComponents.Reset();
    sphere.SetVisibility(false);

    // The panel multiplies the near layer by the world's exposure scale (the near scene colour arrives unexposed)
    const double exposureScale = capture.WorldExposureScale();
    const double firstRatio = eyeFirst > 0.0 ? nearFirst * exposureScale / eyeFirst : 0.0;
    const double steadyRatio = eyeLast > 0.0 ? nearLast * exposureScale / eyeLast : 0.0;
    Check(bRead && nearAlpha < 0.01 && cornerAlpha > 0.99,
        FString::Printf(TEXT("%s: near pass alpha = transmittance (1 = empty)"), label),
        FString::Printf(TEXT("covered alpha %.5f, empty alpha %.5f"), nearAlpha, cornerAlpha));
    Check(bRead && FMath::Abs(steadyRatio - 1.0) <= PARITY_TOLERANCE,
        FString::Printf(TEXT("%s: near x NearExposureScale matches the eye pass"), label),
        FString::Printf(TEXT("emissive %.4g, scale %.5f: steady eye %.5g raw near %.5g (ratio %.5f); first capture eye "
            "%.5g raw near %.5g (ratio %.5f)"), emissive, exposureScale, eyeLast, nearLast, steadyRatio, eyeFirst,
            nearFirst, firstRatio));

    // The eye pass applies the world's manual exposure (2^bias of the unbound volumes)
    const double expected = emissive * exposureScale;
    Check(bRead && FMath::Abs(eyeLast / expected - 1.0) <= PARITY_TOLERANCE,
        FString::Printf(TEXT("%s: eye pass applies the world's exposure"), label),
        FString::Printf(TEXT("scale %.5f: eye %.5g, emissive x scale %.5g"), exposureScale, eyeLast, expected));
}

//////////////////////////////////////////////////////////////////////////
// The synthetic composite: flat textures, two discs against the C++ signed distance, the grey anchor, the overlay
void FSOLTargetZoomPanelSmoke::RunSynthetic()
{
    using namespace SOL::TargetZoomPanelParams;
    UMaterialInstanceDynamic& material = *mSyntheticPanel;
    const int32 side = static_cast<int32>(PANEL_SIDE_PX);
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), mFlatEye.Get(),
        FLinearColor(SYNTHETIC_EYE, SYNTHETIC_EYE, SYNTHETIC_EYE, 1.0f));
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), mFlatNear.Get(),
        FLinearColor(SYNTHETIC_NEAR, SYNTHETIC_NEAR, SYNTHETIC_NEAR, 0.0f));
    const FSOLZoomOccluder discs[2] = { PanelSmokeDisc(FVector2D(0.6, 0.8), 40.0, 120.0),
        PanelSmokeDisc(FVector2D(-1.0, 0.0), 100.0, 1.0e6) };
    material.SetTextureParameterValue(EYE_TEXTURE, mFlatEye.Get());
    material.SetTextureParameterValue(NEAR_TEXTURE, mFlatNear.Get());
    material.SetScalarParameterValue(MAGNIFICATION, 3.0f);
    material.SetScalarParameterValue(NEAR_ENABLED, 1.0f);
    material.SetScalarParameterValue(NEAR_EXPOSURE_SCALE, 1.0f);
    material.SetScalarParameterValue(CAPTURE_SIDE_PX, PANEL_SIDE_PX);
    material.SetScalarParameterValue(OCCLUDER_COUNT, 2.0f);
    material.SetScalarParameterValue(EFFECTS_STRENGTH, 0.0f);
    material.SetScalarParameterValue(OPACITY, 1.0f);
    material.SetScalarParameterValue(OUTPUT_LINEAR, 0.0f);   // Read back display values
    PanelSmokeSetGrade(material, SOLTargetZoomCapture::VisionGrade(0.0));
    PanelSmokeSetDisc(material, 0, discs[0]);
    PanelSmokeSetDisc(material, 1, discs[1]);
    if (!DrawPanel(material, side, mPanelPixels))
    {
        Check(false, TEXT("synthetic composite drawn"), TEXT("failed"));
        return;
    }

    // Plateaus: outside both discs (the centre) and inside disc 0 (its circle centre)
    const double half = 0.5 * side;
    const FVector2D inside = discs[0].DirectionPx * discs[0].CentreDistancePx;
    const double outerLevel = PanelSmokeLum(mPanelPixels[static_cast<int32>(half) * side + static_cast<int32>(half)]);
    const double innerLevel = PanelSmokeLum(mPanelPixels[static_cast<int32>(half + inside.Y) * side
        + static_cast<int32>(half + inside.X)]);
    int32 bad = 0;
    int32 edgePixels = 0;
    FString firstBad;
    for (int32 y = 0; y < side; ++y)
    {
        for (int32 x = 0; x < side; ++x)
        {
            const FVector2D p(x + 0.5 - half, y + 0.5 - half);
            const double d0 = SOLTargetZoom::OccluderSignedDistancePx(discs[0], p);
            const double d1 = SOLTargetZoom::OccluderSignedDistancePx(discs[1], p);
            const double lum = PanelSmokeLum(mPanelPixels[y * side + x]);
            const bool bKept = d0 >= 0.5 + EDGE_MARGIN_PX && d1 >= 0.5 + EDGE_MARGIN_PX;
            const bool bCut = d0 <= -0.5 - EDGE_MARGIN_PX || d1 <= -0.5 - EDGE_MARGIN_PX;
            bool bOk;
            if (bKept)
            {
                bOk = FMath::Abs(lum - outerLevel) <= DISPLAY_TOLERANCE;
            }
            else if (bCut)
            {
                bOk = FMath::Abs(lum - innerLevel) <= DISPLAY_TOLERANCE;
            }
            else
            {
                ++edgePixels;
                bOk = lum >= FMath::Min(innerLevel, outerLevel) - DISPLAY_TOLERANCE
                    && lum <= FMath::Max(innerLevel, outerLevel) + DISPLAY_TOLERANCE;
            }
            if (!bOk && bad++ == 0)
            {
                firstBad = FString::Printf(TEXT("(%d, %d) d %.4f / %.4f value %.5f"), x, y, d0, d1, lum);
            }
        }
    }
    Check(bad == 0 && outerLevel > innerLevel,
        TEXT("synthetic composite: occluder cut matches the C++ signed distance"),
        FString::Printf(TEXT("%d of %d pixels off (first %s), %d edge pixels, levels outside %.5f inside %.5f"), bad,
            side * side, *firstBad, edgePixels, outerLevel, innerLevel));
    Dump(TEXT("synthetic_discs"), mPanelPixels, side);

    // The eye layer alone: the grey anchor of the display curve (0.18 maps to itself before the sRGB encoding)
    material.SetScalarParameterValue(NEAR_ENABLED, 0.0f);
    if (!DrawPanel(material, side, mPanelPixels))
    {
        Check(false, TEXT("synthetic eye-only drawn"), TEXT("failed"));
        return;
    }
    const double eyeLevel = PanelSmokeLum(mPanelPixels[static_cast<int32>(half) * side + static_cast<int32>(half)]);
    Check(FMath::Abs(eyeLevel - GREY_DISPLAY_EXPECTED) <= GREY_DISPLAY_TOLERANCE
        && FMath::Abs(eyeLevel - innerLevel) <= DISPLAY_TOLERANCE, TEXT("display curve: 0.18 grey"),
        FString::Printf(TEXT("%.5f (expected %.4f; inside a disc %.5f)"), eyeLevel, GREY_DISPLAY_EXPECTED,
            innerLevel));

    // Overlay at strength 1: scanline rows darker by PANEL_SCANLINE_DARKEN (median over the middle rows), the edge
    // darkened by PANEL_EDGE_DARKEN at the border
    material.SetScalarParameterValue(EFFECTS_STRENGTH, 1.0f);
    if (!DrawPanel(material, side, mPanelPixels))
    {
        Check(false, TEXT("synthetic overlay drawn"), TEXT("failed"));
        return;
    }
    TArray<double> ratios;
    ratios.Reserve(side / 3);
    const int32 cx = static_cast<int32>(half);
    for (int32 y = side / 6; y < side * 5 / 6 - 1; ++y)
    {
        if (y % static_cast<int32>(SOL::TargetZoom::PANEL_SCANLINE_PERIOD_PX) == 0)
        {
            const double next = PanelSmokeLum(mPanelPixels[(y + 1) * side + cx]);
            ratios.Add(next > 0.0 ? PanelSmokeLum(mPanelPixels[y * side + cx]) / next : 0.0);
        }
    }
    ratios.Sort();
    const double scanRatio = ratios.Num() > 0 ? ratios[ratios.Num() / 2] : 0.0;
    const int32 row = static_cast<int32>(half) + 1;   // Not a scanline row (half = 157, 158 % 3 != 0)
    const double edgeRatio = PanelSmokeLum(mPanelPixels[row * side]) / FMath::Max(1e-6,
        PanelSmokeLum(mPanelPixels[row * side + cx]));
    const double expectedEdge = 1.0 - SOL::TargetZoom::PANEL_EDGE_DARKEN * (1.0 - FMath::SmoothStep(0.0,
        SOL::TargetZoom::PANEL_EDGE_FRACTION, 0.5 / side));
    Check(FMath::Abs(scanRatio - (1.0 - SOL::TargetZoom::PANEL_SCANLINE_DARKEN)) <= SCANLINE_TOLERANCE
        && FMath::Abs(edgeRatio - expectedEdge) <= EDGE_DARKEN_TOLERANCE, TEXT("overlay effect at strength 1"),
        FString::Printf(TEXT("scanline ratio %.4f (expected %.4f), edge ratio %.4f (expected %.4f)"), scanRatio,
            1.0 - SOL::TargetZoom::PANEL_SCANLINE_DARKEN, edgeRatio, expectedEdge));
    Dump(TEXT("synthetic_overlay"), mPanelPixels, side);

    // G vision and the output modes on a saturated flat colour: the eye layer alone, clear (display and linear
    // output); at full G vision the near layer over everything and the eye layer alone; then the tinted grey drawn
    // clear, the expectation of the graded centre
    const FLinearColor colour(SYNTHETIC_COLOUR[0], SYNTHETIC_COLOUR[1], SYNTHETIC_COLOUR[2], 1.0f);
    const int32 centre = static_cast<int32>(half) * side + static_cast<int32>(half);
    material.SetScalarParameterValue(EFFECTS_STRENGTH, 0.0f);
    material.SetScalarParameterValue(OCCLUDER_COUNT, 0.0f);
    material.SetScalarParameterValue(MAGNIFICATION, 1.0f);
    material.SetScalarParameterValue(NEAR_ENABLED, 0.0f);
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), mFlatEye.Get(), colour);
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), mFlatNear.Get(),
        FLinearColor(colour.R, colour.G, colour.B, 0.0f));
    TArray<FFloat16Color> clear;
    TArray<FFloat16Color> eyeOnly;
    bool bDrawn = DrawPanel(material, side, clear);
    material.SetScalarParameterValue(OUTPUT_LINEAR, 1.0f);
    bDrawn = bDrawn && DrawPanel(material, side, mPanelPixels);
    material.SetScalarParameterValue(OUTPUT_LINEAR, 0.0f);
    double linearError = 0.0;
    for (int32 i = 0; bDrawn && i < clear.Num(); ++i)
    {
        linearError = FMath::Max3(linearError,
            FMath::Abs(mPanelPixels[i].R.GetFloat() - PanelSmokeDecode(clear[i].R.GetFloat())),
            FMath::Abs(mPanelPixels[i].G.GetFloat() - PanelSmokeDecode(clear[i].G.GetFloat())));
    }
    Check(bDrawn && linearError <= LINEAR_MODE_TOLERANCE, TEXT("linear output = sRGB decode of the display output"),
        FString::Printf(TEXT("max error %.2e (centre display %.4f, linear %.4f)"), linearError,
            bDrawn ? clear[centre].R.GetFloat() : -1.0f, bDrawn ? mPanelPixels[centre].R.GetFloat() : -1.0f));

    // Full G vision: the near layer over everything against the eye layer alone (same pixels, same grade)
    const FSOLZoomVisionGrade full = SOLTargetZoomCapture::VisionGrade(1.0);
    PanelSmokeSetGrade(material, full);
    material.SetScalarParameterValue(NEAR_ENABLED, 1.0f);
    bDrawn = bDrawn && DrawPanel(material, side, mPanelPixels);
    material.SetScalarParameterValue(NEAR_ENABLED, 0.0f);
    bDrawn = bDrawn && DrawPanel(material, side, eyeOnly);
    double layerError = 0.0;
    double spread = 0.0;
    for (int32 i = 0; bDrawn && i < mPanelPixels.Num(); ++i)
    {
        const FFloat16Color& a = mPanelPixels[i];
        layerError = FMath::Max(layerError, FMath::Abs(PanelSmokeLum(a) - PanelSmokeLum(eyeOnly[i])));
        spread = FMath::Max(spread, static_cast<double>(FMath::Max3(a.R.GetFloat(), a.G.GetFloat(), a.B.GetFloat())
            - FMath::Min3(a.R.GetFloat(), a.G.GetFloat(), a.B.GetFloat())));
    }
    const double clearCentre = bDrawn ? PanelSmokeLum(clear[centre]) : 0.0;
    const double gradedCentre = bDrawn ? PanelSmokeLum(mPanelPixels[centre]) : 0.0;
    const double gradedCorner = bDrawn ? PanelSmokeLum(mPanelPixels[0]) : 0.0;
    Check(bDrawn && layerError <= DISPLAY_TOLERANCE && spread <= VISION_GREY_TOLERANCE,
        TEXT("full G vision: near and eye layers graded alike, grey"),
        FString::Printf(TEXT("layer difference %.2e, channel spread %.2e"), layerError, spread));
    Check(bDrawn && gradedCentre <= VISION_DIM_RATIO_MAX * clearCentre && gradedCorner < gradedCentre,
        TEXT("full G vision: dimmed, vignetted"), FString::Printf(TEXT("centre %.5f (clear %.5f), corner %.5f"),
            gradedCentre, clearCentre, gradedCorner));
    Dump(TEXT("synthetic_g_vision"), mPanelPixels, side);

    // The expectation: the tint times the layer's grey (Rec. 709 luma, AP1's within about 1e-3), drawn clear
    const float grey = full.Tint.R * static_cast<float>(LUMA_709[0] * colour.R + LUMA_709[1] * colour.G
        + LUMA_709[2] * colour.B);
    PanelSmokeSetGrade(material, SOLTargetZoomCapture::VisionGrade(0.0));
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), mFlatEye.Get(), FLinearColor(grey, grey, grey, 1.0f));
    bDrawn = bDrawn && DrawPanel(material, side, eyeOnly);
    const double expectedCentre = bDrawn ? PanelSmokeLum(eyeOnly[centre]) : -1.0;
    Check(bDrawn && FMath::Abs(gradedCentre - expectedCentre) <= VISION_EXPECT_TOLERANCE,
        TEXT("full G vision: centre = the tinted grey"), FString::Printf(TEXT("%.5f, expected %.5f (grey %.5f linear)"),
            gradedCentre, expectedCentre, grey));
}

//////////////////////////////////////////////////////////////////////////
// Judges the panel at full G vision against the Mars case: grey and dimmed
void FSOLTargetZoomPanelSmoke::JudgeVisionCase()
{
    ASOLTargetZoomCapture& capture = *mCapture;
    const FSOLZoomCaptureState& state = capture.GetState();
    const int32 side = state.CaptureSidePx;
    UMaterialInstanceDynamic* panel = capture.GetPanelMaterial();
    const bool bRead = capture.GetEyeTarget() != nullptr && side > 0;
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::EFFECTS_STRENGTH, 0.0f);
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::OUTPUT_LINEAR, 0.0f);
    if (!bRead || !DrawPanel(*panel, side, mPanelPixels))
    {
        Check(false, mCaseName + TEXT(": read back"), TEXT("failed"));
        return;
    }

    // (The eye pass of a split Mars case is black space, the planet hidden: that the captures stay ungraded at full
    // G vision is the "G vision 1" parity run's check, a lit flat emissive through both passes)
    const FSOLZoomVisionGrade& grade = capture.GetVisionGrade();
    // The panel: grey everywhere, the near-layer centre dimmed like the main view
    const double half = 0.5 * side;
    const double centreRadiusPx = FMath::Max(1.5, 0.25 * state.View.TargetFraction * side);
    double centreSum = 0.0;
    int32 centreCount = 0;
    double spread = 0.0;
    for (int32 y = 0; y < side; ++y)
    {
        for (int32 x = 0; x < side; ++x)
        {
            const FFloat16Color& pixel = mPanelPixels[y * side + x];
            spread = FMath::Max(spread, static_cast<double>(FMath::Max3(pixel.R.GetFloat(), pixel.G.GetFloat(),
                pixel.B.GetFloat()) - FMath::Min3(pixel.R.GetFloat(), pixel.G.GetFloat(), pixel.B.GetFloat())));
            if (FVector2D(x + 0.5 - half, y + 0.5 - half).Size() <= centreRadiusPx)
            {
                centreSum += PanelSmokeLum(pixel);
                ++centreCount;
            }
        }
    }
    const double centreMean = centreCount > 0 ? centreSum / centreCount : 0.0;
    Check(grade.Saturation <= 1e-6 && spread <= VISION_GREY_TOLERANCE
        && centreMean <= VISION_DIM_RATIO_MAX * mMarsCentreMean, mCaseName + TEXT(": panel grey and dimmed"),
        FString::Printf(TEXT("near drawn %d, channel spread %.2e, centre %.5f (clear %.5f)"), state.bNearDrawn, spread,
            centreMean, mMarsCentreMean));
    Dump(TEXT("Mars_G_vision"), mPanelPixels, side);
}

//////////////////////////////////////////////////////////////////////////
// Checks the volumes' overrides the panel relies on: its film curve copies the engine defaults, and the only grade the
// captures neutralise is the pawn's G vision
void FSOLTargetZoomPanelSmoke::CheckVolumes()
{
    FString film;
    FString grade;
    for (IInterface_PostProcessVolume& volume : mWorld->GetPostProcessVolumeIterator())
    {
        const FPostProcessVolumeProperties properties = volume.GetProperties();
        if (!properties.bIsUnbound || !properties.bIsEnabled || properties.Settings == nullptr)
        {
            continue;
        }
        const FPostProcessSettings& settings = *properties.Settings;
        const UObject* owner = Cast<UObject>(&volume);
        const FString name = owner != nullptr ? owner->GetPathName() : FString(TEXT("?"));
        if (settings.bOverride_FilmSlope || settings.bOverride_FilmToe || settings.bOverride_FilmShoulder
            || settings.bOverride_FilmBlackClip || settings.bOverride_FilmWhiteClip || settings.bOverride_BlueCorrection
            || settings.bOverride_ToneCurveAmount || settings.bOverride_TonemappingMethod)
        {
            film += TEXT(" ") + name;
        }
        const bool bPawnVision = owner != nullptr && owner->GetTypedOuter<ASOLShipPawn>() != nullptr;
        if ((settings.bOverride_ColorSaturation || settings.bOverride_SceneColorTint) && !bPawnVision)
        {
            grade += TEXT(" ") + name;
        }
    }
    Check(film.IsEmpty(), TEXT("no unbound volume overrides the film curve or the tonemapper"),
        film.IsEmpty() ? FString(TEXT("none")) : film);
    Check(grade.IsEmpty(), TEXT("only the pawn's G vision overrides saturation or tint"),
        grade.IsEmpty() ? FString(TEXT("none")) : grade);
}

//////////////////////////////////////////////////////////////////////////
// Sets the pawn's G vision weight override (negative clears it)
void FSOLTargetZoomPanelSmoke::SetVisionOverride(const float weight)
{
    const APlayerController* controller = mWorld.IsValid() ? mWorld->GetFirstPlayerController() : nullptr;
    if (ASOLShipPawn* pawn = controller != nullptr ? Cast<ASOLShipPawn>(controller->GetPawn()) : nullptr)
    {
        pawn->SetGVisionWeightOverride(weight);
    }
}

//////////////////////////////////////////////////////////////////////////
// One frame of the drops cluster: one more drop each frame the cooldown allows, around the selected drop in the
// comparison's panel frame; true when all are placed
bool FSOLTargetZoomPanelSmoke::RunDropCluster()
{
    mCompareLineOfSight = COMPARE_LINE_OF_SIGHT.GetSafeNormal();
    if (mClusterPlaced >= CLUSTER_COUNT || mStepFrame > CASE_MAX_FRAMES || mDropBoundingRadiusM <= 0.0)
    {
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom drops cluster: %d of %d placed (bounding radius %.3f m)"),
            mClusterPlaced, CLUSTER_COUNT, mDropBoundingRadiusM);
        return true;
    }

    // The panel's right and up (ecliptic) for a ship facing along the line of sight (the ship state is Unreal-handed)
    const FQuat4d facing(FRotationMatrix::MakeFromX(FVector(SOLRender::EclipticToUnreal(mCompareLineOfSight)))
        .ToQuat());
    const FVector3d right = SOLRender::EclipticToUnreal(facing.GetAxisY());
    const FVector3d up = SOLRender::EclipticToUnreal(facing.GetAxisZ());
    const double* offset = CLUSTER[mClusterPlaced];
    const FVector3d target = mCombat->GetTargetPositionsM()[mDropSlot];
    const FVector3d at = target + (right * offset[0] + up * offset[1]) * mDropBoundingRadiusM
        + mCompareLineOfSight * offset[2];
    if (mCombat->DropTarget(at - mCompareLineOfSight * SOL::COMBAT_TARGET_DROP_DISTANCE_M, mCompareLineOfSight)
        != INDEX_NONE)
    {
        ++mClusterPlaced;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the drops-rule comparison: per magnification the player moves along the line of sight, then each rule
// is captured, drawn at strength 0 and dumped (one PNG per tile); true when every tile ran
bool FSOLTargetZoomPanelSmoke::RunDropCompare()
{
    ASOLTargetZoomCapture& capture = *mCapture;
    if (mCompareTile >= COMPARE_MAGNIFICATION_COUNT * COMPARE_RULE_COUNT)
    {
        capture.SetDropsRuleOverride(NullOpt);
        return true;
    }
    capture.RequestPanel(PANEL_SIDE_PX);
    const int32 magnificationIndex = mCompareTile / COMPARE_RULE_COUNT;
    const int32 ruleIndex = mCompareTile % COMPARE_RULE_COUNT;
    const double distanceM = magnificationIndex < static_cast<int32>(UE_ARRAY_COUNT(COMPARE_MAGNIFICATIONS))
        ? PanelSmokeDistanceForMagnification(mDropBoundingRadiusM, COMPARE_MAGNIFICATIONS[magnificationIndex])
        : COMPARE_FAR_DISTANCE_M;
    if (mCompareFrame == 0)
    {
        capture.SetDropsRuleOverride(static_cast<ESOLZoomDropsRule>(ruleIndex));
        if (ruleIndex == 0)
        {
            // Co-moving with the drop's frame body, facing along the line of sight
            const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
            const int32 frameBody = mCombat->GetTargetFrameBodyIndex(mDropSlot);
            FSOLShipState shipState = mShips->GetState();
            const FVector3d eyeM = mCombat->GetTargetPositionsM()[mDropSlot] - mCompareLineOfSight * distanceM;
            shipState.PositionM = SOLRender::EclipticToUnreal(eyeM);
            shipState.VelocityMps = SOLRender::EclipticToUnreal(registry.GetVelocityMps(frameBody != INDEX_NONE
                ? frameBody : mEarth));
            shipState.AngularVelocityRadPerS = FVector3d::ZeroVector;
            shipState.Orientation = FRotationMatrix::MakeFromX(FVector(SOLRender::EclipticToUnreal(
                mCompareLineOfSight))).ToQuat();
            mShips->SetState(shipState);
        }
    }
    ++mCompareFrame;
    const FSOLZoomCaptureState& state = capture.GetState();
    const int32 waitFrames = ruleIndex == 0 ? CASE_SETTLE_FRAMES : COMPARE_RULE_FRAMES;
    if (mCompareFrame < waitFrames || !state.bCapturedThisFrame)
    {
        if (mCompareFrame > CASE_MAX_FRAMES)
        {
            Check(false, TEXT("drops comparison captured"), FString::Printf(TEXT("tile %d"), mCompareTile));
            mCompareTile = COMPARE_MAGNIFICATION_COUNT * COMPARE_RULE_COUNT;
        }
        return false;
    }

    // Draw and dump the tile; log where each other drop projects in the panel (eye capture frame, true half field)
    const int32 side = state.CaptureSidePx;
    UMaterialInstanceDynamic* panel = capture.GetPanelMaterial();
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::EFFECTS_STRENGTH, 0.0f);
    panel->SetScalarParameterValue(SOL::TargetZoomPanelParams::OUTPUT_LINEAR, 0.0f);
    const bool bHides = SOLTargetZoomCapture::HidesDropsInEyePass(capture.GetDropsRule(), state.Plan.bSplit,
        state.Target.Object.Kind == ESOLObjectKind::DroppedTarget, state.Plan.Magnification);
    if (side > 0 && DrawPanel(*panel, side, mPanelPixels))
    {
        Dump(FString::Printf(TEXT("drops_m%d_%s"), magnificationIndex, COMPARE_RULE_NAMES[ruleIndex]), mPanelPixels,
            side);
    }
    const USceneCaptureComponent2D* eyeCapture = capture.GetEyeCapture();
    const FQuat4d rotation(eyeCapture->GetComponentQuat());
    const FVector3d eyeCm(eyeCapture->GetComponentLocation());
    const double focalPx = 0.5 * side / FMath::Tan(state.View.HalfFovRad);
    FString projected;
    for (int32 slot = 0; slot < mCombat->GetTargetSlotCount(); ++slot)
    {
        if (!mCombat->GetTargetActive()[slot] || slot == mDropSlot)
        {
            continue;
        }
        const FVector3d local = rotation.UnrotateVector(FVector3d(mAnchor->GetRenderOrigin().UniverseToRenderCm(
            mCombat->GetTargetPositionsM()[slot])) - eyeCm);
        projected += local.X > 0.0 ? FString::Printf(TEXT(" (%.0f, %.0f)"), 0.5 * side + focalPx * local.Y / local.X,
            0.5 * side - focalPx * local.Z / local.X) : FString(TEXT(" (behind)"));
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom COMPARE tile m%d %s: distance %.1f m, magnification %.4g, split %d, "
        "selected %d (drop %d), drops hidden %d, side %d, other drops at panel px%s"), magnificationIndex,
        COMPARE_RULE_NAMES[ruleIndex], state.DistanceM, state.Plan.Magnification, state.Plan.bSplit,
        state.Target.Object.Index, mDropSlot, bHides, side, *projected);
    ++mCompareTile;
    mCompareFrame = 0;
    return false;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the preset sweep (capture side and rate per preset); true when every preset ran
bool FSOLTargetZoomPanelSmoke::RunPresets()
{
    ASOLTargetZoomCapture& capture = *mCapture;
    capture.RequestPanel(PANEL_SIDE_PX);
    if (mStepFrame < PRESET_FRAMES)
    {
        return false;
    }
    const FSOLZoomCaptureState& state = capture.GetState();
    const int32 expected = SOLTargetZoom::CaptureSidePx(PANEL_SIDE_PX, SOLTargetZoom::CaptureScale(mPresetIndex));
    const double rateHz = SOLTargetZoom::CaptureRateHz(mPresetIndex);
    const double elapsedS = FMath::Max(mTotalTimeS - mPresetTime0, 1e-3);
    const int64 captures = state.CaptureCount - mPresetCaptures0;
    const double measuredHz = captures / elapsedS;
    const UTextureRenderTarget2D* eye = capture.GetEyeTarget();
    const UTextureRenderTarget2D* near = capture.GetNearTarget();
    // The first capture of a preset is forced (its size changed), so allow one over the rate
    const bool bRateOk = rateHz <= 0.0 ? captures >= PRESET_FRAMES - 2 : captures <= rateHz * elapsedS * 1.05 + 2.0;
    Check(state.CaptureSidePx == expected && eye != nullptr && eye->SizeX == expected && near != nullptr
        && near->SizeX == expected && bRateOk, FString::Printf(TEXT("preset %d: capture side and rate"), mPresetIndex),
        FString::Printf(TEXT("side %d / RT %d (expected %d), %lld captures in %.2f s = %.1f Hz (limit %.0f, 0 = every "
            "frame)"), state.CaptureSidePx, eye != nullptr ? eye->SizeX : -1, expected, captures, elapsedS,
            measuredHz, rateHz));
    ++mPresetIndex;
    if (mPresetIndex >= static_cast<int32>(UE_ARRAY_COUNT(SOL::TargetZoom::CAPTURE_SCALE_BY_QUALITY)))
    {
        capture.SetQualityPresetOverride(INDEX_NONE);
        return true;
    }
    capture.SetQualityPresetOverride(mPresetIndex);
    mPresetCaptures0 = state.CaptureCount;
    mPresetTime0 = mTotalTimeS;
    mStepFrame = 0;
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Draws a panel material into the panel scratch target (resized to the side) and reads the display values back
bool FSOLTargetZoomPanelSmoke::DrawPanel(UMaterialInstanceDynamic& material, const int32 sidePx,
    TArray<FFloat16Color>& outPixels)
{
    UTextureRenderTarget2D* target = mPanelTarget.Get();
    if (target->SizeX != sidePx)
    {
        target->ResizeTarget(sidePx, sidePx);
    }
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), target, FLinearColor::Black);
    UKismetRenderingLibrary::DrawMaterialToRenderTarget(mWorld.Get(), target, &material);
    return ReadTarget(target, outPixels) && outPixels.Num() == sidePx * sidePx;
}

//////////////////////////////////////////////////////////////////////////
// Reads a render target back (flushes the render commands)
bool FSOLTargetZoomPanelSmoke::ReadTarget(UTextureRenderTarget2D* target, TArray<FFloat16Color>& outPixels)
{
    FTextureRenderTargetResource* resource = target != nullptr ? target->GameThread_GetRenderTargetResource() : nullptr;
    return resource != nullptr && resource->ReadFloat16Pixels(outPixels)
        && outPixels.Num() == target->SizeX * target->SizeY;
}

//////////////////////////////////////////////////////////////////////////
// Counts the non-finite channels of a read-back image
int32 FSOLTargetZoomPanelSmoke::CountNonFinite(const TConstArrayView<FFloat16Color> pixels)
{
    int32 count = 0;
    for (const FFloat16Color& p : pixels)
    {
        count += !FMath::IsFinite(p.R.GetFloat()) + !FMath::IsFinite(p.G.GetFloat())
            + !FMath::IsFinite(p.B.GetFloat()) + !FMath::IsFinite(p.A.GetFloat());
    }
    return count;
}

//////////////////////////////////////////////////////////////////////////
// Writes display values as a PNG into the dump folder (when -SOLZoomPanelDump is given)
void FSOLTargetZoomPanelSmoke::Dump(const FString& name, const TConstArrayView<FFloat16Color> pixels,
    const int32 sidePx) const
{
    if (mDumpFolder.IsEmpty() || pixels.Num() != sidePx * sidePx)
    {
        return;
    }
    TArray<FColor> colors;
    colors.SetNumUninitialized(pixels.Num());
    for (int32 i = 0; i < pixels.Num(); ++i)
    {
        const auto channel = [](const FFloat16& v)
        {
            return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(v.GetFloat() * 255.0f), 0, 255));
        };
        colors[i] = FColor(channel(pixels[i].R), channel(pixels[i].G), channel(pixels[i].B), 255);
    }
    const FString path = FPaths::Combine(mDumpFolder, FString::Printf(TEXT("zoom_%s.png"), *name));
    FImageUtils::SaveImageByExtension(*path, FImageView(colors.GetData(), sidePx, sidePx));
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom: wrote %s"), *path);
}

//////////////////////////////////////////////////////////////////////////
// Logs one check and counts it
void FSOLTargetZoomPanelSmoke::Check(const bool bPassed, const FString& label, const FString& detail)
{
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom CHECK %s: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *label,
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
// Logs the SUMMARY line, restores the overrides and quits
void FSOLTargetZoomPanelSmoke::Finish(ASOLShipPawn& pawn)
{
    mIsFinished = true;
    if (mCapture.IsValid())
    {
        mCapture->SetQualityPresetOverride(INDEX_NONE);
    }
    if (mTargeting.IsValid())
    {
        mTargeting->ClearTarget();
        if (mDropProxy.IsValid())
        {
            mTargeting->UnregisterTargetable(TScriptInterface<ISOLTargetable>(mDropProxy.Get()));
        }
    }
    mDropProxy.Reset();
    if (mRig.IsValid())
    {
        mRig->Destroy();
    }
    if (mBiasVolume.IsValid())
    {
        mBiasVolume->Destroy();
    }
    mRig.Reset();
    if (mCapture.IsValid())
    {
        mCapture->SetDropsRuleOverride(NullOpt);
    }
    SetVisionOverride(-1.0f);
    PanelSmokeSetCvar(SOL::SpaceDust::CVAR_ENABLED, mDustCvarBefore.IsEmpty() ? TEXT("1") : *mDustCvarBefore);
    const FString failures = mChecksFailed > 0 ? TEXT(" (FAILURES:") + mFailed + TEXT(")")
        : (mChecksPassed == 0 ? FString(TEXT(" (FAILURES: no checks ran)")) : FString());
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoom SUMMARY: %d of %d checks passed after %.1f s%s"), mChecksPassed,
        mChecksPassed + mChecksFailed, mTotalTimeS, *failures);
    if (APlayerController* controller = pawn.GetWorld()->GetFirstPlayerController())
    {
        controller->ConsoleCommand(TEXT("quit"));
    }
}

#endif
