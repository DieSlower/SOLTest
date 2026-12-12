<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Project status: tickets and remaining work

Living document. **Update it whenever a ticket is added, started, finished or re-scoped** (rule in `CLAUDE.md`).
Last updated: 2026-12-11.

Sizes are rough: S = a day of agent work or less, M = a few sessions, L = a large multi-session feature.

## Done

| Issue | What | SDD |
|---|---|---|
| #2 | Part 1: foundations and flight scaffold | 1, 2 |
| #3 | Part 2: jump map | 3 |
| #4 | Part 3: surface-lock | 4 |
| #5 | Part 4: star field (AT-HYG) | 5 |
| #6 | Part 5: moons, dwarf planets, asteroid belt, rings | 6 |
| #7 | Part 6: weapons, target drops, destruction | 7 |
| #8 | Part 7: HUD, menus, controls, info, settings | 8 |
| #11 | Part 10: scale and performance demo (1M NPC ships) | 11 |
| #12 | Planet axial rotation | 12 |
| #13 | Star field quality | 13 |
| #14 | Gas giant fidelity | 14 |
| #15 | Dropped target blur | 7 (amendment) |
| #16 | Ring shadows | 16 |
| #17 | Orbit lines | 17 |
| #18 | Newtonian flight core, G-force pilot model, autopilot, NPC motion | 18 |
| #19 | Three flight modes and controls | 19 |
| #20 | Hologram map, Move/Patrol routes, route overlay, map hologram look | 20 |
| #28 | HUD phase A: event bus, batched Slate renderer, shape material, effects slider | 21 |
| #29 | HUD phase B: every flight HUD element on the glow renderer, hologram panels, glow text | 21 |
| #30 | HUD phase C: 3D hologram radar (ship-horizontal plane, above/below colours, sonar rings) | 21 |
| #21 | HUD hologram rendering (umbrella, phases A-C) | 21 |
| #25 | Map alignment and shimmer (incl. date-dependent smoke fix) | 25 |
| #31 | HUD polish: half glow, Alt yellow circles, borderless panels, steering start setting and hint, stick recenter on release | 19, 21 (amendments) |
| #41 | Project metrics tracking: generated effort page (time, tokens, notional price, agents by model and effort), README summary, update rule | 41 |
| #22 | Overlay icons, Overlay Menu, O keys, interaction menus, hologram cursor (Part 1: icons, O keys, Overlay Menu, cursor; Part 2: radial and list menus, action table) | 22 |
| #32 | Chase Down autopilot (2026-11-03): G bursts above 1.5 G planned against the pilot G model, meter-floor safety margin setting (save schema 8), radial / list menu entry, Esc cancel, HUD CHASE marker; Jump To ends the chase. The NPC ship row stays greyed until #40 | 32 |
| #43 | Space dust speed cues (2026-11-03): GPU Niagara dust in a 400 m wrap volume around the ship, saturating speed map with a dead zone, points to streaks, hidden under warp / jump / map / pause; Space Dust row in the Overlay Menu, not governed by the master O (save schema 9; superseded by #34: space dust is now a global Settings > Graphics option, out of the profiles and the Overlay Menu, save schema 10) | 43 |
| #34 | Overlay profiles (2026-11-04): 5 profiles as vertical tabs in the Ctrl+O menu (enable / disable, first enable copies Profile 1, re-enable restores), per-profile master O and Alt+O orbit lines, RShift+O cycles with a HUD tag, darkening a menu row only, space dust a global Settings > Graphics option (save schema 10, key layout 10) | 34 |
| #46 | Solid console-style menus (2026-11-06): main menu, Settings (tab column), Demo, Controls / Info / About (tab pages) and the pause side panel as a solid brushed-metal console (SDF hull material, shared kit `Menu/SOLSolid*`, amber hover / cyan traces, Rajdhani font, build-time version line), scaled by `HudEffectsStrength`, the #42 cues, scrolling rails, narrow 1000x800 layouts; no schema change; parts 46a-46j, full suite 1537, `-SOLSmokeSolidMenu` 193/193; the whole-frame VR proxy is missed (scene-bound, project-level VR work) | 46 |
| #33 | Player documentation: a Help page (main and pause menus) with a live keyboard and mouse diagram tinted by area and a HUD glossary drawn with the HUD's own shape code; key caps on the Controls page; a generated `Docs/PLAYER_GUIDE.md` (`-SOLWritePlayerGuide`) with a stale check; no schema or key-layout change (2026-11-10). **33a done (2026-11-07):** pure logic, tables and tests (key caps, keyboard layout and diagram model, glossary, player guide text, HUD symbol builder), profile baselines for Controls and Settings Key bindings; **33b done (2026-11-07):** the key cap widget (`USOLKeyCapRow`) on the Controls page and the Settings > Key bindings rows, suite 1627, within the profile budget; O14 answered (D32, modifier marker, built in 33c); **33c done (2026-11-08):** the live keyboard diagram widget (`USOLKeyboardDiagram`: stacked at the 658-unit shell width, D34; legends clipped / badges hidden, D35; fixed hover strip, D36; wide screens only, D37; LED-free diagram caps and three legend abbreviations, D38), not yet on a page until 33d-ii, within the profile budget (three-run medians, worst +0.153 ms CPU / +0.107 ms GPU against the main Settings baseline); **33d-i done (2026-11-08):** the flight HUD draws its symbols through the shared `SOLHudSymbols` builders (same calls and order, proven by a same-frame A/B check; HUD cost unchanged), every glossary symbol builds, the shape layer's retain mode; the five map rows are description-only with screenshot crops planned (D39, new part 33e-ii), the bright planet icon only (D40), a 2 px glossary feature floor (D42); **33d-ii done (2026-11-08):** the Help page in both menus (Keyboard tab with the live diagram, four HUD glossary tabs drawn through `USOLHudSymbolView` and one shared `M_SOLHudShape` MID, rail group captions, 8-entry scrolling stacks), the Info HUD paragraph shortened to a pointer to Help; suite 1714 / 0, `-SOLSmokeSolidMenu` 257 / 257, six new profile passes inside the budget (worst +0.101 ms GPU, +0.084 ms CPU against the main Settings baseline), review fixes done; **33d-iii done (2026-11-08):** the user answered both layout questions (SDD 33 D43, D44): the Keyboard tab's hover strip sits above the diagram under the area legend, in view at the tab's top at 1280x720 and 1920x1080; long glossary text samples get a 200-unit-wide box as tall as their lines, drawn at the HUD's own size and wrapped rather than shrunk (smallest scale 1.0), short ones (MANUAL / ASSISTED / AUTO) unchanged. **33e done (2026-11-08):** `Tools\WritePlayerGuide.bat` runs the game with `-SOLWritePlayerGuide` at 1920x1080: it opens Help, captures one image per Help tab plus the Keyboard tab with a key hovered, writes the generated `Docs/PLAYER_GUIDE.md` and puts the images in `Docs/Images/`; `SOLTest.PlayerGuide.UpToDate` fails while the committed guide is stale; **33e-iii done (2026-11-08):** the Keyboard tab's hover detail is a popup over the page beside the hovered key (D45: the reserved strip is gone, the diagram starts under the legend and the hint), and the guide shows each Help tab in scrolled window shots until the whole tab is covered (D46: 15 tab shots plus the hover shot); **33e-ii done (2026-11-08):** the five map glossary rows (orbit lines, route legs, waypoints, map destination pick, map grid) show 176x176 crops of the real game in the Help page and the guide (D47; capture flag `-SOLWriteGlossaryCrops`, textures under `/Game/SOL/UI/Glossary`, cooked by `DirectoriesToAlwaysCook`), the Waypoints and Map grid texts corrected, and the guide writer's end-of-tab measurement fixed (pages 2, 6, 3, 5, 3; 20 Help images plus 5 crops); **33e-iv done (2026-11-09):** two TECH_DEBT fixes: `-SOLSmokeHoloMenu` passes 86 / 86 at 1920x1080 too (the card steps wait on HUD frames, not a wall-clock margin), and `Tools\WritePlayerGuide.bat` keeps unchanged Help images byte for byte (one shared image compare with the crops; the scene behind the menu held still for the shots); **33f done (2026-11-09):** the one-eye XR-4 and 4K profile view runs now cover the Help page of both menus (12 screens, three runs each, two eyes skipped): verdict PASS (menu GPU at most 0.59 ms at 4K and 1.00 ms at one eye under the 1.2 ms ceiling, at most +0.11 ms over Settings); at the eye's near-square aspect the Help layout clips (outside D37, recorded in TECH_DEBT); the user deferred it to the VR menu presentation work, with no VR work before procedural terrain (D48); **33g done (2026-11-09):** the whole-ticket review fixes (player text made true against the code, one shared key cap painter, Shipping guards for the writer switches, stale comments and references) and the keyboard diagram contrast (D49, user: bright key texts over the kept area tint, 3:1 floor, worst idle face Demo 3.22, free keys 3.12), guide regenerated; **33h done (2026-11-10):** final truth check of the in-game text and docs against the bindings and constants (no text error found, guide unchanged), STATUS, SDD and plan closed, README gallery shots of the finished Help page and the Controls key caps. Design: SDD 33 D1-D49, parts 33a-33h | 33 |
| #48 | Window-open sound replaced (2026-11-10): `S_SOLHoloOpen` (`CUES[0]`, same path, volume 0.8) is now Shapeforms' "FUI Hologram Ping Tone Echoed-2" from the Sonniss GDC 2023 bundle, cut to 0.60 s with a fade-out and levelled to the Select cue in SoundCraft, re-imported with the sibling cues' settings; Sonniss licence (no attribution, redistribution allowed, not CC0) recorded in SDD 42 section 7.1 and the README; new test `SOLTest.HoloMenuKit.CueAssets`; no schema change | 42 (section 7.1) |
| #36 | Radar manual zoom floor (2026-11-10): `-` / `=` step the radar range through powers of ten between 1 km and 1 AU with or without a target (from AUTO with no target: 1,000 km, 100 km, 10 km, 1 km); MANUAL keeps its mode and range when a target is selected or cleared; AUTO unchanged (10,000 km, 1 km with a target); no setting, persistence or schema change. Suite 1774 / 0, `-SOLSmokeHud` 30 / 30 at 1280x720 and 1920x1080, Help text and player guide updated | 36 |
| #37 | HUD glow setting (2026-11-11): a Settings "HUD glow" slider (Gameplay, 0-200% in 5% steps, default 100%, save schema 12, a v11 save migrates to 100%) scales the flight HUD's glow (lines, text, radar, route halo, card readouts, Help glossary pictures, the mouse pointer and a live sample under the slider) by g = slider x 0.3, so the default is 30% of the issue #31 glow (the user's pick from screenshots) and 0% leaves a crisp core; menus and the cards' corner marks keep their look. Parts 37a-37c; suite 1800 / 0; `-SOLSmokeHud` 45 / 45 at 1280x720 and 1920x1080; profile +0.001 to +0.003 ms GPU at 1920x1080, flight HUD 0.32 ms at one XR-4 eye | 37, 21 (Amendment 5) |
| #38 | NPC lane lines (2026-11-11): each lane with ships is drawn as two thin dashed hologram lines between its two body centres (outbound teal-white, inbound cyan, keep right), width and brightness by the lane's ship count, the dashes fixed to the lane and flowing each way on a real-time clock that never stops (coarser dashes, down to 4 per lane, on lanes shorter than about 1,536 px on screen; no dimmer "shadow" copy; since a second follow-up the same day one continuous "accordion" scale per lane keeps a dash period about 24 px near the screen centre (spaced by angle, longer toward the edges at a wide field of view) with no size pop, the dashes sliding as the lane's angle on screen changes), faded out within 100-400 lane radii where the lane ships show as points again; HUD glow, planet occlusion, shown on the map; a Lanes row in the Overlay Menu (default on, per profile, save schema 13, key layout 10 unchanged), `sol.NpcLanes`, `-SOLSmokeNpcLanes` (and `-SOLSmokeNpcLanesProfile`). Parts 38a-38c; suite 1843 / 0; `-SOLSmokeNpcLanes` 35 / 35 at 1280x720 and 1920x1080, `-SOLSmokeOverlay` 50 / 50; 1080p budgets held (lane draw 0.027 ms GPU, redraw +0.003 ms), the 1M ramp PASS | 38 |
| #49 | Lane guidance tunnel (2026-11-13): within 100-50 lane radii of an NPC lane its dashed lines hand over to a tunnel of HUD-cyan rings to fly through (12 o'clock to the ecliptic north), every lane near the player, width 1x-3x the lane radius by ship count (empty lanes kept), one continuous "accordion" ring spacing (rings near the player fixed to the lane), end rings one tunnel radius outside each body (three since #50 part 50a, D14, so the lane U-turns clear the planet; never faded below 0.5, exempt from the vanishing-point fade), keep right shown by filled wall chevrons (fading out at 13-30 tunnel radii, like the mock-up) and green / red guide dots (world-sized near), the lane's ships shown as points again inside it; one wall label per shown tunnel (lane, distance to each end ring, ships; a compact one-line form where space is short; clear of the world-sized dots and the HUD panels); Lanes row, HUD glow, planet occlusion, hidden on the map; `sol.NpcTunnel`, `-SOLSmokeNpcTunnel` (and `-SOLSmokeNpcTunnelProfile`); no schema change (save 13, key layout 10). Parts 49a-49c; suite 1903 / 0; `-SOLSmokeNpcTunnel` 39 / 39 and `-SOLSmokeNpcLanes` 35 / 35 at 1280x720 and 1920x1080; 1080p: tunnel draw 0.034-0.039 ms GPU, CPU on vs off 0.016-0.022 ms at the 0.02 ms budget (judged against the tunnels-off baseline, D20); the 1M ramp PASS | 49 |
| #50 | Lane traffic flow (2026-11-18): closed-form keep-right rails (outbound right, inbound left, U-turn outside each end ring) with a hi/lo GPU and CPU mirror, a speed profile of flip-and-burn along the lane at 1.65 G (50-100 % effort capped at 300 km/s, 20 km/s at the wall, 25 % halo traffic outside it), a HUD traffic merge readout in the tunnel label (traffic speed here, TOO FAST / TOO SLOW / MATCHED), AUTO lane rules (merge and hold the traffic speed, mid-lane stop), the "War power move" (a per-command entry of the round command menu, straight path at maximum thrust ignoring lane rules, nothing saved), the hull flip as a real rigid pitch over each ship's own top (side per NPC index, attitude held through the brake and U-turn, flip window sized for end-of-ship G, not yet fed a ship length), and tunnel guide thinning (every 6th ring kept, dots and chevrons at each kept ring and halfway). Parts 50a-50f; suite 2027 / 0; `-SOLSmokeNpcTraffic` 19 / 19, `-SOLSmokeLaneMerge` 15 / 15, `-SOLSmokeAutoLanes` 13 / 13 at 1280x720; profiling gates held (1080p points draw worst +0.071 ms GPU, NPC update -0.04 to -0.06 ms CPU before the roll change, +0.03 to +0.055 ms after, under the +0.10 gate); no schema change (save 13, key layout 10) | 50 |
| #52 | Lane tunnel far field (2026-11-19): the tunnel is the lane's only look in the flight view, at every distance (the dashed lane lines are map only, far lane ships stay hidden), on a flat ring lattice 12 tunnel radii apart fixed to the lane (the accordion is gone), drawn by a fixed window of 80 ring slots (since raised to 160 per side) and 51 detail slots per side placed in the vertex shader; rings fade by their on-screen radius in 1080p-reference pixels (solid at 6 px, 10% at 1 px, gone at 0.5 px) and by the gap to the next ring (6 -> 4 px), dots and chevrons need a ring gap of 10 -> 16 px (the user's in-game tuning), end rings on the same curve with a 1 px drawn floor (`M_SOLNpcTunnel` rebuilt once for `NpcTunnelLayout4`); the label strength keeps the old 100 -> 50 lane radii band for the labels and the merge readout; interim vertex budget 100,000 for 8 lanes (12,500 per lane, #53 revisits; since replaced by #53's three tunnel pixel classes); gallery reshot plus two far-field shots. Parts 52a-52c; suite 2039 / 0; `-SOLSmokeNpcTunnel` 48 / 48, `-SOLSmokeNpcLanes` 35 / 35, `-SOLSmokeLaneMerge` 15 / 15, `-SOLSmokeNpcTraffic` 19 / 19 at 1280x720 and 1920x1080, `-SOLSmokeAutoLanes` 13 / 13; 1080p (1M NPCs, 8 tunnels): tunnel draw 0.033-0.041 ms GPU (gate 0.15), CPU tunnel + labels on vs off 0.015-0.023 ms (the CPU gate was missed by up to 0.003 ms at 0.02 ms in the T2 views, so the user relaxed it to 0.025 ms on 2026-11-19, D18: passes), the 1M ramp PASS; no schema change (save 13, key layout 10) | 52 |
| #51 | Thruster plume (2026-11-22, accepted by the user): one-piece ballistic flame on the player ship and on every hull-drawn NPC ship, drawn by a Niagara system plus a GPU strip pool (hybrid), with end caps, a player hull light, glow spheres replaced, thrust sampling from #50's per-ship state and a pixel-size visibility rule; parts 51a-51d and 51e1-51e4, SOLTest.Thruster tests, seam sweep 92 configurations; GPU #51 set +0.039 ms (gate 0.20 ms), CPU: lane view 0.033 ms passes, spawn view 0.054 ms vs the 0.05 ms gate (open, TECH_DEBT). **Gas bursts (part 51g) were NOT built** (only the pure math, constants and shader pieces exist): follow-up is #55 | 51 |
| #53 | Lane network (2026-11-26, committed e6e34ee, closed): a 24-node table (planets, the Moon, 5 dwarf planets, 10 belt asteroids), a daily lane set (partners by current distance with hysteresis, island links through Earth, Sun-closed lanes that finish their trips) with 38 lane columns, ships in blocks of 100 that move with the lanes (per-epoch block moves, time-jump re-share, GPU window and CPU mirror), tunnel classes Off / Reduced / Full with a 24-instance pool and a 3 s open fade, every pixel threshold in 1080p reference pixels scaled by one quality factor, AUTO routing for the player (once-per-order plan over the lane graph, per-hop `Left`, re-plan at each node and epoch, VIA line, ETA, map route polyline), Sun safety on every AUTO order (20-radii danger zone, tangent detour, stop at the zone edge) with the session-only "Toggle Sun Safety" row (`MAX_ACTIONS` 11, `SAVE_VERSION` 13 and key layout 10 unchanged). Parts 53a-53f; suite 2175 / 2175 (one pass with a warning, 53f full run with -Build); smokes: `-SOLSmokeNpcTunnel` 48 / 48 at 1920x1080 (53f), `-SOLSmokeLaneRoute` 12 cases (53e at 1280x720, 1920x1080, 2560x1440, 53f re-ran menus and plan-1x 8 / 8), `-SOLSmokeNpcLanes` 35 / 35, `-SOLSmokeLaneMerge` 15 / 15, `-SOLSmokeNpcTraffic` 19 / 19 at 1280x720, 1920x1080 and 2560x1440 (53d). Gates held: rebuild 1.7-2.1 ms, epoch step 0.0056-0.0077 ms per frame, tunnel CPU on minus off 0.019-0.022 ms (gate 0.025). **Gates missed and reported** (TECH_DEBT): the in-game block move 0.58-0.88 ms per block (gate 0.5, the per-entity Mass re-bucket), a lane opening 34-274 ms and a time-jump re-share about 2 s in one frame, and the flame CPU gate at the spawn view (0.054 ms against 0.05 ms, re-measured in 53f). Open (TECH_DEBT): asteroid-end lane routing, the R20 NPC check, the last plan hop at warp, the fast Sunward entry dip (accepted), the list menu screenshots, the stale `33-help-*.png`, the 53f profile gaps | 53 |
| #54 | Hide NPC ships under 1 px (2026-11-27, committed 7417002, closed; the 1 px visibility rule on the bounding-sphere diameter in 1080p reference px, fixed on every preset: hidden under 1 px, a dot fading in linearly from 1 to 2 px, today's look from 2 px; the 2 px point and 3 px hull floors removed; render tiers by true pixel size, hulls become dots under about 4 px; flames keep their own pixel rule; radar, map markers and selection unchanged). **Implemented**: SDD, plan and test contract (`SDDs/54-hide-subpixel-ships.md`), Q1-Q13 answered; render tiers by pixels (mesh above 16 px, hull above 4 px), dots capped at 4 px, far layer dark in flight, flames follow their own rule on dot ships, Demo rows "Mesh from (px)" / "Hull from (px)", new smoke `-SOLSmokeNpcPixel`; A/B against the #53 tree: all SDD 54 gates pass (points draw 0 ms, spawn-view GPU frame -0.8 ms, hulls drawn -78 %, flame gate 0.0493 / 0.0457 ms vs 0.0516 / 0.0539, 1M ramp equal or faster); no schema change (save 13, key layout 10). README gallery shots 54-* | 54 |
| #55 | Thruster gas bursts (2026-11-30, committed 9ca1de1, closed 2026-12-01, README gallery shots 55-*): reverse, lateral and vertical thrust and the start and stop of a turn show short grey-white cold-gas puffs on the player and on hull-drawn NPCs from one shared set of 14 RCS jets (bow pair, fore / aft side jets, 4 tangential roll jets) with per-jet mixing `u = clamp(max(0, f.T) + max(0, r.W), 0, 1)`; look: translucent lit gas with an emissive ambient floor of 0.4 (raised from 0.1 after the look check), no glow at the ports, peak opacity 0.201, life 0.15-0.4 s, about 9 Hz pulse, EMA smoothing tau 0.1 s (the player's puff translation too), hidden above 1x warp, still pulsing in the pause and menus; pixel-based fades scaled by the quality factor (the nozzle glow pop at the hull switch fixed the same way); NPC puffs only inside a pixel-derived Collect burst gate (1 px x the quality factor, a hard cut accepted by the user); developer cvar `sol.ThrusterBursts`. New smoke flags `-SOLSmokeThrusterLook` and `-SOLSmokePlayerThrusterManoeuvre`, the profile gained a battle phase. **Measured (1080p Epic, plumes on minus off, user-approved to accept):** battle combat on 0.148 ms (gate 0.10), spawn combat off 0.134 ms and battle combat off 0.258 ms (gate 0.12) miss, mostly the #51 / #54 per-hull plume set (HEAD alone 0.133 / 0.126 / 0.216 ms; #55 adds about 0.015 / 0 / 0.04-0.07 ms), recorded in TECH_DEBT; spawn combat on is noisy, re-check later. Settings schema unchanged (13). SDD 55, plan 55, contract 55 | 55 |
| #42 | Hologram in-flight menus (2026-11-03 to 2026-11-04): radial menu, Ctrl+O Overlay Menu with profile tabs, F3 speed panel, target/info cards (HUD itself unchanged; full screens are #46); glow-line outline frames on the HUD renderer, faint backdrop tint, open/close draw-in, hover glow and flicker, idle sweep and jitter, open/hover/select cues, a separate hologram-menu effects slider (settings schema 11). Parts 42a-42i (maths and profiling baseline, `HoloMenuEffects` setting, frame kit and menu subsystem, radial, Overlay Menu, speed panel, cards and map list menu, cue assets, final profile within budget, docs and in-game text audit, README shots, review) | 42 |
| #61 | HUD key menu (2026-12-09, done, parts 61a-61f built; SDD and plan from the user's grill-me D1-D27): the flight key-hint line is replaced by a 24 UI px keyboard icon under the date card (a free-cursor Fire press on it, no new key) that opens a 3 x 8 card of 24 live key bindings with the orbit-lines ON / OFF row (closed every session, nothing saved, save 13 and key layout 10 unchanged); the icon and card take the Fire press with a free cursor (it does not fire), the info card sits 8 UI px under the TARGET card and the target zoom panel gap is back at 16 UI px. Parts: **61a** pure logic `UI/SOLKeyMenu`, the 24-entry table and `SOLTest.KeyMenu`; **61b** click and hover plumbing (bus command, interaction rects with a one-frame freshness stamp, `HandleFire` branch, menu layer text cap 128); **61c** the live HUD (hint line removed, icon and card drawn, info card up to 75, Help glossary row and regenerated guide); **61d** the zoom panel gap back at 16 UI px with every #56 pin; **61e** the `-SOLSmokeKeyMenu` smoke with real Fire presses at 720 / 1080 / 1440 / 2160; **61f** the 24 UI px keyboard glyph (1 outline stroke, 9 key dots, space bar, rounded fill, snapped connector) on two new HUD shape kinds (rounded panel, rounded outline), the hide rule (overlay icons and edge arrows centred under the open key card are hidden), the icon halo scaled to the UI scale, the review fixes, and the close-out (the smoke now 190 asserted checks per run, 47 per size, screenshots at 1280x720 / 1920x1080 / 3840x2160). Open follow-ups are in `TECH_DEBT.md` | 61 |
| #24 | Limit Theory feature adoption (decisions made 2026-12-09): all 120 catalogue rows in `Research/LT_features_for_SOL.md` section E decided (Adopt, Defer, Reject, Built, N/A, Folded; see E.8), 72 tickets #62 to #133 created for the adopted rows and the new owner requests, listed in the backlog section below | Research/LT_features_for_SOL.md |

## In progress

| Order | Issue | What | Size | Depends on |
|---|---|---|---|---|
| 3b5c2 | #56 | Target zoom overlay (2026-12-02, **in progress, parts 56a-56g-2b built and committed; the zoom panel look (corner glow, hologram look for the picture) is requested, not yet planned as a part**: contract and zoom math, precision experiment GO, target resolver and drawn-extent clip, two-pass capture, panel material with G vision, smoke; 56f NPC tier, 56g HUD panel and 56g-2a (the HUD scale setting removed, the HUD scale automatic at viewport height / 720, SDD 8 Amendment 4) built and committed; 56g-2b built and committed (the gap returned to 16 under #61, part 61d): the panel moved directly above the radar, right edges aligned, 16 UI px gap (14 until 61d), every edge on a whole pixel, at least 2 UI px clear of the five-line info card; remaining 56h-56n: readouts, quality scaling and refresh, the target ship's thrusters in the panel, smoke checks and the live jitter test, performance gates, the whole-ticket review, docs and close): a square telescope panel directly above the radar, the radar's size, always on while a target is selected (no key, no setting, save 13 and key layout 10 unchanged), a scene capture from the player zoomed so the target's bounding sphere fills it, down to a minimum field of view of 0.00001 deg (user amendment, replaces 6,000,000x), honest occlusion and glare, readouts name / type, distance, zoom (MAX), FOV and time to target while closing; flicker-free design: an eye pass never narrower than 1 deg plus a near pass on the line of sight, with a go / no-go precision experiment (56c); NPC target forced to the mesh tier with a reserved pool slot. SDD, plan and test contract (`SDDs/56-target-zoom-overlay.md`); all open questions resolved 2026-12-02, user-approved (NPC path built now with a smoke-only selection hook, since NPC ships are not selectable until #40) | M | #54 (#40 for player ship targets) |

## To do (ordered)

Finished rows move to Done, started rows to In progress.

| Order | Issue | What | Size | Depends on |
|---|---|---|---|---|
| 3b6 | #39 | NPC ships vanish at distance, brightness side only (the size floor was done by #54, SDD 54 Q11): distance brightness falloff, 4% brightness floor, lighting; see the TECH_DEBT far-point falloff item | M | none |
| 3b6b | #57 | Overlay Options menu: open centred on screen, background about 200% darker, draggable (needs grill-me; GitHub issue DieSlower/SOLTest#57) | S-M | none |
| 3b6c | #58 | More dwarf planets and trans-Neptunian bodies: Sedna, Gonggong, Quaoar, Orcus, Ed138 (reported by the owner as a 2026 Rubin discovery, needs research and verification before building; needs grill-me; GitHub issue DieSlower/SOLTest#58) | M | none |
| 3b6d | #59 | Target zoom companions: other dropped targets (and later ships) near the selected drop drawn sharp and depth-ordered in the zoom's near pass, replacing the blurred magnified eye pass and fixing a drop in front of the target drawn behind it (follow-up of #56 part 56e, SDD 56 D10; best done together with #40; needs grill-me; GitHub issue DieSlower/SOLTest#59) | M | #56 |
| 3b6e | #60 | UI rework: better hologram placement, cockpit geometry with permanent screens, zoom-dependent UI, cleaner text; research and mockups first, reference images in Docs/Research/UILayouts; absorbs the cockpit 3D screens idea (needs grill-me; GitHub issue DieSlower/SOLTest#60) | L | none |
| 3b7 | #40 | NPC ships selectable with T / R / F, only inside the radar range (also enables the ship row of Chase Down, greyed since #32) | M | #22 |
| 3c | #35 | Bolts follow normal perspective (today a constant ~3 px on screen past 100 m), head-and-tail tracer shape, 5 per-ship bolt colours | M | none |
| 3d | #44 | Space dust look: subtler, debris-like particles (user feedback on #43: too coarse, uniform lines or spheres); needs grill-me | S-M | #43 |
| 3e | #45 | Key rebinding conflict prevention: Settings warns and refuses a binding that conflicts with another bound key (also covers the RShift+O cycle key case in TECH_DEBT); needs grill-me | S-M | none |
| 3f | #47 | Review all ship movement control bindings (move Thrust down off Left Ctrl, which is also the Ctrl+F1 / Ctrl+O / Ctrl+RMB / Ctrl+F2 modifier): decide a coherent default layout for thrust, strafe, roll, pitch/yaw, throttle, boost, free look, recenter and steer toggle; needs grill-me first, follows #33; bumping `KEY_BINDING_LAYOUT_VERSION` (10) with migration needs explicit user approval; then update Controls/Info text, GAME_MECHANICS.md, Help keyboard diagram, glossary and PLAYER_GUIDE.md | M | #33 |
| 4 | #23 | Orbit line quality (noise where a line enters a planet) | S-M | none |
| 5 | #27 | Ship jitters slightly at rest | M | #18 |
| 6 | #26 | Anti-aliasing evaluation (TSR vs alternatives), report then change | M | none |
| 8 | #10 | Part 9: procedural terrain and atmospheres | L | #2, #4 |
| 9 | #9 | Part 8: art and audio pass | L | #2-#8 |
| - | #1 | Umbrella: architecture and roadmap, closes when the above is done | - | all |

Order is a proposal; the user can reorder at any time. The #24 decision pass produced the backlog tickets #62 to #133 (section below), not yet ordered.

### Backlog from the issue #24 decision pass (unordered, grouped by theme)

Tickets #62 to #133, created 2026-12-09 and 2026-12-10 (#62 to #105 and #106 to #133, UTC) from the catalogue decisions in `Research/LT_features_for_SOL.md` section E (E.8 has the counts and owner notes). All are "To do (adopted in #24)", unordered, and each needs grill-me before its SDD. Catalogue rows folded into existing tickets: #60 gets rows 13, 14, 86, 95 and 99; #70 gets row 61. The ToDo files `minor-body-targeting`, `sun-glow-and-flare`, `star-diffraction-spikes`, `accurate-pole-directions`, `planetary-perturbations`, `adaptive-body-tessellation`, `asteroid-ring-collision` and `damage-and-death` have graduated to tickets (#123, #124, #127, #128, #129, #130, #62, #63) and are deleted when each ticket's SDD is written.

**Combat and defence**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #62 | Asteroid and ring-particle collision (row 23) | To do (adopted in #24) | related #6; spatial grid in TECH_DEBT; graduates `ToDo/asteroid-ring-collision.md` |
| #63 | Player hull damage, destruction and regeneration (row 29) | To do (adopted in #24) | related #7, #11, #62; graduates `ToDo/damage-and-death.md` |
| #64 | Player shields as a late-game research unlock (row 28) | To do (adopted in #24) | lowest priority; depends on #63 and ship art (#9); research unlock needs #77; may never ship |
| #65 | Lead indicator and impact marker for the player (row 30) | To do (adopted in #24) | related #7, #29, #40 |
| #66 | Multi-target list for the player (row 31) | To do (adopted in #24) | related #40 and the lead marker and turret tickets |
| #67 | Player turrets aimed at the cursor or locked target with lead (row 25) | To do (adopted in #24) | depends on bolt-versus-target hit logic; reuse the NPC gunship turrets where it fits |
| #68 | Beam, missile, rail and payload weapons (row 27) | To do (adopted in #24) | depends on #40, #63, #82; each with its own hit model, effect and HUD cue |
| #70 | Dispositions and friend/foe colours (row 32; row 61 folded in) | To do (adopted in #24) | depends on #40, #63 and a minimal faction model (#94); icons, trackers, radar and cards |
| #125 | Target ship subsystems and hardpoints when visible or known (new owner request) | To do (adopted in #24) | depends on #40, sockets, item model, hull damage, scanner |
| #132 | Glowing smoke-bomb decoy that masks a ship temporarily (from row 35, replaces fireworks) | To do (adopted in #24) | depends on #82, #83, #40; grill decides item, cloud look (pixel-sized, capped) and what masking means |

**Flight and autopilot**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #69 | Autopilot Attack, Wait and Dock/Undock actions (row 16) | To do (adopted in #24) | Attack needs #40; Move To, Follow, Chase Down, Jump To and routes already exist (#18, #20, #22, #32, #50, #53); Dock needs #88/#89 |
| #71 | Power distribution and overcharge (row 11) | To do (adopted in #24) | depends on the item model and the reactor (#72) |
| #72 | Reactor core and power generator objects (row 48) | To do (adopted in #24) | depends on the item model and hardpoints (#82, #83) |

**Items, cargo and ships**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #79 | Credits and player account (row 36) | To do (adopted in #24) | needs the first gameplay save (#121); every credit tracked |
| #80 | Inventory and cargo by mass (row 37) | To do (adopted in #24) | depends on the item model (#82) |
| #81 | Ship mass that changes with cargo (row 12) | To do (adopted in #24) | depends on cargo (#80) and #82; related #18 |
| #82 | Item model: commodities, ore, equipment and ship component types (row 46) | To do (adopted in #24) | foundation for most of this backlog |
| #83 | Sockets and hardpoints for plugging items in (row 47) | To do (adopted in #24) | depends on #82 |
| #84 | Data items: damaged and destroyed data (row 53) | To do (adopted in #24) | depends on #82, #80; belongs with missions (#95) |
| #108 | Procedural and modular ships with a hand-authored option (row 73) | To do (adopted in #24) | related #82, #83, #109 |
| #133 | Player ship designer and shipyard research of hulls (new owner request) | To do (adopted in #24) | depends on #82, #83, #72, stations, blueprints and research (#77), #108, #121 |

**Economy and production**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #73 | Market order books with EMA price history (row 38) | To do (adopted in #24) | depends on credits (#79), cargo (#80), stations (#88); money supply must stay accounted for |
| #74 | Economy aggregation: factories, markets, traders, yields and jobs (row 40) | To do (adopted in #24) | depends on #82, #80, #79, #88, #73, #75; XL, plan as several parts |
| #75 | Factories and production recipes (row 41) | To do (adopted in #24) | depends on #80, #82, #88 |
| #76 | Transport, buy and sell jobs (row 43) | To do (adopted in #24) | depends on cargo, credits, stations, markets, #74 |
| #77 | Blueprints, Tech Lab research, mint and assembly chips (row 49) | To do (adopted in #24) | depends on #82 and stations; related #133 |
| #78 | Production Lab and produce task (row 50) | To do (adopted in #24) | depends on factories (#75), blueprints (#77), stations |
| #96 | Projects with P/L (row 62) | To do (adopted in #24) | low confidence; depends on #74 |
| #105 | Station storage locker (row 39) | To do (adopted in #24) | depends on stations, docking, cargo, #82 |

**Stations and world**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #88 | Stations: procedural stations with markets and docking (row 51) | To do (adopted in #24) | needs a dynamic object store; art via #9 or procedural (#109) |
| #89 | Docking: dock range, prompt and reparent to station (row 20) | To do (adopted in #24) | depends on #88 |
| #90 | Colonies: types, governors and spawned ships (row 52) | To do (adopted in #24) | depends on stations (#88) and factions (#94); ship population is a fixed budget by design |
| #109 | Procedural stations with a hand-authored option (row 74) | To do (adopted in #24) | depends on #88, #82, #83 |
| #106 | Zones: SDF-shaped asteroid, ice and gas fields (row 71) | To do (adopted in #24) | related mining and #107 |
| #107 | Procedural asteroids with LOD and ice variants (row 72) | To do (adopted in #24) | related #6, #9 |

**Mining and scanning**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #85 | Mining: asteroid yield, mining beam, transfer unit and mining jobs (row 42) | To do (adopted in #24) | depends on minor-body targeting (#123) |
| #86 | Drone bay and prospecting drones (row 44) | To do (adopted in #24) | depends on mining (#85), scanner (#87), sockets and item model |
| #87 | Scanner: spectrum, signatures and mini-scanner (row 45) | To do (adopted in #24) | related #85, #86, #114 |
| #123 | Minor-body targeting: target asteroids and small bodies (row 114) | To do (adopted in #24) | graduates `ToDo/minor-body-targeting.md`; prerequisite for #85, #87 and #62; shares the minor-body registry and spatial partition |

**AI and factions**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #91 | Action and task stack per entity (row 54) | To do (adopted in #24) | related #11, #20 |
| #92 | AI Think: pick the best job from sampled opportunities (row 55) | To do (adopted in #24) | depends on markets, mining sites, transport routes and the action stack (#91) |
| #93 | Abstract far-field simulation and task LOD (row 56) | To do (adopted in #24) | builds on the #11 tiers; depends on #74 and #91 |
| #94 | Factions as Players: AI or human owner with assets (row 60) | To do (adopted in #24) | depends on #82 and credits (#79) |
| #95 | Missions and mission board (row 63) | To do (adopted in #24) | depends on #88, #79, #94, #40, #97; uses the greyed Communications rows; data items (#84) can serve as proof |
| #97 | Patrol and pirate tasks for NPC ships (row 57) | To do (adopted in #24) | depends on #91, #92 and factions |
| #98 | Spawn task: colonies spawn ships within the population budget (row 58) | To do (adopted in #24) | depends on #90 |
| #99 | Personality traits for AI owners (row 59) | To do (adopted in #24) | depends on #92 |
| #100 | Escort formations (row 68) | To do (adopted in #24) | needs an owned fleet, #91 and the command layer (#116) |
| #101 | Proximity tracker and queries service (row 67) | To do (adopted in #24) | related rows 23, 54 |
| #102 | Message log and NLP-phrased news (row 64) | To do (adopted in #24) | related row 65 |
| #103 | History component (row 65) | To do (adopted in #24) | depends on the economy aggregation (#74) |
| #104 | Crew (row 66) | To do (adopted in #24) | grill decides what crew means for a designed ship |

**Persistence and wrecks**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #121 | Gameplay save: persist the player, owned objects and the world state (row 112) | To do (adopted in #24) | first gameplay save, schema versioned and migrated; needed by most items above |
| #122 | Persistent ship wrecks and salvage (new owner request) | To do (adopted in #24) | bounded wreck population, pixel-based LOD, far wrecks aggregated; needs #121; also needs #63, #82, #80, #88, #91 |

**UI**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #115 | Object info window with tabs (row 91) | To do (adopted in #24) | related rows 101, 103; layout with #60 |
| #116 | Command (RTS) panel: select, groups and orders (row 92) | To do (adopted in #24) | extends the jump map pick gesture (#20); needs #40, owned fleets (#94, #100) and #91 |
| #117 | Market UI with transaction slider (row 100) | To do (adopted in #24) | depends on markets, credits, stations, docking; layout with #60 |
| #118 | Assets list and cargo screen (row 101) | To do (adopted in #24) | depends on #82, #80, factions, #121; layout with #60 |
| #119 | Dev panel with an entity inspector for the Mass AI (row 107) | To do (adopted in #24) | related #11 |
| #120 | Splash and loading screen (row 109) | To do (adopted in #24) | related rows 109, 112 |
| #131 | Tunables as Data Assets with in-game tuning for admins (row 118) | To do (adopted in #24) | related rows 106, 107 |

**Names, icons, rendering and audio**

| Issue | What | Status | Depends on / note |
|---|---|---|---|
| #110 | Name grammar for stations, owners and items (row 77) | To do (adopted in #24) | related rows 51, 60 |
| #111 | Procedural vector icons for new object kinds (row 78) | To do (adopted in #24) | related rows 46, 51, 89 |
| #112 | Dynamic lights from entities (row 82) | To do (adopted in #24) | related #51 |
| #113 | Audio synthesis and music engine (row 83) | To do (adopted in #24) | related row 84 |
| #114 | Engine and ambience loops tied to speed, UI and scanner sounds (row 84) | To do (adopted in #24) | related rows 45, 83 |
| #124 | Sun glow and lens flare (row 116) | To do (adopted in #24) | graduates `ToDo/sun-glow-and-flare.md` |
| #126 | Orbit-line glow halo and highlight pulse (row 113) | To do (adopted in #24) | related #17, #23 |
| #127 | Star diffraction spikes (row 115) | To do (adopted in #24) | graduates `ToDo/star-diffraction-spikes.md`; related #5, #13 |
| #128 | Accurate pole directions for the bodies (row 117) | To do (adopted in #24) | graduates `ToDo/accurate-pole-directions.md`; related #12 |
| #129 | Planetary perturbations on the orbits (row 117) | To do (adopted in #24) | graduates `ToDo/planetary-perturbations.md`; related #3, #25 |
| #130 | Adaptive body tessellation (row 117) | To do (adopted in #24) | graduates `ToDo/adaptive-body-tessellation.md`; by on-screen pixel size, never distance |

## Not yet ticketed (`Docs/ToDo/`)

Picked up as tickets when scheduled; each needs grill-me first. Eight files graduated to tickets in the #24 pass and are not listed here (see the backlog section above).

- `ship-tech-upgrades.md`: G tolerance, thrust and other upgrades
- `predicted-path.md`: ballistic path under gravity (P key now toggles the route overlay)
- `cockpit-3d-screens.md`: HUD on in-world cockpit screens (absorbed by #60, deleted when #60's SDD is written)
- `map-overlays-shape-renderer.md`: the map's route, waypoint, pick and grid overlays on the HUD glow-shape renderer (issue #33, D39)
- `vr-performance-gate.md`: perf smoke at the Varjo XR-4 resolution, one eye 3840x3744 and two eyes 7680x3744, 90 Hz / 11.1 ms (p99 <= 10 / 9.5 ms), see `Docs/Research/VR_PERFORMANCE_TARGETS.md`
- `centred-gui-layout.md`: every GUI anchored to a centred 16:9 rect so super-wide screens keep empty sides (scale = height / 720 already done in 56g-2a, anchoring not done; folded into #60, catalogue row 99)
- `surface-landing.md`
- `gamepad-support.md`: gamepad flight, key rebinding, menu focus and glyphs (deferred in #24, catalogue row 24, size M-L)
- `fleet-formations-and-stances.md`: player-facing formation and stance selection (deferred in #24, catalogue row 93, size M, blocked on #91, #116 and #100)

## Known follow-ups and checks (not tickets)

- Failing or unverified smokes: `-SOLMenuSmoke=all` 47/50 (stale cursor expectations after #31 and "Thrust flies the ship" at Mars, see TECH_DEBT), `-SOLSmokeJump` 13/14
  (intermittent: check `g3-orientation-rebase` expects Mars as the anchor after the jump but some runs arrive at Deimos, see TECH_DEBT). The menu smoke gives 44/50 when the game window lacks focus. `-SOLSmokeSolidMenu`: `w-help-scroll` is stale (two text-only rows follow the last view row) and three real-cursor checks need the window active (see TECH_DEBT).
- Tech debt list: `Docs/TECH_DEBT.md` (NPC worst-case frame time at 1M, frame spikes and render-thread stalls,
  orbit-line GPU memory, string-path assets not cooked, per-hull plume CPU cost, lane block-move cost, and others).

## How much is left

About 14 tickets (#56 in progress, then #39, #57, #60, #58, #59, #40, #35, #44, #45, #47, #23, #27, #26) before the two large roadmap items (#10, #9),
plus the #24 backlog (#62 to #133, unordered). The ToDo list above is the backlog beyond that.
