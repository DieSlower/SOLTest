<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Plan 61: HUD key menu (keyboard icon and key card)

**Issue:** [#61](https://github.com/DieSlower/SOLTest/issues/61) (Done in [`STATUS.md`](STATUS.md), closed 2026-12-09). SDD:
[`SDDs/61-hud-key-menu.md`](../SDDs/61-hud-key-menu.md); the test contract is SDD 61 section 5 (K1-K12; K13 added by the 61b review).
Status: **done (61a-61f built, closed 2026-12-09, D1-D27).** Drafted 2026-12-06 from the user's grill-me decisions D1-D13. **The open questions (a)-(g) were all
answered by the user on 2026-12-06 and are recorded as D14-D20 (SDD 61 section 3.1)**; none is open. The user also
confirmed `MIN_LABEL_PX_1080` = 10 (D20) on 2026-12-06.
**Persistence: none.** `SAVE_VERSION` 13 and `KEY_BINDING_LAYOUT_VERSION` 10 stay (D4, D7). A part that finds it
needs a saved value stops and reports; a schema change needs the user's approval.
**Timing against #56 (historical, written 2026-12-06, all parts are done):** #56 is in progress (56h-56n to do). Parts 61c (the info card constant D8 and its pins) and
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
   re-measured against the real font (D16, within 1 UI px; 61c review N6: at each size judge the drawn card width
   against the width measured at that size, within 1 UI px of the layout computed from those widths, since Slate
   rounds the font per size and the native widths differ between sizes); a rebound wide key text shrinks within its key cell inside the fixed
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

**CLOSE-OUT (2026-12-09): this plan is closed.** The design and the as-built record are in
[`SDDs/61-hud-key-menu.md`](../SDDs/61-hud-key-menu.md) (decisions D21-D27, sections 4.3, 4.3a, 4.5, 4.9, 4.12, 5, 7, 9).
What 61f shipped, on top of 61a-61e:
- the 24 UI px keyboard glyph icon (1 `RoundedOutline` stroke, 9 key dots, a space bar, a `RoundedPanel` fill when hovered
  or open, a connector snapped to a whole pixel when open; 11 / 12 / 13 shapes) replacing the keycap "?";
- two new HUD shape kinds in `M_SOLHudShape` (5 rounded panel, 6 rounded outline) with their carriers, an automation test
  guarding the asset against the script and the C++ constants (`SOLTest.HudShapes.MaterialAsset`);
- the hide rule: overlay icons and edge arrows centred under the open key card are hidden (`IsHiddenByCard`,
  `KeyCardRect`, `DrawOverlayIcons` after `DrawInfoBlock`);
- the icon halo scaled to the UI scale (`IconGlowFactor`, candidate B);
- the whole-ticket review and its fixes, the re-measure (1080p GPU +0.043 ms against 0.05, scoped CPU +0.016 ms against
  at most 0.02, XR-4 GPU +0.316 ms; the absolute closed figures (1080p P0 0.113 ms, XR-4 P0 0.619 ms, card open 0.939 ms, 78% of the one-eye ceiling) are in
  SDD 61 section 7), and the smoke at 190 asserted checks per run (47 per size x 4 + 2, final count after the two
  `CheckIconGlow` checks), plus K22 (`OverlayArrowSlotsUnderCard`) and K23 (`OverlayBodyIconsUnderCard`);
- the docs sync (ARCHITECTURE, GAME_MECHANICS, TECH_DEBT with the new follow-ups, STATUS to Done, SDD 21 and 37 amendments,
  VR_PERFORMANCE_TARGETS section 7).
The resume-state history below is kept as written.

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

- 2026-12-08 (61e review fix round, not committed): fresh adversarial review, no blocker; fixes applied to
  `UI/SOLKeyMenuSmoke.{h,cpp}`, `SOLConstants.h` (`SOL::KeyMenu::SMOKE_CARD_WIDTH_REFERENCE_PX` 461 /
  `SMOKE_CARD_WIDTH_BAND_PX` 15 / `SMOKE_CARD_HEIGHT_REFERENCE_PX` 173 / `SMOKE_CARD_HEIGHT_BAND_PX` 1 /
  `SMOKE_MENU_SHAPE_HEADROOM_DIVISOR` 8 / `SMOKE_TEXT_SCALE_TOLERANCE`), `Menu/SOLSettingsRules.cpp` (`SMOKE_KEY_MENU`
  moved into the `#if !UE_BUILD_SHIPPING` group) and its test list. Checks now 158 (39 per size): new
  `b-card-width-band` (461 +- 15 x 173 +- 1), `b-card-measured` (widths measured by the smoke with the Slate font
  service, drawn = that layout +0.00 at every size), `f-floor-key-clips` (RecenterStick on `ThumbMouseButton`, plain
  fit 0.310 / 0.298 / 0.305 / 0.299 under the floor 0.417 / 0.417 / 0.392 / 0.400, clipped to its cell exactly); the
  Fire shrink clip is judged against its key cell +- the outline shift (1 / 1 / 1 / 2 px), the map press asserts no
  fire, the second open asserts exactly one cue, TIMEOUT warnings name the step, the verdict prints the expected total,
  a run timeout or unfinished teardown restores the keys, settings, orbit lines (as at the start), notice, autopilot,
  target, info and card state; inline comments and named constants per the style guide. The destructor's
  `ApplyPending` was reviewed and kept (game-instance subsystem, weak-bound broadcast, guarded against a destroyed
  subsystem). D16 width spread stays an open question for the user (SDD 61 section 9). New `TECH_DEBT.md` entry:
  overlay icons and edge arrows draw over the open key card and the info / TARGET cards.
- 2026-12-08 (61e, not committed): `-SOLSmokeKeyMenu` built (`UI/SOLKeyMenuSmoke.{h,cpp}`, not in Shipping,
  `SOL::CommandLine::SMOKE_KEY_MENU`, started by the pawn, in `IsSmokeSlotRun` and its test, both pawn focus lists).
  One process walks all four sizes (`r.SetRes`, window size limit lifted), scripted cursor, real Fire presses through
  `HandleFire` (the hover flag always from the pawn's own tick, never a manual `UpdateHover`); 146 asserted checks
  (36 per size, set-up, run peak), verdict `SmokeKeyMenu: done, N passed, M failed (N/T checks passed)`. Production
  hooks (re-run smokes below): `ASOLFlightHud::ShowControlsNoticeForVerification` (non-shipping),
  `GetLastTopBlockRect`, `GetLastControlsNoticeRect` (read-only, the notice's rect kept per frame); pawn helper
  `IsKeyMenuSmokeRunning`. Results: 146/146 in four runs (two before and two after the final radial change; the
  card, overlap, fit and info numbers identical across runs). Measured:
  - Card, drawn = layout from that size's widths at every size: 454.00 / 460.33 / 471.00 / 467.33 x 173.00 UI px at
    720 / 1080 / 1440 / 2160 (mockup 461: -7.00 / -0.67 / +10.00 / +6.33); key font 16 / 16 / 17 / 16.67 px.
  - Overlaps of the open card (D17, reported): top-centre block (a Move To order to Earth; chase and route variants
    not measured) clear by 38.0 / 31.7 / 21.0 / 24.7 UI px;
    steering ring crosses by 57.7 / 63.4 / 73.1 / 69.8 UI px; controls notice overlaps by 58 UI px at every size
    (`TECH_DEBT.md` entry, with the width spread). Icon 6 UI px under the date card, card 264 UI px above the speed
    card, info card over the map 361 UI px clear of the map hints, info card 8.000 UI px under TARGET at every size.
  - Surface-lock line: date card +20 UI px, icon +20 UI px exactly. Wide key `ThumbMouseButton2` on Fire: fit 0.520 /
    0.500 / 0.506 / 0.500, drawn width = key cell width, clipped inside its cap, card unchanged.
  - Menu layer: the 11-action radial on Earth's icon, info, TARGET and key card open: 178 shapes / 78 texts at every
    size; run peak 178 shapes (fail line 448), 78 texts of 128, nothing dropped. (The radial is opened on Earth, not on
    the selected dropped target: from 1920x1080 up that target is no pointer hit, most likely because the overlay
    icons fade by raw device px; new `TECH_DEBT.md` entry, #22 code.)
  - Open cues: +1 on each open, +0 on close, hover, presses in or outside the card, steering presses, the map
    return, the hidden-HUD presses.
  Screenshots kept: `Saved/KeyMenuSmoke/KeyMenuSmoke_{Closed,Open,InfoUnderTarget}_{1920x1080,3840x2160}.png` (none
  taken at the other two sizes).
  Tests: `SOLTest.KeyMenu` 16/16, `SOLTest.SettingsRules` 52/52 (switch list extended), full suite 2317/2317 (one pass
  with a warning, `Npc.TunnelFarField.NoPopsAlong`). 61c re-run smokes after the hooks: `-SOLSmokeInteract` 21/21,
  `-SOLSmokeHud` 45/45, `-SOLSmokeRouteOverlay` 29/29 at 1080 and 720, zoom HUD 49/49 at 720 / 1080 / 1440 / 2160;
  settings MD5s restored after every run. Not exercised on screen: the D20 floor clip (the wide key's fit 0.50-0.52
  stays above the floor; K12 / K14 cover it). The map info card was opened with `Execute(Info)`, not the list menu.

- 2026-12-07 (61d, not committed): `PANEL_GAP_PX` 14 -> 16 with every pin of SDD 61 4.7 (`SOLConstants.h`,
  `SOLTargetZoomMath.h` header comment unchanged in wording as it names the constant only, `TargetZoomTest.cpp`
  `PanelLayout` rows and the constant pin, `TargetZoomHudTest.cpp` `PanelClearance`, the smoke's `ZOOMHUD_TABLE`; the
  Layout step has floors only, no hard-coded clearances) and the docs of #56 (contract, SDD 4.2 / 4.11 / 4.12 / 13,
  plan note). No disagreement with SDD 61 4.7. `SOLTest.TargetZoom` 48 / 48, full suite 2317 / 2317, zoom HUD smoke
  results in the report of the 61d agent.

- 2026-12-07 (61c review fixes, not committed): fresh adversarial review, no blocker. Fixed: (S1a) `STAT_SOL_HudKeyMenu`
  (`SOL_HudKeyMenu`, `STATGROUP_SOLHud`) around `DrawKeyMenu`; (S2) a shrunk key text (`KeyFit.Scale < 1`) is clipped
  too, to its key cell widened by the outline shift (`KeyTextClip(layout, entry, shift)`), K14 updated, the profile
  smoke's P7 asserts zero clipped key texts at the default keys (`m-key-unclipped`); (S3) `GAME_MECHANICS.md` key card
  row (click in the card swallowed, shrink then clip, `ICON_GLYPH_INTENSITY` 1.0, `CONNECTOR_PX` 6, `CAP_INTENSITY`
  0.18, `SEPARATOR_INTENSITY` 0.3, `ICON_HIT_SLACK_PX` 6) and "Five blocks", the glossary row text shortened into two
  sentences, guide regenerated (`-NoCrops`, page count unchanged); (S4) `-SOLSmokeInteract` asserts the real press:
  `s-key-press-opens` (+1 cue), `t-key-press-closes` (second real press on the icon, +0), `u-key-press-elsewhere` (no
  toggle, +0), the setter no longer used there; (N1) widths and `ComputeLayout` only while the card is open or
  animating; (N2) the cue arm moves to `mIsKeyMenuCueDue` at each `DrawHUD` start (dropped by any hidden path) and the
  cue needs a continuous card (pure `IsCardContinuous`, `ShouldPlayOpenCue`, K15 `SOLTest.KeyMenu.OpenCue`); (N4)
  fixed, not recorded as debt: `USOLHudSymbolView::SetGlowScale` marks the view for a rebuild when the text outline
  turns on or off, and the Help page gives the glow scale before `UpdateBatch`; (N7) stale texts; (N8) K9 pins the
  glyph intensity in all three states; (N9) comments and 120-column wraps. Accepted as is: N3, N5, N6 (instruction
  added to 61e), N10.
  - **S1 measured** (profile, P7 vs P0, medians; table in SDD 61 section 7):
    - CPU at 1920x1080, two figures, and which one the 0.02 ms gate uses is the user's call:
      - The scoped `STAT_SOL_HudKeyMenu` gives +0.016 ms (0.005 closed, 0.021 open), under the gate.
      - The whole `HUD Time` paired delta gives +0.027 ms (five runs, +0.005 to +0.053), over the gate.
    - gpu_ui delta, five runs at 1920x1080: +0.043 ms, under the 0.05 GPU gate.
    - gpu_ui delta at other sizes:
      - 1280x720: +0.028
      - 2560x1440: +0.071
      - 3840x2160: +0.118 (three runs)
      - 3840x3744, XR-4 one eye: +0.321 (two runs)
      - 7680x3744, XR-4 two eyes side by side, the `2eyes` configuration of `VR_PERFORMANCE_TARGETS.md`: +0.294 (one run)
    - 51 UI draws open vs 45 closed.
    - No key text clipped at any size.
  - **Open finding: the profile FAILs at 1280x720.** The three runs fail against the pre-#42 baseline, and the cause
    is not isolated:
    - The verdicts were 1 PASS / 4 FAIL, 1 / 4 and 1 / 4.
    - P1-P3 went over the 0.1 ms CPU budget in all three runs (+0.10 to +0.33 ms). P0 failed once and P4 passed once.
      P4 `cpu_hud` was 1.18 ms in one run, an outlier (0.78 and 0.74 in the others).
    - The GPU deltas stayed under budget (+0.03 to +0.05).
    - The #56 plan recorded 5 PASS at 720, so it has got worse since then.
    - The key card is not the cause: `STAT_SOL_HudKeyMenu` reads 0.005-0.007 ms in P1-P3, the same as P0.
    - At 1920x1080, P1-P4 match the 61c look-fix runs from before the review (P1 `cpu_total` 0.364-0.413 then,
      0.384-0.415 now; GPU unchanged).
    - A 720 baseline at HEAD was not taken, because it would need the dirty tree switched.
  - The 7680 run gave P1-P4 `valid=no` with info_lines=0. Its frames took 50-100 ms, so the 10 s info card lapsed
    between the smoke's re-pins.
- **Tuned look values, awaiting the user's look (S5; not changed by the review):** `ICON_HOVER_FILL` 0.05 (proposed
  0.12), `ICON_OPEN_FILL` 0.15 (proposed 0.25), `ICON_GLYPH_INTENSITY` 1.0 (new; the "?" used the line intensity, 0.7
  idle), `CONNECTOR_PX` 6 = the whole `ICON_GAP_PX` gap (proposed 3), `CAP_INTENSITY` 0.18 (proposed 0.35),
  `SEPARATOR_INTENSITY` 0.3 (new; the title line used `CAP_INTENSITY` 0.35, at `TITLE_ROW_PX - CAP_PAD_PX`, now midway
  between the title's line and the first caps). The main session shows the user the screenshots.

- 2026-12-06 (61c look fixes, not committed): root cause of the "HUD text draws 2-3 px right": Slate shifts an
  outlined text's glyphs right by round(outline x font scale) and `FSlateFontMeasure`'s width holds no outline (SDD 61
  4.11). Fixed key-menu locally (`SOLHudShapeMath::TextOutlineShiftPx`, `SOLKeyMenu::KeyTextDrawX`, the "?" in
  `DrawGlyph` and the glossary view); no existing HUD text moved. Clip only at the D20 floor, to the key cell
  (`SOLKeyMenu::KeyTextClip`). Look constants tuned (SDD 61 4.10, K11 pins), separator midway, new K14
  `SOLTest.KeyMenu.KeyTextDraw`. Card still 460.33 x 173.00 UI px. Measured at 1920x1080 (interact smoke screenshot):
  "Space" ink 6 / 5 px from its cap lines, "Home" 23 / 23 px, centred vertically within 1 px. Profile (three runs,
  medians, P7 vs P0; five runs): gpu_ui 0.154 vs 0.111 (**+0.043 ms, gate 0.05 met**), UI draws 51 vs 45 (was 123);
  cpu_hud 0.173 vs 0.153 (+0.020, at the 0.02 gate; P0 itself spread 0.148-0.179, the per-run paired deltas -0.011
  to +0.025, median +0.010). Smokes: interact 18/18, `-SOLSmokeHud` 45/45, zoom HUD 1080 49/49, profile 15/15 x 5,
  `-SOLSmokeHoloMenu` 87/87 (two earlier runs failed 15 and 4 mouse-hover checks while the real cursor sat over the
  game window's screen; parked on another monitor it passed). Remaining for 61c: items 10-12 (text, guide, docs),
  review, commit.

- 2026-12-06 (61c code, items 1-9 done, not committed; items 10-12 text / guide / docs are the next agent's): the
  flight hint line, `FormatFlightKeyHints`, `GetFlightKeyHints` and the `HUD_HINT_ORBITS_*` / `HUD_HINT_KEYS_FORMAT`
  texts are gone (`HudFormatTest` `KeyHints` became `MapKeyHints`, the map line's coverage kept); the icon, the card,
  the rect hand-over (every drawn frame, only with a player ship) and the D19 cue (armed by the opening toggle) are
  live; `INFO_CARD_TOP_PX` 75 with its `PanelClearance` rows (48 / 72 / 95 / 143 px) and an 8 s pin, and an
  info-under-TARGET check in the zoom HUD smoke's Layout step. As built and deviations: SDD 61 4.11 (key texts clipped
  to their keycap, not the key cell; widths re-measured on a UI scale change; Box fill kept; glossary keycap corners
  floored). Look check: 1920x1080 screenshots from `-SOLSmokeInteract` (new look-only steps KeyHover / KeyOpen
  through `SetKeyMenuOpenForVerification`, no new check); the drawn card measures 460.33 x 173.00 UI px (D16: within
  1 UI px of 461 x 173); proposed constants kept as proposed, pending the user's look. A real Fire press on the icon
  opened the card, open cue +1 on open and +0 on close, 107 menu-layer shapes and 49 texts with the card open, nothing
  dropped (interact smoke log lines). The profile smoke now has 8 passes (P7 added). Profile (`-SOLSmokeHoloMenuProfile` at 1920x1080, new pass
  P7 = P0 with the key card open; three runs, medians): baseline at HEAD `ac3d719` P0 cpu_hud 0.146 ms, cpu_total
  0.293, gpu_ui 0.117, 45 UI draws; 61c P0 (icon closed) cpu_hud 0.146 (+0.000, within noise), cpu_total 0.285,
  gpu_ui 0.111, 45 draws; P7 (card open) cpu_hud 0.157 (open minus closed **+0.011 ms**, gate 0.02 met), cpu_total
  0.344 (+0.059 with Slate), gpu_ui 0.173 (**+0.062 ms, over the proposed 0.05 GPU gate**), 123 UI draws (+78: each
  clipped key text, shadow and text, is its own Slate clip state). The GPU miss goes to the user (options: clip only
  a key text that overflows its cap, or accept). Tests: full suite 2315 with only `SOLTest.Glossary.CoversHudCards`
  failing (expected until the "Key card" glossary row exists). Smokes: zoom HUD 49/49 at 720 / 1080 / 1440 / 2160,
  `-SOLSmokeHud` 45/45, `-SOLSmokeRouteOverlay` 29/29 at 1080 and 720 (non-vacuous marker check), `-SOLSmokeHoloMenu`
  87/87 (the "all cards" checks count the four scripted cards), `-SOLSmokeInteract` 18/18, `-SOLMenuSmoke=all` 47/50
  (the 3 known stale checks of `TECH_DEBT.md`; the rewritten key card Fire check passes), profile 15/15 x 3; settings
  MD5s restored after every run.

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

## Resume state (2026-12-07, written while 61c awaits one verdict)

- **Done:** grill-me (D1-D20), issue #61, SDD and plan. Part **61a committed** (`1b9e356`), part **61b committed**
  (`ac3d719`). Part **61c is committed** (the commit after `ac3d719`, see `git log`: code, tests, glossary row, docs,
  regenerated guide; full suite 2317/2317 and the 61c smokes passed per the fix agent's report).
- **Resolved 2026-12-07 before the 61c commit:** the HUD profile smoke at 1280x720 fails P1-P3 (dcpu +0.10 to +0.16 ms
  against the 0.1 ms budget) on the 61c tree AND on HEAD `ac3d719` (three quiet runs each, worktree build): the 2026-11-04
  baseline is stale, not a 61c regression; recorded in `Docs/TECH_DEBT.md` (the holo profile entry). The CPU gate for the open card at 1080 is accepted on the key card's own scoped cost (+0.016 ms against 0.02;
  the whole-DrawHUD paired delta +0.027 is within noise); GPU open-vs-closed +0.043 ms at 1080, +0.118 at 2160, +0.321 at
  XR-4 one eye (record only, VR work is deferred).
- **61c commit rules (user answers 2026-12-07):** stage the part's own files plus `Docs/PLAYER_GUIDE.md` and ONLY the
  regenerated `Docs/Images/33-help-glossary-flight-hud*.png` pages (base, -2 to -7); every other `33-help-*.png` stays
  unstaged. `PLAYER_GUIDE_TAB_PAGES` is now `{ 2, 7, 3, 6, 3 }` (the user approved this edit). Refresh `STATUS.md`
  (#61 row) and run `Tools\UpdateMetrics.bat` before the commit; commit message `Issue #61: Part 61c - ...`, no AI
  attribution. Show the user the idle, hover and open icon looks (tuned values awaiting their look: `ICON_GLYPH_INTENSITY`
  1.0, connector the whole 6 UI px gap, fills 0.05 / 0.15, `CAP_INTENSITY` 0.18, `SEPARATOR_INTENSITY` 0.3); the
  crops were sent once on 2026-12-07 and the user has not commented.
- **Next step:**
  1. (done) 720 profile verdict resolved, 61c committed and pushed.
  2. (done 2026-12-08) 61d: zoom panel gap back to 16 with every #56 pin; `SOLTest.TargetZoom` 48/48, full suite
     2317/2317, zoom HUD smoke 49/49 at 720 / 1080 / 1440 / 2160 / 900; committed and pushed.
  3. (done 2026-12-08) 61e: `-SOLSmokeKeyMenu` built, reviewed (fresh opus xhigh, no blocker) and fixed; 158/158 twice
     (39 checks x 4 sizes + 2), `SOLTest.KeyMenu` 16/16, `SettingsRules` 52/52, full suite 2317; committed and pushed.
     **Open questions for the user, to ask at the 61f look check:** (a) D16 card width: drawn 454.00 / 460.33 / 471.00 /
     467.33 UI px at 720 / 1080 / 1440 / 2160 against the approved 461 (height 173.00 everywhere), because Slate rounds
     the Small font per size; accept (recommended) or fix; (b) overlay icons and edge arrows draw OVER the open key card
     and the info / TARGET cards (TECH_DEBT entry): skip icons inside the drawn card rects? (c) the tuned icon look
     values (see the 61c commit rules above); (d) the open card is crossed by the steering ring (57.7-73.1 UI px) and
     the "controls changed" notice (58 UI px): reported only, per D17.
  4. 61f (whole-ticket review, 2-3 gallery shots from `Saved\KeyMenuSmoke\` or a cleaner frame, close).
     **STATE 2026-12-09 (work paused at the user's request: "Stop work, we need to update"; nothing is running):**
     - HEAD `6ce374c` (61e) pushed. The whole-ticket review (fresh opus xhigh, report only, 5a1b69d..6ce374c) is DONE:
       **no blocker**. Its findings are NOT yet applied (no code touched since 61e):
       1. (important) SDD 61 lines 11-13 and section 12 say "no open questions": list the open items instead (the D16
          width, now answered; the CPU gate question: scoped stat +0.016 ms under the 0.02 gate, `HUD Time` +0.027 over
          it, the user has not been asked: ask it). Add the CPU gate question to the 61f list.
       2. (important) SDD 4.4 and 7 "Rebind" bullet still say widths are measured "the first DrawHUD after a rebuild,
          off the hot path": as built they are lazy (`UpdateKeyMenuWidths`, 74 `FSlateFontMeasure` calls on the frame the
          card opens after a rebind or resize, and every frame while a resize changes `mUiScale` with the card open).
          Measure or state that frame's cost and the Slate draw-window delta (`STAT_SlateDrawWindowTime` is captured by
          the profile smoke, not reported in SDD 7); explain the 45 -> 51 UI draws (+6 not from clip states).
       3. (important) The Help glossary row, `PLAYER_GUIDE.md:160` and `GAME_MECHANICS.md:49` say a click on the icon or
          card "never fires": soften (first-tick rule, 0.2 s close fade C7, the toggle is the Fire binding, not LMB) and
          regenerate the guide in the same commit (`PlayerGuide.UpToDate`, flight-hud pages only).
       4. (nits) K11 `KeyMenuTest.cpp` ~1593-1642: stale "proposed" labels, three asserts restate static_asserts; no
          automation test for `GlowArc`/`DrawGlyph`/the toggle branch (smoke-only, state it); D20 floor: `KeyFontPx` includes
          the outline (about 16 not 15), so the 10 px floor reads about 9.4 px of face line height (measure with outline 0 or
          say 10 px includes the outline); no vertical-fit assert at 900/1200/1800/4320 (`ROW_PX` 17 vs native 16-17);
          half-pixel outline shift at non-100% DPI (smokes ran at 100% only); TECH_DEBT overlay-icon entry: add that a
          press on an icon under the card does nothing (C8); SDD 4.10 lists proposed and tuned values together (mark
          which is current); lines over 120 columns: `TargetZoomHudTest.cpp:274` (142), `HudEventBusTest.cpp:234`,
          `InteractMenusTest.cpp:1753`, `SOLKeyMenuSmoke.cpp:1120` (121); smoke restore sets default keys not the keys
          found at start (`SOLKeyMenuSmoke.cpp:281`); ARCHITECTURE section 3 frame order omits the rect hand-over; one
          line comparing the XR-4 +0.321 ms with `VR_PERFORMANCE_TARGETS.md` section 7's provisional holo-menu ceiling.
     - **User answers 2026-12-09:** (a) card width: **accept the spread** (454.00 / 460.33 / 471.00 / 467.33 UI px,
       height 173.00; record it as decided in SDD 9, remove the open-question marking, keep the band check). (b) overlay
       icons over the card: the user said "Not sure what you mean, give me more visual examples": three screenshots
       were sent 2026-12-09; the question is STILL OPEN, ask it again with the pictures in view (options: hide icons
       under the open key card only / under every HUD card / leave as debt). (c) icon: the user's 2026-12-06 answer on
       the glyph sheet (`...\scratchpad\hud_hint_menu\glyphs.png` of session ca7076ee, 8a "Icon design") was "F" = the
       keycap "?" (row f), but on 2026-12-09 they wrote "The brightness looks good, but we picked the keyboard icon,
       not the ?" (row d is the keyboard glyph). **Conflict, STILL OPEN: ask which icon they want (the sheet was
       re-sent 2026-12-09).** If the keyboard glyph (d) is wanted it is a change of 61c's `AppendKeyMenuIcon`
       (`UI/SOLHudSymbols.cpp`), `ICON_*` constants, K9, the glossary symbol and `KEY_MENU_ICON_GLYPH`, the guide
       pages, smokes' icon-rect checks (the icon rect and hit rect stay 18 UI px), then the review fix list above.
       Brightness values are approved as they are.
     - **FINAL ANSWERS (user, 2026-12-09, second question batch, then "pause work"):** (c) **ICON = the keyboard glyph,
       row (d)** (rounded key block with key dots and a space bar, 18 UI px, same idle 0.7 / hover / open look and the
       approved brightness values; the keycap "?" (f) is replaced; the glossary row, symbol, guide pages, K9 and icon
       smoke checks follow it); (b) **hide the overlay icons whose centre lies inside the OPEN key card while it is
       open** (key card only; info, TARGET and radial untouched; a small change in `SOLOverlayIconLayer` / the HUD's card
       rect hand-over; add a test and a key menu smoke check, update the TECH_DEBT overlay entry); CPU limit: **the
       card's own scoped timer counts** (+0.016 ms against 0.02: accepted; record it as decided in SDD 7 and remove it
       from the open items). The earlier "STILL OPEN" notes in this block are therefore answered.
     - **The user said "continue the work" later on 2026-12-09: 61f is running** (step 1: test author subagent for the
       keyboard glyph, hide-under-card rule and the review's test nits; then implementation, smokes with a GPU
       re-measure of the keyboard glyph, a fresh opus xhigh review of the 61f delta, one docs pass, gallery, close).
     - **61f progress 2026-12-09 (all uncommitted in the working tree):** step 1 tests (K9, K11, K16-K19, glossary), step 2
       implementation (keyboard glyph 18 UI px, `SOLKeyMenu::IsHiddenByCard`, `FSOLOverlayIconFrame::KeyCardRect`,
       `DrawOverlayIcons` moved after `DrawInfoBlock` so the rect arrives the same frame), step 3 smokes (182 checks per
       full run, hide-under-card steps, 1280x720 shots added) and perf re-measure (1080p GPU +0.044 ms vs 0.05, scoped CPU
       +0.016 ms vs 0.02, XR-4 +0.324 ms: gates met). Full suite: only `PlayerGuide.UpToDate` fails (docs pass).
       Smoke flakes seen: one 1280x720 key menu run (real mouse pattern) and one XR-4 profile run (`b-target` after P7;
       a link to the hide rule not ruled out): investigate in the next verification step.
       Found, not ours to fix now: `DropTarget` called directly lands sideways from the aim at short range (40-690 px at
       10 km), probably a one-frame position mismatch (`SOLInteractionSubsystem.cpp:96` has the same call): TECH_DEBT.
     - **USER ANSWER 2026-12-09 on the icon look (after the 720p / 1080p / 4K crops): "Do option A, and you can make the
       icon a bit larger, try 24px".** Option A = fix all three: (1) 720p dot legibility (bigger dots, more row spacing,
       taller body), (2) hover/open fill as a rounded panel (no corner notches at 4K), (3) connector snapped to the body's
       pixel column (no 1 px jog at 1080p). Icon square 18 -> **24 UI px** (try it, look-check at 720/1080/4K; the hit
       slack stays 6 UI px each side; brightness as approved). Then tests, smokes and perf are redone.
     - **STATE after the 24 px redo (2026-12-09, all still uncommitted in the working tree, unit tests green except
       `PlayerGuide.UpToDate`):** 24 px keyboard glyph (body 24 x 18, corner 4, 9 dots radius 1.0 pitch 4, space bar,
       pixel-snapped connector), hover/open fill = ONE `RoundedPanel` (new shape kind 5 in the regenerated
       `Content/SOL/UI/M_SOLHudShape.uasset`, `AddRoundedPanel`, corner in `MaterialTexCoords` as (corner, 0), 1 px edge,
       the Panel's scanlines and flicker per the user; `ICON_FILL_COVERAGE` 1.0 with Intensity = `ICON_*_FILL`),
       `ESOLHudPrimKind::RoundedPanel` (corner in `RadiusPx`) with both replay paths. Verified: key menu smoke 182/182 x 3
       (real cursor parked on a second monitor), shader no compile errors in `-game` logs (a fresh-vs-DDC compile is not
       distinguishable), XR-4 profile flake did not recur in 4 runs (hide rule cannot cause it: the card rect is invalid
       every frame it is not open), perf 1080p GPU +0.041 (gate 0.05), scoped CPU +0.018 (gate 0.02, worst run exactly
       0.020: the gate reads "at most 0.02" in SDD 7, say so), XR-4 GPU +0.307, `SlateDrawWindowTime` +0.074 (1080p).
     - **USER ANSWERS 2026-12-09, look round 2 (after the 24 px crops):** (1) outline defect (1 px side step at 4K idle,
       faint halo seam at 1080p hover/open, join hot pixels at 4K, from 4 lines + 4 arcs): **fix it with a one-stroke
       rounded outline**; (2) idle/hover/open too alike at 1280x720 (mean body brightness 194 / 209 / 223 of 255; at 4K
       72 / 144 / 183, the halo floods the 24 px body): **"scale the halo to the icon at small sizes"**.
     - **Plan for round 2 (design checked with the advisor):** (0) EXPERIMENT FIRST: `g` scales the halo's WEIGHT only, it
       cannot shrink its reach, and the core falloff is already at its cap, so wrap the icon replay temporarily in
       `SetGlowOverride(0)` and measure 720p idle/hover/open interior (background pixels, not dots); if the states still
       do not separate with the halo fully off, the flood is not the halo: take the numbers back to the user, do not build the
       factor. (1) Land the outline FIRST: new shape kind 6 `RoundedOutline` (glow-lit stroke along a rounded rect,
       the Line kind's core/halo law, carrier `MaterialTexCoords` = (corner, glowScale), glowScale 0 = the material's glow;
       the shader decodes it per kind because the generic path reads x as the glow and y as a flag; check the `EncodeKind` /
       `DecodeKind` kind-id clamp and the 8192 size range); icon body = ONE `ESOLHudPrimKind::RoundedOutline` prim
       (corner in `RadiusPx`, floored by `minCornerPx`, the fill radius equals it); counts become 11 / 12 / 13 (outline + 9 dots
       + bar, + fill, + connector); the glossary test's "18 primitives" and "arc ends meet line ends" asserts go; interior
       brightness will DROP at every size (8 shapes' halos become one), re-measure 720 / 1080 / 4K and tell the user the idle
       interior got dimmer. (2) THEN the halo: a pure `SOLKeyMenu::IconGlowFactor(uiScale)` (1.0 at 1080p and above, monotone,
       clamped; no behaviour below scale 1.0, only 720p-4K is supported), applied by the HUD around the icon replay through
       the batch glow override (base `g` = the HUD's own glow scale x factor); tests pin only the function's SHAPE until the
       user picks tuned numbers; the verifier shoots 2-3 factor values in one pass and the user picks from one sheet.
       (3) Then: fresh opus xhigh review of the whole 61f delta (incl. the material asset and the draw-order move), one docs
       pass (guide regenerate, SDD, ARCHITECTURE, TECH_DEBT: outline/DropTarget placement note, glow debt), gallery, close.
     - **VERIFICATION 3 DONE + USER ANSWERS 2026-12-09 (round 2 closed):** smoke 182/182 on 8 of 8 runs, no shader errors in
       the `-game` logs, one-stroke outline clean, perf gates met (1080p GPU +0.043, scoped CPU +0.016, XR-4 GPU +0.316,
       full suite 2335/2336 with only `PlayerGuide.UpToDate` red). User picked halo **B** (`ICON_GLOW_FULL_SCALE` 3.0,
       `ICON_GLOW_MIN_FACTOR` 0.2, i.e. the current constants, factor 0.33 at 720p, 0.5 at 1080p, 1.0 at 4K) and chose to
       **keep the material's row jitter** on the icon (the 1 px steps are SDD 21's designed jitter; gallery frames are picked
       without a visible jitter row). The one-stroke outline did NOT dim the idle interior at 720p (204 / 215 / 227 with no
       scaling): the separation comes from the halo factor alone (B: 106 / 162 / 204 at 720p, 96 / 155 / 198 at 1080p,
       89 / 151 / 197 at 4K). Next: fresh opus xhigh review of the whole 61f delta, docs pass, gallery, commit.
     - **User direction 2026-12-09: when #61 is closed and pushed, STOP development and go to #24** (the 120 Limit Theory
       features, decisions with the user), **then a review of how the project is done and where it is going; the repo
       might become private.** No other roadmap ticket is started after #61.
     - After the answers (when the user says continue): apply the review fixes (opus high agent, SDD/doc edits by a sonnet agent), gallery shots
       (`Docs/Images/61-*`: closed icon, open card, info card moved up at 1920x1080 and one at 3840x2160; sources in
       `Saved\KeyMenuSmoke\*.png`, six files, from the 61e smoke; the shots show the overlay icons over the card, so
       take them after the question (b) is settled), STATUS #61 to Done, SDD/plan closed, metrics, commit and push
       `Issue #61: Part 61f - review fixes, gallery and close`.
     - Weekly usage on 2026-12-09 01:00 UTC: 1% (the window reset 2026-12-08 10:00 UTC; next reset 2026-12-15 10:00 UTC);
       the user's temporary 90% pause allowance applied to the previous window; the standing 70% pause rule applies.
     The user raised the weekly pause point from 70% to **90%** on 2026-12-08 ("you can work this week to 90%"); the
     current weekly window resets at 2026-12-08 10:00 UTC (epoch 1796724000), so the new window starts near 0%.
  (the old step 2 text follows, kept for the 61e / 61f wording:) 61e (`-SOLSmokeKeyMenu`, opus high, with the instructions in
     the plan notes: asserted real-press checks, card width judged per size against the width measured at that size),
     then 61f (whole-ticket review, 2-3 gallery shots, close).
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
