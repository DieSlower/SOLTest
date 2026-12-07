<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Plan 61: HUD key menu (keycap icon and key card)

**Issue:** [#61](https://github.com/DieSlower/SOLTest/issues/61) (To do in [`STATUS.md`](STATUS.md)). SDD:
[`SDDs/61-hud-key-menu.md`](../SDDs/61-hud-key-menu.md); the test contract is SDD 61 section 5 (K1-K12; K13 added by the 61b review).
Status: **drafted 2026-12-06** from the user's grill-me decisions D1-D13. **The open questions (a)-(g) were all
answered by the user on 2026-12-06 and are recorded as D14-D20 (SDD 61 section 3.1)**; none is open. The user also
confirmed `MIN_LABEL_PX_1080` = 10 (D20) on 2026-12-06.
**Persistence: none.** `SAVE_VERSION` 13 and `KEY_BINDING_LAYOUT_VERSION` 10 stay (D4, D7). A part that finds it
needs a saved value stops and reports; a schema change needs the user's approval.
**Timing against #56:** #56 is in progress (56h-56n to do). Parts 61c (the info card constant D8 and its pins) and
61d (`PANEL_GAP_PX`, D9) edit #56's tests, smoke, SDD, plan and contract, so they run only when no #56 part is
mid-flight: after #56 closes, or between two #56 parts with the user's go-ahead. 61a and 61b touch no #56 file.
**Commit coupling (SDD 61 section 8):** a commit is green on the full suite. The new `ESOLHudSymbol` / `ESOLHudCard`
values need their glossary row and coverage in the same commit, and a glossary row change needs the regenerated
player guide in the same commit (`SOLTest.PlayerGuide.UpToDate` hashes every glossary entry); the info card moves (D8)
in the same commit that removes the hint line. All of that is part 61c.

**Every brief repeats:** the pixel rule (every size and threshold in UI px x s = viewport height / 720, never a
distance or a count; fixed capacities are hard limits, reported when they bind); the decisions D1-D20 and the choices
C1-C9 of SDD 61 (a decision the user has not made is stopped and reported, never taken); temporary screenshots,
dumps and scratch files deleted by exact path after use (only README gallery shots and regenerated guide images stay);
**stage only the part's own files** (the tree already holds unrelated changes: `.mcp.json`, `CLAUDE.md`,
`SOLTest.uproject`, the `graphify-out/` files and 23 `Docs/Images/33-help-*.png`; never `git add -A`, never `git
restore` them); no AI attribution in commits, PRs or code comments, never the project docs filename in code comments;
the banner and comment rules of `Docs/STYLE_GUIDE.md`; asset paths only in `SOLConstants.h`; grep `Docs/TECH_DEBT.md`
for the files touched; the editor closed for builds; bring the editor or game window to the front for smokes and
minimize after; check headless Unreal processes every 15 min and kill a hung one.

## Parts

Each part is built by its own subagent (context under about 35 %; a fresh one continues from SDD 61, this plan and
the notes if it runs over), reviewed by a fresh adversarial `opus` xhigh subagent (report only) where it changes
production code, full suite green (`Tools\RunTests.bat`), `graphify update .`, metrics refreshed
(`Tools\UpdateMetrics.bat`) and **committed and pushed on `master` once the part is done, tested and reviewed**
(`Issue #61: Part 61x - <short description>`) with `STATUS.md`, `Docs/PROJECT_METRICS.md` and `README.md` in the same
commit. Every dispatch states its `model` and `effort`.

| Part | What | Model, effort |
|---|---|---|
| 61a | Tests first (separate spec-only author), stubs, pure logic, review | author `opus` high; stubs `sonnet` medium; implementation `opus` high; review fresh `opus` xhigh |
| 61b | Click and hover plumbing (inert until 61c hands rects over), menu-layer text cap | `opus` high; review fresh `opus` xhigh |
| 61c | HUD drawing live: hint line removed, icon and card, info card up (D8), glossary rows and coverage, player guide, in-game text and `GAME_MECHANICS.md` | `opus` high (code); `sonnet` medium (text, guide, docs, same commit); review fresh `opus` xhigh |
| 61d | Zoom panel gap back to 16 (D9) and every #56 pin | `sonnet` medium |
| 61e | `-SOLSmokeKeyMenu` and the updated smokes | `opus` high; review fresh `opus` xhigh |
| 61f | Whole-ticket review, fixes, screenshots, gallery, close | review fresh `opus` xhigh; fixes `opus` high; close `sonnet` low-medium |

### 61a: tests first (separate author), stubs and pure logic

Decision D20 (wide key text: shrink, clip, card size fixed) is answered; K4 and K12 encode it.

1. **Test author** (`opus`, high, **spec only: SDD 61 sections 4.3-4.5, 4.10 and 5, no implementation shown**):
   `Source/SOLTest/Tests/KeyMenuTest.cpp`, cases K1-K12 (`SOLTest.KeyMenu.<Case>`), constants by name,
   `IMPLEMENT_SIMPLE_AUTOMATION_TEST` with `EditorContext | ProductFilter` as the other test files. **K12
   `WideLabelShrinks` and the shrink rule (D20):** a key text wider than its key cell shrinks to fit, never below
   `MIN_LABEL_PX_1080`, clipped to the cell beyond that, card and cell rects unchanged. The minimum is 10 px at 1080p =
   about 6.7 UI px, proportional to the viewport height (proposed by the author, **confirmed by the user on
   2026-12-06**). K4's 21 / 157 figures are mockup
   numbers that may have counted the dropped "click ? to close" line (D16): the author re-measures them from the
   spec and flags a mismatch rather than inventing values.
2. **Stubs** (`sonnet`, medium): `UI/SOLKeyMenu.{h,cpp}` with every contract signature (including the label shrink function of D20) and stub bodies (empty rects,
   `None`, 0, factor 1); the `SOL::KeyMenu` constants and `SOL::HoloMenu::MENU_LAYER_MAX_TEXTS` in `SOLConstants.h` (not yet
   used); `SOLMenuText::KEY_MENU_ENTRIES` (the SDD 61 4.4 table; a static_assert ties its length to `ENTRY_COUNT`).
   `INFO_CARD_TOP_PX` is not touched (61c).
3. `Tools\RunTests.bat -Build -Filter SOLTest.KeyMenu`: every case fails for the right reason (a wrong value), none
   for a build error; K1 and K11 may already pass. **No commit** (red suite).
4. **Implementation** (`opus`, high): the pure functions per the contract (no allocation in `ComputeLayout`,
   `ClassifyPress`, `IconRect`; `BuildEntryTexts` builds strings once per call, off the hot path; NaN guards). Green
   `SOLTest.KeyMenu`, then the full suite. Nothing is wired; no player-visible change.
5. **Review** (fresh `opus`, xhigh, report only) against the contract and the style guide; fixes; full suite; commit
   (`Issue #61: Part 61a - key menu pure logic, entry table and tests`).

### 61b: click and hover plumbing (inert)

Agent: `opus`, high. **Status (2026-12-06): built, tested, reviewed (no blocker), review fixes applied; awaiting the
commit (steps 1-6 done; step 7's smoke re-run, full suite, review and fixes done, see Notes).**

1. `HudEvents/SOLHudBus.h`: `ESOLHudCommand::ToggleKeyMenu`; `ASOLFlightHud::HandleHudCommand` calls
   `mKeyMenuState.Toggle()`. The member is the tested pure type `FSOLKeyMenuState mKeyMenuState` (`UI/SOLKeyMenu.h`,
   `Toggle` / `IsOpen`, K10; closed at construction; nothing draws it yet), not a raw `mIsKeyMenuOpen` bool, so the
   type the tests cover is the one in use (61a review).
2. `USOLInteractionSubsystem`: `FSOLKeyMenuRects` storage, `SetKeyMenuRects`, `ClearKeyMenuRects` (also in
   `Deinitialize`), the hover flags in `UpdateHover` with the C8 precedence (no overlay icon hovered on the key icon or
   in the open card), `ClassifyKeyMenuPress` (pure `SOLKeyMenu::ClassifyPress`), `IsKeyMenuIconHovered`. The HUD calls
   `ClearKeyMenuRects` at `DrawHUD` start next to `ClearIconHits`; it hands no rects over yet, so every press
   classifies as `None`.
3. `ASOLShipPawn::HandleFire`: the key menu test before `PressPrimary` (SDD 61 4.5 step 4).
4. Menu layer: `.MaxTexts(SOL::HoloMenu::MENU_LAYER_MAX_TEXTS)` at its construction (~464).
5. Tests: extend `InteractMenusTest` (or a new case in `KeyMenuTest.cpp`, test-after is acceptable for this wiring)
   with the subsystem's hover / classify behaviour on fake rects; `HudPanelsTest` / `HudShapeLayerTest` capacity pins
   for the menu layer's 128 texts.
6. `Docs/ARCHITECTURE.md`: the bus command list (~125) and the rect hand-over (mermaid untouched or checked).
7. Re-run `-SOLSmokeInteract` (radial, Fire off an icon unchanged); full suite; review; fixes; commit
   (`Issue #61: Part 61b - key menu click and hover plumbing`).

### 61c: HUD drawing live, info card up, glossary and guide (one commit)

All questions are answered (D15-D19). Not while a #56 part is mid-flight.

**Traps found by the 61a review** (SDD 61 4.3; the code agent handles each and reports how):

- **Replay paths.** `ASOLFlightHud::ReplaySymbolPrims` (`UI/SOLFlightHud.cpp` ~1175-1186) sends `Arc` primitives to
  `MenuArc` (menu layer; the Canvas fallback drops arcs) and a `Text` primitive hits its `ensureMsgf` default: the
  icon needs an arc path onto the HUD layer and a Text path (or the caller draws the glyph). The glossary
  (`Menu/SOLHudSymbolView.cpp` ~316-318, `SOLHudSymbols::AddToBatch` at `UI/SOLHudSymbols.cpp` ~408) skips Text
  primitives: the "?" needs a Text path there too, honouring the Text alignment (B = (0.5, 0.5), `UiScale`). Re-count
  the SDD 4.8 shape figures for the layer the arcs land on.
- **Clip rect.** D20 clipping needs a per-item clip rect in `FSOLHudTextItem` (`UI/SOLHudTextList.h`); nothing in
  `UI/` clips today. Pass `KeyCells[i]` for every key text, always, not only when `bClipped`.
- **Measurement.** `FSlateFontMeasure` with the glow outline, not `Canvas->StrLen` (step 2).
- **Face fill.** The `Box` fill replays as a capsule (`SOLHudShapeLayer` / `GlowBox`): a round blob at 0.12 / 0.25,
  a square in the Canvas fallback. The look check (step 8) decides; a true square needs a `Panel` primitive, which
  `ReplaySymbolPrims` does not support.
- **Face corner radius.** `ICON_CORNER_PX - ICON_FACE_INSET_PX` = 1 UI px is below `GLOSSARY_MIN_FEATURE_PX` 2; in the
  glossary `HudSymbolsApplyFloor` grows the arcs about their centres and they stop meeting the lines. The look check
  or the glossary builder handles it (tune `ICON_FACE_INSET_PX` / `ICON_CORNER_PX`, or accept).

Code (`opus`, high):

1. Remove the flight hint line (SDD 61 4.2): the `DrawInfoBlock` flight branch, `mFlightHintsOrbitsOn/Off`,
   `GetFlightKeyHints`, `SOLHudFormat::FormatFlightKeyHints`, `HUD_HINT_ORBITS_ON/OFF_FORMAT`,
   `HUD_HINT_KEYS_FORMAT`; the map branch untouched; comments on the dodge code say "map hint lines".
2. `RebuildKeyHints` builds the key menu texts (`BuildEntryTexts`), converts them to cached `FText`s once and marks the
   widths dirty; the first `DrawHUD` after measures them once: 73 measurements (24 default keys, 24 current keys, 24
   labels, the orbit row's second label) with `FSlateFontMeasure` on the font's Slate info including the glow
   outline, as `Menu/SOLHudSymbolView.cpp` ~337-341 does, **not** `Canvas->StrLen` (it reads narrower than Slate
   draws, and Slate rounds scaled fonts to whole pixel sizes). Option: the 24 default key and 24 default label widths
   never change on a rebind, so measuring them once per HUD life cuts a rebind to 25 measurements.
3. Icon: `ESOLHudSymbol::KeyMenuIcon`, `SOLHudSymbols::AppendKeyMenuIcon` (shared builder), drawn after the date card
   at `IconRect(date card rect, s)` on the HUD layer in idle / hover / open look; its avoid box;
   `SetKeyMenuRects` after drawing (the feature goes live here). **Every drawn frame** hands the rects over: they carry
   a `GFrameCounter` stamp and the subsystem treats rects stamped more than one frame ago as "not drawn" (61b review,
   SDD 61 4.5 As built and 8), so a frame that draws the icon but skips the hand-over makes it unclickable. Hand the
   rects over only with a player ship (the pawn's tick stops updating the hover and the cursor without one, while
   `HandleFire` still runs; `DrawInfoBlock` runs before the HUD's `HasPlayerShip()` return; SDD 61 8). The rects
   are canvas px (= viewport px) as drawn, never Slate geometry.
   **Stays drawn (D15):** while the icon cannot be clicked (steering with a hidden cursor, free look) it is still
   drawn in its idle look, state unchanged. **Map hide rule (D18):** icon, card and rect hand-over are skipped while
   the jump map is open (plus the HUD's own hide rules: menus, warp, "Show flight HUD" off); `mKeyMenuState` is not
   touched, so the card is back as left; no map-specific key list.
4. Card: `ESOLHudCard::KeyMenu` and its `FSOLHoloMenuAnim` through `HudCardUpdate`; content through
   `BeginCardContent` (title, separator, caps, keys dim, labels, the live orbit row) laid out by `ComputeLayout`;
   `DrawCard`. No "click ? to close" note (D16). A wide rebound key text shrinks to fit its key cell (D20, never below
   the floor (`MIN_LABEL_PX_1080` x 720 / 1080) / native font px, C11; clipped to `KeyCells[i]` beyond). **Sound (D19):** reuse the info card's open cue: when the key card's
   `HudCardUpdate` reports an open (a `ToggleKeyMenu` that opens it), call
   `HoloMenu->PlayCue(ESOLHoloCue::Open, mCardNowS)`, the same call `DrawInfoCard` makes at `SOLFlightHud.cpp`
   ~3379-3383 (the radial uses it at ~3226). No cue on close, hover or the return from the map; no new assets. The cue
   gate's `GetCueRequestCount` / `GetCueAcceptedCount` on the holo menu subsystem count it for the tests and the smoke.
   A non-shipping verification setter opens and closes it for smokes.
5. Review every loop over `ESOLHudCard::Count` (card stats, smokes that expect each card drawn) for the fifth value.
6. Info card up (D8): `INFO_CARD_TOP_PX` 75 and its comment; `TargetZoomHudTest` `PanelClearance` info rows at gap
   14 (48 / 72 / 95 / 143 px; the 2 UI px floor's reason rewritten) and a pin of the 8 s relation to the TARGET card;
   `SOLTargetZoomHudSmoke` Layout step's info-card expectations; a dated "#61 moved the info card to 75" note in SDD 56
   4.2.
7. Tests and smokes: `HudFormatTest` `KeyHints` deleted (coverage moved to K3); `SOLMenuSmoke` ~968 rewritten to the
   key menu's Fire entry (`K`) through a HUD getter; `SOLRouteOverlaySmoke` ~155 made non-vacuous (SDD 61 section 8).
8. Look check: screenshots at 1920x1080 (closed and open through the setter, and a real click if the editor session
   allows) against the mockup; tune the "proposed" constants of SDD 61 4.10 and record the values in the SDD; delete
   the scratch shots.
9. Measure (SDD 61 section 7): `DrawHUD` open minus closed and closed against the old line, three-run medians, at
   1920x1080; record in the notes.

Text and docs (`sonnet`, medium, before the commit):

10. `SOLMenuText.h`: the "Key hints and notices" row rewritten (the contextual hints and the map hint lines), a new
    "Key card" row (Flight HUD tab, symbol `KeyMenuIcon`, covering `ESOLHudCard::KeyMenu`); `SOLGlossary.cpp`
    coverage; green `SOLTest.Glossary.*` and `HudSymbolsTest`.
11. `Tools\WritePlayerGuide.bat`: `Docs/PLAYER_GUIDE.md` and the `33-help-glossary-flight-hud*.png` pages regenerated
    (a page may be added); `SOLTest.PlayerGuide.UpToDate` green.
12. `Docs/GAME_MECHANICS.md` (SDD 61 section 11 lines and the new "Key card (#61)" row), SDD 8 Amendment 5,
    `Docs/TECH_DEBT.md` (~50 deleted, ~105 updated), `Docs/ToDo/centred-gui-layout.md` line, `Docs/ARCHITECTURE.md`
    (~53, 168, 307, 322: the hint line's mentions and the new `UI/SOLKeyMenu`; mermaid checked, say whether rendered).

Close the part:

13. Full suite; `-SOLSmokeTargetZoom -SOLZoomHud`, `-SOLSmokeHud`, `-SOLSmokeRouteOverlay`, `-SOLMenuSmoke`,
    `-SOLSmokeInteract` re-run; review (fresh `opus`, xhigh); fixes; full suite; commit (`Issue #61: Part 61c - key
    icon and card live, hint line removed, info card up, glossary and guide`).

### 61d: zoom panel gap back to 16 (D9)

Agent: `sonnet`, medium. After 61c (D8 first: gap 16 with the old info card position fails `PanelClearance`). Not
while a #56 part is mid-flight.

1. `PANEL_GAP_PX` 16 and every pin of SDD 61 4.7: `SOLConstants.h` (value, comment), `SOLTargetZoomMath.h` comment,
   `TargetZoomTest.cpp` `PanelLayout` rows ((1054, 228)-(1264, 438), (1317, 285)-(1580, 548), (1581, 342)-(1896, 657),
   (2108, 455)-(2528, 875), (3162, 683)-(3792, 1313)) and the constant pin, `TargetZoomHudTest.cpp` `PanelClearance`
   (info 46 / 69 / 91 / 137 px, TARGET floor 152.5 s), `SOLTargetZoomHudSmoke.cpp` `ZOOMHUD_TABLE` and Layout
   expectations.
2. Docs: contract 56 (constants table, Z9), SDD 56 (3.1 D1 note, 4.2 text, formula comment, table, 4.11 "As built"),
   plan 56 (a dated note): "gap returned to 16 under #61 (SDD 61 D9)"; SDD 61 4.7 confirms the numbers.
3. `Tools\RunTests.bat -Build -Filter SOLTest.TargetZoom`, then the full suite; `-SOLSmokeTargetZoom -SOLZoomHud` at
   its sizes; commit (`Issue #61: Part 61d - target zoom panel gap back to 16 UI px`). A number that disagrees with
   SDD 61 4.7 stops the part and is reported.

### 61e: the key menu smoke

Agent: `opus`, high.

1. `UI/SOLKeyMenuSmoke.{h,cpp}`, `SOL::CommandLine::SMOKE_KEY_MENU` (`-SOLSmokeKeyMenu`), started by the pawn: every
   step of SDD 61 section 9 at 1280x720, 1920x1080, 2560x1440, 3840x2160 (window size limit lifted), with the scripted
   cursor (`SetFlightCursorScripted(true)`) and real Fire presses; screenshots closed and open at 1920x1080 and
   3840x2160 kept for the user (the others deleted); menu-layer peak counts and the overlap figures logged. Added by
   D14-D20: **overlap report (D17)** of the open card against the top-centre autopilot / chase / route block and the
   one-time "controls changed" notice at the four sizes, especially 1280x720, reported in px (no dodge, TECH_DEBT if
   it shows in practice); **cue check (D19)** with `GetCueRequestCount(ESOLHoloCue::Open)` before and after each
   step (+1 on open, +0 on close, hover and map return); **map hide rule (D18)**: no icon or card with the map open, a
   press at its place does nothing, the card returns as left after the map closes; **stays-drawn (D15)**: while
   steering with a hidden cursor the icon is still drawn in its idle look and the open state is unchanged; card size
   re-measured against the real font (D16, within 1 UI px); a rebound wide key text shrinks within its key cell inside the fixed
   card (D20). **Real-press toggle (61b review):** assert that `ASOLFlightHud::IsKeyMenuOpen()` flips after a real
   Fire press at the icon (scripted cursor, the press through `HandleFire`, not a bus command sent by the smoke) and
   does not flip after a press elsewhere: until this smoke the toggle case in `HandleHudCommand`, the clears in
   `DrawHUD` and `EndPlay` and the `HandleFire` branch have no automated coverage (`SOLTest.HudEventBus.KeyMenuCommand`
   only checks the bus). With the HUD hidden by `showhud` (no `DrawHUD`), a press at the icon's place does nothing from
   the next frame on (the frame stamp).
2. `Docs/ARCHITECTURE.md` flag table (~482) and `Docs/GAME_MECHANICS.md` smoke list.
3. Full suite; review (fresh `opus`, xhigh); fixes (a fix to production code re-runs the 61c smokes); commit
   (`Issue #61: Part 61e - key menu smoke`).

### 61f: whole-ticket review, screenshots, close

1. Review (fresh `opus`, xhigh, report only): performance and style of the whole ticket against SDD 61,
   `Docs/STYLE_GUIDE.md` and `Docs/Research/UE_PERFORMANCE_GUIDELINES.md` (HUD hot path, `FText` handling, text and
   shape budgets, rect lifetime, click predicate, `EndPlay` / `Deinitialize` cleanup), briefed with the relevant
   TECH_DEBT items.
2. Fixes (`opus`, high), re-check against SDD 61, full suite, `-SOLSmokeKeyMenu` and the 61c re-run smokes.
3. Close (`sonnet`, low-medium): README gallery 2-3 shots (`Docs/Images/61-*`: closed icon, open card, info card moved
   up, at 1920x1080 and one at 3840x2160). Per D14 the 17 old screenshots that show the hint line are **left as dated
   history, not re-shot**; only the regenerated `33-help` pages change. The in-game text truth check, `STATUS.md` #61 to Done,
   SDD 61 and this plan closed, metrics; commit and push (`Issue #61: Part 61f - review fixes, gallery and close`).

## Risks (from SDD 61 section 8)

- Glow-text capacity (settled by `MENU_LAYER_MAX_TEXTS` 128; the smoke asserts zero drops), menu-layer shapes (peak
  logged, 448 fail line).
- Click eating: K7 / K8 and the smoke's four click checks plus the steering check.
- Stale rects when the HUD is hidden or not drawn: cleared at every `DrawHUD` start, set only when drawn, and stamped
  with `GFrameCounter` so a frame with no `DrawHUD` at all leaves them stale after one frame (61b review). The overlay
  icon hits have the same hazard (`TECH_DEBT.md`).
- The HUD does not see the cursor: hover and press live in the interaction subsystem; the HUD reads flags.
- Vacuous smoke checks: the route-overlay and menu smoke checks rewritten to fail when wrong.
- Overlap of the open card with the top-centre block and the controls notice at 1280x720 (D17: accepted, measured and reported by the smoke, TECH_DEBT if it shows).
- Commit coupling of enum values, glossary rows and the guide (61c), and the #56 timing above.

## Notes

- 2026-12-06 (61b, review fixes): fresh adversarial review, no blocker; fixes applied. (1) Key menu rects stamped with
  `GFrameCounter` in `SetKeyMenuRects` (`mKeyMenuRectsFrame`); `UpdateHover` and `ClassifyKeyMenuPress` treat them as
  absent when `GFrameCounter - stamp > 1` (pure `SOLKeyMenu::AreRectsFresh`, K13 `SOLTest.KeyMenu.RectsFresh`);
  overloads with an explicit frame for the tests; new `SOLTest.InteractMenus.KeyMenuStale`. The overlay icon hits'
  same hazard went to `TECH_DEBT.md` unchanged. (2) `SOLTest.HudEventBus.ToggleKeyMenu` replaced by the honest bus
  test `SOLTest.HudEventBus.KeyMenuCommand`; SDD 9 and 61e require the real-press `IsKeyMenuOpen()` check. (3) New
  `SOLTest.InteractMenus.KeyMenuRadialCancel` (radial cancelled inside `UpdateHover`, then the key icon hovers); the
  vacuous flag checks under "radial open" are annotated. (4) Wording "canvas px (= viewport px)", `EndPlay` also
  clears the icon hits, `HandleFire` / `Deinitialize` headers mention the key menu, SDD 4.1 / 4.5 / 4.8 / 4.9 / 6 /
  8 corrected, 61c told to hand the rects over every drawn frame and only with a player ship. Results:
  `SOLTest.InteractMenus` 36/36, full suite 2311/2311 (2308 + `KeyMenu.RectsFresh`, `InteractMenus.KeyMenuStale`,
  `.KeyMenuRadialCancel`; the bus test renamed, not added), `-SOLSmokeInteract` 18/18 at 1920x1080, settings MD5s
  unchanged. Next: commit (main session; `STATUS.md`, metrics and `graphify update .` left to it).

- 2026-12-06 (61b): plumbing built and inert (no rects handed over, so every press is `None`). `ESOLHudCommand::
  ToggleKeyMenu` toggles the HUD's `FSOLKeyMenuState mKeyMenuState`; `USOLInteractionSubsystem` stores the rects
  (`SetKeyMenuRects` / `ClearKeyMenuRects`, the latter also in `Deinitialize` and the HUD's `DrawHUD` start and
  `EndPlay`), computes the hover flags in `UpdateHover` with the C8 precedence and wraps `ClassifyPress` in
  `ClassifyKeyMenuPress`; `HandleFire` tests the key menu before `PressPrimary`; the menu layer is built by the new
  `ASOLFlightHud::MakeMenuLayer()` with `MaxTexts(MENU_LAYER_MAX_TEXTS)` (128). Deviations recorded in SDD 61 4.5 "As
  built in 61b" (the clear keeps the hover flags; the pawn's function is `UpdateInteraction`). Tests (test-after):
  `SOLTest.InteractMenus.KeyMenuHover`, `.KeyMenuPress`, `.KeyMenuClear` (bare subsystem, fake rects, a real radial
  opened on a dropped-target icon), `SOLTest.HudEventBus.ToggleKeyMenu` (renamed `KeyMenuCommand` by the review
  fixes), `SOLTest.HudShapeLayer.MenuLayerCapacities`
  (through `MakeMenuLayer`). Not unit-testable without a world, left to the 61e smoke: the HUD's own toggle handler,
  the `DrawHUD`-start clear and the pawn's `HandleFire` branch. Results: `SOLTest.KeyMenu` 12/12, full suite
  2308/2308; `-SOLSmokeInteract` 18/18 before and after. Next: review (fresh `opus` xhigh), fixes, commit (main
  session; `STATUS.md`, metrics and `graphify update .` left to it).

- 2026-12-06 (61a): the tests exist (`Source/SOLTest/Tests/KeyMenuTest.cpp`, 12 cases), the stubs are built
  (`UI/SOLKeyMenu.{h,cpp}`, `KEY_MENU_*` in `SOLMenuText.h`, `SOL::KeyMenu` constants, `AppendKeyMenuIcon` stub), the red
  run is recorded in the stubs report. Next: the implementation (step 4).

- 2026-12-06 (61a, review fixes): the implementation is green (`SOLTest.KeyMenu` 12/12, full suite 2303/2303); the
  fresh adversarial review found no blocker, and its fixes are applied: a `Text` primitive's B is its alignment
  ((0, 0) top-left by default, (0.5, 0.5) centre) and the icon's "?" is centre-aligned with its `UiScale`; K9 pins
  8 Line + 8 Arc outline primitives, 16 / 17 / 18 shapes, the arc radii, the glyph's anchor and invalid inputs; K4,
  K7 and K12 gained the bad-input cases, a literal content width (422.75 UI px) and an independent fit expectation
  with the exact fit == floor boundary; compile-time checks of the icon / row geometry, `ORBIT_ENTRY` and every
  entry's binding count (the runtime clamp removed); `ComputeLayout` resets its output in place; header notes and
  line wrapping. After the fixes: `SOLTest.KeyMenu` 12/12, full suite 2303/2303. The 61c traps the review
  found are listed under 61c; 61b holds `FSOLKeyMenuState` as the HUD member. Next: commit 61a (main session).

- 2026-12-06 (later): the user answered all open questions (a)-(g). Recorded as D14-D20 in SDD 61 and placed in the
  parts: 61a (K12 and the shrink rule, `MIN_LABEL_PX_1080` 10 px at 1080p = about 6.7 UI px, confirmed by the user on
  2026-12-06), 61c (open cue reuse, map hide rule, stays-drawn icon, no note), 61e (overlap
  report, cue counter, map hide check, stays-drawn check), 61f (the 17 old screenshots stay as dated history).

- 2026-12-06: drafted with SDD 61 from the user's D1-D13 and the approved mockups (placement P1, icon design (f),
  3 x 8 card). The mockups were scratch files of the grill-me session; their essentials for the chosen design (sizes,
  entry order, default labels and their sources, the P1 overlaps) are copied into SDD 61 sections 4.3, 4.4 and 8; the
  rejected placements P2-P7 are not carried over. Open questions (a)-(c) deferred by the user, (d)-(g) added while
  drafting. `STATUS.md`: #61 added to To do.

## Resume state (2026-12-06, written at a context pause)

- **Done:** grill-me finished (D1-D13), GitHub issue #61 created, SDD 61 and this plan written and committed. Parts
  56g, 56g-2a and 56g-2b of #56 are committed (HEAD at the pause: the commit that adds these docs; 56g-2b is
  `58ee5b6`). No #61 code exists yet.
- **Next step:**
  1. Done on 2026-12-06: answers recorded as D14-D20; next: run 61a tests-first (spec-only author) then continue per
     the plan.
- **Standing rules from this session:** tickets are created by Claude without asking (project rule added
  2026-12-06); every user question goes through the question tool; subagents never commit, the main session reviews
  (fresh opus xhigh), commits and pushes; pixel-LOD rule; no AI attribution in commits; settings MD5s
  (`SOLSettings.sav` 97CA05AE42FD3FC3CA23E4172D79027E, `GameUserSettings.ini` cbcf9b65bdecbe5440c883dc632e2dc5) must be
  restored after every smoke; the hardened smoke runners live in the session scratchpad
  (`...\scratchpad\g2b\run_smoke_h.ps1`, `run_tests_h.ps1`, `smokes_g2b.ps1`) and may be gone after a reboot: copy
  them to a durable folder or rebuild them from `Tools\RunTests.ps1` first.
- **Parked #56 items (not part of #61):** the zoom panel look (the corner ticks lack the HUD glow, the Earth picture
  is in full colour and should get a holographic treatment to some degree) is a follow-up part of #56 (name it 56g-3);
  ask the user for the default strength when it starts. #56 still has 56h-56n.
- **Uncommitted and not ours:** the user's own edits in `.mcp.json`, `CLAUDE.md` (plus the ticket rule added
  2026-12-06), `SOLTest.uproject`, `Docs/Images/33-help-*.png`, `graphify-out/`, and the untracked
  `Docs/Research/UILayouts/`: never commit them without asking.
