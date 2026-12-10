<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Review 2026-12, part 1: roadmap coherence and dependency order

Date: 2026-12-09. Scope: the open roadmap tickets (#9, #10, #23, #26, #27, #35, #39, #40, #44, #45, #47, #56 to #60) and the 72 tickets of the #24 decision pass (#62 to #133). Sources: `Docs/Plans/STATUS.md`, `Docs/Research/LT_features_for_SOL.md` (section E, E.8), `Docs/Research/SOLTest_vs_LimitTheory.md` (SvL 6.4 to 6.7, chapter 7, 9.1), `Docs/ARCHITECTURE.md`, `Docs/TECH_DEBT.md`, `Docs/ToDo/`, and the GitHub ticket bodies.

**Summary**

1. The backlog is sound in content but has no owner for six pieces of shared work: player-bolt-vs-NPC hits, NPCs that fight the player, a dynamic object store, the AI tier and warp-policy design, a minor-body spatial index and a fixed-price market. Other tickets or SvL assume each one, but no ticket builds it.
2. Three foundations unblock most of the backlog: ship targeting (#40, plus the missing hits), the item model (#82, about 21 dependants) and a split gameplay save (#121a framework now, world sections after the tier design). Player hull damage (#63) is the fourth.
3. Four dependency cycles (#83/#108, #88/#109, #100/#116, #84/#95), a double claim on Dock (#69/#89) and about 15 ticket bodies with missing or stale dependencies ("not decided yet", row numbers instead of ticket numbers) need fixing before the grills.
4. The largest risk is scope. By SvL 6.5's October estimates the adopted set is well over 100 person-weeks, even after taking off what is now built. Ten weeks of measured work went mostly to HUD and visual polish. Define a vertical-slice milestone and freeze everything outside it.
5. Next five: #40 (with hits), #82, #121a, #63, then #45 and #47 in one grill. Finish #56 first. Ten owner decisions (section 5) gate those grills.

---

## 1. Dependency graphs

**How to read them.** An arrow `A --> B` means A must come before B. A **solid** arrow is a dependency that the ticket body or STATUS states. A **dotted** arrow is one the body leaves out (finding 3.3). Nodes with a **dashed border** (`GAP`) are work that no ticket owns (finding 3.1). Links labelled "cycle" are mutual dependencies (finding 3.2).

### 1.1 Combat, targeting and the player loop

```mermaid
flowchart LR
    classDef gap stroke-dasharray: 5 5,stroke-width:2px
    T56["#56 Target zoom<br/>(in progress)"]
    T40["#40 Ship targeting T/R/F"]
    G1["GAP G1: player bolts hit NPC ships"]
    G2["GAP G2: NPCs engage the player"]
    G5["GAP G5: minor-body spatial index"]
    T63["#63 Player hull damage, death"]
    T65["#65 Lead marker"]
    T66["#66 Multi-target list"]
    T67["#67 Player turrets"]
    T68["#68 Beam, missile, rail, payload"]
    T70["#70 Dispositions, friend/foe"]
    T59["#59 Zoom companions"]
    T123["#123 Minor-body targeting"]
    T62["#62 Asteroid and ring collision"]
    T101["#101 Proximity queries"]
    T125["#125 Subsystem targeting"]
    T132["#132 Smoke-bomb decoy"]
    T64["#64 Shields, late unlock"]
    T82["#82 Item model"]
    T83["#83 Sockets, hardpoints"]
    T87["#87 Scanner"]
    T77["#77 Research, blueprints"]
    T94["#94 Factions as players"]
    T97["#97 Patrol and pirates"]
    T91["#91 Action stack"]
    T69["#69 Attack, Wait, Dock"]
    T35["#35 Bolt size, shape, colours"]
    T9["#9 Art and audio"]
    T60["#60 UI rework"]
    class G1,G2,G5 gap

    T56 --> T59
    T40 --> T59
    T40 --> T65
    T40 --> T66
    T40 -.-> G1
    G1 --> T67
    G1 --> T68
    T63 --> T68
    T82 --> T68
    T82 --> T83
    T83 --> T67
    T9 --> T67
    T40 --> T70
    T63 --> T70
    T94 --> T70
    T63 -.-> G2
    T70 -.-> G2
    G2 --> T97
    T91 --> T97
    T94 --> T97
    T40 --> T69
    T91 -.-> T69
    G5 -.-> T123
    G5 -.-> T62
    G5 -.-> T101
    T123 --> T62
    T63 -.-> T62
    T40 --> T125
    T63 --> T125
    T83 --> T125
    T87 --> T125
    T82 --> T132
    T83 --> T132
    T40 --> T132
    T87 -.-> T132
    T63 --> T64
    T9 --> T64
    T77 -.-> T64
    T63 --> T60
    T35 -. "colour scheme overlap" .- T70
```

### 1.2 Items, ships, power and research

```mermaid
flowchart LR
    classDef todo stroke-dasharray: 2 2
    T131["#131 Tunables as Data Assets"]
    T121["#121 Gameplay save"]
    T82["#82 Item model"]
    T83["#83 Sockets, hardpoints"]
    T72["#72 Reactor core"]
    T71["#71 Power distribution"]
    T80["#80 Cargo by mass"]
    T81["#81 Mass from cargo"]
    T79["#79 Credits"]
    T94["#94 Factions as players"]
    T105["#105 Station storage"]
    T118["#118 Assets and cargo screen"]
    T88["#88 Stations"]
    T89["#89 Docking"]
    T108["#108 Procedural or modular ships"]
    T109["#109 Procedural stations"]
    T9["#9 Art and audio"]
    T133["#133 Ship designer, yard research"]
    T77["#77 Research, blueprints"]
    T78["#78 Production Lab"]
    T75["#75 Factories, recipes"]
    T104["#104 Crew"]
    T64["#64 Shields, late unlock"]
    TDU["ToDo ship-tech-upgrades"]
    class TDU todo

    T131 -.-> T82
    T82 --> T83
    T9 --> T83
    T108 -- "cycle" --> T83
    T83 -- "cycle" --> T108
    T82 --> T108
    T82 --> T72
    T83 --> T72
    T72 --> T71
    T83 --> T71
    T82 --> T80
    T121 -.-> T80
    T80 --> T81
    T82 --> T81
    T121 --> T79
    T79 --> T94
    T82 --> T94
    T88 --> T89
    T88 --> T105
    T89 --> T105
    T80 --> T105
    T82 --> T118
    T80 --> T118
    T94 --> T118
    T121 --> T118
    T88 -- "cycle" --> T109
    T109 -- "cycle" --> T88
    T83 --> T109
    T82 --> T77
    T88 --> T77
    T75 --> T78
    T77 --> T78
    T88 --> T78
    T80 --> T75
    T82 --> T75
    T88 --> T75
    T72 -.-> T75
    T82 --> T133
    T83 --> T133
    T72 --> T133
    T88 --> T133
    T77 --> T133
    T108 --> T133
    T121 --> T133
    T71 -.-> T133
    T77 -.-> T64
    T82 -.-> T104
    TDU -. "fold into" .-> T133
```

### 1.3 Stations, economy and AI

```mermaid
flowchart LR
    classDef gap stroke-dasharray: 5 5,stroke-width:2px
    G3["GAP G3: AI tiers and warp-policy SDD"]
    G4["GAP G4: dynamic object store"]
    G6["GAP G6: fixed-price station market"]
    T40["#40 Ship targeting"]
    T63["#63 Player hull damage"]
    T82["#82 Item model"]
    T80["#80 Cargo"]
    T79["#79 Credits"]
    T121["#121 Gameplay save"]
    T110["#110 Name grammar"]
    T111["#111 Vector icons"]
    T94["#94 Factions as players"]
    T88["#88 Stations"]
    T89["#89 Docking"]
    T69["#69 Attack, Wait, Dock"]
    T91["#91 Action stack"]
    T92["#92 AI Think"]
    T93["#93 Far-field sim, task LOD"]
    T99["#99 Personality traits"]
    T101["#101 Proximity queries"]
    T73["#73 Order books, EMA prices"]
    T74["#74 Economy aggregation (XL)"]
    T75["#75 Factories"]
    T76["#76 Transport jobs"]
    T85["#85 Mining"]
    T117["#117 Market UI"]
    T90["#90 Colonies"]
    T98["#98 Spawn task"]
    T97["#97 Patrol and pirates"]
    T100["#100 Escort formations"]
    T116["#116 Command panel"]
    T95["#95 Missions"]
    T84["#84 Data items"]
    T96["#96 Projects P/L"]
    T102["#102 Message log, news"]
    T103["#103 History"]
    T122["#122 Wrecks and salvage"]
    T119["#119 Dev panel, entity inspector"]
    class G3,G4,G6 gap

    T91 -.-> T119
    G4 --> T88
    T110 -.-> T88
    T111 -.-> T88
    T94 -.-> T88
    T88 --> T89
    T89 -- "both claim Dock" --> T69
    G3 -.-> T91
    G3 -.-> T93
    G3 -.-> T74
    G3 -.-> T121
    T91 --> T92
    T73 --> T92
    T76 --> T92
    T85 --> T92
    T101 -.-> T92
    T92 --> T99
    T91 --> T93
    T74 --> T93
    T79 --> T73
    T80 --> T73
    T88 --> T73
    T88 -.-> G6
    T79 -.-> G6
    G6 -.-> T117
    G6 -.-> T73
    T73 --> T74
    T75 --> T74
    T82 --> T74
    T74 --> T76
    T73 --> T76
    T80 --> T76
    T73 --> T117
    T89 --> T117
    T88 --> T90
    T94 --> T90
    T90 --> T98
    T91 --> T97
    T92 --> T97
    T63 --> T97
    T40 --> T116
    T91 --> T116
    T116 -- "cycle" --> T100
    T100 -- "cycle" --> T116
    T94 --> T100
    T88 --> T95
    T79 --> T95
    T94 --> T95
    T40 --> T95
    T97 --> T95
    T95 -- "cycle" --> T84
    T84 -- "cycle" --> T95
    T74 --> T96
    T74 --> T103
    T74 -- "news part" --> T102
    T63 --> T122
    T80 --> T122
    T88 --> T122
    T91 --> T122
    T121 --> T122
    G4 -.-> T122
    T93 -.-> T122
```

### 1.4 World, mining and presentation tracks

```mermaid
flowchart LR
    T10["#10 Procedural terrain, atmospheres"]
    VR["VR work (deferred, ToDo vr-performance-gate)"]
    SURF["ToDo surface landing (deferred row 22)"]
    T120["#120 Splash and loading"]
    T130["#130 Adaptive tessellation"]
    T9["#9 Art and audio (umbrella)"]
    T107["#107 Procedural asteroids"]
    T113["#113 Synth audio, music"]
    T114["#114 Engine and UI sounds"]
    T127["#127 Diffraction spikes"]
    T124["#124 Sun glow, flare"]
    T112["#112 Dynamic lights"]
    T60["#60 UI rework (L)"]
    T57["#57 Overlay menu placement"]
    T56["#56 Target zoom"]
    T115["#115 Info window"]
    T102["#102 Message log"]
    T23["#23 Orbit-line noise"]
    T126["#126 Orbit-line glow"]
    T26["#26 AA evaluation"]
    T27["#27 Ship jitter at rest"]
    T54["#54 Sub-pixel ships (closed)"]
    T39["#39 Ships vanish at distance"]
    T45["#45 Rebind conflicts"]
    T47["#47 Movement bindings"]
    T123["#123 Minor-body targeting"]
    T62["#62 Asteroid collision"]
    T87["#87 Scanner"]
    T85["#85 Mining"]
    T86["#86 Drones"]
    T106["#106 Zones"]
    subgraph FILL["Independent fillers"]
        T58["#58 More dwarf planets"]
        T128["#128 Pole directions"]
        T129["#129 Perturbations"]
        T44["#44 Space dust look"]
        T35["#35 Bolt look"]
    end

    T10 --> VR
    T10 --> T120
    T10 --> SURF
    T10 -. "likely subsumes" .- T130
    T9 -- "fold-in" --- T107
    T9 -- "fold-in" --- T113
    T9 -- "fold-in" --- T114
    T9 -- "fold-in" --- T127
    T124 -.- T9
    T112 -.- T9
    T56 --> T60
    T57 -. "overlaps" .- T60
    T60 --> T115
    T60 --> T102
    T23 -- "same shader" --- T126
    T26 -.-> T27
    T54 -. "largely supersedes" .-> T39
    T45 -- "one grill" --- T47
    T123 --> T85
    T123 --> T62
    T123 -.-> T87
    T87 -.-> T85
    T85 --> T86
    T87 --> T86
    T106 -.-> T85
    T107 -.- T106
```

---

## 2. Proposed build order

The owner's answer time is the serial resource, because every backlog ticket needs grill-me. So the order batches grills where tickets share a design (marked "one grill"). Sizes and person-week figures are the SvL estimates, not schedules.

### Phase 0: decide and clean (unblocks every later grill)

- **Finish #56** (56h to 56n). It is in progress, and #59, #60, #115 and #125 build on its panel and capture.
- **Reconcile #54 and #39.** #54 is closed on GitHub but listed In progress in STATUS. #39 asks for what #54 built (no pixel floor, hide under 1 px), so close it or rescope it to the photometric brightness term only.
- **Owner decisions D1 to D10** (section 5), then a ticket-body refresh: replace row numbers with ticket numbers, drop "not decided yet", add tickets or parts for G1 to G6.
- **#45 and #47, one grill.** Settle the key layout before the backlog adds bindings (target list, power, docking, decoy, command panel). One `KEY_BINDING_LAYOUT_VERSION` bump with migration instead of several.
- **#60 step 1 only:** the research report and mockups the ticket already asks for, no code. It fixes where the integrity arc, power, cargo, log, info window and market screens go, so later tickets do not each re-decide layout.

### Phase 1: foundations (two lanes, about SvL phase A plus the core of C)

- **Lane A, #40 with G1, then #63 with G2.** #40 has the most combat dependants (#59, #65, #66, #67 via G1, #68, #69 Attack, #70, #95, #116, #125, #132, Chase Down's greyed ship row). #63 is the root of #62, #64, #68, #70, #97, #122, #125 and #60's integrity arc. G1 and G2 go in their scope or a sibling ticket: SDD 11 decision 4 keeps NPC and player combat apart today.
- **Lane B, #82 then #83 (one grill, with #131's data-asset pattern decided in it).** About 21 tickets depend on #82. #83 starts as logical sockets on a hull definition (data), which removes its wait on art (#9) and breaks the #83/#108 cycle.
- **#121a, gameplay save framework v1:** sim time, the player ship and location, a section-per-feature layout with per-section versions and migration. It has no dependants of its own but makes #79, #80, #118, #122 and #133 cheap. The world and economy sections (#121b) wait for G3, because "what is saved per tier" needs the tier model.
- **G3, AI tier and warp-policy SDD (design only).** SvL 7.8 says the far-tier warp switch must be designed before any NPC jobs exist (about 7.2 x 10^8 events per second at 30 days per second with per-agent events). Its outputs feed #91, #93, #74 and #121b.
- **Not foundations now:** #91 (Phase 3: nothing needs NPC jobs before stations exist), #88 (Phase 3: needs G4, a minimal #94 and art), and #10 and #9 (section 2.1).

### Phase 2: a combat slice on the foundations

- **#65, #66 and #59 (one grill)**: the #40 follow-ups.
- **#70 with a minimal owner id from #94 (part a)**: friend/foe needs only ids. Decide the colour semantics together with **#35** (per-ship bolt colours).
- **G5 spatial index, then #123, then #62**: one index serves targeting, collision and #101, and closes the `BuildMinorBodyGrid` debt (~0.4 ms at 19,268 bodies, ~20 ms at 1M).
- **#67, then #68 (split by weapon)**: weapon sockets from #83. #67 ships on placeholder mounts under D8, so it does not wait for 9c ship art.
- **#72 and #71 (one grill, two parts)**: reactor, then distribution.
- **#80, #81, #79**: cargo, mass from cargo and credits, each adding its #121 section.
- **#69 part a (Attack, Wait)** on today's autopilot order. #91 takes the actions over in Phase 3, and Dock moves to #89.

### Phase 3: places (SvL phase C)

- **G4 dynamic object store** as #88's first part. It also serves #122, #90 and future drops. Then **#110 and #111** (small), then **#88**, **#89 with the Dock action**, and **#105**.
- **G6 fixed-price market** as #73's first part, with **#117** (market UI), **#115** (info window) and **#118** (assets screen) laid out by #60.
- **#94 full.**
- **#95 missions v1** (delivery and bounty jobs) with #84 as a part. Missions built on hostile encounters wait for #97 (Phase 5).
- **#102 message log.** Its NLP news part waits for #74 (Phase 5).
- **#131**: move tunables to Data Assets, and add the admin tuning panel, on the pattern #82 set.
- **#91 action stack**: player autopilot vocabulary first (it takes over #69's Attack and Wait), then the near-tier NPC jobs on G3's tiers. Build **#119** (dev panel, Mass entity inspector) alongside it, before the AI layers grow.

### Phase 4: industry (SvL phase D)

- **#87 (in parts), #85, #86**, with **#106** zones and **#107** procedural asteroids (shared with #9).

### Phase 5: living economy and AI (SvL phases E and F, low confidence)

- **#74, split by SvL 7.9 stages.** B: the pure economy core with a conserving ledger (shares data with #73 and #75). C: the opportunity table and K-sampling (this is #92). D: T2 agents with a headless 1M benchmark (the core of #93). E: T1 analytic legs.
- **#73** order books, **#75**, **#76**, **#92 with #99**, **#93**, **#101**, **#97**, **#90 then #98**, **#96**, **#103**, **#121b** world sections, **#122**.

### Phase 6: depth (SvL phase G)

- **#77, then #78**. #77 is the single research mechanism, and #133 and #64 consume it.
- **#108 and #109**, then **#133**.
- **#100 and #116** (one grill, with deferred row 93), **#125**, **#132**, **#104**, and **#64 last**.

### 2.1 Tracks with a serial slot

- **#10 procedural terrain: after Phase 3, before Phase 4.** It is independent of gameplay and SvL-rated 12 to 30 person-weeks. By then the slice is playable and saved, and #10 must come before #90 (colonies on real bodies), surface landing, #120 and VR. **VR work comes after #10** (owner rule), including the VR-floor measurements that #112 and #124 ask for. Settle #130 in #10's grill (it is likely subsumed). **#120** (splash and loading) comes with #10 or with save loading (#121b), whichever brings the first long wait.
- **#9 art and audio: split it.** 9a audio (#114, then #113) can start in Phase 2 (no dependency, high feel gain). 9b planet textures and VFX (#124, #127, #112) can run in any phase. 9c ship art follows D8 and #108. 9d station art comes with #109. #9 as written (a few lines, "real ship model") conflicts with the modular or PCG direction (E.8).
- **#60 implementation, in parts after step 1.** 60b HUD placement plus `ToDo/centred-gui-layout.md` plus #57 (Phase 2). 60c reticle arcs after #63. 60d the composite setting (row 86). 60e camera polish (rows 13, 14). 60f HUD log, hide and lock with #102 (Phase 3). 60g cockpit geometry and permanent screens after 9c.
- **Fillers for an idle agent lane:** #23 with #126, #26 then #27, #44, #58, #128, #129.

---

## 3. Ticket hygiene

### 3.1 Work with no owning ticket

1. **G1, player bolts hit NPC ships.** #67 and #68 say this comes from #40, but #40's body covers selection only. Add it to #40's scope or open a sibling ticket.
2. **G2, NPCs engage the player.** #70 and #97 assume NPCs can attack the player. No ticket covers NPC fire hitting the player, and SDD 11 decision 4 separates the two combats.
3. **G3, AI tier and warp-policy SDD** (SvL 7.9 stage A). #91, #93, #74 and #121 each defer to it implicitly.
4. **G4, dynamic object store.** #88 "needs" it, and #122 and #90 need it too.
5. **G5, minor-body spatial index.** #62, #101 and #123 each say they share it, but none of them builds it.
6. **G6, fixed-price market.** SvL 6.7 puts it first (phase C). #73 covers only order books, and #117 needs a market to show.

### 3.2 Cycles and double claims (proposed cut)

7. **#83 and #108**: sockets need a modular hull or art, and the hull kit needs sockets. Cut: sockets as data on a hull definition in #83, mesh mount points in #108.
8. **#88 and #109**: #88's art may come from #109, and #109 depends on #88. Cut: #88 ships with placeholder or authored stations, and #109 follows.
9. **#100 and #116**: each needs the other. Cut: #116 first for owned-ship orders, #100 adds formation as an order.
10. **#84 and #95**: make #84 a part of #95.
11. **#69 and #89** both claim Dock and Undock. Keep it in #89 and drop it from #69.

### 3.3 Overlaps and duplicates

12. **#71 and #72**: one design (reactor output feeds the distribution). Merge them, or grill them once with #72 first.
13. **#77, #78, #133 and #64**: #133's "yard research rolls good or poor hulls" is a second research system. Make #77 the only research mechanism and #133 one of its consumers. #64's unlock is another consumer.
14. **#108 and #133** both scope hull kits. Kits belong to #108, the designer UI and saved designs to #133. `ToDo/ship-tech-upgrades.md` (G tolerance and thrust upgrades) should fold into #72, #83 and #133.
15. **#69, #91, #100 and #116** form one command vocabulary. #69's Attack and Wait are built first on today's autopilot order (Phase 2). #91 then defines the action vocabulary and takes them over, and #116 and #100 issue the actions.
16. **#60's added scope** (rows 13, 14, 86, 95, 99, layouts for #115, #117 and #118, #56 placement, #57, the cockpit ToDo) is several tickets. See the split in 2.1. #57 should fold in.
17. **#102 and #60 row 99** both list a message log. Keep the log in #102 and its layout in #60.
18. **#35 and #70** both define bolt and ship colour meaning (5 per-ship colours against friend/foe). Decide once.
19. **#130 and #10**: a quadtree sphere LOD is adaptive tessellation. Decide in #10's grill whether #130 closes.
20. **#39 and #54**: see Phase 0.

### 3.4 Oversized (split proposals)

21. **#74 (XL)**: split by SvL 7.9 stages B to E (Phase 5). Stage C is #92 and stage D is most of #93, so re-scope #92 and #93 as its parts or make them consumers.
22. **#9**: split into 9a audio, 9b planets and VFX, 9c ship art, 9d station art (2.1).
23. **#121**: split into 121a framework and player (Phase 1) and 121b tiered world and economy (Phase 5). Each feature adds its own section.
24. **#68**: one part per weapon type (the body already suggests it). **#87**: parts as the body says (signature data, spectrum UI, mini-scanner, audio).
25. **#88**: G4 store, station records and placement, market hook, ownership.

### 3.5 Missing or stale dependencies in bodies

26. **Missing ticket numbers.** #80 needs #121, #85 needs #83 (the beam is a socketed item) and G5, #88 needs #94, #110 and #111, #97 needs #63 and #70, #100 needs #94 and #116, #122 needs #93 and G4, #132 needs #87, #75 needs #72, #87 needs #123.
27. **Stale bodies** that say rows are "not decided yet" or name rows instead of tickets: #64 (items and research), #67 (sockets, now #83), #69 (stations, now #88), #70 (factions, now #94), #84 (missions, #95), #88 (row 74, now #109), #92 (traits, #99). Many say "the player damage ticket" instead of #63.
28. **STATUS.md**: "about 12 tickets" lists 11. #54 is closed but In progress. #1 "closes when the above is done" no longer has an end, so redefine it as the slice milestone (D1). `ToDo/supercruise-travel.md` is still listed although row 10 was Rejected.

### 3.6 Open questions inside tickets

29. **#122 "for all players"**: the project is single-player. Confirm (D10).
30. **Pixel rule against ticket bodies.** #40 limits selection by radar range (distance). #93 says tiers by pixel size while SvL 7.7 tiers by region and distance. #122 asks for a bounded wreck count. See D6.
31. **#112 and #124 ask for VR-floor measurements** while VR is deferred. Record them as deferred checks, not acceptance gates.

---

## 4. Risks

### 4.1 Scope

**Evidence.**
- 72 new tickets on top of about 15 roadmap tickets.
- SvL 6.5 estimates the pilot loop (phases A to C2) at 38 to 74 person-weeks, the living world at 49 to 95+ and the depth layer at 26 to 52+, all with low to medium confidence. These are October figures. Part of phase B (NPC ships, combat AI, lanes) has since been built, so the remainder is smaller but still well over 100 person-weeks.
- `Docs/PROJECT_METRICS.md` shows 224 h of wall-clock work and 860 subagents since 2026-09-27. Most of the recent tickets (#28 to #61) were HUD, menu and visual polish.
- Each ticket carries a fixed process cost: grill, SDD, plan, TDD, adversarial review, smokes, docs (SvL 6.4: about 0.5 to 1 day per S ticket).
- LT itself stalled at phase G (SvL 6.7).

**Mitigation.** Have the owner define one vertical-slice milestone (D1), for example "fight NPCs that fight back, take damage, dock, trade at a fixed price, save and load" (Phases 1 to 3). Freeze polish and Phase 5 and 6 tickets until it is reached, and re-estimate after it.

### 4.2 Performance at 1M with gameplay state

**Evidence.** Today's NPCs carry no jobs, cargo or ownership, yet several gates are already missed (`TECH_DEBT.md`):
- the maximum-Demo worst case misses 60 fps from 250k NPCs up (1M p95 20.4 ms)
- lane block moves take 0.58 to 0.88 ms per block against a 0.5 ms gate (34 to 274 ms per lane opening under warp)
- a time jump causes a 1.76 to 2.07 s hitch
- the rail re-epoch takes 9.85 ms median at 1M under warp
- the minor-body grid scan grows to about 20 ms at 1M

The backlog adds per-entity jobs (#91), owners (#94), cargo (#80) and wrecks (#122), plus the warp event-rate problem (SvL 7.8).

**Mitigation.** Make G3 a hard gate before #91, #93 and #74: per-entity byte budgets, an aggregate switch above a warp threshold (D7), and a headless 1M benchmark (SvL 7.9 stage D) that must pass before any economy content. Fix the batched Mass re-bucket debt before Phase 5.

### 4.3 Persistence and save size

**Evidence.**
- Only settings persist today (`SOLSettings.sav`, `SAVE_VERSION` 13, which means 13 schema versions in ten weeks).
- #121 has to cover the player, items, owned ships and stations, factions, missions, wrecks "until completely scavenged" (#122) and the economy.
- Even 64 bytes per NPC is 64 MB at 1M.
- The persistence rule (write only at lifecycle boundaries) conflicts with crash loss in a living world (SvL 6.4).
- Loading a save at another sim date would likely trigger today's 2 s time-jump re-share. This is inferred from the clock-set path, not measured.

**Mitigation.**
- Decide D4 first: a deterministic world from seed plus elapsed time, with only player-caused deltas saved.
- Version each section separately and migrate, never discard.
- Add a save-size and load-time budget test to #121a.
- Fix the batched re-bucket before loading saves at arbitrary dates.

### Watch item: art dependency

#9 is a few-line umbrella, yet #64, #67, #83, #88, #108, #109 and #60's cockpit depend on it, and the ship is a placeholder. Logical sockets (finding 7) and placeholder kits keep the art from blocking code. D8 settles the authoring path.

---

## 5. Next five tickets and what the owner decides first

**Finish first: #56** (in progress, 56h to 56n).

Selection tests: no open owner decision blocks the grill once the listed D is answered, no art dependency, and the most dependants unblocked.

1. **#40 ship targeting, with G1 added.** Unblocks 11 tickets plus Chase Down's ship row. No art. Gated by D6 (whether radar-range selection fits the pixel rule).
2. **#82 item model, grilled together with #83.** About 21 dependants. Pure data, no art. Gated by D2, D3 and D8.
3. **#121a gameplay save framework v1.** Small, technical, and makes every later stateful ticket cheaper. Gated by D4.
4. **#63 player hull damage and death, with G2.** Root of the combat set. With #40 it gives a real combat loop. Gated by D5.
5. **#45 and #47, one grill.** Cheap, and it settles the key layout before new gameplay bindings arrive. Gated by approval of a `KEY_BINDING_LAYOUT_VERSION` bump with migration. The alternative fifth is #60 step 1 (research and mockups only). #45 and #47 sit in Phase 0 but rank fifth because they unblock no code. Their grill can run first while the Phase 1 grills are prepared.

**Owner decisions, each with the tickets it gates:**

- **D1, milestone.** What "the game" is for the next months (SvL 9.1 q1), and near-tier-first or simulation-first (q7). Gates the phase order and #1.
- **D2, Mass-for-everything scope.** Are items, stations, markets and owners subsystem SoA records or Mass entities (q9)? Gates #82, G4, #88.
- **D3, data format.** Data Assets for tunables and item types, and whether modding is a goal (q11, q12). Gates #131, #82.
- **D4, living-world persistence.** Saved or regenerated from seed, and how much crash loss is acceptable (q10). Gates #121, #122.
- **D5, death and hostility.** What death costs, and whether NPCs may fire at the player (reverses SDD 11 decision 4). Gates #63, G2, #70, #97.
- **D6, pixel rule scope.** Does it govern simulation tiers, selection range and population caps? Gates #40, #93, #122.
- **D7, warp threshold** for aggregate NPC simulation (q4). Gates G3, #91, #93, #74.
- **D8, ship authoring path.** Logical sockets now, and whether #9 delivers a hand-authored player ship or waits for #108's kit. Gates #83, #9, #67.
- **D9, UI framework.** CommonUI or MVVM before strategic screens (q14). Gates #115, #117, #118, #133.
- **D10, setting.** Who builds stations and colonies and in which year (q3), and single-player confirmed (q16, #122). Gates #88, #90, #94.

---

*Mermaid check:* all four diagrams were rendered with `@mermaid-js/mermaid-cli` on 2026-12-09 without syntax errors. The blocks contain no `;` or `%%`, and every label is quoted.
