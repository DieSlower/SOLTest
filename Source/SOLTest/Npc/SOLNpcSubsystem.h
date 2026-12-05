/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "Npc/SOLLaneNodeTable.h"
#include "Npc/SOLNpcBlockMoves.h"
#include "Npc/SOLNpcCombat.h"
#include "Npc/SOLNpcRail.h"
#include "Npc/SOLNpcScaleMath.h"
#include "Npc/SOLNpcTierProcessor.h"
#include "Traffic/SOLLaneNetworkSchedule.h"

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"
#include "MassArchetypeTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "SOLNpcSubsystem.generated.h"

class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLNpcFullAiProcessor;
class USOLNpcMidProcessor;
class USOLNpcStatsWidget;
class USOLShipSubsystem;
class USOLSimClockSubsystem;
class UStaticMeshComponent;
struct FMassCommandBuffer;
struct FMassEntityManager;
struct FSOLNpcStateFragment;

// Fired after the NPCs are updated for the frame (positions and tiers final)
DECLARE_MULTICAST_DELEGATE(FSOLOnNpcsUpdated);

// One lane slot's open window this frame (SDD 53 5.4, seconds since J2000) and its traffic active flag (Q22, P5): the
// inputs of the group texture's row 6 (SOLLaneNetwork::LaneWindowTexel, written by ASOLNpcVisuals at its GPU epoch)
struct FSOLNpcLaneSlotWindow
{
    double OpenStartS = 0.0;
    double CloseS = 0.0;
    bool bHasWindow = false;
    bool bActive = false;
    bool bOpenNow = false;      // Open at this frame's sim time (LaneOpenAt): the tunnel open fade's target (Q9, 53d)
};

// Per-frame NPC statistics (the 10b measurements; the 10e overlay later)
struct FSOLNpcStats
{
    int32 Total = 0;
    int32 Full = 0;
    int32 Mid = 0;
    int32 Far = 0;
    int32 Mesh = 0;                     // Mesh render tier CPU ships, a CPU-tier zoom target included (forced to Mesh);
                                        // a Far zoom target, placed from its rail, is not counted (SDD 56 4.7)
    int32 Instanced = 0;
    int32 Point = 0;                    // CPU-fed points (Mid or Full beyond the instanced radius)
    int32 Candidates = 0;               // Ships evaluated this frame
    int32 CandidateGroups = 0;
    int32 TierChanges = 0;
    double EvaluateMs = 0.0;
    double BudgetMs = 0.0;
    double SelectMs = 0.0;              // Select pass plus the command flush
    double MidMs = 0.0;
    double FullAiMs = 0.0;              // Full AI gather, combat step and scatter
    double CollectMs = 0.0;
    double TotalMs = 0.0;               // Whole NPC update on the game thread
    double FullRadiusM = 0.0;           // Budgeted radii this frame
    double MidRadiusM = 0.0;
    double MeshRadiusM = 0.0;           // Derived from the pixel thresholds (SDD 54 4.5), then budgeted
    double InstancedRadiusM = 0.0;
    bool bMeshBudgetBound = false;      // The fixed mesh pool shrank the mesh radius this frame (a reported limit)
    bool bInstancedBudgetBound = false; // The fixed hull pool shrank the hull radius this frame
    bool bZoomSlotReserved = false;     // A zoom target reserves its slot this frame (held, alive and in space): it
                                        // owns one mesh pool slot, the others' mesh budget
                                        // is one less (a reported limit, SDD 56 4.7)
    FSOLNpcCombatStats Combat;          // Full AI and NPC combat (Part 10d)
};

/**
 * Owns the NPC ship population (SDD 11, Part 10b): spawns it in batches from SOLNpcScale::MakeSpawn (one const shared
 * group fragment per lane, cluster or battle, so chunks are grouped by group), keeps the per-population rail array the
 * GPU far layer uploads once, and runs the tier and Mid processors explicitly every frame on the anchor subsystem's
 * OnUniverseUpdated (after the bodies, ship and render origin are final), then broadcasts OnNpcsUpdated for the
 * visuals. The population is (re)spawned lazily once the player ship exists, from -SOLNpcCount=<n>, the
 * sol.Npc.Count console command or the stress ramp (-SOLNpcRamp, sol.Npc.Ramp).
 */
UCLASS()
class SOLTEST_API USOLNpcSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:

    // Declares its dependencies, prepares the processors, reads the command line and hooks the universe update
    virtual void Initialize(FSubsystemCollectionBase& collection) override;

    // Destroys the NPC entities while the entity manager is still alive
    virtual void PreDeinitialize() override;

    // Unhooks from the universe update and releases the Mass objects
    virtual void Deinitialize() override;

    // Creates the subsystem only in game and PIE worlds that run ASOLGameMode
    virtual bool ShouldCreateSubsystem(UObject* outer) const override;

    // Requests a population size; it is (re)spawned at the next update once the player ship exists
    void RequestNpcCount(int32 count);

    // Starts the stress ramp up to maxCount (SDD 11 section 3.8); bQuitWhenDone quits the game after the last stage
    void StartRamp(int32 maxCount, bool bQuitWhenDone);

    // Stops the ramp (if any) and despawns every NPC
    void Stop();

    // Turns the player ship to face a battle centre (verification screenshots; sol.Npc.FaceBattle)
    void FaceBattle(int32 battleIndex);

    // Sets the battle ship count and respawns the population (sol.Npc.BattleShips, -SOLNpcBattleShips=)
    void SetBattleShipCount(int32 count);

    // Starts a demo with these options (the Demo page's Start / Apply, Part 10e): sets the options and the combat
    // model, shows or hides the stats overlay per the options, then respawns options.NpcCount ships at the next update
    // (once the player ship exists), or runs the stress ramp up to that count when bRamp
    void StartDemo(const SOLNpcScale::FDemoOptions& options, int32 combatModel, bool bRamp);

    // Sets one demo option (sanitized as on the Demo page) and respawns a live population (sol.Npc.Option)
    void SetOptionValue(SOLNpcScale::EDemoOption option, double value);

    // Returns the NPC combat model in use (the Demo page's, or sol.Npc.CombatModel once the console changes it)
    int32 GetCombatModel() const { return mCombatModel; }

    // Shows or hides the stats overlay (sol.Npc.Stats, Ctrl+F2)
    void SetStatsVisible(bool bVisible);

    // Returns whether the stats overlay is on
    bool IsStatsVisible() const { return mIsStatsVisible; }

    // Returns the overlay widget, or nullptr before it was first shown (verification)
    USOLNpcStatsWidget* GetStatsWidget() const { return StatsWidget; }

    // Returns the ramp state, its stage counts and the last finished stage's result
    const SOLNpcScale::FRampState& GetRampState() const { return mRamp; }
    TConstArrayView<int32> GetRampStages() const { return mRampStages; }
    const FString& GetLastRampResult() const { return mLastRampResult; }

    // Returns the NPC count currently requested (0 when stopped)
    int32 GetRequestedCount() const { return mRequestedCount; }

    // Returns the plume gate: live ships nearer than this, however drawn, get their flame data in the Collect pass (SDD
    // 51 section 4.2, R4; SDD 54 4.7: SOLThruster::NpcThrustGateM of the view, the ribbon reach included while ribbons
    // are on; public for the traffic smoke's V2 setup)
    double ViewPlumeGateM() const;

    // Returns the Full AI and NPC combat state (bolts and events relative to GetCombatFrameBodyM)
    const FSOLNpcCombat& GetCombat() const { return mCombat; }

    // Returns this frame's position of the NPC combat frame body (the battles' body), universe metres
    const FVector3d& GetCombatFrameBodyM() const { return mCombatFrameBodyM; }

    // Returns the current options
    const SOLNpcScale::FDemoOptions& GetOptions() const { return mOptions; }

    // Returns the rails of the current population (index = NPC index), and a revision bumped by every respawn
    TConstArrayView<FSOLNpcRail> GetRails() const { return mRails; }
    uint32 GetPopulationRevision() const { return mPopulationRevision; }

    // Returns the group table and this frame's rail frame (group points in universe metres)
    const FSOLNpcGroupTable& GetGroups() const { return mGroups; }
    const FSOLNpcRailFrame& GetRailFrame() const { return mRailFrame; }

    // Returns this frame's Mid radius margin per group (a lane's hand-over margin, SDD 50 section 4.6; 0 otherwise)
    TConstArrayView<double> GetGroupMidMarginsM() const { return mGroupMidMarginM; }

    // Returns this frame's CPU-simulated (Mid and Full) ships, for the renderer
    TConstArrayView<FSOLNpcCpuShip> GetCpuShips() const { return mCpuShips; }

    // Returns whether the thruster gas bursts are on (sol.ThrusterBursts, game thread only; SDD 55 4.10)
    static bool AreThrusterBurstsEnabled();

    // The last Collect pass's gas-burst inputs (SDD 55 4.4), for the thruster smoke's rotation checks
    struct FBurstFrame
    {
        uint32 CollectCount = 0;            // Collect passes run so far (a frame without an NPC update adds none)
        double RealDeltaS = 0.0;            // The smoothers' step
        bool bThrusterBursts = true;        // sol.ThrusterBursts as Collect read it
        bool bReseedRotation = false;       // A time jump: every burst smoother (translation and rotation) re-seeded
        double BurstGateM = 0.0;            // The burst gate Collect used (SOLThruster::NpcBurstGateM of the view)
        FVector3d ViewpointM = FVector3d::ZeroVector;   // The viewpoint Collect measured it from
    };

    // Returns the last Collect pass's gas-burst inputs
    const FBurstFrame& GetBurstFrame() const { return mBurstFrame; }

    // Returns this frame's lane slot windows and active flags, per slot (empty without a lane network)
    TConstArrayView<FSOLNpcLaneSlotWindow> GetLaneSlotWindows() const { return mLaneSlotWindows; }

    // Sets the group columns whose tunnel open fade is above 0 (1 = still visible; SDD 53 4.5, contract: a slot whose
    // tunnel is fading is held): a closed network column keeps its slot and its end points until its 3 s fade is over.
    // ASOLNpcVisuals writes it after each tunnel update; a column that stops fading re-checks the pending releases
    void SetTunnelFadingColumns(TConstArrayView<uint8> fadingColumns);

    // Block moves (SDD 53 4.5, 53c2b). A revision bumped by every per-step move, with that move's lane-local ship
    // ranges (the partial rail upload); a revision bumped by a time jump's full re-share (one full rail upload); the
    // NPC index of the first lane ship (lane ships follow the battle ships); the lane ships per lane column
    uint32 GetBlockMoveRevision() const { return mBlockMoveRevision; }
    TConstArrayView<FSOLShipRange> GetBlockMoveRanges() const { return mBlockMoveRanges; }
    uint32 GetRailRevision() const { return mRailRevision; }
    int32 GetLaneShipFirstIndex() const { return mLaneSpawn.Counts.Battle; }
    TConstArrayView<int32> GetColumnLaneShips() const { return mColumnLaneShips; }

    // Returns the sim time (seconds since J2000) of the population's rail epoch
    double GetEpochSecondsSinceJ2000() const { return mEpochSecondsSinceJ2000; }

    // Target zoom (SDD 56 4.7, part 56f). Sets the NPC the zoom panel frames (INDEX_NONE or an index outside the
    // population clears it); from the next update, while it is alive and in space, it is drawn as a mesh in its
    // faction's first pool slot whatever its size and tier, its distance kept out of the budget distances, and the
    // others' mesh budget is one less
    // (SOLNpcScale::ZoomMeshBudget). A Far target stays Far: it is placed from its rail in double (the step 0 choice)
    void SetZoomTargetNpc(int32 npcIndex);

    // Returns the NPC index the zoom panel asked for (INDEX_NONE: none)
    int32 GetZoomTargetNpc() const { return mZoomTargetNpc; }

    // Returns the zoom target as this frame's update placed it (its CPU ship, or for a Far one the ship built from its
    // rail), or nullptr: none held, or it reserved no slot this frame (dead, docked or parked)
    const FSOLNpcCpuShip* GetZoomTargetShip() const;

    // Returns the zoom target's index in GetCpuShips this frame (INDEX_NONE: none, or a Far one placed from its rail)
    int32 GetZoomTargetCpuIndex() const { return mZoomCpuIndex; }

    // Records how ASOLNpcVisuals drew the zoom target this frame (nullptr and INDEX_NONE: not drawn): its pool
    // component, the plain hull's local bounds (the framing box: user decision after the 56f review, whatever
    // sol.NpcPlumes draws) and the render scale of its placement (1 within 1,000,000 km, below 1 when pulled in)
    void SetZoomTargetPlacement(UStaticMeshComponent* component, int32 npcIndex,
        const FBoxSphereBounds& plainHullBoundsCm, double renderScale);

    // Returns the pool component that drew the zoom target this frame (the reserved slot), valid for
    // GetZoomTargetPlacedNpc only; nullptr when none was drawn
    UStaticMeshComponent* GetZoomTargetPoolComponent() const { return ZoomPoolComponent.Get(); }

    // Returns the NPC index GetZoomTargetPoolComponent drew this frame (INDEX_NONE: none)
    int32 GetZoomTargetPlacedNpc() const { return mZoomPlacedNpc; }

    // Returns the plain hull's local bounds (cm) the zoom target is framed by, valid with GetZoomTargetPoolComponent
    const FBoxSphereBounds& GetZoomTargetPlainHullBoundsCm() const { return mZoomPlainHullBoundsCm; }

    // Returns the render scale the zoom target's pool mesh was placed with (1 within 1,000,000 km of the viewpoint)
    double GetZoomTargetRenderScale() const { return mZoomRenderScale; }

    // Writes a ship's universe position (ecliptic metres): a CPU ship's simulated one, a Far ship's rail point (also a
    // docked lane ship's, which is hidden); false for an index outside the population, a ship not yet created or a
    // parked lane ship
    bool GetShipPositionM(int32 npcIndex, FVector3d& outPositionM) const;

    // Returns this frame's statistics
    const FSOLNpcStats& GetStats() const { return mStats; }

    // Fired after every NPC update
    FSOLOnNpcsUpdated& OnNpcsUpdated() { return mOnNpcsUpdated; }

protected:

    // Limits the subsystem to game and PIE worlds so editor and automation worlds are unaffected
    virtual bool DoesSupportWorldType(const EWorldType::Type worldType) const override;

private:

    // Destroys every NPC entity and clears the population
    void Despawn();

    // Spawns a population of count ships around the current viewpoint
    void Spawn(int32 count);

    // Creates the next slice of a pending spawn's entities (at most NPC_SPAWN_ENTITIES_PER_FRAME per call)
    void ContinueSpawn();

    // On a population's first spawn, puts the player ship at rest relative to the battles' body, so the battles formed
    // around it stay around it (an explicit exception to SDD 18 decision 1; skipped while the autopilot flies)
    // (since SDD 18 an assisted ship only brakes at 1.5 G, so it would otherwise keep its spawn orbit and leave them)
    void MatchShipToBattleBody();

    // Returns the angle one screen pixel spans, from the player camera (the Mid-to-Far snap gate)
    double ViewPixelAngleRad() const;

    // Writes the player camera's horizontal FOV (degrees) and the viewport size (px), with reference fallbacks
    void ViewCamera(double& outFovDeg, FVector2D& outViewportPx) const;

    // Resolves the layout's body names and fills the group table (battles around the current anchor)
    void BuildGroups(const SOLNpcScale::FLayout& layout, const SOLNpcScale::FBattleParams& battle);

    // Per-frame update: respawn if requested, tiers, Mid motion, stats, ramp; bound to OnUniverseUpdated
    void Update();

    // Runs the Full AI and NPC combat for this frame (gather, step, scatter)
    void UpdateFullAi(double realDeltaS);

    // Advances the ramp by one frame and logs finished stages
    void StepRamp(double realDeltaS);

    // Logs the periodic NpcStats line
    void LogStats(double realDeltaS);

    // Records the frame time and refreshes the stats overlay's text at 4 Hz while it is on
    void UpdateOverlay(double realDeltaS);

    // Returns an NPC's entity (invalid for an index outside the population or a ship not yet created)
    FMassEntityHandle NpcEntity(int32 npcIndex) const;

    // Returns the zoom target's state fragment (nullptr: none held or not yet created): the cached pointer while its
    // archetype has had no entity removed or moved since the lookup, else a new lookup (IsEntityActive, entity view)
    // that refreshes the cache. Any flushed archetype move (Select's tier moves, a Mid or Full AI flush) can relocate it
    const FSOLNpcStateFragment* ZoomTargetState();

    // Looks the zoom target's entity up once (validated with IsEntityActive) and caches its state fragment pointer and
    // its archetype's entity-order version; writes its combat fragment (nullptr when inactive). Returns the state
    const FSOLNpcStateFragment* LookUpZoomTarget(const FSOLNpcCombatFragment** outCombat);

    // Drops the cached zoom target state pointer (the next ZoomTargetState looks it up again)
    void ResetZoomStateCache();

    // Returns whether a ship's rail is in space (false for a parked or docked lane ship, or an index outside the rails)
    bool IsRailInSpace(int32 npcIndex) const;

    // Decides before the tier passes whether the zoom target reserves its slot this frame (alive and in space)
    void UpdateZoomReservation();

    // Builds this frame's zoom target ship after the Collect pass: its CPU ship, else (a Far ship) from its rail in
    // double; not placed when it reserved no slot
    void UpdateZoomTargetShip(const FVector3d& viewpointM);

    UPROPERTY(Transient)
    TObjectPtr<USOLNpcStatsWidget> StatsWidget;

    /** The pool component that drew the zoom target this frame (ASOLNpcVisuals' reserved slot), else null. */
    UPROPERTY(Transient)
    TWeakObjectPtr<UStaticMeshComponent> ZoomPoolComponent;

    UPROPERTY(Transient)
    TObjectPtr<USOLAnchorSubsystem> Anchor;

    UPROPERTY(Transient)
    TObjectPtr<USOLSimClockSubsystem> SimClock;

    UPROPERTY(Transient)
    TObjectPtr<USOLBodyRegistrySubsystem> BodyRegistry;

    UPROPERTY(Transient)
    TObjectPtr<USOLShipSubsystem> Ship;

    UPROPERTY(Transient)
    TObjectPtr<USOLNpcTierProcessor> TierProcessor;

    UPROPERTY(Transient)
    TObjectPtr<USOLNpcMidProcessor> MidProcessor;

    UPROPERTY(Transient)
    TObjectPtr<USOLNpcFullAiProcessor> FullAiProcessor;

    TSharedPtr<FMassEntityManager> mEntityManager;          // The world's default Mass entity manager
    TSharedPtr<FMassCommandBuffer> mCommandBuffer;          // Reused by every run
    TArray<FMassEntityHandle> mEntities;                    // Every spawned NPC
    TArray<int32> mSpawnOrder;                              // Pending spawn: NPC indices in (group, class) bucket order
    TArray<int32> mSpawnBucketStarts;                       // ...each bucket's first position in mSpawnOrder
    FMassArchetypeHandle mSpawnArchetype;                   // ...the archetype the entities are created in
    int32 mSpawnCreated = 0;                                // ...entities created so far
    double mSpawnStartS = 0.0;                              // ...when Spawn started (platform seconds)
    double mSpawnMaxSliceMs = 0.0;                          // ...the longest Spawn / ContinueSpawn call
    int32 mSpawnSlices = 0;
    TArray<FSOLNpcRail> mRails;                             // Rail per NPC index (the GPU far layer's upload source)
    FSOLNpcGroupTable mGroups;
    FSOLNpcRailFrame mRailFrame;
    TArray<uint8> mGroupCandidate;                          // Per group: 1 when within the Mid keep radius
    TArray<double> mDistancesM;                             // Budget distances (one slot per NPC; front filled)
    TArray<double> mGroupMaxSpeedMps;                       // Per cluster / battle group: bound on a ship's speed
                                                            // relative to the group point, per rail (sim) second
                                                            // (lanes: recomputed each frame, LaneWakeSpeedBoundMps)
    TArray<double> mGroupTravelM;                           // Per group: viewer path length relative to the group
    TArray<double> mGroupShipTravelM;                       // Per group: integral of the ship speed bound over the
                                                            // rail time steps (the ships' possible travel)
    TArray<FVector3d> mGroupPrevViewM;                      // Per group: last viewpoint relative to the group point
    TArray<int32> mGroupWakeDirty;                          // Per group: chunk wake minimums stale (a demotion or a
                                                            // spawn slice); cleared once Evaluate visited the group
    TArray<double> mGroupWakeClockM;                        // Per group: viewer travel + ship travel
    TArray<double> mGroupMidMarginM;                        // Per group: Mid radius margin this frame (lanes:
                                                            // SOLNpcRail::LaneHandOverMarginM; clusters, battles 0)
    double mLastRailTimeS = 0.0;
    bool mHasGroupPrevView = false;
    TArray<double> mBudgetScratch[2];                       // BudgetedRadiusM working storage (one per thread)
    TArray<FSOLNpcCpuShip> mCpuShips;                       // Mid and Full ships for the renderer
    FSOLNpcCombat mCombat;                                  // Full AI and NPC combat (Part 10d)
    FVector3d mCombatFrameBodyM = FVector3d::ZeroVector;    // The battles' body this frame (universe metres)
    FVector3d mPrevCombatFrameBodyM = FVector3d::ZeroVector;
    bool mHasPrevCombatFrameBody = false;
    bool mIsRespawnRequested = false;                       // Respawn at the next update (an option changed)
    int32 mPendingFaceBattle = INDEX_NONE;                  // -SOLNpcFaceBattle: battle to face once the frame is built
    SOLNpcScale::FDemoOptions mOptions;
    FSOLNpcStats mStats;
    FSOLOnNpcsUpdated mOnNpcsUpdated;
    FDelegateHandle mUniverseUpdatedHandle;
    double mEpochSecondsSinceJ2000 = 0.0;                   // Sim time of the population's rail epoch
    int32 mRequestedCount = 0;
    int32 mSpawnedCount = 0;
    uint32 mPopulationRevision = 0;
    double mStatsLogElapsedS = 0.0;
    int32 mStatsLogFrames = 0;
    double mStatsLogNpcMsSum = 0.0;
    double mStatsLogNpcMsMax = 0.0;
    double mStatsLogFrameMsSum = 0.0;
    double mStatsLogFrameMsMax = 0.0;                       // Longest frame of the period (soak spikes)
    double mStatsLogFullAiMsSum = 0.0;
    double mStatsLogPhaseMaxMs[7] = {};                     // Per-phase maxima of the log window (NpcPhaseMax)
    double mStatsLogGpuMsSum = 0.0;
    double mStatsLogGameMsSum = 0.0;

    // Ramp state (SOLNpcScale ramp functions)
    SOLNpcScale::FRampState mRamp;
    TArray<int32> mRampStages;
    TArray<double> mRampFrameMs;
    TArray<double> mRampNpcMs;
    bool mIsRampQuitWhenDone = false;
    FString mLastRampResult;                                // Last finished stage (overlay)

    // Combat model in use: the Demo page's choice, or sol.Npc.CombatModel when the console last changed it. The console
    // variable itself is never written, so nothing outlives this world (SDD 11 Amendment 7)
    int32 mCombatModel = SOL::NPC_COMBAT_DEFAULT_MODEL;
    int32 mLastSeenCVarCombatModel = SOL::NPC_COMBAT_DEFAULT_MODEL;

    // The sim clock's time-set count last seen: a change (any SetJulianDate) marks a lane network time jump
    // (SDD 53 4.3) and re-seeds the translation and rotation puff smoothers (SDD 55 4.3, 4.4)
    uint32 mSeenClockTimeSetCount = 0;
    FBurstFrame mBurstFrame;                // The last Collect pass's gas-burst inputs (GetBurstFrame)

    // Lane network wiring (SDD 53 4.5, parts 53c2a, 53c2b). Lane ships sit in ship blocks owned by slots; blocks move
    // at the network's epoch steps (StepLaneBlocks), and every slot that owns blocks is held
    SOLLaneNodeTable::FTable mNodeTable;                    // The spawn's node table (asteroid node positions)
    bool mHasNodeEndpoints = false;                         // A lane column ends on a node without a registry body
    TArray<FVector3d> mNodePositionsM;                      // Per node, this frame's asteroid positions (scratch)
    TArray<int32> mBlockSlot;                               // Per ship block, its slot (INDEX_NONE = parked)
    TArray<double> mGroupOpenStartRailS;                    // Per lane column: its slot's window in rail time (NaN
    TArray<double> mGroupCloseRailS;                        // = none); empty without a network
    TArray<FSOLNpcLaneSlotWindow> mLaneSlotWindows;         // Per slot: this frame's window and active flag (row 6)
    TArray<int32> mColumnCpuShips;                          // Per column: this frame's CPU-tier ships (scratch)
    TArray<uint8> mColumnTunnelFading;                      // Per column: tunnel open fade above 0 (SetTunnelFading...)
    uint64 mTunnelFadingFrame = 0;                          // Frame of the last SetTunnelFadingColumns
    static constexpr uint64 NPC_TUNNEL_FADING_MAX_AGE_FRAMES = 2; // Older fading reports hold no slot

    // Block moves (53c2b)
    SOLNpcBlockMoves::FLaneSpawnInputs mLaneSpawn;          // The spawn inputs lane rails are rebuilt from
    bool mHasLaneNetwork = false;                           // The population's lane ships follow a lane network
    TArray<int32> mBlockInWall;                             // Per block: in-wall ships (CountBlockSpawns)
    TArray<int32> mBlockHalo;                               // Per block: halo ships
    TArray<int32> mBlockShips;                              // Per block: ships (the last block partial)
    TArray<FMassEntityHandle> mLaneEntities;                // Per lane-local ship index: its entity (ContinueSpawn)
    TArray<FMassEntityHandle> mNonLaneEntities;             // The battle ships' entities, then the cluster ships'
                                                            // (NpcEntity; with mLaneEntities every NPC index maps)

    // Target zoom (SDD 56 4.7)
    int32 mZoomTargetNpc = INDEX_NONE;                      // Requested by the zoom panel (SetZoomTargetNpc)
    int32 mZoomCpuIndex = INDEX_NONE;                       // This frame: its index in mCpuShips (a CPU-tier ship)
    bool mHasZoomShip = false;                              // This frame: mZoomShip holds the placed target
    FSOLNpcCpuShip mZoomShip;                               // This frame's target (a copy of its CPU ship, or a Far
                                                            // one built from its rail)
    int32 mZoomPlacedNpc = INDEX_NONE;                      // ZoomPoolComponent's NPC this frame
    bool mIsZoomSlotReserved = false;                       // This frame: the target is alive and in space, so it
                                                            // owns a pool slot (UpdateZoomReservation)
    FBoxSphereBounds mZoomPlainHullBoundsCm;                // The plain hull's local bounds it is framed by
    double mZoomRenderScale = 1.0;                          // The render scale its pool mesh was placed with
    const FSOLNpcStateFragment* mZoomState = nullptr;       // This frame: its state fragment from the last lookup,
                                                            // valid only while mZoomArchetype is up to date
    int32 mZoomStateNpc = INDEX_NONE;                       // The NPC mZoomState was looked up for
    FMassArchetypeVersionedHandle mZoomArchetype;           // Its archetype and entity-order version at the lookup
    TArray<FSOLLanePair> mBlockSlotLanes;                   // Per slot: its lane at the last block step
    TArray<uint8> mBlockSlotInSet;                          // Per slot: its lane in the set at the last block step
    TArray<FSOLLanePair> mSlotLanesNow;                     // Per slot: its lane now (scratch)
    TArray<uint8> mSlotInSetNow;                            // Per slot: in the set now (scratch)
    TArray<double> mSlotWeightsNow;                         // Per slot: LaneWeight now, 0 outside the set (scratch)
    TArray<int32> mSlotCpuShips;                            // Per slot: CPU-tier ships (scratch)
    FSOLShipBlockStep mBlockStep;                           // The last block step
    TArray<FSOLShipRange> mBlockMoveRanges;                 // The last move's lane-local ship ranges
    TArray<int32> mColumnLaneShips;                         // Per lane column: lane ships (block sizes summed)
    uint32 mBlockMoveRevision = 0;
    uint32 mRailRevision = 0;
    bool mIsBlockStepPending = false;                       // The network stepped while a spawn was pending
    bool mIsBlockReshareRequested = false;                  // A time jump's exact re-share is due
    bool mHasPendingRelease = false;                        // A slot owns blocks while its lane is out of the set
    bool mHasFadeHolds = false;                             // A slot out of the set is held only by its tunnel fade
    int32 mBlockStepRuns = 0;                               // Block steps run past the early-out (logged at despawn)

    // Runs the block step after the network's advance (releases, episode opens and takes, holds; a time jump's
    // exact re-share); deferred while a spawn is pending
    void StepLaneBlocks(ESOLLaneNetworkAdvance advance);

    // Writes each slot's lane, in-set flag and weight now (the scratch arrays); returns the slot count
    int32 ReadSlotsNow();

    // Re-rails and re-buckets the moved blocks' ships after the opening slots' columns are refreshed; a full re-share
    // bumps the rail revision, a step the move revision
    void ApplyBlockMoves(TConstArrayView<int32> movedBlocks, TConstArrayView<uint8> slotOpens, bool bFullReshare,
        double startS);

    // Refreshes a slot's column at its episode open: end points and radius (a network slot), and the profile frozen
    // from its blocks' in-wall count (SlotLaneProfile); the column's largest peak is reset
    void RefreshSlotColumn(int32 slot, const FSOLLanePair& lane, int32 inWall, int32 halo);

    // Returns a lane node's end point index: its registry body, else registry count + node
    int32 NodeEndpoint(int32 node) const;

    // Configures the lane network for the spawn epoch and advances it there (the slots exist before the rails);
    // false without a network (node table incomplete)
    bool ConfigureLaneNetwork(const SOLNpcScale::FLayout& layout);

    // Fills the slot columns (end points, radii) and returns each slot's traffic weight over the spawn epoch's set
    void BuildSlotColumns(const SOLNpcScale::FLayout& layout, bool bNetwork, TArray<double>& outSlotWeights);

    // Returns this frame's node positions for the end points past the registry (only the asteroid nodes evaluated),
    // empty when no lane column ends on one
    TConstArrayView<FVector3d> LaneEndpointPositions();

    // Writes this frame's slot windows (rail time per column for the tiers, J2000 per slot for row 6) and the active
    // flags (SDD 53 Q22, P5)
    void UpdateLaneWindows(double railTimeS, const FVector3d& viewpointM);

    // Stats overlay (Part 10e)
    bool mIsStatsVisible = false;
    TArray<double> mOverlayFrameMs;                         // Ring of the last NPC_STATS_FRAME_WINDOW frame times
    TArray<double> mOverlayScratch;                         // Sorted copy for the p95 (reserved once)
    int32 mOverlayFrameCursor = 0;
    double mOverlayRefreshElapsedS = 0.0;
};
