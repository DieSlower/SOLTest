/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomTargets.h"

#include "Combat/SOLCombatVisuals.h"
#include "Flight/SOLTargeting.h"
#include "GasGiants/SOLGasGiantVisuals.h"
#include "Interaction/SOLDroppedTargetTargetable.h"
#include "MinorBodies/SOLPlanetRing.h"
#include "SOLConstants.h"
#include "Targeting/SOLTargetable.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"
#include "Visuals/SOLBodyVisuals.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Test-after (issue #56 part 56d, written after the code; the plan allows it for the resolver's pure parts): the target
// zoom resolver (SDD 56 4.6) - candidate object refs, types, bounds, drawn extent, the primitive list, and the world
// path on a bare game world with the universe and targeting subsystems. Ring actors are not spawned here (no test
// spawns ASOLRingVisuals); the ring table's extent is checked as data.
// Helpers here carry a ZoomTargets / ZOOM_TARGETS prefix so unity builds do not collide
namespace
{
    constexpr double ZOOM_TARGETS_TEST_REL = 1.0e-12;
    constexpr double ZOOM_TARGETS_TEST_NAN = std::numeric_limits<double>::quiet_NaN();
    constexpr double ZOOM_TARGETS_TEST_INF = std::numeric_limits<double>::infinity();

    // A targetable outside the UObject system with a fixed snapshot, object ref and liveness
    class FZoomTargetsFakeTargetable final : public ISOLTargetable
    {
    public:

        FSOLObjectRef Ref;
        bool bAlive = true;

        //////////////////////////////////////////////////////////////////////////
        // Returns a fixed snapshot named "Fake" with a 5 m radius
        virtual FSOLTargetInfo GetTargetInfo() const override
        {
            FSOLTargetInfo info;
            info.Name = FName(TEXT("Fake"));
            info.PositionM = FVector3d(1.0e6, 2.0e6, -3.0e5);
            info.RadiusM = 5.0;
            return info;
        }

        //////////////////////////////////////////////////////////////////////////
        // Returns the configured liveness
        virtual bool IsTargetAlive() const override { return bAlive; }

        //////////////////////////////////////////////////////////////////////////
        // Returns the configured object ref
        virtual FSOLObjectRef GetTargetObjectRef() const override { return Ref; }
    };

    //////////////////////////////////////////////////////////////////////////
    // Returns an object ref of a kind and index
    FSOLObjectRef ZoomTargetsRef(const ESOLObjectKind kind, const int32 index)
    {
        FSOLObjectRef object;
        object.Kind = kind;
        object.Index = index;
        return object;
    }

    //////////////////////////////////////////////////////////////////////////
    // Expects actual within a relative tolerance of expected
    void ZoomTargetsExpectRel(FAutomationTestBase& test, const FString& what, const double actual,
        const double expected, const double rel = ZOOM_TARGETS_TEST_REL)
    {
        const bool bOk = FMath::Abs(actual - expected) <= rel * FMath::Max(FMath::Abs(expected), 1.0e-300);
        test.TestTrue(FString::Printf(TEXT("%s: %.17g (expected %.17g)"), *what, actual, expected), bOk);
    }

    // A temporary game world with begun play (no game mode), destroyed at scope exit
    struct FZoomTargetsTestWorld
    {
        UWorld* World = nullptr;

        //////////////////////////////////////////////////////////////////////////
        // Creates the world and its context and marks play as begun so spawned actors run BeginPlay
        FZoomTargetsTestWorld()
        {
            World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SOLZoomTargetsTestWorld"));
            FWorldContext& context = GEngine->CreateNewWorldContext(EWorldType::Game);
            context.SetCurrentWorld(World);
            World->InitializeActorsForPlay(FURL());
            World->SetBegunPlay(true);
        }

        //////////////////////////////////////////////////////////////////////////
        // Ends play on every actor, then destroys the world and its context
        ~FZoomTargetsTestWorld()
        {
            for (TActorIterator<AActor> it(World); it; ++it)
            {
                it->RouteEndPlay(EEndPlayReason::Quit);
            }
            World->SetBegunPlay(false);
            GEngine->DestroyWorldContext(World);
            World->DestroyWorld(false);
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsObjectRefTest, "SOLTest.TargetZoomTargets.CandidateObjectRef",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A body candidate is {Body, index}; a targetable candidate is its own ref (none by default or without a targetable)
bool FSOLZoomTargetsObjectRefTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    FZoomTargetsFakeTargetable fake;
    TestTrue(TEXT("Body 0"), CandidateObjectRef(0, 30, nullptr) == ZoomTargetsRef(ESOLObjectKind::Body, 0));
    TestTrue(TEXT("Body 29"), CandidateObjectRef(29, 30, &fake) == ZoomTargetsRef(ESOLObjectKind::Body, 29));
    TestFalse(TEXT("Negative index: none"), CandidateObjectRef(-1, 30, &fake).IsValid());
    TestFalse(TEXT("Targetable slot without a targetable: none"), CandidateObjectRef(30, 30, nullptr).IsValid());
    TestFalse(TEXT("Targetable without a kind: none"), CandidateObjectRef(30, 30, &fake).IsValid());
    fake.Ref = ZoomTargetsRef(ESOLObjectKind::DroppedTarget, 7);
    TestTrue(TEXT("Dropped target ref"), CandidateObjectRef(31, 30, &fake) == fake.Ref);
    fake.Ref = ZoomTargetsRef(ESOLObjectKind::Ship, 1234);
    TestTrue(TEXT("Ship ref"), CandidateObjectRef(30, 30, &fake) == fake.Ref);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsTypeTest, "SOLTest.TargetZoomTargets.ObjectType",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Bodies are classified by their parent (Star, Planet, Dwarf, Moon); the other kinds map to their types; none is Count
bool FSOLZoomTargetsTypeTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    const int32 lastPlanet = SOL::Overlay::LAST_PLANET_INDEX;
    TestTrue(TEXT("Sun: Star"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, 0), INDEX_NONE) ==
        ESOLObjectType::Star);
    TestTrue(TEXT("Body 3 of the Sun: Planet"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, 3), 0) ==
        ESOLObjectType::Planet);
    TestTrue(TEXT("Last planet: Planet"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, lastPlanet), 0) ==
        ESOLObjectType::Planet);
    TestTrue(TEXT("After the last planet: Dwarf"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, lastPlanet + 1),
        0) == ESOLObjectType::Dwarf);
    TestTrue(TEXT("Child of a planet: Moon"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, lastPlanet + 2), 3) ==
        ESOLObjectType::Moon);
    TestTrue(TEXT("Dropped target"), ObjectType(ZoomTargetsRef(ESOLObjectKind::DroppedTarget, 0), INDEX_NONE) ==
        ESOLObjectType::DroppedTarget);
    TestTrue(TEXT("Ship"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Ship, 5), INDEX_NONE) == ESOLObjectType::Ship);
    TestTrue(TEXT("Asteroid"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Asteroid, 2), INDEX_NONE) ==
        ESOLObjectType::Asteroid);
    TestTrue(TEXT("None: Count"), ObjectType(FSOLObjectRef(), INDEX_NONE) == ESOLObjectType::Count);
    TestTrue(TEXT("Body -1: Count"), ObjectType(ZoomTargetsRef(ESOLObjectKind::Body, -1), 0) == ESOLObjectType::Count);
    TestEqual(TEXT("Count has an empty type name"), FString(SOLActionTable::TypeName(ESOLObjectType::Count)),
        FString());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsBoundsTest, "SOLTest.TargetZoomTargets.Bounds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Mesh boxes convert cm to m; a dropped target is framed by its mesh (the smaller of the box half diagonal and the
// bounds' sphere, so the 10 m round target frames 10 m) or, without one, by the shared sphere at its hit radius (the
// same size); bodies, ships and kindless targets by the snapshot radius; bad input gives radius 0
bool FSOLZoomTargetsBoundsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    const FVector3d position(1.0e8, -2.0e7, 3.0e6);

    // The shared body sphere (50 cm) at the 10 m hit radius: scale 20 (TargetInstanceScale), a 10 m cube whose half
    // diagonal is 10 sqrt(3), but the sphere radius (10 m) is smaller and frames it
    TestTrue(TEXT("TargetInstanceScale(10) = 20"),
        FVector3d(ASOLCombatVisuals::TargetInstanceScale(10.0)).Equals(FVector3d(20.0), 1.0e-12));
    const FBoxSphereBounds sphereCm(FVector::ZeroVector, FVector(50.0), 50.0);
    const FSOLZoomMeshBox box = MeshBoxFromBounds(sphereCm, FVector3d(20.0));
    TestTrue(TEXT("Sphere box valid"), box.bValid);
    ZoomTargetsExpectRel(*this, TEXT("Sphere box extent m"), box.ExtentLocalM.X, 0.5);
    ZoomTargetsExpectRel(*this, TEXT("Sphere box sphere radius m"), box.SphereRadiusLocalM, 0.5);
    const FSOLZoomBounds dropped = TargetBounds(ESOLObjectKind::DroppedTarget, position, 10.0, box);
    ZoomTargetsExpectRel(*this, TEXT("Dropped target radius: the sphere, 10 m"), dropped.RadiusM, 10.0);

    // A flat mesh (half extents 3 x 3 x 0 m) with a loose 5 m bounds sphere: the box half diagonal (sqrt 18) is
    // smaller and wins; a negative scale counts by its magnitude
    const FBoxSphereBounds longCm(FVector::ZeroVector, FVector(300.0, 300.0, 0.0), 500.0);
    ZoomTargetsExpectRel(*this, TEXT("Box tighter than the sphere"), TargetBounds(ESOLObjectKind::DroppedTarget,
        position, 10.0, MeshBoxFromBounds(longCm, FVector3d(1.0))).RadiusM, 4.242640687119285);
    ZoomTargetsExpectRel(*this, TEXT("Sphere at the largest |scale|"), TargetBounds(ESOLObjectKind::DroppedTarget,
        position, 10.0, MeshBoxFromBounds(sphereCm, FVector3d(-3.0, 2.0, 1.0))).RadiusM, 1.5);
    TestTrue(TEXT("Dropped target centre at its position"), dropped.CentreM.Equals(position, 1.0e-6));

    // An off-centre box moves the bounds centre by the scaled offset (identity rotation)
    const FBoxSphereBounds offsetCm(FVector(10.0, 0.0, 0.0), FVector(50.0), 50.0);
    const FSOLZoomBounds offset = TargetBounds(ESOLObjectKind::DroppedTarget, position, 10.0,
        MeshBoxFromBounds(offsetCm, FVector3d(20.0)));
    TestTrue(TEXT("Offset box centre"), offset.CentreM.Equals(position + FVector3d(2.0, 0.0, 0.0), 1.0e-6));

    // Fallbacks of a dropped target without a mesh box
    ZoomTargetsExpectRel(*this, TEXT("No box: hit radius"),
        TargetBounds(ESOLObjectKind::DroppedTarget, position, 12.5, FSOLZoomMeshBox()).RadiusM, 12.5);
    ZoomTargetsExpectRel(*this, TEXT("No box, no radius: combat default"),
        TargetBounds(ESOLObjectKind::DroppedTarget, position, 0.0, FSOLZoomMeshBox()).RadiusM,
        SOL::COMBAT_TARGET_RADIUS_M);
    ZoomTargetsExpectRel(*this, TEXT("No box, NaN radius: combat default"),
        TargetBounds(ESOLObjectKind::DroppedTarget, position, ZOOM_TARGETS_TEST_NAN, FSOLZoomMeshBox()).RadiusM,
        SOL::COMBAT_TARGET_RADIUS_M);

    // An NPC ship (56f, written before the code against SDD 56 4.6): its pool mesh's box half diagonal times the
    // scale (HullBounds, Z14), never the bounds' sphere, centred at the bounds centre; without a mesh box (no pool
    // mesh this frame) its snapshot radius
    const FBoxSphereBounds coneCm(FVector::ZeroVector, FVector(1500.0, 600.0, 600.0), 1500.0);
    ZoomTargetsExpectRel(*this, TEXT("Ship: cone hull half diagonal, not the smaller sphere"),
        TargetBounds(ESOLObjectKind::Ship, position, 17.2335, MeshBoxFromBounds(coneCm, FVector3d(1.0))).RadiusM,
        17.233687939614086);
    ZoomTargetsExpectRel(*this, TEXT("Ship: the sphere box at scale 20 frames its half diagonal"),
        TargetBounds(ESOLObjectKind::Ship, position, 17.2335, box).RadiusM, 10.0 * FMath::Sqrt(3.0));
    FSOLZoomMeshBox turned = MeshBoxFromBounds(FBoxSphereBounds(FVector(100.0, 0.0, 0.0), FVector(1500.0, 600.0,
        600.0), 1500.0), FVector3d(2.0, 1.0, 1.0));
    turned.Rotation = FQuat4d(FVector3d(0.0, 0.0, 1.0), UE_DOUBLE_PI / 2.0);
    const FSOLZoomBounds turnedShip = TargetBounds(ESOLObjectKind::Ship, FVector3d(100.0, 200.0, 300.0), 17.2335,
        turned);
    TestTrue(TEXT("Ship: offset and rotated centre (Z14)"),
        turnedShip.CentreM.Equals(FVector3d(100.0, 202.0, 300.0), 1.0e-9));
    TestNearlyEqual(TEXT("Ship: offset and rotated radius (Z14)"), turnedShip.RadiusM, 31.176914536239792, 1.0e-9);
    ZoomTargetsExpectRel(*this, TEXT("Ship without a mesh box: snapshot radius"),
        TargetBounds(ESOLObjectKind::Ship, position, 17.2335, FSOLZoomMeshBox()).RadiusM, 17.2335);

    // Other kinds use the snapshot radius, never the mesh box
    ZoomTargetsExpectRel(*this, TEXT("Body: snapshot radius"),
        TargetBounds(ESOLObjectKind::Body, position, 3389.5e3, box).RadiusM, 3389.5e3);
    TestEqual(TEXT("No kind, radius 0: none"), TargetBounds(ESOLObjectKind::None, position, 0.0, box).RadiusM, 0.0);
    TestEqual(TEXT("No kind, negative radius: none"),
        TargetBounds(ESOLObjectKind::None, position, -4.0, box).RadiusM, 0.0);

    // Bad input
    const FSOLZoomBounds badPosition = TargetBounds(ESOLObjectKind::DroppedTarget,
        FVector3d(ZOOM_TARGETS_TEST_NAN, 0.0, 0.0), 10.0, box);
    TestEqual(TEXT("NaN position: radius 0"), badPosition.RadiusM, 0.0);
    TestTrue(TEXT("NaN position: centre zero"), badPosition.CentreM.IsZero());
    TestFalse(TEXT("Zero extent box invalid"),
        MeshBoxFromBounds(FBoxSphereBounds(FVector::ZeroVector, FVector::ZeroVector, 0.0), FVector3d(1.0)).bValid);
    TestFalse(TEXT("NaN scale box invalid"),
        MeshBoxFromBounds(sphereCm, FVector3d(ZOOM_TARGETS_TEST_NAN, 1.0, 1.0)).bValid);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsExtentTest, "SOLTest.TargetZoomTargets.DrawnExtent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The drawn extent is the largest of the bounding, ring and shell radius; a giant's shell is its haze shell or the near
// cloud layer's top, whichever is higher
bool FSOLZoomTargetsExtentTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    const double saturnR = 58232.0e3;
    const double shell = GasGiantShellRadiusM(saturnR);
    ZoomTargetsExpectRel(*this, TEXT("Saturn shell: the haze"), shell, saturnR * SOL::GAS_GIANT_HAZE_RADIUS_SCALE);
    ZoomTargetsExpectRel(*this, TEXT("Saturn: the ring"), DrawnExtentRadiusM(saturnR, 2.35 * saturnR, shell),
        2.35 * saturnR);
    ZoomTargetsExpectRel(*this, TEXT("Jupiter without rings: the shell"),
        DrawnExtentRadiusM(71492.0e3, 0.0, GasGiantShellRadiusM(71492.0e3)), 71492.0e3 * 1.003);
    ZoomTargetsExpectRel(*this, TEXT("Mars: the registry radius"), DrawnExtentRadiusM(3389.5e3, 0.0, 0.0), 3389.5e3);

    // A small radius: the cloud top (bottom plus height above the deck) is higher than the haze
    const double cloudTop = 1.0e6 + (static_cast<double>(SOL::GAS_GIANT_CLOUD_LAYER_BOTTOM_KM) +
        static_cast<double>(SOL::GAS_GIANT_CLOUD_LAYER_HEIGHT_KM)) * 1000.0;
    ZoomTargetsExpectRel(*this, TEXT("1000 km giant: the cloud top"), GasGiantShellRadiusM(1.0e6), cloudTop);

    // Bad values count as 0
    TestEqual(TEXT("Shell of radius 0"), GasGiantShellRadiusM(0.0), 0.0);
    TestEqual(TEXT("Shell of a negative radius"), GasGiantShellRadiusM(-5.0), 0.0);
    TestEqual(TEXT("Shell of NaN"), GasGiantShellRadiusM(ZOOM_TARGETS_TEST_NAN), 0.0);
    ZoomTargetsExpectRel(*this, TEXT("NaN ring ignored"), DrawnExtentRadiusM(10.0, ZOOM_TARGETS_TEST_NAN, -3.0), 10.0);
    TestEqual(TEXT("All bad: 0"), DrawnExtentRadiusM(ZOOM_TARGETS_TEST_NAN, -1.0, ZOOM_TARGETS_TEST_INF),
        0.0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsPrimitivesTest, "SOLTest.TargetZoomTargets.PrimitiveList",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The primitive list skips null and duplicates, sets bHasVisual, and refuses past its hard capacity
bool FSOLZoomTargetsPrimitivesTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    TestEqual(TEXT("Capacity constant"), SOL::TargetZoom::MAX_TARGET_PRIMITIVES, 4);
    FSOLZoomTarget target;
    TestTrue(TEXT("Null is skipped"), AddPrimitive(target, nullptr));
    TestEqual(TEXT("Still empty"), target.NumPrimitives, 0);
    TestFalse(TEXT("No visual yet"), target.bHasVisual);

    UStaticMeshComponent* components[SOL::TargetZoom::MAX_TARGET_PRIMITIVES + 1];
    for (UStaticMeshComponent*& component : components)
    {
        component = NewObject<UStaticMeshComponent>(GetTransientPackage());
    }
    TestTrue(TEXT("First added"), AddPrimitive(target, components[0]));
    TestTrue(TEXT("Visual"), target.bHasVisual);
    TestTrue(TEXT("Duplicate skipped"), AddPrimitive(target, components[0]));
    TestEqual(TEXT("One primitive"), target.NumPrimitives, 1);
    for (int32 index = 1; index < SOL::TargetZoom::MAX_TARGET_PRIMITIVES; ++index)
    {
        TestTrue(FString::Printf(TEXT("Added %d"), index), AddPrimitive(target, components[index]));
    }
    TestEqual(TEXT("Full"), target.NumPrimitives, SOL::TargetZoom::MAX_TARGET_PRIMITIVES);
    TestFalse(TEXT("Past the capacity: refused"),
        AddPrimitive(target, components[SOL::TargetZoom::MAX_TARGET_PRIMITIVES]));
    TestEqual(TEXT("Still full"), target.NumPrimitives, SOL::TargetZoom::MAX_TARGET_PRIMITIVES);
    TestTrue(TEXT("Order kept"), target.Primitives[2].Get() == components[2]);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsResolveTest, "SOLTest.TargetZoomTargets.ResolveInWorld",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// On a game world: a planet resolves to its body mesh at its render placement, a giant to its deck and haze with the
// shell as the drawn extent, a kindless targetable to no visual at the point placement, a dropped target to the proxy
// only while it is alive; a negative index does not resolve
bool FSOLZoomTargetsResolveTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    FZoomTargetsTestWorld testWorld;
    const USOLBodyRegistrySubsystem* registrySubsystem = testWorld.World->GetSubsystem<USOLBodyRegistrySubsystem>();
    const USOLAnchorSubsystem* anchor = testWorld.World->GetSubsystem<USOLAnchorSubsystem>();
    if (!TestTrue(TEXT("Universe subsystems exist"), registrySubsystem != nullptr && anchor != nullptr))
    {
        return false;
    }
    const FSOLBodyRegistry& registry = registrySubsystem->GetRegistry();
    const int32 bodyCount = registry.Num();
    const int32 mars = registry.FindByName(FName(SOL::BodyNames::MARS));
    const int32 jupiter = registry.FindByName(FName(SOL::BodyNames::JUPITER));
    if (!TestTrue(TEXT("Mars and Jupiter exist"), mars != INDEX_NONE && jupiter != INDEX_NONE))
    {
        return false;
    }

    // Body visuals and Jupiter's shells, spawned as the game mode does
    ASOLBodyVisuals* bodyVisuals = testWorld.World->SpawnActor<ASOLBodyVisuals>();
    ASOLGasGiantVisuals* giant = testWorld.World->SpawnActorDeferred<ASOLGasGiantVisuals>(
        ASOLGasGiantVisuals::StaticClass(), FTransform::Identity);
    giant->PlanetName = FName(SOL::BodyNames::JUPITER);
    giant->BodyVisuals = bodyVisuals;
    giant->FinishSpawning(FTransform::Identity);
    TestEqual(TEXT("Giant knows its body"), giant->GetBodyIndex(), jupiter);
    TestTrue(TEXT("Body mesh accessor"), bodyVisuals->GetBodyMesh(mars) != nullptr);
    TestTrue(TEXT("Body mesh accessor: bad index"), bodyVisuals->GetBodyMesh(-1) == nullptr &&
        bodyVisuals->GetBodyMesh(bodyCount) == nullptr);

    FSOLZoomVisualSources sources;
    BuildVisualSources(testWorld.World, bodyCount, sources);
    TestTrue(TEXT("Sources: body visuals"), sources.BodyVisuals == bodyVisuals);
    TestTrue(TEXT("Sources: Jupiter's giant"), sources.GiantByBody.Num() == bodyCount &&
        sources.GiantByBody[jupiter] == giant && sources.GiantByBody[mars] == nullptr);

    // Builds a body candidate's snapshot from the registry (the targeting cache is the Unreal-handed registry)
    const auto bodyInfo = [&registry](const int32 body)
    {
        FSOLTargetInfo info;
        info.Name = registry.GetName(body);
        info.PositionM = SOLRender::EclipticToUnreal(registry.GetPositionM(body));
        info.RadiusM = registry.GetRadiusM(body);
        return info;
    };

    // Mars: its placeholder mesh, at its render placement, extent = radius
    FSOLZoomTarget target;
    TestTrue(TEXT("Mars resolves"), ResolveCandidate(mars, bodyCount, bodyInfo(mars), nullptr, *registrySubsystem,
        *anchor, sources, target));
    TestTrue(TEXT("Mars: planet"), target.Type == ESOLObjectType::Planet);
    TestEqual(TEXT("Mars: type name"), FString(target.TypeName),
        FString(SOLActionTable::TypeName(ESOLObjectType::Planet)));
    TestTrue(TEXT("Mars: object"), target.Object == ZoomTargetsRef(ESOLObjectKind::Body, mars));
    TestEqual(TEXT("Mars: name"), target.Name, registry.GetName(mars));
    TestEqual(TEXT("Mars: one primitive"), target.NumPrimitives, 1);
    TestTrue(TEXT("Mars: the body mesh"), target.Primitives[0].Get() == bodyVisuals->GetBodyMesh(mars));
    TestTrue(TEXT("Mars: visual"), target.bHasVisual);
    ZoomTargetsExpectRel(*this, TEXT("Mars: bounding radius"), target.BoundingRadiusM, registry.GetRadiusM(mars));
    ZoomTargetsExpectRel(*this, TEXT("Mars: drawn extent"), target.DrawnExtentRadiusM, registry.GetRadiusM(mars));
    const FSOLRenderPlacement marsPlacement = anchor->ComputeBodyRenderPlacement(mars);
    TestTrue(TEXT("Mars: render centre"), target.RenderCentreCm.Equals(marsPlacement.LocationCm, 0.0));
    const double marsRenderRadiusM = marsPlacement.RadiusCm * SOL::CM_TO_METERS;
    ZoomTargetsExpectRel(*this, TEXT("Mars: render radius m"), target.RenderRadiusM, marsRenderRadiusM, 1.0e-9);
    ZoomTargetsExpectRel(*this, TEXT("Mars: render drawn extent m"), target.RenderDrawnExtentM, marsRenderRadiusM,
        1.0e-9);

    // Jupiter: placeholder hidden, so the deck and haze; extent = the shell
    TestTrue(TEXT("Jupiter resolves"), ResolveCandidate(jupiter, bodyCount, bodyInfo(jupiter), nullptr,
        *registrySubsystem, *anchor, sources, target));
    TestEqual(TEXT("Jupiter: deck and haze"), target.NumPrimitives, 2);
    TestTrue(TEXT("Jupiter: deck first"), target.Primitives[0].Get() == giant->GetDeckMesh());
    TestTrue(TEXT("Jupiter: haze second"), target.Primitives[1].Get() == giant->GetHazeMesh());
    ZoomTargetsExpectRel(*this, TEXT("Jupiter: drawn extent = shell"), target.DrawnExtentRadiusM,
        GasGiantShellRadiusM(registry.GetRadiusM(jupiter)));
    ZoomTargetsExpectRel(*this, TEXT("Jupiter: render drawn extent scales with the placement"),
        target.RenderDrawnExtentM, target.RenderRadiusM * target.DrawnExtentRadiusM / target.BoundingRadiusM, 1.0e-9);

    // A kindless targetable: no visual, framed by its snapshot radius at the point placement
    FZoomTargetsFakeTargetable fake;
    const FSOLTargetInfo fakeInfo = fake.GetTargetInfo();
    TestTrue(TEXT("Kindless resolves"), ResolveCandidate(bodyCount, bodyCount, fakeInfo, &fake, *registrySubsystem,
        *anchor, sources, target));
    TestTrue(TEXT("Kindless: Count"), target.Type == ESOLObjectType::Count);
    TestEqual(TEXT("Kindless: empty type name"), FString(target.TypeName), FString());
    TestFalse(TEXT("Kindless: no visual"), target.bHasVisual);
    ZoomTargetsExpectRel(*this, TEXT("Kindless: radius"), target.BoundingRadiusM, 5.0);
    const FVector expectedCm = anchor->ComputePointRenderLocationCm(SOLRender::EclipticToUnreal(fakeInfo.PositionM));
    TestTrue(TEXT("Kindless: point placement"), target.RenderCentreCm.Equals(FVector3d(expectedCm), 1.0e-3));

    // Non-body render scale: 5 million km from the viewpoint the placement compresses depth (scale under 1, radius
    // scaled the same as the anchor's placement); 1 km from the viewpoint it is 1:1
    FSOLTargetInfo farInfo = fakeInfo;
    const FVector3d farEclipticM = anchor->GetViewpointM() + FVector3d(5.0e9, 0.0, 0.0);
    farInfo.PositionM = SOLRender::EclipticToUnreal(farEclipticM);
    TestTrue(TEXT("Far point resolves"), ResolveCandidate(bodyCount, bodyCount, farInfo, &fake, *registrySubsystem,
        *anchor, sources, target));
    const FSOLRenderPlacement farPlacement = anchor->ComputeRenderPlacement(farEclipticM, 5.0);
    ZoomTargetsExpectRel(*this, TEXT("Far point: render radius m"), target.RenderRadiusM,
        farPlacement.RadiusCm * SOL::CM_TO_METERS, 1.0e-9);
    ZoomTargetsExpectRel(*this, TEXT("Far point: render scale"), target.RenderScale,
        farPlacement.RadiusCm * SOL::CM_TO_METERS / 5.0, 1.0e-9);
    TestTrue(TEXT("Far point: scale under 1"), target.RenderScale < 1.0);
    FSOLTargetInfo nearInfo = fakeInfo;
    nearInfo.PositionM = SOLRender::EclipticToUnreal(anchor->GetViewpointM() + FVector3d(1000.0, 0.0, 0.0));
    TestTrue(TEXT("Near point resolves"), ResolveCandidate(bodyCount, bodyCount, nearInfo, &fake, *registrySubsystem,
        *anchor, sources, target));
    ZoomTargetsExpectRel(*this, TEXT("Near point: render scale 1"), target.RenderScale, 1.0, 1.0e-9);
    ZoomTargetsExpectRel(*this, TEXT("Near point: render radius 5 m"), target.RenderRadiusM, 5.0, 1.0e-9);

    // A dropped target: the proxy while alive, none when gone; framed by its hit radius without combat visuals
    fake.Ref = ZoomTargetsRef(ESOLObjectKind::DroppedTarget, 2);
    TestTrue(TEXT("Dropped resolves"), ResolveCandidate(bodyCount, bodyCount, fakeInfo, &fake, *registrySubsystem,
        *anchor, sources, target));
    TestTrue(TEXT("Dropped: type"), target.Type == ESOLObjectType::DroppedTarget);
    TestFalse(TEXT("Dropped without a proxy: no visual"), target.bHasVisual);
    ZoomTargetsExpectRel(*this, TEXT("Dropped: hit radius without a mesh"), target.BoundingRadiusM, 5.0);
    sources.DroppedTargetProxy = NewObject<UStaticMeshComponent>(GetTransientPackage());
    ResolveCandidate(bodyCount, bodyCount, fakeInfo, &fake, *registrySubsystem, *anchor, sources, target);
    TestTrue(TEXT("Dropped with a proxy: visual"), target.bHasVisual &&
        target.Primitives[0].Get() == sources.DroppedTargetProxy);
    fake.bAlive = false;
    ResolveCandidate(bodyCount, bodyCount, fakeInfo, &fake, *registrySubsystem, *anchor, sources, target);
    TestTrue(TEXT("Dropped and gone: valid"), target.bValid);
    TestFalse(TEXT("Dropped and gone: no visual"), target.bHasVisual);

    // No candidate: a negative index, a non-finite position, a body ref outside the body count
    TestFalse(TEXT("Negative index"), ResolveCandidate(-1, bodyCount, fakeInfo, &fake, *registrySubsystem, *anchor,
        sources, target));
    TestFalse(TEXT("Negative index: default target"), target.bValid);
    FSOLTargetInfo badInfo = bodyInfo(mars);
    badInfo.PositionM.Y = ZOOM_TARGETS_TEST_NAN;
    TestFalse(TEXT("NaN position"), ResolveCandidate(mars, bodyCount, badInfo, nullptr, *registrySubsystem, *anchor,
        sources, target));
    TestFalse(TEXT("NaN position: default target"), target.bValid);
    fake.Ref = ZoomTargetsRef(ESOLObjectKind::Body, bodyCount + 5);
    TestFalse(TEXT("Body ref past the body count"), ResolveCandidate(bodyCount, bodyCount, fakeInfo, &fake,
        *registrySubsystem, *anchor, sources, target));
    TestFalse(TEXT("Body ref past the body count: default target"), target.bValid);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsSubsystemTest, "SOLTest.TargetZoomTargets.ResolveSelected",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// On a SOL game world (the project's default game mode is ASOLGameMode): the targeting subsystem reports its body
// count, hands back the targetable behind a candidate (null for bodies and out of range), and ResolveSelected follows the
// selection (a body, a registered dropped-target proxy, nothing once cleared)
bool FSOLZoomTargetsSubsystemTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomTargets;
    FZoomTargetsTestWorld testWorld;
    USOLTargetingSubsystem* targeting = testWorld.World->GetSubsystem<USOLTargetingSubsystem>();
    const USOLBodyRegistrySubsystem* registrySubsystem = testWorld.World->GetSubsystem<USOLBodyRegistrySubsystem>();
    const USOLAnchorSubsystem* anchor = testWorld.World->GetSubsystem<USOLAnchorSubsystem>();
    if (!TestTrue(TEXT("Targeting and universe subsystems exist in the SOL game world"),
        targeting != nullptr && registrySubsystem != nullptr && anchor != nullptr))
    {
        return false;
    }
    const FSOLBodyRegistry& registry = registrySubsystem->GetRegistry();
    const int32 bodyCount = registry.Num();
    const int32 mars = registry.FindByName(FName(SOL::BodyNames::MARS));
    TestEqual(TEXT("Body count = registry count"), targeting->GetBodyCount(), bodyCount);

    // A registered dropped-target proxy (no combat subsystem: its snapshot is the bound name at the origin, not alive)
    USOLDroppedTargetTargetable* proxy = NewObject<USOLDroppedTargetTargetable>(GetTransientPackage());
    proxy->Bind(nullptr, 2, 1, FName(TEXT("Target 2")));
    targeting->RegisterTargetable(TScriptInterface<ISOLTargetable>(proxy));
    targeting->RefreshCandidates();
    TestTrue(TEXT("Candidate after the bodies: the proxy"),
        targeting->GetCandidateTargetable(bodyCount) == static_cast<const ISOLTargetable*>(proxy));
    TestNull(TEXT("A body has no targetable"), targeting->GetCandidateTargetable(mars));
    TestNull(TEXT("Past the end: none"), targeting->GetCandidateTargetable(bodyCount + 1));
    TestNull(TEXT("Negative: none"), targeting->GetCandidateTargetable(-1));

    FSOLZoomVisualSources sources;
    BuildVisualSources(testWorld.World, bodyCount, sources);
    FSOLZoomTarget target;
    TestTrue(TEXT("Select Mars"), targeting->SelectCandidate(mars));
    TestTrue(TEXT("Mars resolves"), ResolveSelected(*targeting, *registrySubsystem, *anchor, sources, target));
    TestTrue(TEXT("Mars: body ref"), target.Object == ZoomTargetsRef(ESOLObjectKind::Body, mars));
    TestTrue(TEXT("Select the proxy"), targeting->SelectCandidate(bodyCount));
    TestTrue(TEXT("Proxy resolves"), ResolveSelected(*targeting, *registrySubsystem, *anchor, sources, target));
    TestTrue(TEXT("Proxy: dropped target slot 2"), target.Object == ZoomTargetsRef(ESOLObjectKind::DroppedTarget, 2));
    TestEqual(TEXT("Proxy: name"), target.Name, FName(TEXT("Target 2")));
    ZoomTargetsExpectRel(*this, TEXT("Proxy: no radius, the combat default"), target.BoundingRadiusM,
        SOL::COMBAT_TARGET_RADIUS_M);
    TestFalse(TEXT("Proxy not alive: no visual"), target.bHasVisual);
    targeting->ClearTarget();
    TestFalse(TEXT("Cleared: nothing resolves"), ResolveSelected(*targeting, *registrySubsystem, *anchor, sources,
        target));
    TestFalse(TEXT("Cleared: default target"), target.bValid);
    targeting->UnregisterTargetable(TScriptInterface<ISOLTargetable>(proxy));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsRingTableTest, "SOLTest.TargetZoomTargets.SaturnRingExtent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The ring table's Saturn outer edge is about 2.35 Saturn radii (the drawn extent the near clip must keep, SDD 56 4.6)
bool FSOLZoomTargetsRingTableTest::RunTest(const FString& /*parameters*/)
{
    const double saturnRadiusM = 58232.0e3;    // Saturn's equatorial radius (reference value, test-local)
    bool bFound = false;
    for (const FSOLPlanetRingDef& ring : SOLPlanetRing::RealRings())
    {
        if (ring.PlanetName == FName(SOL::BodyNames::SATURN))
        {
            bFound = true;
            const double ratio = ring.OuterRadiusM / saturnRadiusM;
            TestTrue(FString::Printf(TEXT("Saturn outer edge %.4f radii, about 2.35"), ratio),
                FMath::Abs(ratio - 2.35) < 0.01);
            TestTrue(TEXT("Drawn extent picks the ring"), FMath::IsNearlyEqual(
                SOLTargetZoomTargets::DrawnExtentRadiusM(saturnRadiusM, ring.OuterRadiusM,
                SOLTargetZoomTargets::GasGiantShellRadiusM(saturnRadiusM)), ring.OuterRadiusM));
        }
    }
    TestTrue(TEXT("Saturn has a ring"), bFound);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLZoomTargetsNpcHullFramingTest, "SOLTest.TargetZoomTargets.NpcHullFraming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Issue #56 (part 56f review, user decision; written after the code): an NPC ship is framed by its plain hull, the
// placeholder hulls of SDD 56 4.6 (the 100 cm basic shapes scaled to a 12 x 12 x 30 m cone, half extents 6, 6, 15 m,
// and a 30 x 15 x 5.4 m box, half extents 15, 7.5, 2.7 m), at true scale whatever the render scale of a pulled-in
// placement; the drawn (plume) mesh only widens the drawn extent, measured from the framing centre
bool FSOLZoomTargetsNpcHullFramingTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoomTargets::NpcHullFraming;
    const FBoxSphereBounds basicShapeCm(FVector::ZeroVector, FVector(50.0), 50.0 * FMath::Sqrt(3.0));
    const FVector3d coneScale = FVector3d(0.4, 0.4, 1.0) * 30.0;
    const FVector3d boxScale = FVector3d(1.0, 0.5, 0.18) * 30.0;
    const FVector3d position(1.0e5, -2.0e5, 3.0e5);
    const FQuat4d rotation(FVector3d(0.0, 0.0, 1.0), 0.7);
    double drawnM = 0.0;

    // The plain hulls at render scale 1: 17.2337 m and 16.9865 m, centred on the ship point
    const FSOLZoomBounds cone = NpcHullFraming(position, rotation, coneScale, 1.0, basicShapeCm, basicShapeCm, 5.0,
        drawnM);
    TestNearlyEqual(TEXT("Cone hull: sqrt(6^2 + 6^2 + 15^2)"), cone.RadiusM, 17.233687939614086, 1.0e-9);
    TestTrue(TEXT("Cone hull: centred on the ship point"), cone.CentreM.Equals(position, 1.0e-9));
    TestNearlyEqual(TEXT("Plain mesh drawn: drawn extent = framing"), drawnM, cone.RadiusM, 1.0e-9);
    const FSOLZoomBounds box = NpcHullFraming(position, rotation, boxScale, 1.0, basicShapeCm, basicShapeCm, 5.0,
        drawnM);
    TestNearlyEqual(TEXT("Box hull: sqrt(15^2 + 7.5^2 + 2.7^2)"), box.RadiusM, 16.98646520027048, 1.0e-9);

    // Pulled in by 1e-3 (a target beyond 1,000,000 km): the component carries the render scale, the framing does not
    const FSOLZoomBounds far = NpcHullFraming(position, rotation, coneScale * 1.0e-3, 1.0e-3, basicShapeCm,
        basicShapeCm, 5.0, drawnM);
    TestNearlyEqual(TEXT("Pulled in: true radius kept"), far.RadiusM, 17.233687939614086, 1.0e-9);

    // A plume mesh reaching 25 cm (local) behind the hull: its box half diagonal plus its centre's offset
    const FBoxSphereBounds plumeCm(FVector(0.0, 0.0, -25.0), FVector(50.0, 50.0, 75.0), 100.0);
    const FSOLZoomBounds plumed = NpcHullFraming(position, FQuat4d::Identity, coneScale, 1.0, basicShapeCm, plumeCm,
        5.0, drawnM);
    TestNearlyEqual(TEXT("Plume drawn: framing still the plain hull"), plumed.RadiusM, 17.233687939614086, 1.0e-9);
    TestNearlyEqual(TEXT("Plume drawn: drawn extent = 7.5 m offset + |(6, 6, 22.5)|"), drawnM, 31.546829312822098,
        1.0e-9);

    // Without a plain hull box: the snapshot radius, for the drawn extent too
    const FSOLZoomBounds none = NpcHullFraming(position, rotation, coneScale, 1.0, FBoxSphereBounds(ForceInit),
        plumeCm, 5.0, drawnM);
    TestNearlyEqual(TEXT("No hull box: snapshot radius"), none.RadiusM, 5.0, 1.0e-12);
    TestNearlyEqual(TEXT("No hull box: drawn extent = snapshot radius"), drawnM, 5.0, 1.0e-12);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
