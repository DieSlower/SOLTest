<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Review 2026-12, part 2: process and cost

Date: 2026-12-09

**Summary**
1. Context traffic (cache reads 50%, cache writes 31%) is about 81% of the $4,668 notional price, so context size and turn count matter more than which model runs.
2. Review, review fixes and verification take about 40% of agent spend overall (62% in the latest week, W49), and the reviews clearly caught real defects in numerics, GPU and Mass code (#4, #11, #43, #50, #53) but mostly nits in UI parts (#61: at least five rounds, no blocker).
3. UI and HUD tickets cost the most: #33, #37, #42, #46 and #61 together come to about $1,190 of attributed spend, against about $740 for the lane tickets #38, #49, #50, #52 and #53, and look-decision rounds after the code is written are the main reason (#61f).
4. The sync rules do not keep the docs true: STATUS is stale on #53, #54 and #55, and TECH_DEBT grew from 74 to 163 items in a month with nothing paying it down.
5. Before the 72 new tickets: tier the process by size and risk, shrink the agents' context, run review by risk, design by theme, move look tuning into data assets, and generate the status docs.

---

## 1. Where the effort goes

### 1.1 Measured totals (`Docs/PROJECT_METRICS.md`, 2026-12-09)

| Category | Value | Reading |
|---|---|---|
| Work time (wall-clock) | 224.0 h over 74 days | about 3 h a day of agent activity |
| Owner answer time | 16.0 h | **lower bound**: the timer counts a reply only if it came within 10 minutes. Longer waits do not show up (plan 61: crops sent on 2026-12-07 "and the user has not commented") |
| Agent time (summed) | 911.8 h | **inflated by idle time**: `scan_session` uses the last timestamp minus the first, with no gap skip (6 agents tagged #11 show 128 h). Do not read it as effort |
| Tokens | 12,000.7M | 11,641.9M of them (97%) are cache reads |
| Notional price | $4,668 | subagents $4,107 (88%), main sessions $561 (12%, Sonnet) |
| Subagents | 860 | about 635 dispatched after 2026-11-01 |
| By model (price) | Opus 5.5 $3,964 (85%), Sonnet 5.5 and 5 $704, Haiku $0.03 | |

### 1.2 Price by token kind (computed for this review with the metrics script's own `cost_of`, all transcripts)

| Kind | Notional price | Share |
|---|---:|---:|
| Cache reads | $2,331 | 50% |
| Cache writes | $1,451 | 31% |
| Output (including thinking) | $892 | 19% |
| New input | about $0 | 0% |

The median agent runs 41 turns and costs $3.28. Every turn reads the whole cached context again, and writes are first ingestion or re-writes after a cache expiry, so **context size times turns drives about four fifths of the price**. The cache-read rate is $0.20 per million tokens for both Opus 5.5 and Sonnet 5, so changing the model does nothing for the largest cost bucket.

**What that context is made of (the #61 agents, 37 of them, medians):**

| Measure | Tokens |
|---|---:|
| First-turn prompt | about 64k |
| Mean prompt per turn | about 190k |
| Peak | about 400k |

- **The first turn** comes before any file is read: system prompt, tool definitions, the instructions of every configured MCP server (about fifteen, most unrelated to Unreal: Blender, photo, vector, audio, CAD), the project docs file and the brief.
- **SDD 61 plus plan 61** are about 43k tokens read in full, only part of the 190k mean. The rest is code reads and tool output (build, test and smoke logs).
- **Not measured:** the exact split. A per-tool-result size log would measure it.

### 1.3 Spend by role (this review's estimate, from the 863 dispatch descriptions; total $4,112 against the generated $4,107)

The roles were assigned by keyword matching on each dispatch description. A hand check of 15 random descriptions per bucket found about 15 to 25% in the wrong bucket for most roles, and **about half for verification**: implementation, debugging and research landed there ("Implement Part 5c", "Debug traffic smoke", "VR performance targets research"). The verification share is therefore an upper bound, and the shares are rounded to 5%.

| Role | Agents | Share of agent spend |
|---|---:|---:|
| Implementation | 181 | ~35% |
| Verification: smokes, profiling, look checks | 95 | ~15% |
| Adversarial review | 151 | ~15% |
| Review fixes | 81 | ~10% |
| Test authoring (separate author) | 132 | ~10% |
| Docs and records (SDD, plan, STATUS, notes) | 95 | ~5% |
| Mock-ups and visual options for the owner | 70 | ~5% |
| Lookups, research, other | 55 | ~5% |

**Weekly series** (agent spend, review plus fixes share, verification share):

| Week | Agent spend | Review and fixes | Verification |
|---|---:|---:|---:|
| W43 | $184 | 8% | 5% |
| W44 | $1,179 | 26% | 16% |
| W46 | $584 | 19% | 21% |
| W48 | $340 | 35% | 18% |
| W49 | $211 | 38% | 24% |

W48 and W49 are small samples, so read this as a series, not a trend.

**Before and after the effort table** (`CLAUDE.md` commit `3d85c33`, 2026-11-01): 228 agents for about $810 ($3.55 each, almost all Opus medium) before it, against 635 agents for about $3,300 ($5.20 each, mostly Opus high or xhigh) after it.

### 1.4 Spend by ticket (attributed agent spend only, from #33 on)

Earlier descriptions use Part numbers (Part N is issue N+1), so per-ticket figures before #33 are unreliable. 271 agents ($772) carry no ticket at all.

| Ticket | Agents | Agent spend | Note |
|---|---:|---:|---|
| #33 Help page, player guide | 70 | $392 | SDD 149 KB, decisions D1-D49 |
| #46 Solid menus | 49 | $281 | 11 SDD amendments |
| #50 Lane traffic | 31 | $245 | SDD 148 KB |
| #56 Target zoom (open) | 33 | $241 | 56h-56n still to do |
| #53 Lane network | 40 | $238 | 3 docs of 110 / 42 / 78 KB |
| #42 Hologram menus | 41 | $220 | |
| #61 HUD key card | 36 | $213 | 6 parts, SDD 110 KB, plan 60 KB, D1-D42 |
| #51 Thruster plume | 28 | $200 | gas bursts split off to #55 |

For comparison, issues #2 to #8 (flight scaffold, jump map, surface lock, star field, moons and rings, weapons, HUD and settings) were all built between 2026-09-27 and 2026-10-12, with SDDs of 18 to 45 KB. The test suite has grown from 308 tests (#4) to 2,335, and test code is now 143k lines against about 170k lines of production code.

**What the metrics cannot split:** cost per ticket, part and role; real agent effort; owner-blocked time; build and smoke time. The instrumentation that would measure them is §5 item 9.

---

## 2. Rule-by-rule verdict

| Rule | What it costs | What it demonstrably bought | Verdict and concrete change |
|---|---|---|---|
| **Grill-me before features** | Part of the 16 h total owner answer time (a lower bound for all questions, not grill-me alone). The mock-up agents cost about $200. Decisions per SDD: 21 (#42, #46), 25 (#38, #50), 42 (#61), 49 (#33) | It caught real intent conflicts before code: #61's icon (the owner picked "F" on 12-06 but meant the keyboard glyph, plan 61 lines 520-531), the gate relaxation in #52 (D18), the accepted misses in #55 | **Change.** Scale it to the ticket: an S ticket gets at most 5 questions in one widget call. Keep a standing-preferences list (pixel rule, no persistence unless asked, the gate-acceptance policy, "dated screenshots stay") and do not ask those again. All look questions go on one sheet at 720/1080/4K **before** code |
| **SDD plus plan per ticket** | 3.4 MB of SDDs and plans (2.3 MB of SDDs). Cache traffic is 81% of the price, and every cold part agent re-reads these files | Cold resume works: "Resume 46h after reboot", and plan 61's resume block let a paused 61f continue. The as-built record is precise | **Simplify.** Cap the SDD body at about 25 KB: decisions table, contract, gates, as-built deltas. Rewrite amendments into the body (history lives in git). The plan becomes the parts table plus **one** resume block that is overwritten, not appended. Dated progress notes go into commit messages |
| **TDD, tests by a separate subagent** | About 10% of spend (132 agents) | Spec-first numeric contracts for orbit, rail, zoom and router maths. It did **not** stop vacuous or dishonest tests: #25's review fixed a vacuous test, and #61b's review replaced the misleading `HudEventBus.ToggleKeyMenu` test | **Change.** Keep the separate author for pure maths and numerics (Mass rails, lane router, zoom precision, orbits). Drop it for UI layout and wiring: the implementer writes tests after the code, and the tests assert invariants (clearance ≥ N, no overlap), not pinned pixel rows |
| **One subagent per part, context cap** | Cold-start payload times turns: a 64k-token first turn for the #61 agents (§1.2). #61 used 36 agents over 6 parts | Lean main context. Parallel work. Cold resumes after pauses | **Keep, change the payload.** Brief each part from a generated 2-3 KB "brief card" (decisions, files, gates, the standing rules by name). Today the brief restates a 10-line rule list every time (plan 61 lines 20-29) and the agent then also reads the full SDD and plan |
| **Fresh adversarial Opus xhigh review per part** | Review plus fixes about 25% of spend (151 plus 81 agents), 38% in W49 | **Real defects:** #4 (two design bugs plus a smoke regression, 7/9 → 9/9), #11 (17 findings including a Mid-band double draw and per-frame region allocations), #43 (blocker: every dust sprite had size 0, dust invisible), #50b (GPU rail rewritten for double-float precision), #53 (Sun-check latch, early-hop exit), #61b (stale click rects without a frame stamp), #6 (uniform ring-gap bug) | **Change.** Run reviews by risk: per part for Mass processors, shaders, numerics, persistence and threading. For UI and HUD layout, one whole-ticket review only (#61's five-plus rounds found no blocker; beyond the 61b stale rects, findings were wording, line length and doc truth). Use high effort, not xhigh, for low-risk parts. Hand style nits to clang-format plus a Sonnet pass. Add a findings log per review (severity, real or not, fixed or not) so the hit rate can be measured |
| **Docs sync set** (STATUS, ARCHITECTURE, GAME_MECHANICS, in-game text, PLAYER_GUIDE, TECH_DEBT, graphify) | About 5% direct, plus commit coupling: `PlayerGuide.UpToDate` forces the guide and its images to be regenerated in the same commit (the 61c commit rules needed the owner to decide which `33-help` pages to stage) | 33g/33h truth checks against bindings and constants. The in-game text stays honest | **Simplify.** Generate STATUS from issue labels and commits. Generate the GAME_MECHANICS tunables table from `SOLConstants.h`. Regenerate the guide at ticket close only, and hash text, not pixels. Keep ARCHITECTURE manual, but only for structural changes |
| **README gallery after every ticket** | 73 images, 63 MB in `Docs/Images`; `.git` is 501 MB; recurring re-shoot churn | Public showcase | **Change.** Shoot at milestones or theme ends, with a size cap per image (WebP/JPEG). No shots for internal or tooling tickets |
| **Metrics** | Seconds per run, but a README and PROJECT_METRICS diff in every part commit | Every number in this review | **Keep, fix the instrument** (§1.4 list). Refresh at ticket close and at pause points, not on every part commit |
| **Pause points** (35% context, usage limits, weekly 70%, raised to 90% once) | Resume blocks that grow (plan 61's runs 150+ lines, with superseded "STILL OPEN" items) | No lost work across compactions and reboots | **Keep the usage-limit rules. Simplify the resume state** into a fixed template that is overwritten each time. Context % cannot be measured reliably (memory note), so tie the pause to part boundaries instead |
| **Commit and push per part** | Low | Small, bisectable diffs (61d: 4 files). Clear history | **Keep.** Allow trivial parts to be bundled, as already happens in practice (42c+42h, 51e1-51e4, 53a-53b) |

---

## 3. Top five failure modes

| # | Failure mode | Evidence | Process fix |
|---|---|---|---|
| 1 | **Look-decision loops after the code exists** | #61f: icon conflict (keycap "?" against keyboard glyph), then 18 → 24 px, then an outline defect (1 px step, halo seam), then a halo-factor experiment and A/B/C picks. Each round re-ran tests, smokes (182 checks × 8 runs) and the GPU re-measure, all **after** the whole-ticket review. #56g-2a/2b: panel gap 16 → 14, then back to 16 under #61d. Brightness values were "proposed" in 61c and approved days later | Make one look sheet from the real renderer at 720/1080/4K **before** implementation, and have the owner pick once. Put every look constant in a data asset the owner can tune in game (adopted ticket #131: pull it forward). Look changes then stop being code, test and smoke rounds |
| 2 | **Pin cascades: one number, many files** | 61d was a whole part to change `PANEL_GAP_PX` from 14 to 16: the constant, a math header comment, `TargetZoomTest` rows, `TargetZoomHudTest` rows, the smoke table, contract 56, SDD 56 (four sections) and plan 56 | Tests assert relations (gap = constant, clearance ≥ floor), not literal pixel rows. Docs cite constants by name. One source of truth per value |
| 3 | **Stale docs despite sync rules** | STATUS: #54 is "In progress … awaiting the commit" though `7417002` landed on 2026-11-27; the #53 Done row still says "pending the whole-ticket review and commit"; #55 says "uncommitted at the time of writing"; "About 12 tickets" lists 11; the #33 row is a single cell of about 800 words. Plan 61 keeps superseded "STILL OPEN" items next to their answers | Generate STATUS (one line per ticket, details link to the SDD). Close-out checklist item: "STATUS row reads as of today", checked by a cheap Sonnet pass |
| 4 | **Known-red smokes and stale baselines tolerated** | `-SOLMenuSmoke=all` 47/50 "known stale" since #31 (late October), still red. `-SOLSmokeJump` 13/14. The 720p holo profile baseline from 2026-11-04 fails on HEAD too, and finding that out cost a worktree A/B in 61c. `-SOLSmokeHoloMenu` failed 15 and 4 hover checks while the real cursor sat over the window. The key-menu and XR-4 runs flaked | Stop-the-line: a red smoke is fixed or quarantined, with an owner-approved expiry. Re-capture baselines at each ticket close. Smokes force the scripted cursor and never read the real mouse |
| 5 | **Missed gates accepted, debt only grows** | TECH_DEBT went from 74 to 163 items (2026-11-08 → 2026-12-09) and is 106 KB. Accepted misses: #53 block move 0.58-0.88 ms against a 0.5 gate, a 34-274 ms lane-opening hitch and a ~2 s time-jump frame; #55 0.258 ms against 0.12; #51 0.054 against 0.05. Gate relaxed in #52 (D18). #56 left open with 56h-56n while #61 started and edited #56's files | A debt budget: one debt-burn ticket every ~5 feature tickets, chosen from items tagged with severity. A WIP limit of one feature ticket in flight. Hitches over a frame (the 34-274 ms and 2 s items) become tickets, not debt lines |

---

## 4. Model and effort allocation

| Area | Evidence | Verdict |
|---|---|---|
| Implementation on Opus high (98 agents, ~$834 after 11-01) | Needed for Mass, shader and numerics work (#50b precision, #53 router). 61d (a constant change) ran fine on Sonnet medium | Keep Opus high for logic-dense parts. **Use Sonnet high for routine HUD and menu wiring**, which is most of the UI tickets |
| Verification and smokes on Opus high (61 agents, at most ~$551 after 11-01: about half of that bucket is misfiled implementation or debugging, §1.3) | Pure smoke runs are running, reading logs, restoring settings MD5s and judging screenshots. 19 Sonnet-medium verification agents cost about $1 each, though on smaller tasks | **Move pure smoke and measurement runs to Sonnet** (high where it judges screenshots). Escalate to Opus to debug a failure |
| Docs and records | 31 Opus-high agents cost $161, against 42 Sonnet-medium agents at $34 for the same kind of work; the table already says Sonnet | Compliance gap: **enforce Sonnet** |
| Mock-ups for the owner | 25 Opus-high agents $139, against 31 Sonnet-medium agents $15 | Sonnet |
| Lookups | Only 3 Haiku agents in the project's history. 6 Opus-high lookups cost $53 | Haiku is 40x cheaper on input. **Enforce it** |
| Reviews on Opus xhigh (85 agents, $417, ~$4.90 each) | Not the main cost driver. The value is concentrated in risky code | xhigh for numerics, GPU, Mass and persistence. **High** for UI. Whole-ticket review always |
| Opus medium (217 agents, $777) | Nearly all before the table (211 of them). The table has no Opus-medium row | Fine historically. The table should state its intended default for "moderate but cross-file" work |

The main session runs on Sonnet: $561 (12%) for all coordination, grill-me included. That is sound.

The model lever is real but secondary. Opus 5.5 costs 2x Sonnet 5 on writes and output and the **same** on cache reads. Moving the post-11-01 verification, docs, mock-up and lookup agents (at most ~$900) to Sonnet would therefore save at most about a quarter of that (under ~$225). Trimming what each agent carries is likely to save more (§1.2), though how much is unmeasured.

---

## 5. Before the roadmap grows by 72 tickets (ranked by payoff)

1. **Cut what each agent carries (largest lever: about 81% of the price is context traffic).** Steps:
   - Disable the MCP servers unrelated to Unreal for this project. It costs nothing, and it shrinks the 64k-token first turn of every agent.
   - Use an SDD template with a hard body cap (~25 KB) and a generated brief card per part.
   - Split the project docs file into core rules (always loaded) and reference sections (linked).
   - Have builds, tests and smokes print a short summary and keep full logs on disk, read only on failure.
   - Keep the resume block fixed and overwritten.

   Measure the effect with a per-tool-result size log before and after. The size of the saving is not known yet.
2. **Process tiers by size and risk.** Most of the backlog is S-M: UI rows, icons, names, splash screen, audio loops.
   - **S:** decisions in the issue body plus a one-page SDD section, one implementation agent, tests after the code, one whole-ticket review on high.
   - **M:** today's flow minus the per-part UI reviews.
   - **L or high-risk** (economy aggregation #74, far-field AI #93, gameplay save #121, collision #62): the full flow, with xhigh reviews per part.
3. **Grill and design by theme, not by ticket.** The backlog is already grouped (items and cargo #79-#84, economy #73-#78, stations #88-#90, AI #91-#104). Write one theme SDD with short per-ticket addenda, and one grill session per theme. Order the foundations first: item model #82, sockets #83, gameplay save #121, task stack #91.
4. **Run reviews by risk and log the findings.** Per-part review only for risky code. A structured findings table (severity, real, fixed) in each SDD's review section. After ten tickets, use the hit rate to decide whether per-part xhigh pays.
5. **Move look decisions out of the code loop.** Pull #131 (tunables as data assets, in-game tuning) forward, ahead of the UI-heavy tickets #115-#118. One look sheet before code, one owner pick.
6. **A shared smoke and test harness.** There are about 48k lines of smoke code in `Source/`, and each new ticket adds a smoke with its own steps, resolution sweep, cursor scripting, settings restore and verdict line (not audited here for duplication). Build one step runner with forced scripted input, baseline capture, MD5 restore and a quarantine list, plus layout-invariant helpers for tests. This cuts verification (at most ~15% of spend) and its flakiness.
7. **Generate the docs.** STATUS from issues and commits. The GAME_MECHANICS tunables table from constants. Metrics at ticket close. Gallery at milestones with size caps. The guide hashes text only.
8. **Debt and WIP limits.** One feature ticket in flight. A debt-burn ticket every ~5 tickets. Red smokes are fixed or quarantined with an expiry.
9. **Fix the metrics instrument**, so the next review can measure instead of estimate:
   - a mandatory `[#61 61f review]`-style tag in every dispatch description, bucketed by `update_metrics.py`;
   - the 10-minute gap skip applied to agent time;
   - owner-blocked time from question to answer, whatever the length;
   - build, test and smoke wall-clock logged by the runners;
   - a per-tool-result size log.
