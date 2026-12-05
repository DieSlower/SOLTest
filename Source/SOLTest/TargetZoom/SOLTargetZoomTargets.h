/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "Interaction/SOLActionTable.h"
#include "SOLConstants.h"
#include "TargetZoom/SOLTargetZoomMath.h"

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"

#include "SOLTargetZoomTargets.generated.h"

class ASOLBodyVisuals;
class ASOLCombatVisuals;
class ASOLGasGiantVisuals;
class ASOLRingVisuals;
class ISOLTargetable;
class UPrimitiveComponent;
class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLNpcSubsystem;
class USOLTargetingSubsystem;
class UWorld;
struct FSOLTargetInfo;

// The target zoom resolver (SDD 56 4.6): turns the selected targeting candidate into what the zoom panel frames and
// draws. The pure parts (object ref, type, bounds, drawn extent, primitive list) are testable without a world; the
// world part reads the registry, the anchor's render placement and the visuals actors through FSOLZoomVisualSources,
// built once, and allocates nothing per frame.

// The selected target as the zoom panel sees it (SDD 56 4.6); default = no target
struct FSOLZoomTarget
{
    bool bValid = false;
    int32 CandidateIndex = INDEX_NONE;              // Targeting candidate (a body index below the body count)
    FSOLObjectRef Object;                           // {Body, index}, a targetable's own ref, or None (no kind)
    ESOLObjectType Type = ESOLObjectType::Count;    // Count for a target without a kind
    FName Name;
    const TCHAR* TypeName = TEXT("");               // SOLActionTable::TypeName(Type), empty for Count
    FVector3d PositionM = FVector3d::ZeroVector;    // Bounds centre, Unreal-handed universe frame (FSOLTargetInfo's)
    FVector3d VelocityMps = FVector3d::ZeroVector;  // Unreal-handed universe frame
    double BoundingRadiusM = 0.0;                   // True framing radius (0: none, the zoom stays at 1)
    double DrawnExtentRadiusM = 0.0;                // True radius of what it draws (rings, shells), at least the above
    FVector3d RenderCentreCm = FVector3d::ZeroVector; // Render-space bounds centre (cm, Unreal axes)
    double RenderScale = 1.0;                       // Render length per true length at the target (1 within 1e6 km,
                                                    // under 1 where the placement compresses depth)
    double RenderRadiusM = 0.0;                     // BoundingRadiusM in render metres (render cm / 100)
    double RenderDrawnExtentM = 0.0;                // DrawnExtentRadiusM in render metres (the near clip's radius);
                                                    // PlanZoomPasses takes D and radii in metres, render or true
    TWeakObjectPtr<UPrimitiveComponent> Primitives[SOL::TargetZoom::MAX_TARGET_PRIMITIVES]; // Dedicated primitives
    int32 NumPrimitives = 0;                        // Primitives[0, NumPrimitives) are set
    bool bHasVisual = false;                        // At least one dedicated primitive (else the panel tags NO VISUAL)
};

// A static mesh's local bounds (m) and its instance transform part, for TargetBounds
struct FSOLZoomMeshBox
{
    bool bValid = false;
    FVector3d OriginLocalM = FVector3d::ZeroVector;
    FVector3d ExtentLocalM = FVector3d::ZeroVector;
    double SphereRadiusLocalM = 0.0;                // The bounds' sphere radius (a round mesh frames by it)
    FVector3d Scale = FVector3d::OneVector;
    FQuat4d Rotation = FQuat4d::Identity;
};

/** The visuals actors the resolver reads, built once (BuildVisualSources), held by the zoom's owner as a UPROPERTY. */
USTRUCT()
struct SOLTEST_API FSOLZoomVisualSources
{
    GENERATED_BODY()

    /** The body placeholder meshes (one per body). */
    UPROPERTY(Transient)
    TObjectPtr<ASOLBodyVisuals> BodyVisuals;

    /** The dropped targets' instanced mesh, whose static mesh bounds a dropped target. */
    UPROPERTY(Transient)
    TObjectPtr<ASOLCombatVisuals> CombatVisuals;

    /** Per body index: the giant's shells, null for every other body. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<ASOLGasGiantVisuals>> GiantByBody;

    /** Per body index: the planet's rings, null for every other body. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<ASOLRingVisuals>> RingByBody;

    /** The dropped target's capture-only proxy mesh (set by the capture actor, part 56e); null until then. */
    UPROPERTY(Transient)
    TObjectPtr<UPrimitiveComponent> DroppedTargetProxy;

    /** The NPC subsystem, whose reserved pool mesh draws an NPC ship target (part 56f); null without NPCs. */
    UPROPERTY(Transient)
    TObjectPtr<USOLNpcSubsystem> Npcs;
};

namespace SOLTargetZoomTargets
{
    // Returns a candidate's object: {Body, index} below the body count, else the targetable's own ref; none for a
    // negative index or a missing targetable
    SOLTEST_API FSOLObjectRef CandidateObjectRef(int32 candidateIndex, int32 bodyCount,
        const ISOLTargetable* targetable);

    // Returns the action-table type of an object (a body by its parent: Star, Planet, Moon, Dwarf); Count for none
    SOLTEST_API ESOLObjectType ObjectType(const FSOLObjectRef& object, int32 parentIndex);

    // Returns a mesh box in metres from a mesh's local bounds (cm, box and sphere) and the instance scale; invalid for
    // bad input
    SOLTEST_API FSOLZoomMeshBox MeshBoxFromBounds(const FBoxSphereBounds& localBoundsCm, const FVector3d& scale);

    // Returns a target's bounding sphere: a body by its registry radius; a dropped target by its mesh (centre from
    // HullBounds, radius the smaller of the box half diagonal and the bounds' sphere radius times the largest |scale|,
    // so a round target fills the panel), else the shared sphere at its hit radius (COMBAT_TARGET_RADIUS_M without
    // one); an NPC ship with a mesh box (its pool mesh) by HullBounds (box half diagonal times the scale, centred at
    // the bounds centre); anything else by its snapshot radius (0 when not positive)
    SOLTEST_API FSOLZoomBounds TargetBounds(ESOLObjectKind kind, const FVector3d& positionM, double infoRadiusM,
        const FSOLZoomMeshBox& meshBox);

    // Returns an NPC ship's framing from its pool mesh (SDD 56 4.6, user decision after the 56f review): the plain
    // hull's box half diagonal times the true scale (the component scale over the render scale of a pulled-in
    // placement), centred at its bounds centre, whatever mesh is drawn; outDrawnExtentM is the radius about that centre
    // that covers the drawn mesh's box (the plume meshes reach past the hull, so the near clip never cuts them). The
    // snapshot radius without a valid plain hull box
    SOLTEST_API FSOLZoomBounds NpcHullFraming(const FVector3d& positionM, const FQuat4d& rotation,
        const FVector3d& componentScale, double renderScale, const FBoxSphereBounds& plainHullCm,
        const FBoxSphereBounds& drawnMeshCm, double infoRadiusM, double& outDrawnExtentM);

    // Returns the outermost shell of a gas giant (the haze shell or the near cloud layer's top), 0 for a bad radius
    SOLTEST_API double GasGiantShellRadiusM(double registryRadiusM);

    // Returns the drawn-extent radius: the largest of the bounding, ring outer and shell radius (bad values count as 0)
    SOLTEST_API double DrawnExtentRadiusM(double boundingRadiusM, double ringOuterRadiusM, double shellRadiusM);

    // Appends a primitive to the target's list (null and duplicates skipped); false when the list is full
    SOLTEST_API bool AddPrimitive(FSOLZoomTarget& target, UPrimitiveComponent* primitive);

    // Finds the visuals actors once (after the game mode spawned them; allocates the per-body lookups)
    SOLTEST_API void BuildVisualSources(UWorld* world, int32 bodyCount, FSOLZoomVisualSources& outSources);

    // Resolves one candidate (its snapshot, and the targetable behind it or null for a body); false and a default
    // target for a negative index, a body index outside the body count or a non-finite position. No allocation
    SOLTEST_API bool ResolveCandidate(int32 candidateIndex, int32 bodyCount, const FSOLTargetInfo& info,
        const ISOLTargetable* targetable, const USOLBodyRegistrySubsystem& registrySubsystem,
        const USOLAnchorSubsystem& anchor, const FSOLZoomVisualSources& sources, FSOLZoomTarget& outTarget);

    // Resolves the selected candidate of the targeting subsystem; false and a default target without a selection
    SOLTEST_API bool ResolveSelected(const USOLTargetingSubsystem& targeting,
        const USOLBodyRegistrySubsystem& registrySubsystem, const USOLAnchorSubsystem& anchor,
        const FSOLZoomVisualSources& sources, FSOLZoomTarget& outTarget);
}
