/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"
#include "SOLConstants.h"

// Pure logic for the NPC scale demo (SDD 11, Part 10a): AI and render tier selection with hysteresis and budgets,
// population distribution and rails, the stress ramp and frame statistics, and the Demo-page option model. No UObjects,
// no world access, no global mutable state; the contract is in Docs/Plans/11-scale-and-performance-demo-plan.md.
namespace SOLNpcScale
{
    // AI tier, nearest first; the value is the tier index used by SelectTierIndex
    enum class EAiTier : uint8
    {
        Full = 0,
        Mid = 1,
        Far = 2,
    };

    // Render tier of a CPU-simulated (Mid or Full) ship, nearest first
    enum class ERenderTier : uint8
    {
        Mesh = 0,
        Instanced = 1,
        Point = 2,
    };

    // Which rail a ship rides
    enum class EPlacementKind : uint8
    {
        Battle,
        Lane,
        Cluster,
    };

    // Stress ramp phase
    enum class ERampPhase : uint8
    {
        Idle,
        Settling,
        Measuring,
        Done,
    };

    // A lane between two registry bodies
    struct FLaneDef
    {
        FName BodyA;
        FName BodyB;
        double RadiusM = 0.0;            // Lateral radius of the lane capsule
        double Weight = 0.0;             // Relative share of lane ships
    };

    // A cluster shell around a registry body
    struct FClusterDef
    {
        FName Body;
        double InnerRadiusM = 0.0;
        double OuterRadiusM = 0.0;
        double MaxInclinationRad = 0.0;
        double Weight = 0.0;             // Relative share of cluster ships
    };

    // Lanes and clusters of a population
    struct FLayout
    {
        TArray<FLaneDef> Lanes;
        TArray<FClusterDef> Clusters;
    };

    // Battles near the player
    struct FBattleParams
    {
        int32 BattleCount = 1;
        double RadiusM = 0.0;            // Ball radius each battle's ships are spread over
        double MinDistanceM = 0.0;       // Battle centre distance range from the player
        double MaxDistanceM = 0.0;
    };

    // Ships per placement kind
    struct FCounts
    {
        int32 Battle = 0;
        int32 Lane = 0;
        int32 Cluster = 0;

        // Returns the population size
        int32 Total() const { return Battle + Lane + Cluster; }
    };

    // Kind and index within that kind of one NPC index
    struct FPlacementSlot
    {
        EPlacementKind Kind = EPlacementKind::Cluster;
        int32 LocalIndex = INDEX_NONE;
    };

    // Spawn parameters of one ship (fields of other kinds keep their defaults)
    struct FSpawn
    {
        EPlacementKind Kind = EPlacementKind::Cluster;
        int32 GroupIndex = INDEX_NONE;                          // Lane, cluster or battle index
        int32 Faction = 0;                                      // 0 or 1
        double LanePhase = 0.0;                                 // Lane only: cycle phase in [0, 1) (SDD 50 4.7)
        double LaneEffort = 0.0;                                // Lane only: [NPC_LANE_EFFORT_MIN, _MAX]
        double LaneRho = 0.0;                                   // Lane only: wall radii off the axis ([0, 1)
                                                                // inside, [1, H] in the halo)
        double LaneClockRad = 0.0;                              // Lane only: clock angle in [0, pi] (right half)
        bool bLaneHalo = false;                                 // Lane only: in the halo beyond the wall
        double OrbitRadiusM = 0.0;                              // Cluster only
        double OrbitInclinationRad = 0.0;                       // Cluster only
        double OrbitNodeRad = 0.0;                              // Cluster only
        double OrbitPhaseRad = 0.0;                             // Cluster only
        FVector3d BattleSlotOffsetM = FVector3d::ZeroVector;    // Battle only
    };

    // Ramp state machine state
    struct FRampState
    {
        ERampPhase Phase = ERampPhase::Idle;
        int32 StageIndex = INDEX_NONE;
        double PhaseElapsedS = 0.0;
    };

    // Result of one ramp step
    struct FRampStep
    {
        FRampState State;
        bool bRecordFrame = false;       // This frame's time belongs to the stage's measurement
        bool bStageFinished = false;
        int32 FinishedStageIndex = INDEX_NONE;
    };

    // Summary of a stage's frame times
    struct FFrameStats
    {
        int32 Count = 0;
        double MeanMs = 0.0;
        double MinMs = 0.0;
        double P50Ms = 0.0;
        double P95Ms = 0.0;
        double P99Ms = 0.0;
        double MaxMs = 0.0;
    };

    // Demo-page options, in menu order
    enum class EDemoOption : uint8
    {
        NpcCount,
        LaneFraction,
        BattleShipCount,
        BattleCount,
        BattleRadiusM,
        BattleMinDistanceM,
        BattleMaxDistanceM,
        FullAiRadiusM,
        MidAiRadiusM,
        FullAiBudget,
        MidAiBudget,
        AiHysteresis,
        MeshMinPx,
        HullMinPx,
        MeshBudget,
        InstancedBudget,
        RenderHysteresis,
        NpcCombat,
        ShowStats,
        RampSettleS,
        RampMeasureS,
        Count
    };

    // Every Demo-page option; the initializers are the descriptor defaults (SDD 11 section 3.8)
    struct FDemoOptions
    {
        int32 NpcCount = 1000000;
        double LaneFraction = 0.4;
        int32 BattleShipCount = 2000;
        int32 BattleCount = 4;
        double BattleRadiusM = 3000.0;
        double BattleMinDistanceM = 5000.0;
        double BattleMaxDistanceM = 20000.0;
        double FullAiRadiusM = 50000.0;
        double MidAiRadiusM = 2000000.0;
        int32 FullAiBudget = 4000;
        int32 MidAiBudget = 100000;
        double AiHysteresis = 0.1;
        double MeshMinPx = SOL::NPC_MESH_MIN_PX;      // Full mesh above this true size (reference px, SDD 54 Q6)
        double HullMinPx = SOL::NPC_HULL_DOT_PX;      // Instanced hull above this true size, else a dot
        int32 MeshBudget = 32;                        // Fixed mesh pool: a hard limit only (SDD 54 Q6)
        int32 InstancedBudget = 20000;                // Fixed hull pool: a hard limit only
        double RenderHysteresis = 0.1;
        bool bNpcCombat = true;
        bool bShowStats = true;
        double RampSettleS = 5.0;
        double RampMeasureS = 10.0;
        uint32 Seed = SOL::NPC_DEFAULT_SEED;   // Not a menu option; untouched by SetOption / SanitizeOptions
    };

    // Range, step and default of one option
    struct FOptionDesc
    {
        EDemoOption Id;
        double Min;
        double Max;
        double Step;
        double Default;
        bool bInteger;
        bool bBool;
    };

    // What SanitizeOptions changed or warns about
    enum class EOptionIssue : uint32
    {
        None = 0,
        ValueClamped = 1 << 0,                // A field was non-finite or outside its descriptor range
        MidRadiusRaised = 1 << 1,
        MeshPxRaised = 1 << 3,                // MeshMinPx < HullMinPx: raised to it (1 << 2 is retired, SDD 54 Q6)
        BattleShipsLimited = 1 << 4,          // BattleShipCount > NpcCount
        BattleDistanceRaised = 1 << 5,        // BattleMaxDistanceM < BattleMinDistanceM
        BattleShipsOverFullBudget = 1 << 6,   // Warning only, nothing changed
        BattlesBeyondFullAi = 1 << 7,         // Warning only: BattleMaxDistanceM + BattleRadiusM > FullAiRadiusM
        MidBudgetRaised = 1 << 8,             // MidAiBudget < FullAiBudget: raised to it
    };
    ENUM_CLASS_FLAGS(EOptionIssue);

    // Sanitized options and the issues found
    struct FSanitizeResult
    {
        FDemoOptions Options;
        EOptionIssue Issues = EOptionIssue::None;
    };

    // ---- Tiers ----

    // Returns the tier in [0, N] for a distance against N promote radii, keeping the current tier up to R*(1+h)
    SOLTEST_API int32 SelectTierIndex(int32 currentTier, double distanceM, TConstArrayView<double> promoteRadiiM,
        double hysteresisFraction);

    // Returns the AI tier for a distance with hysteresis (radii {full, mid})
    SOLTEST_API EAiTier SelectAiTier(EAiTier current, double distanceM, double fullRadiusM, double midRadiusM,
        double hysteresisFraction);

    // Returns the render tier of a CPU ship for a distance with hysteresis (radii {mesh, instanced})
    SOLTEST_API ERenderTier SelectRenderTier(ERenderTier current, double distanceM, double meshRadiusM,
        double instancedRadiusM, double hysteresisFraction);

    // Returns the largest radius <= nominal that keeps at most budget distances inside its keep radius
    SOLTEST_API double BudgetedRadiusM(TConstArrayView<double> distancesM, double nominalRadiusM,
        double hysteresisFraction, int32 budget, TArray<double>& scratch);

    // Returns the mesh budget of the ships other than a held zoom target (SDD 56 4.7): the target owns one pool slot,
    // so max(0, min(meshBudget - 1, SOL::NPC_MESH_POOL_SIZE - 1)) while one is held, else max(0, meshBudget)
    SOLTEST_API int32 ZoomMeshBudget(int32 meshBudget, bool bZoomTargetHeld);

    // Returns whether a zoom target reserves its pool slot this frame (SDD 56 4.7): its entity exists, it is alive and
    // its rail is in space (not docked or parked); otherwise nothing is drawn and the others keep the whole budget
    SOLTEST_API bool IsZoomSlotReserved(bool bEntityActive, bool bAlive, bool bRailInSpace);

    // Returns whether the zoom target's cached state fragment pointer may be reused without a new entity lookup (SDD 56
    // 4.7): one is cached for the current target and its archetype has had no entity removed or moved since the lookup
    // (FMassArchetypeVersionedHandle::IsUpToDate; any removal, also another ship's, can relocate it in its chunk)
    SOLTEST_API bool IsZoomStateCacheValid(bool bHasCachedState, int32 cachedNpc, int32 targetNpc,
        bool bArchetypeUpToDate);

    // Returns an NPC's index in its entity table (SDD 56 4.7): a lane ship (npc in [battle, battle + lane)) in the lane
    // table (bOutLane true); a battle ship at npc and a cluster ship at npc - lane in the other table; INDEX_NONE for a
    // negative index. The caller checks the result against the table's size
    SOLTEST_API int32 NpcEntityTableIndex(int32 npcIndex, int32 battleCount, int32 laneCount, bool& bOutLane);

    // Returns the index of element in the array [first, first + count) of strideBytes-sized elements, INDEX_NONE when
    // it lies outside or a pointer is null (one address range test, no per-element work)
    SOLTEST_API int32 IndexInArray(const void* element, const void* first, int32 count, SIZE_T strideBytes);

    // Returns the value that would sit at index nth (clamped into range) if values were sorted ascending; quickselect,
    // linear on average, reorders values. Returns 0 for an empty array
    SOLTEST_API double SelectNth(TArray<double>& values, int32 nth);

    // ---- Temporal cull (SDD 11 Amendments 1 and 6) ----

    // Returns whether a Far chunk takes part in a tier pass: its group is a candidate and either the group's chunk
    // minimums are stale (Evaluate only) or the chunk's smallest wake key has been reached by the group's wake clock
    SOLTEST_API bool IsFarChunkActive(bool bGroupCandidate, bool bGroupWakeDirty, bool bEvaluatePass,
        double chunkMinWakeKeyM, double groupWakeClockM);

    // Clears the wake-dirty flag of every candidate group (the ones Evaluate visited); the others keep theirs until
    // they become candidates
    SOLTEST_API void ClearVisitedWakeDirty(TArrayView<int32> groupWakeDirty, TConstArrayView<uint8> groupCandidate);

    // ---- Distribution and rails ----

    // Returns a deterministic, uniform value in [0, 1) for (seed, index, stream)
    SOLTEST_API double HashUnit(uint32 seed, uint32 index, uint32 stream);

    // Returns the weighted pick for a unit value, or INDEX_NONE when no weight is positive
    SOLTEST_API int32 PickWeighted(double unit, TConstArrayView<double> weights);

    // Splits a population into battle, lane and cluster ships
    SOLTEST_API FCounts SplitCounts(int32 total, int32 battleShips, double laneFraction);

    // Returns the placement kind and local index of an NPC index
    SOLTEST_API FPlacementSlot ClassifyIndex(int32 npcIndex, const FCounts& counts);

    // Returns the deterministic spawn parameters of one NPC index
    SOLTEST_API FSpawn MakeSpawn(uint32 seed, int32 npcIndex, const FCounts& counts, const FLayout& layout,
        const FBattleParams& battle);

    // Returns the spawn parameters with lane ships in blocks (SDD 53 4.5): a lane ship's group is its block's slot
    // (blockSlot[lane-local index / blockSize]), INDEX_NONE for a free block (parked); every other field as above
    SOLTEST_API FSpawn MakeSpawn(uint32 seed, int32 npcIndex, const FCounts& counts, const FLayout& layout,
        const FBattleParams& battle, TConstArrayView<int32> blockSlot, int32 blockSize);

    // Counts each ship block's lane ships inside the wall and in the halo (one entry per block, by bLaneHalo)
    SOLTEST_API void CountBlockSpawns(uint32 seed, const FCounts& counts, int32 blockSize, TArray<int32>& outInWall,
        TArray<int32>& outHalo);

    // Returns a lane ship's AI tier: the selected tier in space, Far when docked (never promoted, demoted at once, P2)
    SOLTEST_API EAiTier LaneShipAiTier(EAiTier previous, EAiTier selected, bool bInSpace);

    // Returns a battle centre's offset from the player's frame
    SOLTEST_API FVector3d BattleCenterOffsetM(uint32 seed, int32 battleIndex, const FBattleParams& battle);

    // Counts each layout lane's ships inside the wall and in the halo (SDD 50 section 4.7 step 1): both arrays reset to
    // one zero per lane, then one count per lane ship with a lane, by bLaneHalo, exactly as MakeSpawn places it
    SOLTEST_API void CountLaneSpawns(uint32 seed, const FCounts& counts, const FLayout& layout,
        TArray<int32>& outInWall, TArray<int32>& outHalo);

    // Adds the lane counts of the NPC index range [begin, end) (clamped to the population; empty or reversed adds
    // nothing) to the arrays without resetting them; non-lane indices and lanes past the arrays' ends are skipped (one
    // share of the parallel counting pass)
    SOLTEST_API void AccumulateLaneSpawns(uint32 seed, const FCounts& counts, const FLayout& layout,
        int32 beginNpcIndex, int32 endNpcIndex, TArrayView<int32> inOutInWall, TArrayView<int32> inOutHalo);

    // Returns a cluster ship's circular-orbit offset from its body
    SOLTEST_API FVector3d ClusterOffsetM(const FSpawn& spawn, double bodyGM, double timeS);

    // Returns the distance from a point to a closed segment
    SOLTEST_API double DistancePointToSegmentM(const FVector3d& p, const FVector3d& a, const FVector3d& b);

    // Returns the distance from a point to a lane capsule (0 inside)
    SOLTEST_API double DistanceToLaneM(const FVector3d& p, const FVector3d& a, const FVector3d& b, double laneRadiusM);

    // Returns the distance from a point to a spherical shell (0 inside)
    SOLTEST_API double DistanceToShellM(const FVector3d& p, const FVector3d& center, double innerRadiusM,
        double outerRadiusM);

    // Returns the default demo layout (lanes between neighbouring planets, clusters around bodies and the belt)
    SOLTEST_API FLayout DefaultLayout();

    // ---- Ramp and frame statistics ----

    // Returns the ramp's stage counts up to maxCount
    SOLTEST_API TArray<int32> BuildRampStages(int32 maxCount);

    // Returns the state that starts a ramp
    SOLTEST_API FRampState StartRamp(int32 stageCount);

    // Advances the ramp by one real frame
    SOLTEST_API FRampStep StepRamp(const FRampState& state, int32 stageCount, double settleS, double measureS,
        double realDtS);

    // Returns the NPC count the ramp wants now, or INDEX_NONE to keep the current count
    SOLTEST_API int32 StageNpcCount(const FRampState& state, TConstArrayView<int32> stages);

    // Returns the nearest-rank percentile of an ascending array
    SOLTEST_API double PercentileNearestRank(TConstArrayView<double> sortedAscending, double fraction);

    // Drops invalid frame times, sorts the rest in place and summarizes them
    SOLTEST_API FFrameStats SummarizeFrameTimes(TArray<double>& inOutFrameTimesMs);

    // Returns whether a stage's 95th-percentile frame time meets a frame-rate target
    SOLTEST_API bool MeetsFrameTarget(const FFrameStats& stats, double targetFps);

    // Returns the log line of one finished ramp stage
    SOLTEST_API FString FormatRampStageLine(int32 npcCount, const FFrameStats& stats, double usedPhysicalMB,
        bool bPass);

    // ---- Demo options ----

    // Returns one descriptor per option, in enum order
    SOLTEST_API TConstArrayView<FOptionDesc> OptionDescriptors();

    // Returns every option at its default
    SOLTEST_API FDemoOptions DefaultOptions();

    // Returns an option's value as a double (bools 0 or 1)
    SOLTEST_API double GetOption(const FDemoOptions& options, EDemoOption id);

    // Clamps every option to its range and applies the cross-option rules
    SOLTEST_API FSanitizeResult SanitizeOptions(const FDemoOptions& options);

    // Sets one option (clamped, rounded) and sanitizes the result
    SOLTEST_API FDemoOptions SetOption(const FDemoOptions& options, EDemoOption id, double value);

    // Steps one option up or down by its step, preset or toggle
    SOLTEST_API FDemoOptions StepOption(const FDemoOptions& options, EDemoOption id, int32 direction);

    // Parses an NPC count such as "250000", "250k", "1M" or "1.5k", or returns INDEX_NONE
    SOLTEST_API int32 ParseNpcCount(const FString& text);
}
