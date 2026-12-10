<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Code and architecture health against the adopted roadmap

Review date: 2026-12-09 (repository at `fb5b804`, read-only review; nothing was built, run or profiled for it).

**Summary**

1. The core is sound: double-precision universe, pure-logic and thin-glue split, 2,339 passing automation tests, and a 1M NPC population that meets its own 60 fps gate.
2. The roadmap moves from "one player ship among bodies and ambient traffic" to "many owned, persistent, dynamic objects with data". The code has no shared object identity, no dynamic object store, no spatial query service and no data-driven ship or item definitions.
3. Three hot spots will take most of the new work: the player flight step (at least 574 lines in one function), the 4,148-line flight HUD and the 3,762-line `SOLConstants.h`.
4. Restoring a save while a population exists sets the clock, which today costs a 1.8-2.1 s hitch and has a bug that brings dead ships back. A load at world start pays the spawn instead (447 ms at 1M).
5. Pay down a small set of items before or inside the first foundation tickets (section c). Leave the lane network, the renderers and the HUD look alone until their own tickets come up.

---

## (a) Verdict

The project is healthy for what it was built to do. It has 121k lines of production C++ and 191k lines of tests and smokes, written in about ten weeks (first commit 2026-09-27, 228 commits). The architecture rules work: pure math in plain C++ with tests, engine glue in thin UObjects, Mass for scale, and explicit frame ordering. The last automation report (`Saved/AutomationReports/index.json`, 2026-12-09 15:05) shows 2,339 passed, 0 failed, 34.5 s summed test time. **The code is not yet in shape to carry the #62-#133 backlog without some groundwork.** The backlog needs every object (ships, stations, wrecks, dropped items, asteroids) to be addressable, savable, queryable by space and described by data. Today each of those exists only as a special case: a body index, a combat slot, an NPC population index, and one proxy UObject for "the selected drop". Without groundwork, each adopted ticket would add another special case to targeting, interaction, the HUD and the save. A few structural changes made first cost less than retrofitting after #82, #83, #121 and #40 land. None of them is a rewrite.

---

## (b) Findings, ranked by threat to the adopted roadmap

Line counts are `wc -l`. The function lengths come from a scan that sees only braces at column 0, so read them as "at least". Code inside named namespaces (the pure math files) was not measured.

| # | Finding | Evidence | Consequence for adopted tickets | Recommended action (size) |
|---|---|---|---|---|
| 1 | **No object identity or dynamic object store.** Targeting rebuilds its candidates every frame from the registry bodies, then the registered `ISOLTargetable` UObjects. Candidate indices shift when a targetable leaves, and all non-body targets share one proxy UObject. | `Targeting/SOLTargetingSubsystem.h` 132-137. `Interaction/SOLInteractionSubsystem.cpp` ~500: "The one proxy moves to this drop". The body registry is append-only (`AddBody`), with no removal, and candidate index equals body index. `FSOLObjectRef` (33 lines) is `{Kind, Index}` with 4 kinds and no generation, and `Index` means something different per kind. | #40, #123, #88, #122, #80 (dropped cargo), #66, #116, #125, and #121 (a save needs stable IDs). | Turn `FSOLObjectRef` into a handle (kind, index, generation). Add a world-level dynamic object store (SoA, double positions relative to a frame body) for stations, wrecks and items. Targeting then reads handles from queries. Design this in #40's grill, before #88. **(M-L)** |
| 2 | **The player flight step is one long untested function, and the pawn is a god object.** | `Ship/SOLShipFlightProcessor.cpp` `ProcessChunk` at least 574 lines. TECH_DEBT (53e leftovers, item 8): "no unit test drives `USOLShipFlightProcessor` itself". `SOLShipPawn.cpp` 3,705 lines (`Tick` at least 295, `BeginPlay` at least 256). `SOLShipPawn.h` 1,203 lines with about 108 members. | Power (#71, #72), mass from cargo (#81), hull damage (#63) and designed ships (#108, #133) all plug in here. | Extract the per-ship step into a tested free function over plain inputs, as the debt item proposes. Do it before #72 and #81. **(S-M)** |
| 3 | **Two ship models, both hard-coded, neither data-driven.** | Player: `FSOLFlightParams` (`Flight/SOLFlight.h` 16-25) is a G envelope with no mass field, held in a const shared fragment keyed by CRC. NPC: classes come from a C++ table (`SOLNpcAi::GetClass`, `Npc/SOLNpcAiMath.h` 33-58). Every NPC hull uses the 30 m placeholder length, and `FSOLNpcRail` is "a packed 32-byte GPU struct with no spare field" (TECH_DEBT). The module has one `UDataAsset` in total (`USOLStarFieldData`). | #82, #83, #108, #133, #81 (mass needs kg and N, not G), #72, #125 and #131. | Choose one ship-design data shape: hull plus sockets plus items, stored as data assets or tables. Derive both the player's flight parameters and the NPC class parameters from it. Settle it in the #82/#83 grill, and use it as the pilot for #131's data-asset pattern. **(M)** |
| 4 | **Setting the clock while a population exists is slow and buggy.** A save restored in flight sets the clock. | `USOLNpcSubsystem` (cpp ~1800) watches the clock's time-set count and calls `MarkNetworkTimeJump` when it changes. The re-share then re-buckets 210-220k entities one at a time, a "1.76-2.07 s game-thread hitch". The re-share demotion "resurrects dead CPU-tier lane ships" (TECH_DEBT). A rail re-epoch costs 9.85 ms per re-base under warp. `NpcIndex` is stable only for one population's life (`SOLNpcFragments.h` 123). | #121 (in-flight load or quickload), #122, #90 and #98 spawn tasks, #93. | Before #121: batch the Mass re-bucket by chunk or destination group, and route the demotion through the normal tier path. Decide how much of the NPC world a save holds (question 2). **(M)** |
| 5 | **There is no gameplay persistence. The settings save is a good template but only covers flat settings.** | `Menu/SOLSettingsSave.h`: one `USaveGame`, schema 13, 22 saved fields, and a 12-step if-chain in `MigrateToCurrentVersion`. `LoadOnce` reads the slot once, `FlushSave` writes async, and `Deinitialize` writes synchronously only when a write is still owed. The CLAUDE.md persistence rules hold in this code. The one known breach: a smoke rewrites `GameUserSettings.ini`. | #121 and its dependants (#79, #80, #94, #118, #122, #133). An XL economy (#74) saved as tagged `UPROPERTY` arrays would be large and slow to write. | Design #121 with its own slot and version, a versioned section per subsystem, a binary archive for the large SoA blocks, async writes at lifecycle boundaries, and the `ClassifySaveVersion` pattern. It needs findings 1 and 3 first. **(L, the ticket itself)** |
| 6 | **Frame order relies on delegate bind order, and all simulation runs in one game-thread chain.** | `USOLAnchorSubsystem::Tick` drives `OnBodiesUpdated`, `OnShipsStepped` and `OnUniverseUpdated`, which has about nine listeners (ARCHITECTURE section 3). TECH_DEBT has three "no enforced order" items. `RemoveAtSwap` reorders native multicast lists (ARCHITECTURE section 8). UE_PERFORMANCE_GUIDELINES item 10 asks for a budgeted deferred-task scheduler; none exists. | #74, #91-#93, #89 (reparent to a station) and #122 add listeners, and the economy and AI work needs slower, time-sliced cadences. | Add an explicit, ordered phase list in the anchor subsystem, plus a slow time-sliced lane for aggregate work (run off the game thread where it is pure). Before #74 and #91. **(S-M)** |
| 7 | **Spatial queries are linear scans.** | The combat minor-body grid takes about 0.4 ms for 19,268 entities, which projects to "~20 ms at the 1M-entity goal" (measured, SDD 7 Amendment 4). The radar sorts every candidate each frame. Overlay icons rank every CPU NPC ship each frame. The collision broadphase is an O(bodies) reject. | #62, #85, #123, #40, #66, #87, #88, #89 (dock range). | Bring #101 (proximity service) forward as the shared spatial index, and move the combat grid, radar and overlay selection onto it with a bounded top-k. **(M)** |
| 8 | **Compile fan-in and oversized files.** | `SOLConstants.h`: 3,762 lines, 42 namespaces, 1,874 constants, included by 280 files and changed in 114 of 228 commits. Most edits probably rebuild most of the module (inferred, not measured). `SOLShipPawn.h` includes about 30 smoke headers, and 42 files include it. `SOLFlightHud.cpp` 4,148 lines plus a 1,036-line header (about 151 members, 26 `Draw*` methods, `DrawLaneTunnelLabels` at least 307 lines). `SOLNpcSubsystem.cpp` 2,264 lines (`Spawn` at least 293). `ASOLNpcVisuals::UpdateCpuShips` at least 488 lines. | Every ticket adds constants, #131 moves some of them, and new readouts (#65, #66, #70) land in the HUD. | Split `SOLConstants.h` per feature. Move smoke ownership out of the pawn (TECH_DEBT item 1). Leave the HUD's structure until #60. **(S-M)** |
| 9 | **Folder dependency cycles in the single module.** | Cycles: `Ship` and `UI` (through the smokes), `Npc` and `Menu` (#38), `Ship` and `Combat`, `Interaction` and `Ship`. `Npc` also drives the `OrbitLines` actor. See ARCHITECTURE section 2. | New domains (items, economy, stations) will be pulled into these cycles unless they start with a rule. | Start new domains as pure folders with no engine includes, plus thin subsystems. Break the old cycles with the coordinator and bus pattern from #28. **(S each)** |
| 10 | **Placement near the ship is not trustworthy at short range.** | `DropTarget` lands "40 to 690 px" sideways at 10 km, probably because the ship and the frame body are one frame apart (#61 part 61f). Combat stores non-body-frame targets relative to the anchor under warp. AUTO does not arrive at a heavy body's standoff under warp. | #89, #69 (Dock, Wait), #80, #122 (wreck at the kill position), #132. | Find the root cause of the `DropTarget` mismatch, and store objects relative to their reference candidate. Do it before #88 and #89. **(S-M)** |
| 11 | **Never packaged.** | Assets loaded by string path are not cooked: the HUD material, sounds, the solid kit, thruster and NPC materials. The font licence is not staged. Guide file IO is compiled into Shipping. Frame spikes are still "to be re-checked in the packaged run", and SDD 11's packaged 1M confirmation run is still open. The VR proxy (4K, p99 at most 10 ms) reads MISS at 15.7-17.7 ms. | Every content ticket adds more string-path assets. | Run one packaged Development build and the 1M ramp now. Fix the cook list. Hard-reference item and ship data assets from the start. **(S-M)** |
| 12 | **The UI has no layout system, and in-flight menus have no room left at the VR floor.** | HUD cards overlap each other (the key card, notice, icons and Overlay Menu items in TECH_DEBT). `AddHudAvoidBox` steers only the lane labels. Strokes and the glow pad do not scale with the UI. One-eye XR-4 GPU: speed panel 1.259 ms, Overlay Menu 1.182 ms, HUD with the key card 0.939 ms, against the 1.2 ms ceiling (VR targets section 7). These VR figures are owner-deferred: reported here, not ranked as blockers. | #115, #116, #117, #118, #66, #65 and #70 all add panels. | Decide #60 first. Then add a HUD region allocator, build the data windows on the solid menu kit, and settle the VR UI presentation before the in-flight panel count grows. **(M, after #60)** |
| 13 | **Smokes are large, hand-run and flaky.** The automation tests are solid. | 49 `-SOLSmoke*` flags in 38 smoke files (48k lines), with no runner, no aggregate verdict and no CI. Flakes come from the cursor and window focus (Interact, Overlay, MapPick, SolidMenu, HoloMenu). Stale checks: `-SOLMenuSmoke=all` 47/50, `-SOLSmokeJump` 13/14. Profile baselines are stale. Helpers are copied in 6 places. `SOLHoloMenuSmoke` `ExitStep` is at least 1,112 lines. 29 lines in the tests use wall-clock timing. | Each foundation ticket needs smokes (docking, save and load, ship designer). | Add a smoke runner with an aggregate pass/fail, a shared smoke utility, median profile verdicts and Slate-event-only cursor checks. Fix or retire the stale checks. **(M)** |
| 14 | **The docs are drifting and the debt list is hard to use.** | `TECH_DEBT.md`: 163 bullets, 17,136 words. ARCHITECTURE section 8 says "Dropped targets are not yet `ISOLTargetable`s", which is wrong since #22, and section 2 points to "the CLAUDE.md tech-debt list". The SDDs total 23k lines. `GAME_MECHANICS.md` has no currency test, while the player guide does (`SOLTest.PlayerGuide.IsGuideCurrent`). | Every brief for the new tickets reads these docs, and stale extension points mislead the #40 and #88 designs. | Restructure TECH_DEBT by theme, with an ID and a "blocks ticket" field per item, and move the measurement logs into the SDDs. Fix ARCHITECTURE section 8. **(S)** |

### Per-frame budget and the adopted tickets that add to it

SDD 11 section 3.7 sets the frame budget at 1080p and 60 fps (16.67 ms): about 5 ms GPU and 2 ms game thread for the existing game, 3 ms game thread and 4.5 ms GPU for NPCs, and about 4 ms headroom. These adopted tickets add per-frame or per-entity cost and should each bring a gate:

- #62 collision.
- #74 and #93, the aggregate simulation: per tick, sliced.
- #91 and #92 AI jobs: per promoted ship.
- #101 index maintenance.
- #112 dynamic lights.
- #122 wreck population.
- #87 scanner.
- #66 and #70: more HUD marks.
- #88: station meshes and markets.

Today the game thread's 4.4-6.7 ms at 4K is already above the 2 ms planning figure (VR targets section 7, menu open).

### The debt list, grouped by theme

These counts are approximate, from reading all 163 items once. The oldest item dates from 2026-09-30 (#6), the newest from 2026-12-09 (#61). About 11 items are marked "Accepted" by the owner, and about 11 say "not profiled" or "unmeasured".

| Theme | About | Oldest | Blocks an adopted ticket? |
|---|---|---|---|
| Per-entity and scale cost (minor bodies, belt, rings, combat grid, hull upload, re-epoch, re-bucket, radar and overlay selection, flame and plume gates) | 30 | #6 | Yes: #62, #85, #123, #40, #121 |
| Lane network and AUTO routing leftovers | 25 | #49 | Mostly no. Heavy-body arrival affects #69 |
| HUD and menu layout, UI scale, glow, cosmetics | 45 | #22 | Yes, through #60: #115-#118, #66 |
| Smoke and test harness | 20 | #32 | Indirectly |
| Target zoom (#56, still open) | 16 | #56 | No |
| Coupling and frame order | 8 | #6 | Yes: #74, #91, #89 |
| Frame and placement precision | 5 | #7 | Yes: #88, #89, #122 |
| Packaging and cook | 5 | #42 | Before any release |
| Legacy distance or count LOD | 5 | #11 | Fold the AI tiers into #93 |

---

## (c) Proposed paydown and refactor order

**Step 0. Cheap enablers, no behavior change**

1. Fix the doc drift and restructure `TECH_DEBT.md` (finding 14), so later briefs read true docs.
2. Split `SOLConstants.h` into per-feature headers (finding 8). HLSL-mirrored and `static_assert`ed constants stay in code. New code includes only its own header.
3. Move smoke ownership out of `ASOLShipPawn` into a verification owner.
4. Make one packaged Development build, run the 1M ramp on it, and close the cook list (finding 11).
5. Add a smoke runner and a shared smoke utility (finding 13). New smokes use them from day one.

**Step 1. With #82 (item model) and #83 (sockets)**

6. Extract the per-ship flight step into a tested free function (finding 2).
7. Settle the ship-design data shape (player and NPC ships, items, sockets) and the data-asset pattern for it, as the first slice of #131 (finding 3). Item definitions go in hard-referenced data assets or tables, never in `SOLConstants.h`.
8. Start `Items/` as a pure folder (finding 9).

**Step 2. With #40 (ship targeting), before #123 and #88**

9. Build the object handle and the dynamic object store, with targeting driven by handles (finding 1).
10. Bring #101 forward. Move the combat grid, radar and overlay selection onto it with a bounded top-k (finding 7).
11. Find the root cause of the `DropTarget` short-range mismatch (finding 10).

**Step 3. Before #121 (gameplay save)**

12. Batch the Mass re-bucket and fix the time-jump demotion (finding 4).
13. Add the explicit phase order and the slow lane (finding 6).
14. Then do the #121 design: separate slot, versioned sections, binary blocks (finding 5).

**Alongside, after #60:** the HUD region allocator, and the rule that data windows use the solid kit (finding 12).

**Do NOT refactor yet**

- **The HUD's drawing and layout code.** #60 (UI rework, mockups pending) and #56 parts 56h-56n (in progress) both change it, so a split now would be redone. Moving strings into constants where a test needs them is fine.
- **The target zoom.** The ticket is still open, and its 16 debt items belong to its own closing parts.
- **The lane network, tunnels and traffic math.** They are recent (#53, closed 2026-11-26), heavily tested, and not on an adopted ticket's path. The exception is the re-bucket.
- **Renderers and shaders** (thruster flames, rings, orbit-line memory, menu pixel shaders). No foundation ticket needs them, and their open items are VR-floor work the owner deferred until after procedural terrain.
- **The legacy AI-tier radii.** #93 builds on the #11 tiers and will rework their scheduling, so convert them to pixel rules there.
- **HUD stroke and glow scaling.** That is the owner's call inside #60.

---

## (d) What is healthy and should be left alone

- **The pure-logic split and the test suite.** 136 topics and 2,339 tests, all passing, mostly on pure functions; only 8 test files build a world. Keep TDD on pure functions for items, economy and save rules.
- **The universe core.** Double-precision ecliptic positions, the render origin with 10 km rebases, far depth compression, the Kepler registry and the single anchor tick with a documented order. #128 and #129 only extend the orbit math.
- **The NPC scale design.** Rails plus bounded deviation, Far, Mid and Full tiers, temporal cull and the GPU rail texture. SDD 11's hard gate holds: NPC game thread 0.88 ms mean and 1.07 ms p95 at 1M, and the default battle worst case runs at 8.75 ms p95 frame. Only the maximum Demo settings miss. Build #93 on this design.
- **Settings persistence.** Versioned, migrated step by step, read once, written async. Copy the pattern into #121.
- **The HUD event bus (#28) and the Slate shape batch.** The batch draws in one custom-vertex draw (0.113 ms GPU at 1080p with the key card closed).
- **The solid menu kit** (`SOLSolidPanel`, `SOLSolidSlider`, `SOLSolidScroll`, `SOLSolidTabRail`, `SOLSolidStyle`). This is the base for the market, cargo and assets screens.
- **The combat SoA pools, `FSOLObjectRef`, and ship parameters as const shared fragments keyed by CRC.** Each design can map to one shared fragment. Extend these; do not replace them.
- **Generated content and docs.** About 17 Python scripts generate most committed materials and assets (exception: `M_SOLRingFar`, per TECH_DEBT). The player guide and glossary crops have currency tests, and the metrics are script-generated.

---

## (e) Questions for the owner

1. **Which NPCs are economic agents?** Option A: a bounded set of "real" ships with cargo, jobs and owners, plus the 1M rail population as ambient traffic. Option B: every NPC carries economic state. This answer sizes #74, #91-#94 and #121. The code favors A: `FSOLNpcCombatFragment` holds only health and a target.
2. **What does a gameplay save hold for the NPC world?** Option A: a seed, the clock and deltas (deaths, captured ships, wrecks). Option B: the full population state. Is an in-flight quickload required? That decides whether finding 4 is a blocker.
3. **One ship-design data model for player and NPC ships?** It would retire `SOLNpcAi::FClassParams` and the 30 m placeholder hull, and it touches the packed GPU rail.
4. **Scope of #131.** Option A: all tunables move to data assets. Option B: only gameplay tunables move, and HLSL-mirrored, `static_assert`ed and layout constants stay in code. The recommendation is B, piloted on item and ship data.
5. **#60 before #115-#118?** Should the UI rework and the VR UI presentation choice (stereo layer or quad) be settled before more in-flight panels are built?
6. **Packaged build now?** Should one packaged Development build and the 1M confirmation run come before the foundation tickets?
7. **Module split.** Option A: stay single-module (STYLE_GUIDE section 14.2). Option B: allow a pure `SOLCore` module (math, items, economy and save rules) that cannot include engine glue, so the cycles cannot come back.

---

## Appendix: size and shape

- **Lines by folder** (`.h` and `.cpp`): Menu 36,904 · UI 28,434 · Npc 27,577 · Ship 12,900 · Map 11,066 · TargetZoom 8,633 · Visuals 8,623 · Traffic 6,840 · MinorBodies 5,455 · Interaction 4,079 · Flight 3,456 · Combat 3,387 · Universe 2,409 · OrbitLines 2,045 · smaller folders under 1,400 each · Tests 143,259.
- **Total:** about 312,900 lines: about 121k of production code, 48k of smokes, and 143k of tests in 139 files.
- **Largest test files:** `SOLSettingsRulesTest.cpp` 3,795 and `NpcRailTest.cpp` 3,490. Most tests per topic: SolidMenu 71, NewtonianFlightMath 71, SettingsRules 52.
- **Mass:** 21 fragment and tag types and 5 processors. All 5 set `bAutoRegisterWithProcessingPhases = false` and are run by subsystems. There are 20 subsystem classes.
- **Build health:** not verified (read-only review). The last UBT log shows 0 warnings, but that run may have been up to date.
