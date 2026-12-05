/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "SOLConstants.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "TargetZoom/SOLTargetZoomTargets.h"

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "SOLTargetZoomCapture.generated.h"

class ASOLShipPawn;
class ASOLStarField;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class USceneComponent;
class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLCombatSubsystem;
class USOLSettingsSubsystem;
class USOLTargetingSubsystem;
class UTextureRenderTarget2D;

// The occluding body discs of one capture (SDD 56 4.5.4): only discs that reach the panel are counted, the nearest
// MAX_OCCLUDERS kept (the panel material's inputs, a hard limit reported when it binds, never the LOD rule)
struct FSOLZoomOccluderSet
{
    FSOLZoomOccluder Discs[SOL::TargetZoom::MAX_OCCLUDERS];
    double DistancesM[SOL::TargetZoom::MAX_OCCLUDERS] = {};   // Eye to body centre (true m), ascending
    int32 Bodies[SOL::TargetZoom::MAX_OCCLUDERS] = {};        // Body index per disc
    int32 Num = 0;                                          // Discs kept, nearest first
    int32 NumReaching = 0;                                  // Discs that reach the panel (Num + those over the cap)
};

// What forces a capture besides the refresh rate (SDD 56 4.9)
struct FSOLZoomCaptureKey
{
    bool bShown = false;
    FSOLObjectRef Object;
    int32 CandidateIndex = INDEX_NONE;
    bool bSplit = false;
    int32 SidePx = 0;
};

// The capture's per-frame state, read by the HUD panel (56g, 56h) and the smoke checks
struct FSOLZoomCaptureState
{
    bool bShown = false;                // The panel was requested this frame or the last, the cvar is on
    bool bHasTarget = false;            // The selected target resolved
    FSOLZoomTarget Target;
    FSOLZoomView View;                  // From the true radius and the true distance
    FSOLZoomPassPlan Plan;              // In render metres (the render placement keeps angles)
    double DistanceM = 0.0;             // True centre distance from the eye
    bool bNearDrawn = false;            // Split, the target has a visual and covers at least 1 panel px (Q10)
    int32 CaptureSidePx = 0;
    FSOLZoomOccluderSet Occluders;      // Split only
    bool bCapturedThisFrame = false;
    bool bCaptureCurrent = false;       // The render targets hold a capture of the current key (target, plan, size):
                                        // the HUD draws the picture only then (56g; a degenerate render distance
                                        // returns before capturing and must not leave the last picture shown)
    int64 CaptureCount = 0;             // Captures since BeginPlay
    FSOLZoomPanelTargetId Held;         // The target of the last capture, what the render targets hold (unset before
                                        // the first; kept by Release like CaptureCount: the HUD fades it out, D2)
    double AppliedAngleRad = 0.0;       // Largest angle between the rotation requested for last frame's captures and
                                        // the one they hold at the start of this tick, i.e. what the deferred render
                                        // used (0 up to double rounding: the placement bypasses the rotator check)
};

// One unbound post-process volume's exposure bias, for ManualExposureBias
struct FSOLZoomExposureLayer
{
    double Bias = 0.0;                  // AutoExposureBias (EV)
    double Weight = 1.0;                // BlendWeight
    bool bOverride = false;             // bOverride_AutoExposureBias
};

// The pilot G vision grade the panel applies to its composite (SDD 56 4.5.6): the pawn's G vision volume blended in
// by its weight, as the engine blends the main view's (overrides lerped from the neutral values)
struct FSOLZoomVisionGrade
{
    double Saturation = 1.0;            // ColorSaturation (AP1, before the film curve)
    FLinearColor Tint = FLinearColor::White;   // SceneColorTint (linear, before the film curve)
    double VignetteIntensity = 0.0;     // Cos^4 vignette intensity in panel space (0 = none)
};

// Which drops the eye pass hides while split on a dropped target (SDD 56 4.5.6; user decision 2026-12-03: never, until
// the sharp companions of issue #59): the drops' instanced mesh (every drop, the target's own instance included)
enum class ESOLZoomDropsRule : uint8
{
    HideWhileSplit,                     // Always while split
    HideAboveStarMagnification,         // Only while the magnification is over STAR_MAX_MAGNIFICATION
    NeverHide                           // Never (the default)
};

namespace SOLTargetZoomCapture
{
    // The world's manual exposure bias (EV): the engine's default bias (r.DefaultFeature.AutoExposure.Bias, the base
    // of every view's post-process settings) lerped through the unbound volumes in ascending priority by their blend
    // weights (FSceneView's post-process blend; the world's method is manual, no physical camera)
    SOLTEST_API double ManualExposureBias(double baseBias, TConstArrayView<FSOLZoomExposureLayer> layersAscendingPriority);

    // The world's manual exposure scale, 2^ManualExposureBias. The eye pass is given this bias in its own settings and
    // the near pass's scene colour arrives unexposed (SDD 56 4.5.6), so the panel multiplies the near layer by it
    SOLTEST_API double ManualExposureScale(double baseBias, TConstArrayView<FSOLZoomExposureLayer> layersAscendingPriority);

    // The G vision grade at a volume weight (0 = the identity, 1 = the full blackout look: SOL::G_VISION_*)
    SOLTEST_API FSOLZoomVisionGrade VisionGrade(double weight);

    // Whether the eye pass hides the drops' instanced mesh: only while split on a dropped target, then per the rule
    SOLTEST_API bool HidesDropsInEyePass(ESOLZoomDropsRule rule, bool bSplit, bool bTargetIsDrop, double magnification);

    // Places a scene component at an exact world location and rotation (absolute transforms, no attach offset): the
    // normal setter, then the component-to-world transform set directly, because USceneComponent keeps the old
    // rotation when a change is under 1e-4 degrees and round-trips it through a rotator (SDD 56 4.4)
    SOLTEST_API void PlaceExact(USceneComponent& component, const FVector3d& locationCm, const FQuat4d& rotation);

    // The angle between two rotations (rad), 2 atan2(|v|, |w|) of their difference: accurate down to double rounding
    // (FQuat::AngularDistance's acos has a floor of about 2e-8 rad)
    SOLTEST_API double RotationAngleRad(const FQuat4d& a, const FQuat4d& b);

    // Offers a disc: kept when it occludes and reaches the panel (its edge distance under the panel's half diagonal),
    // nearest first, at most MAX_OCCLUDERS; returns whether it reached the panel
    SOLTEST_API bool OfferOccluder(FSOLZoomOccluderSet& set, const FSOLZoomOccluder& disc, double distanceM,
        int32 bodyIndex, double panelSidePx);

    // Collects the discs of every body but skipBodyIndex in front of the target: positions ecliptic (universe m),
    // camera axes and target distance Unreal-handed and true; the set is reset first. No allocation
    SOLTEST_API void CollectOccluders(TConstArrayView<FVector3d> bodyPositionsEclipticM,
        TConstArrayView<double> bodyRadiiM, const FVector3d& observerEclipticM, int32 skipBodyIndex,
        double targetDistanceM, const FQuat4d& cameraRotation, double halfFovRad, double panelSidePx,
        FSOLZoomOccluderSet& outSet);

    // Whether the near pass is drawn: split, a visual, and the target at least 1 panel px across (Q10: else nothing)
    SOLTEST_API bool IsNearPassDrawn(const FSOLZoomPassPlan& plan, const FSOLZoomView& view, bool bHasVisual,
        double panelSidePx);

    // Whether a capture is forced: the panel appears, the target changes, the plan switches, the size changes
    SOLTEST_API bool IsCaptureForced(const FSOLZoomCaptureKey& previous, const FSOLZoomCaptureKey& current);

    // Whether a capture of the current key exists after this frame: a capture sets it, a frame of the same key without
    // a capture keeps it, a key change without a capture clears it (56g; release, no target and a degenerate render
    // distance clear it in the actor)
    SOLTEST_API bool NextCaptureCurrent(bool bWasCurrent, bool bKeyChanged, bool bCaptured);
}

/**
 * The target zoom's two-pass capture (SDD 56 4.5, part 56e). Two scene captures with absolute, exactly placed
 * transforms, never attached to the target: the eye pass at the player ship (final colour HDR: exposure and bloom, no
 * tone curve; the overlays and the player's own ship hidden, the star field hidden above STAR_MAX_MAGNIFICATION, the
 * target hidden while split, the drops per ESOLZoomDropsRule while split on a drop; the world's manual exposure in its
 * own settings, no G vision grade) and, above 114.59x, the near pass on the line of sight at the stand-off (scene
 * colour with its inverted alpha as coverage, unexposed: the panel scales it by the same exposure; only the target's
 * primitives). The panel material composites them (eye magnified, near over it by its transmittance, cut by the
 * occluder discs), applies the player's G vision grade and one display curve to the composite. Captures run only
 * while the panel is requested (RequestPanel, by the HUD each frame),
 * sol.TargetZoom is on and a target resolves, at the quality preset's size and rate. Ticks in TG_PostUpdateWork, after
 * the universe, NPC and camera updates. Also owns the dropped target's capture-only proxy (one instance at the
 * identity, double component transform, same mesh, material and custom data as the target's instance).
 */
UCLASS()
class SOLTEST_API ASOLTargetZoomCapture : public AActor
{
    GENERATED_BODY()

public:

    // Ticks in TG_PostUpdateWork; creates the root, the two captures and the dropped-target proxy
    ASOLTargetZoomCapture();

    // Asks for the panel this frame (the HUD, each frame it draws the panel; the smoke): captures run while asked
    // this frame or the last, so the panel stops on its own when the HUD stops drawing it
    void RequestPanel(double panelSidePx);

    // Returns this frame's state (after the tick)
    const FSOLZoomCaptureState& GetState() const { return mState; }

    // Returns the eye pass render target, null before the first capture
    UTextureRenderTarget2D* GetEyeTarget() const { return EyeTarget; }

    // Returns the near pass render target, null before the first capture
    UTextureRenderTarget2D* GetNearTarget() const { return NearTarget; }

    // Returns the panel composite material instance, null when the material asset is missing
    UMaterialInstanceDynamic* GetPanelMaterial() const { return PanelMaterial; }

    // Returns the eye capture (smoke checks)
    USceneCaptureComponent2D* GetEyeCapture() const { return EyeCapture; }

    // Returns the near capture (smoke checks)
    USceneCaptureComponent2D* GetNearCapture() const { return NearCapture; }

    // Returns whether the overlay is on (sol.TargetZoom)
    static bool IsEnabled();

    // Returns the manual exposure bias of the world's unbound post-process volumes (EV)
    double WorldExposureBias() const;

    // Returns the manual exposure scale of the world's unbound post-process volumes (the eye pass's exposure, the
    // near layer's multiplier)
    double WorldExposureScale() const { return FMath::Exp2(WorldExposureBias()); }

    // Writes this frame's exposure into the eye pass's own post-process settings (manual, the world's bias, no
    // physical camera; they blend after the world's volumes); every capture calls it, and so must a direct capture
    void ApplyPassExposure();

    // Returns how many primitives the eye pass always hides (the overlays found on the first capture; smoke checks)
    int32 GetEyeHiddenBaseCount() const { return mEyeHiddenBase.Num(); }

    // Returns the drops rule in force (the default unless a smoke override is set)
    ESOLZoomDropsRule GetDropsRule() const;

    // Returns the G vision grade last pushed to the panel material
    const FSOLZoomVisionGrade& GetVisionGrade() const { return mVisionGrade; }

#if !UE_BUILD_SHIPPING
    // Forces the quality preset of the capture size and rate (INDEX_NONE = the saved preset); smoke checks only
    void SetQualityPresetOverride(const int32 preset) { mPresetOverride = preset; }

    // Forces the drops rule (unset = the default); smoke checks and the comparison sheet only
    void SetDropsRuleOverride(const TOptional<ESOLZoomDropsRule> rule) { mDropsRuleOverride = rule; }
#endif

protected:

    // Caches the subsystems, configures the captures and the proxy, creates the panel material instance
    virtual void BeginPlay() override;

    // Releases the render targets and the cached references
    virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;

    // Resolves the target, plans the passes, places and captures them on capture frames
    virtual void Tick(float deltaSeconds) override;

private:

    // Finds the visuals actors, the hidden overlays and the body radii once (after every visuals actor began play)
    void BuildSources();

    // Stops capturing: hides the proxy and clears the state
    void Release();

    // Shows the dropped-target proxy while a live drop is selected (hidden for any other target); returns its slot
    int32 UpdateProxyVisibility();

    // Places the proxy on the selected drop and pushes its custom data where it changed (capture frames only)
    void PlaceProxy(int32 slot);

    // Creates or resizes a capture render target
    UTextureRenderTarget2D* EnsureTarget(UTextureRenderTarget2D* target, int32 sidePx);

    // Rebuilds the eye pass hidden lists and the near pass show-only list for this frame's plan
    void UpdateVisibilityLists(bool bStarsShown);

    // Pushes this capture's parameters to the panel material
    void UpdatePanelMaterial();

    // Pushes the player's G vision grade to the panel material where it changed (every shown frame)
    void UpdateVisionGrade();

    UPROPERTY(VisibleAnywhere, Category = "SOL|TargetZoom")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, Category = "SOL|TargetZoom")
    TObjectPtr<USceneCaptureComponent2D> EyeCapture;

    UPROPERTY(VisibleAnywhere, Category = "SOL|TargetZoom")
    TObjectPtr<USceneCaptureComponent2D> NearCapture;

    /** The dropped target's capture-only proxy (one instance at the identity), shown only while a drop is selected. */
    UPROPERTY(VisibleAnywhere, Category = "SOL|TargetZoom")
    TObjectPtr<UInstancedStaticMeshComponent> DroppedTargetProxy;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> EyeTarget;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> NearTarget;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> PanelMaterial;

    /** The visuals actors the resolver reads (built on the first capture). */
    UPROPERTY(Transient)
    FSOLZoomVisualSources Sources;

    /** Hidden from the eye pass while the magnification is over STAR_MAX_MAGNIFICATION. */
    UPROPERTY(Transient)
    TObjectPtr<ASOLStarField> StarField;

    /** World-space overlay actors no camera sees (orbit lines, map hologram; Q7), hidden from the eye pass. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<AActor>> OverlayActors;

    /** The dropped targets' instanced mesh, hidden from the split eye pass on a dropped target. */
    UPROPERTY(Transient)
    TObjectPtr<UPrimitiveComponent> CombatTargetMesh;

    UPROPERTY(Transient)
    TObjectPtr<USOLAnchorSubsystem> Anchor;

    UPROPERTY(Transient)
    TObjectPtr<USOLBodyRegistrySubsystem> Registry;

    UPROPERTY(Transient)
    TObjectPtr<USOLTargetingSubsystem> Targeting;

    UPROPERTY(Transient)
    TObjectPtr<USOLCombatSubsystem> Combat;

    UPROPERTY(Transient)
    TObjectPtr<USOLSettingsSubsystem> Settings;

    FSOLZoomCaptureState mState;
    FSOLZoomCaptureKey mLastKey;
    TArray<double> mBodyRadiiM;                         // Per body, filled once (the registry radii are constant)
    TArray<TWeakObjectPtr<UPrimitiveComponent>> mEyeHiddenBase;   // Overlays and the proxy, found once
    uint64 mRequestFrame = 0;                           // GFrameCounter of the last RequestPanel
    double mRequestedSidePx = 0.0;
    double mLastCaptureS = 0.0;
    FQuat4d mEyeRequestedRotation = FQuat4d::Identity;  // Last capture's requested rotations (AppliedAngleRad)
    FQuat4d mNearRequestedRotation = FQuat4d::Identity;
    bool mHasEyeRequest = false;
    bool mHasNearRequest = false;
    bool mHasSources = false;
    bool mIsProxyShown = false;
    bool mHasVisionGrade = false;                       // A grade was pushed to the panel material
    int32 mProxySlot = INDEX_NONE;
    int32 mPresetOverride = INDEX_NONE;                 // Smoke checks' quality preset (INDEX_NONE = the saved one)
    TOptional<ESOLZoomDropsRule> mDropsRuleOverride;    // Smoke checks' drops rule (unset = the default)
    float mProxyCustomData[SOL::COMBAT_TARGET_CUSTOM_DATA_FLOATS] = {};
    FSOLZoomVisionGrade mVisionGrade;                   // Last grade pushed to the panel material

    // The panel material's parameter names (SOL::TargetZoomPanelParams), built once
    FName mEyeTextureParam;
    FName mNearTextureParam;
    FName mMagnificationParam;
    FName mNearEnabledParam;
    FName mNearExposureParam;
    FName mCaptureSideParam;
    FName mOccluderCountParam;
    FName mOccluderParams[SOL::TargetZoom::MAX_OCCLUDERS];
    FName mVisionSaturationParam;
    FName mVisionTintParam;
    FName mVisionVignetteParam;
};
