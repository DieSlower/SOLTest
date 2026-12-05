/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomTargets.h"

#include "Combat/SOLCombatVisuals.h"
#include "Flight/SOLTargeting.h"
#include "GasGiants/SOLGasGiantVisuals.h"
#include "MinorBodies/SOLRingVisuals.h"
#include "Npc/SOLNpcSubsystem.h"
#include "Targeting/SOLTargetable.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "UI/SOLOverlayIcons.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"
#include "Visuals/SOLBodyVisuals.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"

// Names here carry a ZOOM_TARGETS / ZoomTargets prefix so unity builds do not collide with other anonymous namespaces
namespace
{
    constexpr double ZOOM_TARGETS_KM_TO_M = 1000.0;

    //////////////////////////////////////////////////////////////////////////
    // Returns the value when it is finite and positive, else 0
    double ZoomTargetsPositiveOrZero(const double value)
    {
        return FMath::IsFinite(value) && value > 0.0 ? value : 0.0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether every component of a vector is finite
    bool ZoomTargetsIsFinite(const FVector3d& vector)
    {
        return FMath::IsFinite(vector.X) && FMath::IsFinite(vector.Y) && FMath::IsFinite(vector.Z);
    }

    //////////////////////////////////////////////////////////////////////////
    // Adds a primitive and flags (once) a full list. The worst case is 4, the capacity: a body whose placeholder mesh
    // is still visible (a giant before its BeginPlay hid it) plus the deck, the haze and the ring annulus; a hull or a
    // dropped target adds one
    void ZoomTargetsAddChecked(FSOLZoomTarget& target, UPrimitiveComponent* primitive)
    {
        const bool bAdded = SOLTargetZoomTargets::AddPrimitive(target, primitive);
        ensureMsgf(bAdded, TEXT("Target zoom: more than MAX_TARGET_PRIMITIVES (%d) primitives for one target"),
            SOL::TargetZoom::MAX_TARGET_PRIMITIVES);
    }

    //////////////////////////////////////////////////////////////////////////
    // Adds a body's dedicated primitives and returns its drawn extent: its visible placeholder mesh, the giant's deck
    // and haze shells, the ring's far-field annulus (the near cloud layer is a scene component, not a primitive)
    double ZoomTargetsAddBodyVisuals(const int32 bodyIndex, const double radiusM, const FSOLZoomVisualSources& sources,
        FSOLZoomTarget& target)
    {
        if (IsValid(sources.BodyVisuals))
        {
            UStaticMeshComponent* bodyMesh = sources.BodyVisuals->GetBodyMesh(bodyIndex);
            if (bodyMesh != nullptr && bodyMesh->IsVisible())
            {
                ZoomTargetsAddChecked(target, bodyMesh);
            }
        }

        double shellRadiusM = 0.0;
        const ASOLGasGiantVisuals* giant = sources.GiantByBody.IsValidIndex(bodyIndex)
            ? sources.GiantByBody[bodyIndex].Get() : nullptr;
        if (giant != nullptr)
        {
            ZoomTargetsAddChecked(target, giant->GetDeckMesh());
            ZoomTargetsAddChecked(target, giant->GetHazeMesh());
            shellRadiusM = SOLTargetZoomTargets::GasGiantShellRadiusM(radiusM);
        }

        double ringOuterRadiusM = 0.0;
        const ASOLRingVisuals* ring = sources.RingByBody.IsValidIndex(bodyIndex)
            ? sources.RingByBody[bodyIndex].Get() : nullptr;
        if (ring != nullptr)
        {
            ZoomTargetsAddChecked(target, ring->GetFarFieldComponent());
            ringOuterRadiusM = ring->GetOuterRadiusM();
        }
        return SOLTargetZoomTargets::DrawnExtentRadiusM(radiusM, ringOuterRadiusM, shellRadiusM);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a dropped target's mesh box from the combat visuals' mesh and the instance scale of its hit radius
    FSOLZoomMeshBox ZoomTargetsDroppedMeshBox(const FSOLZoomVisualSources& sources, const double hitRadiusM)
    {
        const UStaticMesh* mesh = IsValid(sources.CombatVisuals) ? sources.CombatVisuals->GetTargetStaticMesh()
            : nullptr;
        if (mesh == nullptr)
        {
            return FSOLZoomMeshBox();
        }
        const double radiusM = hitRadiusM > 0.0 && FMath::IsFinite(hitRadiusM) ? hitRadiusM
            : SOL::COMBAT_TARGET_RADIUS_M;
        return SOLTargetZoomTargets::MeshBoxFromBounds(mesh->GetBounds(),
            FVector3d(ASOLCombatVisuals::TargetInstanceScale(radiusM)));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the pool mesh that drew an NPC ship as the zoom target this frame and the ship as placed, else nullptr
    UStaticMeshComponent* ZoomTargetsNpcPool(const FSOLZoomVisualSources& sources, const int32 npcIndex,
        FVector3d& outPositionEclipticM)
    {
        const USOLNpcSubsystem* npcs = sources.Npcs.Get();
        if (npcs == nullptr || npcIndex < 0 || npcs->GetZoomTargetPlacedNpc() != npcIndex)
        {
            return nullptr;
        }
        UStaticMeshComponent* pool = npcs->GetZoomTargetPoolComponent();
        const FSOLNpcCpuShip* ship = npcs->GetZoomTargetShip();
        if (pool == nullptr || ship == nullptr || ship->NpcIndex != npcIndex || pool->GetStaticMesh() == nullptr
            || !pool->IsVisible())
        {
            return nullptr;
        }
        outPositionEclipticM = ship->PositionM;
        return pool;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns a candidate's object: {Body, index} below the body count, else the targetable's own ref, else none
FSOLObjectRef SOLTargetZoomTargets::CandidateObjectRef(const int32 candidateIndex, const int32 bodyCount,
    const ISOLTargetable* targetable)
{
    FSOLObjectRef object;
    if (candidateIndex < 0)
    {
        return object;
    }
    if (candidateIndex < bodyCount)
    {
        object.Kind = ESOLObjectKind::Body;
        object.Index = candidateIndex;
        return object;
    }
    return targetable != nullptr ? targetable->GetTargetObjectRef() : object;
}

//////////////////////////////////////////////////////////////////////////
// Returns the action-table type of an object (a body classified by its parent); Count for none or a bad index
ESOLObjectType SOLTargetZoomTargets::ObjectType(const FSOLObjectRef& object, const int32 parentIndex)
{
    if (!object.IsValid())
    {
        return ESOLObjectType::Count;
    }
    switch (object.Kind)
    {
    case ESOLObjectKind::Body:
        return SOLActionTable::TypeForCategory(SOLOverlayIcons::ClassifyBody(object.Index, parentIndex,
            SOL::Overlay::LAST_PLANET_INDEX));
    case ESOLObjectKind::Asteroid:
        return ESOLObjectType::Asteroid;
    case ESOLObjectKind::DroppedTarget:
        return ESOLObjectType::DroppedTarget;
    case ESOLObjectKind::Ship:
        return ESOLObjectType::Ship;
    default:
        return ESOLObjectType::Count;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns a mesh box in metres from a mesh's local bounds (cm) and the instance scale; invalid for bad input
FSOLZoomMeshBox SOLTargetZoomTargets::MeshBoxFromBounds(const FBoxSphereBounds& localBoundsCm, const FVector3d& scale)
{
    FSOLZoomMeshBox box;
    const FVector3d originM = FVector3d(localBoundsCm.Origin) * SOL::CM_TO_METERS;
    const FVector3d extentM = FVector3d(localBoundsCm.BoxExtent) * SOL::CM_TO_METERS;
    if (!ZoomTargetsIsFinite(originM) || !ZoomTargetsIsFinite(extentM) || !ZoomTargetsIsFinite(scale) ||
        !(extentM.GetMax() > 0.0))
    {
        return box;
    }
    box.bValid = true;
    box.OriginLocalM = originM;
    box.ExtentLocalM = extentM;
    const double sphereRadiusM = localBoundsCm.SphereRadius * SOL::CM_TO_METERS;
    box.SphereRadiusLocalM = FMath::IsFinite(sphereRadiusM) && sphereRadiusM > 0.0 ? sphereRadiusM : 0.0;
    box.Scale = scale;
    return box;
}

//////////////////////////////////////////////////////////////////////////
// Returns a target's bounding sphere by its kind (SDD 56 4.6)
FSOLZoomBounds SOLTargetZoomTargets::TargetBounds(const ESOLObjectKind kind, const FVector3d& positionM,
    const double infoRadiusM, const FSOLZoomMeshBox& meshBox)
{
    FSOLZoomBounds bounds;
    if (!ZoomTargetsIsFinite(positionM))
    {
        return bounds;
    }
    bounds.CentreM = positionM;
    const double snapshotRadiusM = ZoomTargetsPositiveOrZero(infoRadiusM);

    // A dropped target: its mesh (centre from HullBounds; radius the smaller of the box half diagonal and the bounds'
    // sphere at the largest |scale|, so the round target fills the panel), else the shared sphere at its hit radius
    if (kind == ESOLObjectKind::DroppedTarget)
    {
        if (meshBox.bValid)
        {
            FSOLZoomBounds hull = SOLTargetZoom::HullBounds(positionM, meshBox.Rotation, meshBox.Scale,
                meshBox.OriginLocalM, meshBox.ExtentLocalM);
            const double sphereRadiusM = meshBox.SphereRadiusLocalM * meshBox.Scale.GetAbsMax();
            if (sphereRadiusM > 0.0 && FMath::IsFinite(sphereRadiusM))
            {
                hull.RadiusM = FMath::Min(hull.RadiusM, sphereRadiusM);
            }
            if (hull.RadiusM > 0.0)
            {
                return hull;
            }
        }

        // The same size as the loaded mesh: the shared body sphere at the instance scale of the hit radius
        const double hitRadiusM = snapshotRadiusM > 0.0 ? snapshotRadiusM : SOL::COMBAT_TARGET_RADIUS_M;
        bounds.RadiusM = ASOLCombatVisuals::TargetInstanceScale(hitRadiusM).X * SOL::BODY_MESH_RADIUS_CM *
            SOL::CM_TO_METERS;
        return bounds;
    }

    // An NPC ship with its reserved pool mesh this frame (56f): the box half diagonal times the scale (HullBounds),
    // centred at the bounds centre
    if (kind == ESOLObjectKind::Ship && meshBox.bValid)
    {
        const FSOLZoomBounds hull = SOLTargetZoom::HullBounds(positionM, meshBox.Rotation, meshBox.Scale,
            meshBox.OriginLocalM, meshBox.ExtentLocalM);
        if (hull.RadiusM > 0.0)
        {
            return hull;
        }
    }

    // A body (its registry radius is the snapshot's), a ship without its pool mesh this frame, or no kind
    bounds.RadiusM = snapshotRadiusM;
    return bounds;
}

//////////////////////////////////////////////////////////////////////////
// Returns an NPC ship's framing by its plain hull at true scale, and the radius about it covering the drawn mesh
FSOLZoomBounds SOLTargetZoomTargets::NpcHullFraming(const FVector3d& positionM, const FQuat4d& rotation,
    const FVector3d& componentScale, const double renderScale, const FBoxSphereBounds& plainHullCm,
    const FBoxSphereBounds& drawnMeshCm, const double infoRadiusM, double& outDrawnExtentM)
{
    const double scale = renderScale > 0.0 && FMath::IsFinite(renderScale) ? renderScale : 1.0;
    const FVector3d trueScale = componentScale / scale;
    FSOLZoomMeshBox hull = MeshBoxFromBounds(plainHullCm, trueScale);
    hull.Rotation = rotation;
    const FSOLZoomBounds bounds = TargetBounds(ESOLObjectKind::Ship, positionM, infoRadiusM, hull);
    outDrawnExtentM = bounds.RadiusM;

    // The drawn mesh's box about the same ship point, measured from the framing centre (its centre may sit apart)
    const FSOLZoomMeshBox drawn = MeshBoxFromBounds(drawnMeshCm, trueScale);
    if (hull.bValid && drawn.bValid)
    {
        const FSOLZoomBounds drawnBounds = SOLTargetZoom::HullBounds(positionM, rotation, drawn.Scale,
            drawn.OriginLocalM, drawn.ExtentLocalM);
        outDrawnExtentM = FMath::Max(bounds.RadiusM, (drawnBounds.CentreM - bounds.CentreM).Size()
            + drawnBounds.RadiusM);
    }
    return bounds;
}

//////////////////////////////////////////////////////////////////////////
// Returns the outermost shell of a gas giant: the haze shell or the near cloud layer's top, whichever is higher
double SOLTargetZoomTargets::GasGiantShellRadiusM(const double registryRadiusM)
{
    const double radiusM = ZoomTargetsPositiveOrZero(registryRadiusM);
    if (radiusM <= 0.0)
    {
        return 0.0;
    }
    const double cloudTopM = radiusM + (static_cast<double>(SOL::GAS_GIANT_CLOUD_LAYER_BOTTOM_KM) +
        static_cast<double>(SOL::GAS_GIANT_CLOUD_LAYER_HEIGHT_KM)) * ZOOM_TARGETS_KM_TO_M;
    return FMath::Max(radiusM * SOL::GAS_GIANT_HAZE_RADIUS_SCALE, cloudTopM);
}

//////////////////////////////////////////////////////////////////////////
// Returns the largest of the bounding, ring outer and shell radius (bad values count as 0)
double SOLTargetZoomTargets::DrawnExtentRadiusM(const double boundingRadiusM, const double ringOuterRadiusM,
    const double shellRadiusM)
{
    return FMath::Max3(ZoomTargetsPositiveOrZero(boundingRadiusM), ZoomTargetsPositiveOrZero(ringOuterRadiusM),
        ZoomTargetsPositiveOrZero(shellRadiusM));
}

//////////////////////////////////////////////////////////////////////////
// Appends a primitive to the target's list (null and duplicates skipped); false when the list is full
bool SOLTargetZoomTargets::AddPrimitive(FSOLZoomTarget& target, UPrimitiveComponent* primitive)
{
    if (primitive == nullptr)
    {
        return true;
    }
    for (int32 index = 0; index < target.NumPrimitives; ++index)
    {
        if (target.Primitives[index].Get() == primitive)
        {
            return true;
        }
    }
    if (target.NumPrimitives >= SOL::TargetZoom::MAX_TARGET_PRIMITIVES)
    {
        return false;
    }
    target.Primitives[target.NumPrimitives++] = primitive;
    target.bHasVisual = true;
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Finds the visuals actors once and builds the per-body lookups of the giants and rings
void SOLTargetZoomTargets::BuildVisualSources(UWorld* world, const int32 bodyCount, FSOLZoomVisualSources& outSources)
{
    outSources = FSOLZoomVisualSources();
    const int32 count = FMath::Max(bodyCount, 0);
    outSources.GiantByBody.SetNum(count);
    outSources.RingByBody.SetNum(count);
    if (world == nullptr)
    {
        return;
    }
    outSources.Npcs = world->GetSubsystem<USOLNpcSubsystem>();
    for (TActorIterator<ASOLBodyVisuals> it(world); it && outSources.BodyVisuals == nullptr; ++it)
    {
        outSources.BodyVisuals = *it;
    }
    for (TActorIterator<ASOLCombatVisuals> it(world); it && outSources.CombatVisuals == nullptr; ++it)
    {
        outSources.CombatVisuals = *it;
    }
    for (TActorIterator<ASOLGasGiantVisuals> it(world); it; ++it)
    {
        const int32 body = it->GetBodyIndex();
        if (outSources.GiantByBody.IsValidIndex(body))
        {
            outSources.GiantByBody[body] = *it;
        }
    }
    for (TActorIterator<ASOLRingVisuals> it(world); it; ++it)
    {
        const int32 body = it->GetPlanetIndex();
        if (outSources.RingByBody.IsValidIndex(body))
        {
            outSources.RingByBody[body] = *it;
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Resolves one candidate into the zoom target: kind, type, bounds, render placement, drawn extent and primitives
bool SOLTargetZoomTargets::ResolveCandidate(const int32 candidateIndex, const int32 bodyCount,
    const FSOLTargetInfo& info, const ISOLTargetable* targetable, const USOLBodyRegistrySubsystem& registrySubsystem,
    const USOLAnchorSubsystem& anchor, const FSOLZoomVisualSources& sources, FSOLZoomTarget& outTarget)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(SOLTargetZoomTargets::ResolveCandidate);
    outTarget = FSOLZoomTarget();
    const FSOLBodyRegistry& registry = registrySubsystem.GetRegistry();
    const FSOLObjectRef object = CandidateObjectRef(candidateIndex, bodyCount, targetable);
    const bool bIsBody = object.Kind == ESOLObjectKind::Body && object.Index >= 0 && object.Index < bodyCount &&
        object.Index < registry.Num();
    if (candidateIndex < 0 || (object.Kind == ESOLObjectKind::Body && !bIsBody) || !ZoomTargetsIsFinite(info.PositionM))
    {
        return false;
    }

    // Identity: the candidate's name and the action table's type name
    outTarget.bValid = true;
    outTarget.CandidateIndex = candidateIndex;
    outTarget.Object = object;
    outTarget.Type = ObjectType(object, bIsBody ? registry.GetParent(object.Index) : INDEX_NONE);
    outTarget.TypeName = SOLActionTable::TypeName(outTarget.Type);
    outTarget.Name = info.Name;
    outTarget.VelocityMps = info.VelocityMps;

    // Bounds (true metres, Unreal-handed) and, for dropped targets, the mesh box of the instance; an NPC ship drawn on
    // its reserved pool mesh this frame is framed by that mesh, at the position the mesh was placed from (the
    // targeting snapshot is taken before the NPC update, a frame behind a fast ship)
    const bool bAlive = targetable == nullptr || targetable->IsTargetAlive();
    FVector3d shipEclipticM = FVector3d::ZeroVector;
    UStaticMeshComponent* npcPool = object.Kind == ESOLObjectKind::Ship && bAlive
        ? ZoomTargetsNpcPool(sources, object.Index, shipEclipticM) : nullptr;
    const USOLNpcSubsystem* npcs = sources.Npcs.Get();
    const double npcRenderScale = npcPool != nullptr ? npcs->GetZoomTargetRenderScale() : 1.0;
    double npcDrawnExtentM = 0.0;
    FSOLZoomBounds bounds;
    if (npcPool != nullptr)
    {
        // Framed by the plain hull at true scale; the drawn (plume) mesh only widens the near clip's drawn extent
        bounds = NpcHullFraming(SOLRender::EclipticToUnreal(shipEclipticM), FQuat4d(npcPool->GetComponentQuat()),
            FVector3d(npcPool->GetComponentScale()), npcRenderScale, npcs->GetZoomTargetPlainHullBoundsCm(),
            npcPool->GetStaticMesh()->GetBounds(), info.RadiusM, npcDrawnExtentM);
    }
    else
    {
        bounds = TargetBounds(object.Kind, info.PositionM, info.RadiusM, object.Kind == ESOLObjectKind::DroppedTarget
            ? ZoomTargetsDroppedMeshBox(sources, info.RadiusM) : FSOLZoomMeshBox());
    }
    outTarget.PositionM = bounds.CentreM;
    outTarget.BoundingRadiusM = bounds.RadiusM;
    outTarget.DrawnExtentRadiusM = npcPool != nullptr ? npcDrawnExtentM : bounds.RadiusM;

    // Render placement: bodies exactly as their meshes; an NPC ship's pool mesh where it was drawn (the plain hull's
    // bounds centre through the component transform, at the render scale it was placed with: 1 within 1,000,000 km,
    // pulled in like a body beyond); any other point through the same placement (the placement takes ecliptic metres,
    // the candidates are Unreal-handed, and the Y flip is its own inverse)
    FSOLRenderPlacement placement;
    double placedRadiusM = 0.0;
    if (bIsBody)
    {
        placement = anchor.ComputeBodyRenderPlacement(object.Index);
        placedRadiusM = registry.GetRadiusM(object.Index);
    }
    else
    {
        placedRadiusM = bounds.RadiusM > 0.0 ? bounds.RadiusM : 1.0;
        placement = anchor.ComputeRenderPlacement(SOLRender::EclipticToUnreal(bounds.CentreM), placedRadiusM);
    }
    outTarget.RenderCentreCm = placement.LocationCm;
    const double placedRadiusCm = placedRadiusM * SOL::METERS_TO_CM;
    outTarget.RenderScale = placedRadiusCm > 0.0 && FMath::IsFinite(placement.RadiusCm)
        ? placement.RadiusCm / placedRadiusCm : 1.0;
    if (npcPool != nullptr)
    {
        outTarget.RenderCentreCm = npcPool->GetComponentTransform().TransformPosition(
            npcs->GetZoomTargetPlainHullBoundsCm().Origin);
        outTarget.RenderScale = npcRenderScale;
    }

    // Dedicated primitives and the drawn extent; a targetable that is gone keeps its framing but shows no visual
    if (bIsBody)
    {
        outTarget.DrawnExtentRadiusM = ZoomTargetsAddBodyVisuals(object.Index, bounds.RadiusM, sources, outTarget);
    }
    else if (object.Kind == ESOLObjectKind::DroppedTarget && bAlive)
    {
        ZoomTargetsAddChecked(outTarget, sources.DroppedTargetProxy);
    }
    else if (npcPool != nullptr)
    {
        ZoomTargetsAddChecked(outTarget, npcPool);
    }
    outTarget.RenderRadiusM = outTarget.BoundingRadiusM * outTarget.RenderScale;
    outTarget.RenderDrawnExtentM = outTarget.DrawnExtentRadiusM * outTarget.RenderScale;
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Resolves the targeting subsystem's selected candidate; false and a default target without a selection
bool SOLTargetZoomTargets::ResolveSelected(const USOLTargetingSubsystem& targeting,
    const USOLBodyRegistrySubsystem& registrySubsystem, const USOLAnchorSubsystem& anchor,
    const FSOLZoomVisualSources& sources, FSOLZoomTarget& outTarget)
{
    const FSOLTargetInfo* info = targeting.GetSelectedTarget();
    if (info == nullptr)
    {
        outTarget = FSOLZoomTarget();
        return false;
    }
    const int32 candidateIndex = targeting.GetSelectedIndex();
    return ResolveCandidate(candidateIndex, targeting.GetBodyCount(), *info,
        targeting.GetCandidateTargetable(candidateIndex), registrySubsystem, anchor, sources, outTarget);
}
