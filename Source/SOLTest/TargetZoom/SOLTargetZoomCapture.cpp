/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomCapture.h"

#include "Combat/SOLCombatSubsystem.h"
#include "Combat/SOLCombatVisuals.h"
#include "Menu/SOLSettingsSubsystem.h"
#include "Npc/SOLNpcTunnelComponent.h"
#include "Npc/SOLNpcVisuals.h"
#include "OrbitLines/SOLOrbitLineComponent.h"
#include "OrbitLines/SOLOrbitLineVisuals.h"
#include "SOLTest.h"
#include "StarField/SOLStarField.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"
#include "Visuals/SOLHologramVisuals.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
    // Developer switch (SDD 56 4.10): 0 hides the panel and skips every capture (A/B profiling)
    TAutoConsoleVariable<int32> CVarSOLTargetZoom(SOL::TargetZoom::TARGET_ZOOM_CVAR, 1,
        TEXT("1: the target zoom panel captures while the HUD shows it; 0: no capture and no panel (A/B profiling, "
            "SDD 56 4.10)"));

    // Capture sources, one constant per pass (SDD 56 4.5.5, coverage mechanism chosen from engine source, part 56e).
    // Eye: final colour HDR = exposure, bloom and grading in linear light, no tone curve (HDR_LinearNoToneCurve).
    // Near: scene colour HDR, colour premultiplied and alpha inverted (1 = nothing drawn: the transmittance), pre-exposed
    // by its view state with the same manual exposure as the eye pass's post chain; SCCM_Composite is not usable (it
    // blends 1:1 into the capture's own target, while the panel magnifies the eye pass and cuts only the near layer).
    // The panel material applies one display curve to the composite of both.
    constexpr ESceneCaptureSource ZOOM_EYE_CAPTURE_SOURCE = ESceneCaptureSource::SCS_FinalColorHDR;
    constexpr ESceneCaptureSource ZOOM_NEAR_CAPTURE_SOURCE = ESceneCaptureSource::SCS_SceneColorHDR;
    // The near layer's colour multiplier in the panel: 1, as the near pass is expected to be pre-exposed with the eye
    // pass's exposure (view state, eye adaptation flag on); the 56e smoke read-back confirms it or sets the correction
    constexpr float ZOOM_NEAR_EXPOSURE_SCALE = 1.0f;
    constexpr int32 ZOOM_EYE_HIDDEN_RESERVE = 8 + SOL::TargetZoom::MAX_TARGET_PRIMITIVES;  // Hidden list capacity
    constexpr int32 ZOOM_EYE_HIDDEN_ACTORS_RESERVE = 4;                                   // Pawn, overlays, stars

    //////////////////////////////////////////////////////////////////////////
    // Configures a scene capture: absolute transform, manual captures, a view state, the pass's source and show flags
    void ZoomConfigureCapture(USceneCaptureComponent2D& capture, const bool bNear)
    {
        capture.SetUsingAbsoluteLocation(true);
        capture.SetUsingAbsoluteRotation(true);
        capture.SetUsingAbsoluteScale(true);
        capture.bCaptureEveryFrame = false;
        capture.bCaptureOnMovement = false;
        capture.bAlwaysPersistRenderingState = true;   // View state: PreExposure = the manual exposure (both passes)
        capture.CaptureSource = bNear ? ZOOM_NEAR_CAPTURE_SOURCE : ZOOM_EYE_CAPTURE_SOURCE;
        capture.PrimitiveRenderMode = bNear ? ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList
            : ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
        capture.ProjectionType = ECameraProjectionMode::Perspective;
        capture.bOverride_CustomNearClippingPlane = bNear;

        // No temporal or jittered effects (they alone would break the 0.1 px rule), no AA, no lens effects
        capture.ShowFlags.SetAntiAliasing(false);
        capture.ShowFlags.SetTemporalAA(false);
        capture.ShowFlags.SetMotionBlur(false);
        capture.ShowFlags.SetDepthOfField(false);
        capture.ShowFlags.SetAmbientOcclusion(false);
        capture.ShowFlags.SetScreenSpaceReflections(false);
        capture.ShowFlags.SetLumenGlobalIllumination(false);
        capture.ShowFlags.SetLumenReflections(false);
        capture.ShowFlags.SetVolumetricFog(false);
        capture.ShowFlags.SetGrain(false);
        capture.ShowFlags.SetVignette(false);
        // Eye adaptation stays on: with the world's manual method it computes no histogram, and it is what makes the
        // view state's PreExposure the manual exposure (PostProcessEyeAdaptation.cpp IsPreExposureRelevant needs the
        // flag); off, the near pass's scene colour would be unexposed
        capture.ShowFlags.SetEyeAdaptation(true);
        capture.ShowFlags.SetBloom(!bNear);            // Honest Sun glare in the eye pass (D3); the near pass has no post

        // The near pass draws only the target: no full-screen sky, cloud or fog passes (they would write its alpha); a
        // gas giant's near volumetric cloud layer is not a primitive, so it shows only through the eye pass
        if (bNear)
        {
            capture.ShowFlags.SetAtmosphere(false);
            capture.ShowFlags.SetCloud(false);
            capture.ShowFlags.SetFog(false);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Inserts a disc into the ascending set at its distance (the caller checked that it belongs)
    void ZoomInsertOccluder(FSOLZoomOccluderSet& set, const FSOLZoomOccluder& disc, const double distanceM,
        const int32 bodyIndex)
    {
        constexpr int32 CAP = SOL::TargetZoom::MAX_OCCLUDERS;
        int32 at = FMath::Min(set.Num, CAP - 1);
        while (at > 0 && set.DistancesM[at - 1] > distanceM)
        {
            if (at < CAP)
            {
                set.Discs[at] = set.Discs[at - 1];
                set.DistancesM[at] = set.DistancesM[at - 1];
                set.Bodies[at] = set.Bodies[at - 1];
            }
            --at;
        }
        set.Discs[at] = disc;
        set.DistancesM[at] = distanceM;
        set.Bodies[at] = bodyIndex;
        set.Num = FMath::Min(set.Num + 1, CAP);
    }
}

//////////////////////////////////////////////////////////////////////////
// Places a scene component exactly: the normal setter, then the component-to-world transform directly
void SOLTargetZoomCapture::PlaceExact(USceneComponent& component, const FVector3d& locationCm,
    const FQuat4d& rotation)
{
    // The setter keeps the relative state close (it may drop a change under 1e-4 degrees or 1e-4 cm); the direct set
    // makes the exact transform the one the capture reads (GetComponentToWorld) without a rotator round trip
    component.SetWorldLocationAndRotation(locationCm, FQuat(rotation));
    component.SetComponentToWorld(FTransform(FQuat(rotation), locationCm, component.GetComponentScale()));
}

//////////////////////////////////////////////////////////////////////////
// The angle between two rotations, cancellation-free (no acos near 1)
double SOLTargetZoomCapture::RotationAngleRad(const FQuat4d& a, const FQuat4d& b)
{
    const FQuat4d d = a.Inverse() * b;
    return 2.0 * FMath::Atan2(FMath::Sqrt(d.X * d.X + d.Y * d.Y + d.Z * d.Z), FMath::Abs(d.W));
}

//////////////////////////////////////////////////////////////////////////
// Offers a disc: kept when it occludes and reaches the panel, nearest first, at most MAX_OCCLUDERS
bool SOLTargetZoomCapture::OfferOccluder(FSOLZoomOccluderSet& set, const FSOLZoomOccluder& disc,
    const double distanceM, const int32 bodyIndex, const double panelSidePx)
{
    const double halfDiagonalPx = 0.5 * panelSidePx * UE_DOUBLE_SQRT_2;
    if (!disc.bOccludes || !FMath::IsFinite(disc.EdgeDistancePx) || disc.EdgeDistancePx >= halfDiagonalPx
        || !FMath::IsFinite(distanceM))
    {
        return false;
    }
    ++set.NumReaching;
    if (set.Num < SOL::TargetZoom::MAX_OCCLUDERS || distanceM < set.DistancesM[set.Num - 1])
    {
        ZoomInsertOccluder(set, disc, distanceM, bodyIndex);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Collects the discs of the bodies in front of the target (ecliptic positions, Unreal-handed camera)
void SOLTargetZoomCapture::CollectOccluders(const TConstArrayView<FVector3d> bodyPositionsEclipticM,
    const TConstArrayView<double> bodyRadiiM, const FVector3d& observerEclipticM, const int32 skipBodyIndex,
    const double targetDistanceM, const FQuat4d& cameraRotation, const double halfFovRad, const double panelSidePx,
    FSOLZoomOccluderSet& outSet)
{
    outSet = FSOLZoomOccluderSet();
    const double tanHalf = FMath::Tan(halfFovRad);
    if (bodyPositionsEclipticM.Num() != bodyRadiiM.Num() || !(tanHalf > 0.0) || !(panelSidePx > 0.0))
    {
        return;
    }
    const double pxPerRad = 0.5 * panelSidePx / tanHalf;
    const FVector3d forward = cameraRotation.GetAxisX();
    const FVector3d right = cameraRotation.GetAxisY();
    const FVector3d up = cameraRotation.GetAxisZ();
    for (int32 body = 0; body < bodyPositionsEclipticM.Num(); ++body)
    {
        if (body == skipBodyIndex)
        {
            continue;
        }

        // Relative vector in true metres from universe doubles, then into Unreal axes like the camera
        const FVector3d eyeToBodyM = SOLRender::EclipticToUnreal(bodyPositionsEclipticM[body] - observerEclipticM);
        const FSOLZoomOccluder disc = SOLTargetZoom::OccluderDisc(eyeToBodyM, bodyRadiiM[body], targetDistanceM,
            forward, right, up, pxPerRad);
        OfferOccluder(outSet, disc, eyeToBodyM.Size(), body, panelSidePx);
    }
}

//////////////////////////////////////////////////////////////////////////
// Whether the near pass is drawn: split, a visual, and at least 1 panel px across
bool SOLTargetZoomCapture::IsNearPassDrawn(const FSOLZoomPassPlan& plan, const FSOLZoomView& view,
    const bool bHasVisual, const double panelSidePx)
{
    return plan.bValid && plan.bSplit && bHasVisual && view.TargetFraction * panelSidePx >= 1.0;
}

//////////////////////////////////////////////////////////////////////////
// Whether a capture is forced: appearing, a new target, a plan switch, a new size
bool SOLTargetZoomCapture::IsCaptureForced(const FSOLZoomCaptureKey& previous, const FSOLZoomCaptureKey& current)
{
    if (!current.bShown)
    {
        return false;
    }
    return !previous.bShown || previous.Object != current.Object || previous.CandidateIndex != current.CandidateIndex
        || previous.bSplit != current.bSplit || previous.SidePx != current.SidePx;
}

//////////////////////////////////////////////////////////////////////////
// Ticks in TG_PostUpdateWork; creates the root, the two captures and the dropped-target proxy
ASOLTargetZoomCapture::ASOLTargetZoomCapture()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;
    EyeCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("EyeCapture"));
    EyeCapture->SetupAttachment(SceneRoot);
    ZoomConfigureCapture(*EyeCapture, false);
    NearCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("NearCapture"));
    NearCapture->SetupAttachment(SceneRoot);
    ZoomConfigureCapture(*NearCapture, true);

    // The proxy: one instance at the identity, so the component's double transform is the instance's placement
    DroppedTargetProxy = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DroppedTargetProxy"));
    DroppedTargetProxy->SetupAttachment(SceneRoot);
    DroppedTargetProxy->SetUsingAbsoluteLocation(true);
    DroppedTargetProxy->SetUsingAbsoluteRotation(true);
    DroppedTargetProxy->SetUsingAbsoluteScale(true);
    DroppedTargetProxy->SetMobility(EComponentMobility::Movable);
    DroppedTargetProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DroppedTargetProxy->SetCastShadow(false);
    DroppedTargetProxy->SetVisibleInSceneCaptureOnly(true);
    DroppedTargetProxy->SetVisibility(false);
}

//////////////////////////////////////////////////////////////////////////
// Asks for the panel this frame
void ASOLTargetZoomCapture::RequestPanel(const double panelSidePx)
{
    mRequestFrame = GFrameCounter;
    mRequestedSidePx = panelSidePx;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the overlay is on (sol.TargetZoom)
bool ASOLTargetZoomCapture::IsEnabled()
{
    return CVarSOLTargetZoom.GetValueOnGameThread() != 0;
}

//////////////////////////////////////////////////////////////////////////
// Caches the subsystems, configures the proxy, creates the panel material instance
void ASOLTargetZoomCapture::BeginPlay()
{
    Super::BeginPlay();

    UWorld* world = GetWorld();
    Anchor = world->GetSubsystem<USOLAnchorSubsystem>();
    Registry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    Targeting = world->GetSubsystem<USOLTargetingSubsystem>();
    Combat = world->GetSubsystem<USOLCombatSubsystem>();
    Settings = USOLSettingsSubsystem::Get(this);
    if (Anchor == nullptr || Registry == nullptr || Targeting == nullptr)
    {
        UE_LOG(LogSOL, Error, TEXT("TargetZoomCapture %s: anchor, registry or targeting subsystem missing; no zoom"),
            *GetName());
        SetActorTickEnabled(false);
        return;
    }

    // The proxy draws the dropped target's mesh and material with its per-instance data (shield, health, flash)
    UStaticMesh* targetMesh = LoadObject<UStaticMesh>(nullptr, SOL::Paths::COMBAT_TARGET_MESH);
    UMaterialInterface* targetMaterial = LoadObject<UMaterialInterface>(nullptr, SOL::Paths::COMBAT_TARGET_MATERIAL);
    if (targetMesh != nullptr && targetMaterial != nullptr)
    {
        DroppedTargetProxy->SetStaticMesh(targetMesh);
        DroppedTargetProxy->SetMaterial(0, targetMaterial);
        DroppedTargetProxy->SetNumCustomDataFloats(SOL::COMBAT_TARGET_CUSTOM_DATA_FLOATS);
        DroppedTargetProxy->AddInstance(FTransform::Identity, false);
    }

    // The panel composite (asset from Tools/UI/create_target_zoom_panel_material.py); absent: the HUD shows no picture
    if (UMaterialInterface* panel = LoadObject<UMaterialInterface>(nullptr, SOL::Paths::TARGET_ZOOM_PANEL_MATERIAL,
        nullptr, LOAD_NoWarn | LOAD_Quiet))
    {
        PanelMaterial = UMaterialInstanceDynamic::Create(panel, this);
    }
    mEyeHiddenBase.Reserve(ZOOM_EYE_HIDDEN_RESERVE);
    EyeCapture->HiddenComponents.Reserve(ZOOM_EYE_HIDDEN_RESERVE);
    EyeCapture->HiddenActors.Reserve(ZOOM_EYE_HIDDEN_ACTORS_RESERVE);
    NearCapture->ShowOnlyComponents.Reserve(SOL::TargetZoom::MAX_TARGET_PRIMITIVES);
}

//////////////////////////////////////////////////////////////////////////
// Releases the render targets and the cached references
void ASOLTargetZoomCapture::EndPlay(const EEndPlayReason::Type endPlayReason)
{
    Release();
    EyeCapture->TextureTarget = nullptr;
    NearCapture->TextureTarget = nullptr;
    EyeCapture->HiddenComponents.Reset();
    EyeCapture->HiddenActors.Reset();
    NearCapture->ShowOnlyComponents.Reset();
    EyeTarget = nullptr;
    NearTarget = nullptr;
    PanelMaterial = nullptr;
    Sources = FSOLZoomVisualSources();
    StarField = nullptr;
    OverlayActors.Reset();
    CombatTargetMesh = nullptr;
    mEyeHiddenBase.Reset();
    mHasSources = false;
    Super::EndPlay(endPlayReason);
}

//////////////////////////////////////////////////////////////////////////
// Finds the visuals actors, the hidden overlays and the body radii once
void ASOLTargetZoomCapture::BuildSources()
{
    UWorld* world = GetWorld();
    const FSOLBodyRegistry& registry = Registry->GetRegistry();
    const int32 bodyCount = Targeting->GetBodyCount();
    SOLTargetZoomTargets::BuildVisualSources(world, bodyCount, Sources);
    Sources.DroppedTargetProxy = DroppedTargetProxy;
    mBodyRadiiM.SetNum(registry.Num());
    for (int32 body = 0; body < registry.Num(); ++body)
    {
        mBodyRadiiM[body] = registry.GetRadiusM(body);
    }

    // Overlays no camera sees (Q7) and the proxy (the eye pass draws the drop's own instance when not split)
    mEyeHiddenBase.Reset();
    mEyeHiddenBase.Add(DroppedTargetProxy);
    for (TActorIterator<ASOLNpcVisuals> it(world); it; ++it)
    {
        // The tunnels are a scene component over its own primitives (found once; they are created at its BeginPlay)
        if (const USOLNpcTunnelComponent* tunnels = it->FindComponentByClass<USOLNpcTunnelComponent>())
        {
            TArray<USceneComponent*> children;
            tunnels->GetChildrenComponents(true, children);
            for (USceneComponent* child : children)
            {
                if (UPrimitiveComponent* primitive = Cast<UPrimitiveComponent>(child))
                {
                    mEyeHiddenBase.Add(primitive);
                }
            }
        }
        mEyeHiddenBase.Add(it->FindComponentByClass<USOLOrbitLineComponent>());
    }
    OverlayActors.Reset();
    for (TActorIterator<ASOLOrbitLineVisuals> it(world); it; ++it)
    {
        OverlayActors.Add(*it);
    }
    for (TActorIterator<ASOLHologramVisuals> it(world); it; ++it)
    {
        OverlayActors.Add(*it);
    }
    for (TActorIterator<ASOLStarField> it(world); it && StarField == nullptr; ++it)
    {
        StarField = *it;
    }
    CombatTargetMesh = Sources.CombatVisuals != nullptr
        ? Sources.CombatVisuals->FindComponentByClass<UInstancedStaticMeshComponent>() : nullptr;
    mHasSources = true;
}

//////////////////////////////////////////////////////////////////////////
// Stops capturing: hides the proxy and clears the state
void ASOLTargetZoomCapture::Release()
{
    if (mIsProxyShown)
    {
        DroppedTargetProxy->SetVisibility(false);
        mIsProxyShown = false;
    }
    const int64 captureCount = mState.CaptureCount;
    mState = FSOLZoomCaptureState();
    mState.CaptureCount = captureCount;
    mLastKey = FSOLZoomCaptureKey();
}

//////////////////////////////////////////////////////////////////////////
// Places the dropped-target proxy on the selected drop, exactly where the combat visuals put its instance
void ASOLTargetZoomCapture::UpdateProxy()
{
    const FSOLZoomTarget& target = mState.Target;
    const int32 slot = target.Object.Kind == ESOLObjectKind::DroppedTarget ? target.Object.Index : INDEX_NONE;
    const bool bShow = slot != INDEX_NONE && target.bHasVisual && Combat != nullptr
        && DroppedTargetProxy->GetInstanceCount() > 0 && Combat->GetTargetActive().IsValidIndex(slot)
        && Combat->GetTargetActive()[slot] && Combat->GetTargetPositionsM().IsValidIndex(slot);
    if (bShow != mIsProxyShown)
    {
        DroppedTargetProxy->SetVisibility(bShow);
        mIsProxyShown = bShow;
    }
    if (!bShow)
    {
        mProxySlot = INDEX_NONE;
        return;
    }

    // Same conversion and scale as ASOLCombatVisuals::UpdateTargets, in double through the component transform
    const FVector3d locationCm = Anchor->GetRenderOrigin().UniverseToRenderCm(Combat->GetTargetPositionsM()[slot]);
    DroppedTargetProxy->SetWorldTransform(FTransform(FQuat::Identity, locationCm,
        ASOLCombatVisuals::TargetInstanceScale(Combat->GetTargetRadiusM())));

    // Custom data only where it changed (or the slot changed)
    const float values[SOL::COMBAT_TARGET_CUSTOM_DATA_FLOATS] = { Combat->GetTargetShieldFractions()[slot],
        Combat->GetTargetHealthFractions()[slot], Combat->GetTargetHitFlash()[slot] };
    if (slot != mProxySlot || FMemory::Memcmp(values, mProxyCustomData, sizeof(values)) != 0)
    {
        FMemory::Memcpy(mProxyCustomData, values, sizeof(values));
        DroppedTargetProxy->SetCustomData(0, MakeArrayView(values), true);
        mProxySlot = slot;
    }
}

//////////////////////////////////////////////////////////////////////////
// Creates or resizes a capture render target (FP16 RGBA, linear)
UTextureRenderTarget2D* ASOLTargetZoomCapture::EnsureTarget(UTextureRenderTarget2D* target, const int32 sidePx)
{
    if (target == nullptr)
    {
        target = NewObject<UTextureRenderTarget2D>(this);
        target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA16f;
        target->ClearColor = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
        target->bAutoGenerateMips = false;
        target->InitAutoFormat(sidePx, sidePx);
        target->UpdateResourceImmediate(true);
    }
    else if (target->SizeX != sidePx || target->SizeY != sidePx)
    {
        target->ResizeTarget(sidePx, sidePx);
    }
    return target;
}

//////////////////////////////////////////////////////////////////////////
// Rebuilds the eye pass hidden lists and the near pass show-only list for this frame's plan (no allocation: the
// capacities were reserved in BeginPlay and the lists only shrink and refill)
void ASOLTargetZoomCapture::UpdateVisibilityLists(const bool bStarsShown)
{
    const FSOLZoomTarget& target = mState.Target;
    const bool bSplit = mState.Plan.bSplit;

    // Eye pass: the player's own ship (hull, thrusters, plume, dust: Q6), the overlay actors (Q7), the stars above
    // STAR_MAX_MAGNIFICATION, and while split the target and (on a drop) the drops' instanced mesh
    TArray<TObjectPtr<AActor>>& hiddenActors = EyeCapture->HiddenActors;
    hiddenActors.Reset();
    const APlayerController* controller = GetWorld()->GetFirstPlayerController();
    if (controller != nullptr && controller->GetPawn() != nullptr)
    {
        hiddenActors.Add(controller->GetPawn());
    }
    hiddenActors.Append(OverlayActors);
    if (!bStarsShown && StarField != nullptr)
    {
        hiddenActors.Add(StarField);
    }
    TArray<TWeakObjectPtr<UPrimitiveComponent>>& hidden = EyeCapture->HiddenComponents;
    hidden.Reset();
    hidden.Append(mEyeHiddenBase);
    if (bSplit)
    {
        for (int32 i = 0; i < target.NumPrimitives; ++i)
        {
            hidden.Add(target.Primitives[i]);
        }
        if (target.Object.Kind == ESOLObjectKind::DroppedTarget && CombatTargetMesh != nullptr)
        {
            hidden.Add(CombatTargetMesh);
        }
    }

    // Near pass: only the target's dedicated primitives
    TArray<TWeakObjectPtr<UPrimitiveComponent>>& showOnly = NearCapture->ShowOnlyComponents;
    showOnly.Reset();
    for (int32 i = 0; i < target.NumPrimitives; ++i)
    {
        showOnly.Add(target.Primitives[i]);
    }
}

//////////////////////////////////////////////////////////////////////////
// Pushes this capture's parameters to the panel material
void ASOLTargetZoomCapture::UpdatePanelMaterial()
{
    if (PanelMaterial == nullptr)
    {
        return;
    }
    using namespace SOL::TargetZoomPanelParams;
    PanelMaterial->SetTextureParameterValue(EYE_TEXTURE, EyeTarget);
    PanelMaterial->SetTextureParameterValue(NEAR_TEXTURE, NearTarget);
    PanelMaterial->SetScalarParameterValue(MAGNIFICATION, static_cast<float>(mState.Plan.Magnification));
    PanelMaterial->SetScalarParameterValue(NEAR_ENABLED, mState.bNearDrawn ? 1.0f : 0.0f);
    PanelMaterial->SetScalarParameterValue(NEAR_EXPOSURE_SCALE, ZOOM_NEAR_EXPOSURE_SCALE);
    PanelMaterial->SetScalarParameterValue(CAPTURE_SIDE_PX, static_cast<float>(mState.CaptureSidePx));
    PanelMaterial->SetScalarParameterValue(OCCLUDER_COUNT, static_cast<float>(mState.Occluders.Num));
    for (int32 i = 0; i < SOL::TargetZoom::MAX_OCCLUDERS; ++i)
    {
        const FSOLZoomOccluder& disc = mState.Occluders.Discs[i];
        const bool bSet = i < mState.Occluders.Num;
        PanelMaterial->SetVectorParameterValue(OCCLUDERS[i], bSet
            ? FLinearColor(static_cast<float>(disc.DirectionPx.X), static_cast<float>(disc.DirectionPx.Y),
                static_cast<float>(disc.EdgeDistancePx), static_cast<float>(disc.RadiusPx))
            : FLinearColor(1.0f, 0.0f, TNumericLimits<float>::Max(), 0.0f));
    }
}

//////////////////////////////////////////////////////////////////////////
// Resolves the target, plans the passes, places and captures them on capture frames
void ASOLTargetZoomCapture::Tick(const float deltaSeconds)
{
    Super::Tick(deltaSeconds);
    TRACE_CPUPROFILER_EVENT_SCOPE(ASOLTargetZoomCapture::Tick);
    using namespace SOLTargetZoom;

    // The rotations the last frame's deferred captures rendered with, against the requested ones (measured before
    // re-placing, so anything that re-derived the transform before the end-of-frame render would show here)
    mState.AppliedAngleRad = 0.0;
    if (mHasEyeRequest)
    {
        mState.AppliedAngleRad = SOLTargetZoomCapture::RotationAngleRad(EyeCapture->GetComponentQuat(),
            mEyeRequestedRotation);
    }
    if (mHasNearRequest)
    {
        mState.AppliedAngleRad = FMath::Max(mState.AppliedAngleRad,
            SOLTargetZoomCapture::RotationAngleRad(NearCapture->GetComponentQuat(), mNearRequestedRotation));
    }
    mHasEyeRequest = false;
    mHasNearRequest = false;

    // Shown while the HUD asked for the panel this frame or the last and the cvar is on (SDD 56 4.10)
    const bool bRequested = mRequestFrame != 0 && GFrameCounter - mRequestFrame <= 1;
    if (!bRequested || !IsEnabled() || mRequestedSidePx <= 0.0)
    {
        if (mState.bShown || mIsProxyShown)
        {
            Release();
        }
        return;
    }
    if (!mHasSources)
    {
        BuildSources();
    }
    mState.bShown = true;
    mState.bCapturedThisFrame = false;
    mState.bHasTarget = SOLTargetZoomTargets::ResolveSelected(*Targeting, *Registry, *Anchor, Sources, mState.Target);
    UpdateProxy();
    if (!mState.bHasTarget)
    {
        mState.View = FSOLZoomView();
        mState.Plan = FSOLZoomPassPlan();
        mState.bNearDrawn = false;
        mState.Occluders = FSOLZoomOccluderSet();
        mLastKey = FSOLZoomCaptureKey();
        mLastKey.bShown = true;
        return;
    }
    const FSOLZoomTarget& target = mState.Target;

    // Distance and zoom from universe doubles (true metres, Unreal-handed like the target's position)
    const FVector3d observerEclipticM = Anchor->GetObserverPositionM();
    const FVector3d eyeToTargetM = target.PositionM - SOLRender::EclipticToUnreal(observerEclipticM);
    mState.DistanceM = eyeToTargetM.Size();
    mState.View = ComputeZoomView(target.BoundingRadiusM, mState.DistanceM, SOL::TargetZoom::MIN_FOV_DEG);

    // The pass plan in render metres (the placement keeps angles, so the half field is the true one)
    const FVector3d eyeCm = FVector3d(Anchor->UniverseToRenderCm(observerEclipticM));
    const FVector3d lineOfSightCm = target.RenderCentreCm - eyeCm;
    const double renderDistanceM = lineOfSightCm.Size() / SOL::METERS_TO_CM;
    if (!(renderDistanceM > 0.0) || !FMath::IsFinite(renderDistanceM))
    {
        return;
    }
    mState.Plan = PlanZoomPasses(renderDistanceM, mState.View.HalfFovRad, target.RenderRadiusM,
        target.RenderDrawnExtentM, SOL::TargetZoom::NEAR_PASS_FOV_DEG, SOL::TargetZoom::NEAR_CLIP_RADII,
        SOL::TargetZoom::NEAR_CLIP_MIN_M);

    // Capture size and rate from the quality preset and the requested panel side
    const int32 preset = Settings != nullptr ? Settings->GetSavedValues().QualityPreset : 3;
    const int32 sidePx = CaptureSidePx(mRequestedSidePx, CaptureScale(preset));
    mState.CaptureSidePx = sidePx;
    mState.bNearDrawn = SOLTargetZoomCapture::IsNearPassDrawn(mState.Plan, mState.View, target.bHasVisual,
        mRequestedSidePx);

    // Orientation: forward along the line of sight, up the main camera's up made orthogonal (Q17)
    FVector3d viewUp = FVector3d::UpVector;
    FVector3d viewRight = FVector3d::RightVector;
    const APlayerController* controller = GetWorld()->GetFirstPlayerController();
    if (controller != nullptr && controller->PlayerCameraManager != nullptr)
    {
        const FQuat4d cameraQuat(controller->PlayerCameraManager->GetCameraRotation().Quaternion());
        viewUp = cameraQuat.GetAxisZ();
        viewRight = cameraQuat.GetAxisY();
    }
    const FQuat4d rotation = ZoomCameraRotation(lineOfSightCm, viewUp, viewRight);

    // Occluder discs (split only: the unsplit eye pass shows occlusion itself), picked by pixels then capped
    if (mState.bNearDrawn)
    {
        const int32 skipBody = target.Object.Kind == ESOLObjectKind::Body ? target.Object.Index : INDEX_NONE;
        SOLTargetZoomCapture::CollectOccluders(Registry->GetRegistry().GetPositionsM(), mBodyRadiiM,
            observerEclipticM, skipBody, mState.DistanceM, rotation, mState.View.HalfFovRad, sidePx,
            mState.Occluders);
    }
    else
    {
        mState.Occluders = FSOLZoomOccluderSet();
    }

    // Capture this frame? (rate buckets in real time, or forced)
    FSOLZoomCaptureKey key;
    key.bShown = true;
    key.Object = target.Object;
    key.CandidateIndex = target.CandidateIndex;
    key.bSplit = mState.Plan.bSplit;
    key.SidePx = sidePx;
    const bool bForce = SOLTargetZoomCapture::IsCaptureForced(mLastKey, key);
    mLastKey = key;
    const double nowS = GetWorld()->GetRealTimeSeconds();
    if (!ShouldCapture(nowS, mLastCaptureS, CaptureRateHz(preset), bForce))
    {
        return;
    }
    mLastCaptureS = nowS;

    // Render targets (created on the first capture, resized only when the side changes)
    EyeTarget = EnsureTarget(EyeTarget, sidePx);
    NearTarget = EnsureTarget(NearTarget, sidePx);
    EyeCapture->TextureTarget = EyeTarget;
    NearCapture->TextureTarget = NearTarget;
    UpdateVisibilityLists(EyePassShowsStars(mState.Plan.Magnification, SOL::TargetZoom::STAR_MAX_MAGNIFICATION));

    // Eye pass at the player ship, never narrower than the near field
    SOLTargetZoomCapture::PlaceExact(*EyeCapture, eyeCm, rotation);
    EyeCapture->FOVAngle = static_cast<float>(FMath::RadiansToDegrees(2.0 * mState.Plan.EyeHalfFovRad));
    EyeCapture->CaptureSceneDeferred();
    mEyeRequestedRotation = rotation;
    mHasEyeRequest = true;

    // Near pass on the line of sight at the stand-off, clipped in front of the drawn extent
    if (mState.bNearDrawn)
    {
        const FVector3d nearCm = target.RenderCentreCm
            - rotation.GetAxisX() * (mState.Plan.NearStandOffM * SOL::METERS_TO_CM);
        SOLTargetZoomCapture::PlaceExact(*NearCapture, nearCm, rotation);
        NearCapture->FOVAngle = static_cast<float>(FMath::RadiansToDegrees(2.0 * mState.Plan.NearHalfFovRad));
        NearCapture->CustomNearClippingPlane = static_cast<float>(mState.Plan.NearClipM * SOL::METERS_TO_CM);
        NearCapture->CaptureSceneDeferred();
        mNearRequestedRotation = rotation;
        mHasNearRequest = true;
    }
    mState.bCapturedThisFrame = true;
    ++mState.CaptureCount;
    UpdatePanelMaterial();
}
