<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# SDD 61: HUD key menu (keycap icon and key card replace the key-hint line)

**Issue:** [#61](https://github.com/DieSlower/SOLTest/issues/61) (created 2026-12-06). Plan:
[`Plans/61-hud-key-menu-plan.md`](../Plans/61-hud-key-menu-plan.md). Related: #56 (target zoom overlay: this ticket
moves the info card up and returns its panel gap `PANEL_GAP_PX` to 16), #60 (UI rework umbrella, later placement work).
Builds on SDD 8 (HUD, Amendment 4: scale = viewport height / 720), SDD 21 / 37 (glow renderer, HUD glow), SDD 22
(interaction menus, flight cursor, info card), SDD 33 (HUD symbols, Help glossary, player guide), SDD 42 (hologram
cards D15, cues D21), SDD 56 4.2 (zoom panel geometry).
**Status: drafted 2026-12-06 from the user's grill-me decisions D1-D13 (section 3.1). The open questions (a)-(g) were
all answered by the user on 2026-12-06 and are recorded as D14-D20 (section 3.1); section 12 keeps a short resolved
trail. No open questions remain.**
**Persistence: none.** No settings field, no save field, no new key binding (D4, D7): `SOL::Settings::SAVE_VERSION`
stays **13**, `KEY_BINDING_LAYOUT_VERSION` stays **10**. The card's open state is transient (section 10).

**Pixel rule (project docs, user rule 2026-11-21), repeated for every part:** every size, gap and threshold here is
in UI px (px at the 720 px reference canvas, times s = viewport height / 720, no cap, no floor), never a distance or
a count. Fixed capacities (text lists, shape batches) are hard resource limits, reported when they bind.

## 1. Problem

The flight HUD draws one long dim line of 13 key hints under the top-left date and anchor card
(`ASOLFlightHud::DrawInfoBlock`, `SOLHudFormat::FormatFlightKeyHints`): `ORBITS OFF (Alt+O)   F3 speed panel   ...
V resume`, at x = 16 s, y = 84 s (104 s with the surface-lock line), small font. It is always on screen, it is cut off
at 1000 px wide (`TECH_DEBT.md`), it crosses the steering ring, it pushes the autopilot block, the Sun-safety line and
the route marker down at 1280x720, and the info card had to sit low (120 s) to clear it, which in turn forced the
target zoom panel's gap down to 14 (SDD 56 4.2). It also lists only 13 of the keys a new player needs. Issue #61
replaces it with a small keycap icon that opens a compact card of 24 live key bindings on click, and moves the info
card up into the freed space.

## 2. Goals and non-goals

**Goals**

- The flight branch's key-hint line is gone; everything placed against it returns to its no-hint place (D2).
- A keycap "?" icon at the left margin under the date card, following that card's bottom edge (D3).
- A left click on the icon (free cursor only) opens a 3 x 8 key card below it; a second click closes it; clicks on
  the open card never fire the guns; clicks elsewhere work as before (D4).
- The card shows 24 entries read live from the key bindings, including the orbit-lines ON / OFF state (D5, D6).
- Closed at the start of every session, no persistence (D7).
- The info card moves up to 8 UI px under the TARGET card (D8); the zoom panel gap returns to 16 UI px (D9).
- The Help glossary, `GAME_MECHANICS.md`, the player guide and the docs tell the truth about it (D11, D13).
- Pure parts tested first by a separate author, smokes with real screenshots at 1920x1080 and 3840x2160 (D12).

**Non-goals (D10)**

- The centred / super-wide layout (`Docs/ToDo/centred-gui-layout.md`), the jump map's own hint lines (kept
  unchanged), the UMG menus, scaling of strokes and the glow pad.
- A key binding or Esc handling for the card (D4).
- VR (deferred until after procedural terrain; GPU cost at 4K and the XR-4 eye is recorded only).

## 3. Decisions

### 3.1 User decisions (grill-me, 2026-12-06)

| # | Decision (the user's intent) | Rationale | Where |
|---|---|---|---|
| D1 | A **new ticket #61**, not part of #56 | The hint line, the icon and the card are their own feature; #56 only gains the freed space | - |
| D2 | **Remove the flight key-hint line** (the `FormatFlightKeyHints` output drawn at `SOLFlightHud.cpp` ~1817-1818: 13 hints plus the `ORBITS ON/OFF (Alt+O)` prefix). The **map branch** sharing `ESOLHudLine::Hints` (map hints and the pick hints, ~1802-1815) **stays untouched**. The contextual hints stay (surface-lock hint, `PAUSED` / `V resume`, `Hold Space to steer`, `TARGET none (T)`, the Attack hint). Everything positioned against `mLastHintsRect` (lane-label and merge-fallback avoid box, the Sun-safety line top, the AUTOPILOT / chase block moving from 64 s to the hint bottom + 16 s, the route marker below the hint + 2 s) returns to its no-hint position in flight; the map hints keep the same logic. `TECH_DEBT.md` "key-hints line cut off at 1000 px" is fixed by the removal and deleted | An always-on line of 13 hints is clutter for a player who knows the keys and incomplete for one who does not | 4.2 |
| D3 | **Icon:** design (f), the **keycap question mark** (a rounded square with an inner keycap face and a "?"), **18 UI px** across (27 px at 1080p), a thin holographic cyan line with glow like the other HUD marks; **idle 0.7** brightness, **hover** brighter with a faint fill, **open** brighter fill plus a short connector tick toward the card. **Placement P1:** the left margin directly under the date / anchor card, following the card's bottom edge (it moves down 20 s when the surface-lock line appears, as the old line did); the card **opens downward** below the icon. The user: *"Let's do P1, we might move it in the future"*, so the anchor rule lives in **one place**. Sizes are s = viewport height / 720, no cap, no floor (SDD 8 Amendment 4, `SOLHoloMenu::UiScaleForHeight`). The icon **stays drawn while steering** with a hidden cursor (idle look, state unchanged); it simply cannot be clicked then | P1 overlaps nothing when closed, sits where players already looked for the hints, and opens into empty space; one anchor function makes a later move cheap | 4.3 |
| D4 | **Open / close by mouse click only, no new key binding** (no key layout change). The click is the Fire binding (default LMB). The pawn's `HandleFire` (`SOLShipPawn.cpp` ~2215-2233, precedent ~2219-2231) consumes a press on the icon, or on the open card, before it fires. While the card is open, a left click **anywhere inside the card and on the icon is swallowed**; a click outside works as before. Clicks only work while `IsInteractCursorFree` (~3536-3540: steer off, free look off, no map / panel / menu, no warp, focused viewport); Space hold, the MMB steer toggle and Alt free look hide the cursor and make clicks impossible. Clicking the icon again closes the card; **Esc does not touch it** (Esc stays radial, chase, pause). The card is **non-modal** and does not suspend ship control. The icon has a **hover highlight** with its own hit rect and slack (`ICON_HIT_SLACK_PX` 6 s); the existing `FSOLIconHit` / `FSOLObjectRef` path carries world objects only, so the hand-over is new (section 4.5) | No key to learn or rebind; reuses the flight cursor rules players already know from the radial menu | 4.5 |
| D5 | **Card contents: 24 entries read live** from the key bindings (a rebind shows at once; rebuilt on `Settings->OnKeyBindingsChanged` like `RebuildKeyHints` ~1221-1228; no per-frame string building): the 13 of the old line (orbit lines Alt+O with its live ON / OFF, F3 speed panel, Shift+M map, T/R/F/X target, M match frame, L surface-lock, `[ ]` warp, `- =` radar zoom, Home radar auto, LMB fire, G drop target, P routes, V resume) **plus** boost, assist, stop spin, steer (hold), free look, recenter, warp reset, O master, Ctrl+O menu, RShift+O profile, Shift+J jump map. A **compact grid, 3 columns x 8 rows** (approved mockup), the key in a dim keycap-style text then the action label, a `KEYS` title, frame ticks like the info card, about **461 x 173 UI px** (mockup figure, to be re-measured in 61a / 61e, D16). Key labels come from `SOLKeyBindings::BindingDisplayName` (reused, never retyped). At 1080p the card **crosses the big steering ring** (an arc of about 149 UI px): **accepted by the user** | Everything a new player needs in one glance, without a line across the screen | 4.4 |
| D6 | **Orbit-lines state:** the old line's `ORBITS ON/OFF` prefix was its only on-screen readout; it becomes a live ON / OFF row inside the card. Nothing extra while the card is closed; the brief `OVERLAYS: PROFILE N` tag still appears when switching profiles | Keeps the state readable without an always-on line | 4.4 |
| D7 | The card is **closed at the start of every session**; open / closed lives **in memory only** (like the F3 panel, route overlay, radar zoom). **No settings or save-schema change** (`SAVE_VERSION` 13, `KEY_BINDING_LAYOUT_VERSION` 10); the state resets when the HUD actor is recreated | Nothing to migrate; a fresh session starts uncluttered | 10 |
| D8 | **Info card moves up** so its rect top is **8 UI px under the TARGET card rect** (target card rect 8-75 s). `INFO_CARD_TOP_PX` 120 -> **75** (content top 136 s -> 91 s, rect 128-227 s -> 83-182 s for five lines; the approved mockup moved it up by 45 UI px). One constant. Every pin is updated: `SOLTest.TargetZoomHud.PanelClearance` (`TargetZoomHudTest.cpp` ~292, 319-332), the smoke Layout step (`SOLTargetZoomHudSmoke.cpp` ~977-1028), SDD 56 4.2 numbers, the `INFO_CARD_TOP_PX` comment ("under the target readout and the key hints"), SDD 22 | The hint line that kept it low is gone; the card reads as part of the target readout | 4.6 |
| D9 | **Zoom panel gap back to the original 16 UI px** (`SOL::TargetZoom::PANEL_GAP_PX` 14 -> 16; it was lowered in 56g-2b only to clear the old info card position). The user chose *"Back to 16"*. It touches #56's committed panel code and pins (section 4.7); its own small step with tests re-run, cross-referenced both ways in SDD 56 and plan 56 | The reason for 14 is gone | 4.7 |
| D10 | **Scope:** the flight HUD canvas only. Not the centred / super-wide layout, not the jump map UI, not the UMG menus, not strokes / glow pad scaling | Keeps the ticket small; the centred layout is its own ToDo | 2 |
| D11 | **New HUD symbol and card:** the keycap icon is a new `ESOLHudSymbol`, the card a new `ESOLHudCard` (section 3.3 C3 decides that no `ESOLHudLine` is added); each forces a glossary row and coverage entries (`SOLGlossary.cpp`, `SOLMenuText.h` glossary rows; `GlossaryTest.cpp` `CoversHudLines` ~523, `CoversHudCards` ~559, `CoverageTable` ~613, `HudSymbolsTest`). The glossary row "Key hints and notices" (`SOLMenuText.h` ~553-556, "The hint lines at the screen edge remind you which keys do what right now") is rewritten truthfully and a new row added for the icon and key card; the in-game Help glossary pages, their screenshots `Docs/Images/33-help-glossary-flight-hud*.png` and `Docs/PLAYER_GUIDE.md` (generated, `Tools\WritePlayerGuide.bat`) change with it | The player-facing text must never describe a line that no longer exists | 11 |
| D12 | **Verification:** tests first by a separate spec-only author for the pure parts (entry list and order from a binding set, 3 x 8 grid layout, icon and card rect formulas at 1280x720 / 1920x1080 / 2560x1440 / 3840x2160 and the 540 px and 900 px heights, hit testing with slack, the open / close toggle, the click-consume predicate, the info card top constant); smokes: a click step (`SOLInteractSmoke` pattern: `SetFlightCursorScripted(true)`, press-on-icon helpers) proving icon click opens, a second click closes, a click on the open card fires nothing, a click outside still fires (`h-fire-off-icon` pattern), no click while steering; rects checked against the HUD-drawn rects at the four sizes; zero overlap of the icon with the date card and of the open card with the speed card (the steering-ring crossing reported); the info card 8 UI px under the TARGET card; the zoom HUD smoke numbers recomputed with gap 16; real screenshots of closed and open at 1920x1080 and 3840x2160 for the user. Existing tests and smokes updated: `HudFormatTest` KeyHints (rewritten, `FormatFlightKeyHints` goes), `SOLMenuSmoke.cpp` ~968-970 (`GetFlightKeyHints` contains `"   K fire   "`), `SOLRouteOverlaySmoke.cpp` ~155-160 (made non-vacuous), `TargetZoomHudTest` PanelClearance, `SOLTargetZoomHudSmoke` Layout, glossary and symbol coverage tests. Performance: HUD hot path, no per-frame allocation or `FString` growth, cost measured and stated; the glow-text and shape budgets settled here (section 4.8); GPU at 4K and XR-4 recorded only | Tests against the spec, not the code; smokes against what is drawn | 5, 9 |
| D13 | **Docs that change:** `GAME_MECHANICS.md` (~15, 103, 193, 206, 240 "top right under the target readout", 408, a new controls / HUD row), `ARCHITECTURE.md` (~53 mermaid label, 125, 168, 307, 322, 482; mermaid kept parseable), SDDs 8, 21, 22, 42, 20, 4, 33, 49 and plans 19, 7, 4 that mention the line are dated history: **one amendment note in SDD 8** instead of editing history; `TECH_DEBT.md` ~50 removed; `Docs/ToDo/centred-gui-layout.md` gains a line that this ticket's icon and card anchor rules are the first things to move with the centred layout | History stays history; the living docs stay true | 11 |
| D14 | **Old screenshots stay as dated history** (open question (a)). The 17 README / Docs screenshots that show the old hint line are **not re-shot**. Only the `33-help` glossary pages regenerate (they show the new help text), and #61 adds **2-3 new gallery shots** (closed icon, open card, info card moved up) in its close-out part 61f. The user: leave them as dated history | A screenshot is a record of its ticket's time; re-shooting 17 for a removed line is cost without value | 11, plan 61f |
| D15 | **The icon stays drawn while it cannot be clicked** (open question (b)): steering with a hidden cursor, free look. It keeps its **idle look, state unchanged** (no dim, no hide). This is the D3 rule, now confirmed | A stable icon is easier to find than one that blinks in and out | 4.3, 4.5 |
| D16 | **No "click ? to close" note on the card** (open question (c)). The icon's open look shows the state. The text is removed from the layout and the mockup description. **Numbers:** the 461 x 173 UI px card, the 21 UI px `TITLE_ROW_PX`, the 157 UI px content height and the 8-row layout were taken from the approved mockup; if any of them included a line for the note, they are **not recomputed here**: they are marked "to be re-measured in 61a / 61e" (61a re-checks the pure layout, `-SOLSmokeKeyMenu` re-measures the drawn card against the real font) rather than replaced by invented values | The open icon already says "open"; one line less on the card | 4.4, 5, 9 |
| D17 | **Overlap with the top-centre block and the controls notice: accept, measure and report** (open question (d)). **No dodge logic.** `-SOLSmokeKeyMenu` measures the overlap of the open card with the top-centre autopilot / chase / route block and with the one-time "controls changed" notice at the four sizes (especially 1280x720) and reports it in px. If it shows in practice it goes to `Docs/TECH_DEBT.md` | The card is opened on demand and closes with one click | 8, 9 |
| D18 | **Hide rules** (open question (e)): the icon and the card follow the **flight HUD's own hide rules** (hidden in menus, in a warp, with "Show flight HUD" off) **and are also hidden while the jump map is open** (clicks belong to the map). The open / closed state is **kept in memory** and the card is back as left when returning to flight. **No map-specific key list** | The map owns the screen and its clicks; the state is the player's, not the screen's | 4.5, 9 |
| D19 | **Sound: reuse the info card's open cue when the card OPENS, no sound on close, no new assets** (open question (f)). The info card plays it in `ASOLFlightHud::DrawInfoCard` (`SOLFlightHud.cpp` ~3379-3383) as `HoloMenu->PlayCue(ESOLHoloCue::Open, mCardNowS)` when `HudCardUpdate` reports an open; the radial plays the same cue at ~3226. The key card plays it from the same place the open comes from: the key card's own `HudCardUpdate` call in the HUD draw (part 61c), when its open is reported (a `ToggleKeyMenu` that opens the card), and never on close, hover or a restore after the map. The cue gate has request and accepted counters (`GetCueRequestCount` / `GetCueAcceptedCount` on `USOLHoloMenuSubsystem`), so the smoke and a test count it | Same card family, same sound, nothing new to author | 4.5, 9, plan 61c |
| D20 | **A rebound key name too wide for its cell: shrink that label's text to fit** (open question (g)), **never below a readable minimum size, with the card the same size.** The minimum is a pixel size proportional to the screen height at the 1080p reference: **10 px at 1080p, i.e. about 6.7 UI px (`MIN_LABEL_PX_1080`; the 61a test author's proposal, CONFIRMED by the user on 2026-12-06)**. A label that would still not fit at the minimum is **clipped to its cell**. The card size does not change with a rebind. This replaces the earlier recommended answer "the column widens"; pinned by unit test K12 | A fixed-size card stays predictable and never grows over other HUD parts | 4.4, 5 |

### 3.2 Earlier decisions kept (not re-asked)

| Source | Decision | Effect here |
|---|---|---|
| SDD 8 Am. 4 | s = viewport height / 720, no cap, no floor | Every size in this SDD |
| SDD 42 D15, D18 | HUD cards are frameless hologram cards (fill, corner ticks, sweep) on the menu layer, draw-in / draw-out over `OPEN_S` 0.2 s, flat at menu strength 0 | The key card is such a card (`DrawCard`) |
| SDD 22 2.4 | A Fire press with a free cursor over an icon opens the radial instead of firing; only an object hovered at the last update reacts | The same "hovered at the last update" rule for the key icon |
| SDD 21 D4 | The pawn and the flight HUD never include each other; they talk through `USOLHudEventSubsystem` | The toggle travels as an `ESOLHudCommand` (4.5) |
| SDD 37 | The HUD glow slider scales HUD lines and text; menu strength scales the card frames | Icon on the HUD layer (HUD glow), card content follows `BeginCardContent` |
| SDD 56 4.2 | Panel rect formula and whole-pixel snapping | Only the gap constant changes (D9) |

### 3.3 Design choices made in this SDD (not user decisions; the user may overrule)

| # | Choice | Why |
|---|---|---|
| C1 | **Rect hand-over through `USOLInteractionSubsystem`**, as the icon hits: the HUD calls `SetKeyMenuRects(rects)` each frame it draws the icon, and `ClearKeyMenuRects()` at `DrawHUD` start (next to `ClearIconHits`, ~1327-1331). The pawn asks `Interaction->ClassifyKeyMenuPress(cursorPx)` in `HandleFire`. **The toggle** goes back to the HUD (which owns the state, D7) as a new `ESOLHudCommand::ToggleKeyMenu` on the HUD bus, like the orbit-lines toggle | No new module edge: HUD -> Interaction, Ship -> Interaction and Ship -> HudEvents exist. Clearing at `DrawHUD` start means a frame that does not draw the icon (HUD hidden, map open, early return) leaves nothing to click. Not folded into `SetIconHits`, which is skipped when the Icons overlay is off |
| C2 | **Anchor rule:** icon top = the **drawn date card rect bottom** (content + `HUD_PANEL_PADDING_PX`, the rect `DrawCard` builds) **+ `ICON_GAP_PX` 6 s**, icon left = `HUD_MARGIN_PX` 16 s. The old line used the text pitch cursor (`y` after the card's lines + `HUD_PANEL_GAP_PX` 8 s = 84 / 104 s); the card-rect rule gives 84.7 / 104.7 s at the measured font (mockup), 0.7 s lower | Follows the card itself (any line count, any font), honours the mockup's 6 UI px gap, one function `SOLKeyMenu::IconRect` |
| C3 | **No new `ESOLHudLine`.** The 48 entry texts and the `KEYS` title are cached `FText`s built on rebind and added straight to the menu layer's text list (`FSOLHudTextList::Add` takes an `FText`, a reference-count copy). New enum values: `ESOLHudSymbol::KeyMenuIcon`, `ESOLHudCard::KeyMenu` | 48 line slots would each need an `mText` compare cache and a glossary coverage entry for nothing |
| C4 | **Menu layer text capacity raised to `SOL::HoloMenu::MENU_LAYER_MAX_TEXTS` 128** (passed as `.MaxTexts(...)` where the menu layer is built, `SOLFlightHud.cpp` ~464); the HUD layer keeps `HUD_MAX_TEXTS` 80 | The worst case reaches the old cap exactly (section 4.8) |
| C5 | The icon's "?" is a glow-text glyph (`ESOLHudPrimKind::Text`, small font, centred on the keycap face), not built from arcs | Crisp at 27 px; the HUD layer frees the hint line's text slot, so the net text count is unchanged |
| C6 | **Entry order** column by column, as the approved mockup (table in 4.4) | The user approved that image |
| C7 | The open card's click rect is the **card rect as drawn** (content + padding, `FSOLHudCardStats::Rect`), handed over **only while the card is open**; during the 0.2 s close fade, clicks pass through | The state, not the fade, decides; no click lands on a card that is going away |
| C8 | **Precedence:** a press is tested against the key icon first, then the open card, then the overlay icons. While the cursor is on the key icon (with slack) or inside the open card, no overlay icon is hovered | A click inside the card must not open a radial on an icon under it |
| C9 | A new smoke flag **`-SOLSmokeKeyMenu`** (`SOL::CommandLine::SMOKE_KEY_MENU`, started by the pawn like the other smokes, `UI/SOLKeyMenuSmoke.cpp`) with the window size limit lifted (as the zoom HUD smoke `-SOLSmokeTargetZoom -SOLZoomHud`) for the four sizes in one run | The interaction smoke runs at one size; this one needs four |
| C10 | A clipped key text is anchored at its cell's **left edge**, otherwise centred in the cap (61a test author) | A clipped text must show its start, not its middle |
| C11 | `KeyFontPx` is the **native pixel height of the key text font** (`FSOLKeyMenuWidths::KeyFontPx`, UI px at s = 1); it decides when clipping starts: floor = min(1, (`MIN_LABEL_PX_1080` x 720 / `MIN_LABEL_REFERENCE_HEIGHT_PX`) / `KeyFontPx`) (1 for a font height that is not finite and > 0), fit = text <= cell ? 1 : cell / text, Scale = max(fit, floor), clipped = fit < floor (61a test author) | One native-unit rule, the UI scale cancels |
| C12 | A font already below the minimum is **never enlarged**, only clipped (floor capped at 1) (61a test author) | The minimum is a floor for shrinking, not a target size |
| C13 | A **card hit includes the rect's edge** (`IsInCard`: inside or on the rect, as `IsInIconHit`); the "exclusive outside" wording of 4.5 / section 5 K7 means a point outside the rect misses (61a test author) | A press exactly on the edge is on the card, one pixel out is not |
| C14 | The pure layer does **no pixel snapping**: every rect is the exact formula value (the HUD draws what it is given) (61a test author) | Keeps the formulas linear in s and testable to 1e-3 px |
| C15 | The orbit row is sized by the **wider of its ON / OFF labels** (`LabelPx[ORBIT_ENTRY]`), so the card does not change size when the orbit lines toggle; the layout's orbit label cell uses the ON text (the table label) (61a test author) | A fixed-size card (the D20 principle) |

## 4. Design

### 4.1 What exists (code survey, HEAD `58ee5b6`)

| Piece | Where | State |
|---|---|---|
| Hint line | `ASOLFlightHud::DrawInfoBlock` ~1800-1818 | After the date card: `y += HUD_PANEL_GAP_PX 8 s`; map open: `mMapHints` and the pick line, `return`; else `mFlightHintsOrbitsOn/Off` drawn dim (`HudDimText`, 0.7) in `ESOLHudFont::Small` on the HUD layer, rect into `mLastHintsRect` |
| Hint text | `SOLHudFormat::FormatFlightKeyHints` (`SOLHudFormat.cpp` ~260-276), `SOLMenuText::HUD_HINT_ORBITS_ON/OFF_FORMAT`, `HUD_HINT_KEYS_FORMAT` (~170-172) | Built in `RebuildKeyHints` from `Settings->GetAppliedKeys()` (or `SOLKeyBindings::DefaultKeys()`), on `OnKeyBindingsChanged` |
| Users of `mLastHintsRect` | ~1425 `AddHudAvoidBox`, ~1992-1996 Sun-safety line, ~2045-2050 autopilot / chase block, ~2257-2260 route marker; `GetLastHintsRect` (smokes) | All dodge the hint rect; in flight it becomes invalid, so each falls back to its no-hint place |
| Date card | `DrawInfoBlock` ~1708-1798 | Content at (16 s, 16 s), Medium lines at 20 s pitch (3, or 4 with the surface-lock line), `DrawCard(ESOLHudCard::DateAnchor, ...)` |
| Cards | `DrawCard` ~797-841, `BeginCardContent` ~713, `BeginReadoutGlow` ~760 | Frame + backing on the menu layer; rect = content grown by `HUD_PANEL_PADDING_PX` 8 s; registers an avoid box; stats per `ESOLHudCard` |
| TARGET card | `DrawTargetCard` ~2371-2393 | Content top 16 s, Medium + Small + Small: rect 8-75 s (small font 15 px tall at s = 1, smoke-measured), x from W - (16 + 250 + 8) s |
| Info card | `DrawInteraction` -> `DrawInfoCard` ~3358-3453 | x = W - (16 + 230) s, content top (16 + `INFO_CARD_TOP_PX` 120) s; five lines at most; plays the Open cue on a new object (SDD 42 D21) |
| Menu layer | `mMenuLayer = SNew(SSOLHudShapeLayer).MaxShapes(MENU_LAYER_MAX_SHAPES)` ~464 | Its text list takes the default `HUD_MAX_TEXTS` 80 |
| Flight cursor | `ASOLShipPawn::UpdateInteraction` ~3569-3594 (called from the pawn's `Tick`), `HandleFire` ~2217, `IsInteractCursorFree` ~3553 | The pawn feeds `UpdateHover(cursor, bFree)` each tick; `PressPrimary` / `ReleasePrimary` |
| HUD bus | `HudEvents/SOLHudBus.h` `ESOLHudCommand` (ToggleOrbitLines, RadarZoomIn/Out, RadarAuto, ShowOverlayProfileTag) | Pawn sends, HUD handles in `HandleHudCommand` ~399 |

### 4.2 What goes and what returns (D2)

- `DrawInfoBlock` flight branch: the two hint-line statements (~1817-1818) are replaced by the icon draw (4.3). The
  map branch is byte-for-byte unchanged (`mMapHints`, the pick line, `mLastHintsRect` accumulation).
- `mFlightHintsOrbitsOn/Off`, `GetFlightKeyHints`, `SOLHudFormat::FormatFlightKeyHints` and
  `HUD_HINT_ORBITS_ON/OFF_FORMAT` / `HUD_HINT_KEYS_FORMAT` are deleted (the 13 labels move into the key menu table,
  4.4). `RebuildKeyHints` keeps `mMapHints` and `mKeyTexts` and rebuilds the key menu texts.
- `mLastHintsRect` stays (map only). In flight it is invalid, so the Sun-safety line, the autopilot / chase block and
  the route marker take their no-hint places (64 s, `HUD_AUTOPILOT_TOP_PX`) with no code change to the dodge logic;
  comments that say "key-hint lines" are updated to "map hint lines".
- `AddHudAvoidBox(mLastHintsRect)` stays for the map; in flight the icon's rect (and the open card via `DrawCard`) are
  avoid boxes instead, so lane labels and the merge fallback avoid them next frame.
- The contextual hints are untouched (they are separate lines and owners).

### 4.3 The icon (D3, C2, C5)

**Geometry** (`SOLKeyMenu::IconRect`, the only anchor rule):

```
s       = viewport height / 720
icon    = (HUD_MARGIN_PX s, dateCardRect.Max.Y + ICON_GAP_PX s) .. + (ICON_SIZE_PX s, ICON_SIZE_PX s)
hit     = icon grown by ICON_HIT_SLACK_PX s on every side
```

With 16 / 6 / 18 / 6 UI px: icon (16, B + 6)-(34, B + 24) s, hit (10, B)-(40, B + 30) s, where B is the date card rect
bottom (about 78.7 s with three lines, 98.7 s with the surface-lock line, at the measured font). The slack reaches the
date card's rect edge but not into it.

**Look** (`SOLHudSymbols::AppendKeyMenuIcon(topLeft, uiScale, state, out)`, the shared builder the HUD and the Help
glossary both use, SDD 33 8.1): an outer rounded square (4 lines + 4 corner arcs, radius `ICON_CORNER_PX`), an inner
keycap face inset `ICON_FACE_INSET_PX` and raised `ICON_FACE_RAISE_PX` (4 lines + 4 arcs), the "?" as a small glow
text centred on the face; HUD Primary, the HUD glow (HUD layer). States:

| State | Line intensity | Fill (`Box` prim, Primary) | Connector |
|---|---|---|---|
| Idle (also while not clickable and the card is closed: "not clickable" only removes the HOVER look) | `ICON_IDLE_INTENSITY` 0.7 | none | none |
| Hover | 1.0 | `ICON_HOVER_FILL` (faint, proposed 0.12) | none |
| Open | 1.0 | `ICON_OPEN_FILL` (brighter, proposed 0.25) | a `CONNECTOR_PX` 3 s line from the icon's bottom centre down into the 6 s gap |

Hover while open shows the open look. "Not clickable" (D15: steering with a hidden cursor, free look) means only that
the icon gets no HOVER look: it is still drawn, and its look still follows the open state. With the card open and the
cursor hidden the icon therefore shows the OPEN look (the card is still drawn then and the connector links the two);
with the card closed it shows idle. Shapes: 8 Line + 8 Arc outline primitives, 16 / 17 / 18 shapes replayed for idle
/ hover / open, plus one text line (pinned, K9). The "?" is a `Text` primitive centred on the face: its A is the face
centre (the icon centre moved up by `ICON_FACE_RAISE_PX` s), its B the alignment (0.5, 0.5) (a `Text` primitive's B is
its alignment, (0, 0) = top-left as before), its `UiScale` the UI scale; the 61c Text paths honour that alignment.

**61c traps found by the 61a review** (the 61c code part handles each and reports how):

1. **The HUD and glossary replays have no path for this icon yet.** `ASOLFlightHud::ReplaySymbolPrims`
   (`UI/SOLFlightHud.cpp` ~1175-1186) sends `Arc` primitives to `MenuArc`, which draws on the **menu** layer (the
   Canvas fallback drops arcs), and a `Text` primitive hits the `ensureMsgf` default. The HUD needs an arc path onto
   the HUD layer and a Text path (or the caller draws the glyph itself). The glossary (`Menu/SOLHudSymbolView.cpp`
   ~316-318 through `SOLHudSymbols::AddToBatch`, `UI/SOLHudSymbols.cpp` ~408) skips Text primitives, so the "?" needs
   a Text path there too. The 4.8 shape counts are re-counted for whichever layer the arcs land on.
2. **D20 clipping needs a clip rect per text item.** `FSOLHudTextItem` (`UI/SOLHudTextList.h`) has none, and nothing
   in `UI/` calls a clip today. Add one and pass `KeyCells[i]` for every key text, always, not only when `bClipped`.
3. **Measure with `FSlateFontMeasure`, not `Canvas->StrLen`** (4.4).
4. **The face fill is a `Box`, replayed as a capsule** (`SOLHudShapeLayer` / `GlowBox`): a round blob rather than a
   square at fill 0.12 / 0.25, while the Canvas fallback draws a square. The 61c look check decides; a true square
   needs a `Panel` primitive, which `ReplaySymbolPrims` does not support.
5. **The face corner radius is below the glossary floor.** `ICON_CORNER_PX - ICON_FACE_INSET_PX` = 1 UI px, below
   `SOL::Help::GLOSSARY_MIN_FEATURE_PX` 2. In the glossary `HudSymbolsApplyFloor` grows arcs about their centres, so
   the face's corner arcs stop meeting its lines. The 61c look check or the glossary builder handles it (tune
   `ICON_FACE_INSET_PX` / `ICON_CORNER_PX`, or accept).

### 4.4 The key card (D5, D6, C3, C6)

**Entries** (`SOLMenuText::KEY_MENU_ENTRIES[24]`, in this order; keys from `BindingDisplayName`, never retyped; several
bindings of one entry are joined by the separator shown). Defaults verified from `SOLKeyBindings.cpp`
`KEY_BINDING_DEFS`, the chord prefixes `Shift+`, `Alt+`, `Ctrl+`, `RShift+` (`KEY_BINDING_CHORD_PREFIXES`) and the
display names of `SOLBindingLabel.cpp` (LeftMouseButton = LMB, SpaceBar = Space, LeftAlt = Alt, LeftBracket = `[`,
RightBracket = `]`, Hyphen = `-`, Equals = `=`, BackSpace = Backspace; others as-is). The 13 old labels keep the
old line's wording; the 11 new ones are shortened from `KEY_BINDING_TEXTS`:

| # | Column / row | Bindings (`EBinding`) | Sep. | Default key | Label |
|---|---|---|---|---|---|
| 0 | 1 / 1 | SteerHold | - | Space | steer (hold) |
| 1 | 1 / 2 | Boost | - | Tab | boost |
| 2 | 1 / 3 | ToggleAssist | - | C | assist |
| 3 | 1 / 4 | StopSpin | - | Z | stop spin |
| 4 | 1 / 5 | FreeLook | - | Alt | free look |
| 5 | 1 / 6 | RecenterStick | - | B | recenter |
| 6 | 1 / 7 | SpeedPanel | - | F3 | speed panel |
| 7 | 1 / 8 | SurfaceLock | - | L | surface-lock |
| 8 | 2 / 1 | SelectTarget, NextTarget, PreviousTarget, ClearTarget | `/` | T/R/F/X | target |
| 9 | 2 / 2 | MatchLock | - | M | match frame |
| 10 | 2 / 3 | Fire | - | LMB | fire |
| 11 | 2 / 4 | DropTarget | - | G | drop target |
| 12 | 2 / 5 | WarpDown, WarpUp | space | `[ ]` | warp |
| 13 | 2 / 6 | WarpReset | - | Backspace | warp 1x |
| 14 | 2 / 7 | Resume | - | V | resume |
| 15 | 2 / 8 | ToggleRouteOverlay | - | P | routes |
| 16 | 3 / 1 | OpenMap | - | Shift+M | map |
| 17 | 3 / 2 | OpenMapJump | - | Shift+J | jump map |
| 18 | 3 / 3 | OverlayMaster | - | O | overlays |
| 19 | 3 / 4 | ToggleOrbitLines | - | Alt+O | orbits ON / orbits OFF (live, D6) |
| 20 | 3 / 5 | OverlayMenu | - | Ctrl+O | overlay menu |
| 21 | 3 / 6 | CycleOverlayProfile | - | RShift+O | profile |
| 22 | 3 / 7 | RadarZoomIn, RadarZoomOut | space | `- =` | radar zoom |
| 23 | 3 / 8 | RadarAuto | - | Home | radar auto |

The mouse steer toggle (MMB, `SteerToggle`) is not in the 24 (the mockup's judgement call: "steer" is the Space hold).
A binding `BindingDisplayName` reports as unbound shows that text unchanged (the same as the Controls page).

**Texts are cached.** `RebuildKeyHints` (on `OnKeyBindingsChanged`) calls `SOLKeyMenu::BuildEntryTexts(keys, out)`:
24 key `FString`s, 24 labels, the two orbit labels; the HUD converts them once to `FText` (49 plus the title) and
marks the widths dirty. The first `DrawHUD` after a rebuild measures the native widths once: **73 measurements** (24
default key texts, the `FSOLKeyMenuWidths::DefaultKeyPx` that size the caps; 24 current key texts; 24 labels; the
orbit row's second label, so `LabelPx[ORBIT_ENTRY]` is the wider of ON / OFF), then never again until the next
rebind. The 24 default key widths and the 24 default label widths never change on a rebind, so measuring them once
per HUD life cuts a rebind to 25 measurements (an option for 61c). **Measured as drawn (61a review):** with
`FSlateFontMeasure` on the font's Slate info including the glow outline, as `Menu/SOLHudSymbolView.cpp` ~337-341
records (`Canvas->StrLen` reads narrower than Slate draws, and Slate rounds a scaled font to whole pixel sizes), not
with `Canvas->StrLen`. Per frame the HUD only scales cached widths by s and picks one of the two orbit `FText`s by
`AreOrbitLinesVisible()`. No string is built per frame.

**Layout** (`SOLKeyMenu::ComputeLayout`, pure, takes the measured native widths, so tests need no font). Column-major
3 x 8. Per column: cap width = the column's widest key text + 2 `CAP_PAD_PX` (every cap in a column the same width,
key text centred); column width = cap width + `CAP_LABEL_GAP_PX` + the column's widest label **at the default
labels** (D20: the cell widths are the fixed default widths, a rebound key text never changes them; a key text wider
than its key cell is shrunk, then clipped, see below). Content:

```
content.Min   = (HUD_MARGIN_PX s, icon.Max.Y + ICON_GAP_PX s + HUD_PANEL_PADDING_PX s)
title         = "KEYS" at content.Min, small font; a faint separator line under it
row r (0..7)  = top content.Min.Y + (TITLE_ROW_PX + r ROW_PX) s, cap CAP_HEIGHT_PX s tall, centred in the row
content.W     = sum(column widths) + 2 COLUMN_GAP_PX           (all x s)
content.H     = TITLE_ROW_PX + ROWS x ROW_PX                   (21 + 8 x 17 = 157, x s)
card rect     = content grown by HUD_PANEL_PADDING_PX s         (DrawCard)
```

At the default keys and the measured font this is the approved 461 x 173 UI px card at (8, B + 30)-(469, B + 203) s,
i.e. about (8, 109)-(469, 282) s, or (8, 129)-(469, 302) s with the surface-lock line. A rebind to a longer key text
does **not** change the card size (D20): a key text wider than its key cell is **shrunk** to fit, never below
`MIN_LABEL_PX_1080` (10 px at 1080p = about 6.7 UI px, confirmed by the user on 2026-12-06, D20); a key text still too
wide at the minimum is clipped to its cell. The 461 x 173
card, `TITLE_ROW_PX` 21 and content height 157 came from the approved mockup; if the mockup counted a line for the
dropped "click ? to close" note (D16) they are **to be re-measured in 61a / 61e**, not recomputed here.

**Look.** A frameless hologram card (`DrawCard(ESOLHudCard::KeyMenu, content, look)`: backing, corner ticks, sweep,
draw-in / draw-out over `OPEN_S` 0.2 s through the same `HudCardUpdate` anim as the info card). Content through
`BeginCardContent(ESOLHudCard::KeyMenu)` (menu layer, HUD glow on its readouts): the title in HUD Primary, keys dim
(`HudDimText`) inside faint keycap outlines (4 thin lines each, `CAP_INTENSITY` proposed 0.35, flat pad
`FRAME_FLAT_PAD_PX`, no glow), labels in Primary; the orbit row's ON / OFF word follows the live state. The mockup's
"click ? to close" note is **not** drawn (D16), and no layout number includes it.

**Wide key text (D20).** Shrink factor per cell = min(1, cell width / measured text width) applied to the cell's text
scale, floored at (`MIN_LABEL_PX_1080` x 720 / `MIN_LABEL_REFERENCE_HEIGHT_PX` 1080) / native font px, never above 1
(C11; the floor in screen pixels is proportional to the viewport height, 10 px at the 1080p reference = about 6.7 UI
px, confirmed by the user on 2026-12-06). At the floor a still-wider key text is clipped to its key cell. The card
rect never changes.

### 4.5 Click and hover path (D4, C1, C7, C8)

New pure type in `UI/SOLKeyMenu.h`: `FSOLKeyMenuRects { FBox2D Icon; FBox2D Card; float UiScale; }` (`Card` invalid
while closed) and `enum class ESOLKeyMenuPress : uint8 { None, Icon, Card }`.

Per frame:

1. `ASOLFlightHud::DrawHUD` start: `Interaction->ClearKeyMenuRects()` (with `ClearIconHits`).
2. `DrawInfoBlock` (flight branch) draws the icon at `IconRect(dateCardRect, s)` in the look of
   `Interaction->IsKeyMenuIconHovered()` and `mKeyMenuState.IsOpen()`; the card is drawn when its anim is visible;
   then `Interaction->SetKeyMenuRects({icon, mKeyMenuState.IsOpen() ? cardRect : invalid, s})`. Not called when the
   icon is not drawn (the flight HUD's own hide rules: menus, warp, "Show flight HUD" off, early return, **and the
   jump map open**, D18), so nothing stale can be clicked. `mKeyMenuState` is untouched while hidden, so the card is
   back as left.
3. Pawn tick, `UpdateInteraction` -> `Interaction->UpdateHover(cursor, bFree)`: `mKeyIconHovered = bFree && !radial
   open && hit(icon grown by slack)`; `mKeyCardHovered = bFree && !radial open && Card contains cursor`; if either,
   no overlay icon is hovered (C8).
4. `ASOLShipPawn::HandleFire(bHeld)`: when `bHeld && IsInteractCursorFree() && !IsRadialMenuOpen()`:
   `press = Interaction->ClassifyKeyMenuPress(cursor)` (pure `SOLKeyMenu::ClassifyPress`: `Icon` only if the icon was
   hovered at the last update and the cursor is in the hit rect; else `Card` if the card rect is valid and contains
   the cursor; else `None`). `Icon`: `SendHudCommand(ESOLHudCommand::ToggleKeyMenu)`, `mIsFireHeld = false`,
   return. `Card`: `mIsFireHeld = false`, return. `None`: the existing radial / fire path. The release of a consumed
   press finds no radial open, so `ReleasePrimary` returns false and the trigger stays released.
5. `ASOLFlightHud::HandleHudCommand(ToggleKeyMenu)`: `mKeyMenuState.Toggle()` (the anim follows next draw). The HUD
   holds the tested pure type `FSOLKeyMenuState mKeyMenuState` (`UI/SOLKeyMenu.h`, closed at construction; `Toggle` /
   `IsOpen`, test K10) as the member, not a raw bool, so the type the tests cover is the one in use.
   **Sound (D19):** when the toggle opens the card, the HUD plays the existing open cue,
   `HoloMenu->PlayCue(ESOLHoloCue::Open, mCardNowS)`, from the key card's `HudCardUpdate` open report, the same
   pattern as `DrawInfoCard` (`SOLFlightHud.cpp` ~3379-3383). No cue on close, hover or a restore after the map.

Not clickable while steering, free-looking, in the map, a panel, a menu, a jump warp or an unfocused viewport
(`IsInteractCursorFree`); the icon **stays drawn in its idle look, state unchanged** then (step 3 gives no hover, D15). Esc is never routed to the card. The
card never suspends ship input (no focus change, no mapping change).

**As built in 61b (2026-12-06):** steps 1, 3, 4 and the toggle of step 5 are wired and inert (nothing calls
`SetKeyMenuRects` until 61c, so every press classifies as `None`); step 2 and the D19 cue of step 5 are 61c.
Differences from the text above, none of them a behaviour change:
- The pawn's step 3 function is `ASOLShipPawn::UpdateInteraction` (the first draft named it `UpdateFlightCursor`, a
  name that does not exist; 4.1 and step 3 now say `UpdateInteraction`), called from the pawn's `Tick`; it already
  calls `UpdateHover(mFlightCursorPx, IsInteractCursorFree())` every tick.
- The hover flags are `mIsKeyIconHovered` / `mIsKeyCardHovered` (the style guide's `mIs…` form for non-reflected
  bools; the text says `mKeyIconHovered` / `mKeyCardHovered`).
- `ClearKeyMenuRects` forgets only the rects, **not the hover flags**: the HUD reads `IsKeyMenuIconHovered()` later in
  the same `DrawHUD` (step 2, 61c), right after the clear, so clearing the flags there would make the hover look
  impossible. A stale flag cannot click: `ClassifyPress` also needs the cursor in the (cleared, invalid) icon rect.
  `Deinitialize` clears the rects and both flags. This matches `ClearIconHits`, which keeps `mHovered`.
- While the radial menu is open, `UpdateHover` sets both key flags false before its early return (the menu's object
  keeps the hover); when the radial closes inside `UpdateHover` (its object left the icons) the key flags are computed
  as for a closed radial.
- `ClassifyKeyMenuPress` itself does not test the free cursor or the radial menu (the pure `ClassifyPress` does not
  either); `HandleFire` checks `IsInteractCursorFree() && !IsRadialMenuOpen()` before calling it, as step 4 says.
- Added beyond the text: the HUD's `EndPlay` also calls `ClearKeyMenuRects` (section 8 "Stale rects" said so); the
  menu layer is built by a new `static ASOLFlightHud::MakeMenuLayer()` (`MaxShapes(MENU_LAYER_MAX_SHAPES)`,
  `MaxTexts(MENU_LAYER_MAX_TEXTS)`) so the capacity test pins the HUD's own call; verification getters
  `ASOLFlightHud::IsKeyMenuOpen()` and `USOLInteractionSubsystem::GetKeyMenuRects()` for the 61e smoke.
- `Interaction/SOLInteractionSubsystem.h` now includes `UI/SOLKeyMenu.h`, needed for the by-value `FSOLKeyMenuRects`
  member; the header is light (`SOLConstants.h` and `CoreMinimal.h`) and adds no module edge (Interaction -> UI already
  exists, also at header level through `SOLActionTable.h` -> `UI/SOLOverlayIcons.h`; section 6).
- **Frame stamp (61b review):** `SetKeyMenuRects` stamps the rects with `GFrameCounter`
  (`mKeyMenuRectsFrame`), and `UpdateHover` and `ClassifyKeyMenuPress` treat them as absent when
  `GFrameCounter - stamp > 1` (pure `SOLKeyMenu::AreRectsFresh(stampFrame, nowFrame)`: unsigned difference 0 or 1,
  so a counter wrap stays fresh and a stamp ahead of now is stale; test K13). `DrawHUD` runs in frame F after the world
  tick; input (`HandleFire`) and the pawn's `Tick` (`UpdateInteraction` -> `UpdateHover`) run in F + 1, so a difference
  of 1 is the normal case. A frame that runs no `DrawHUD` (`AHUD::PostRender` skips it without a canvas or with
  `bShowHUD` false, e.g. the dev `showhud` command) therefore leaves nothing to hover or press from the next frame on:
  no flag, every press `None`, and the overlay icon under the key icon hovers again. Both functions have an overload
  with an explicit frame for the tests (`SetKeyMenuRects(rects, frame)`, `UpdateHover(cursor, bFree, nowFrame)`,
  `ClassifyKeyMenuPress(cursor, nowFrame)`); the game calls the ones that pass `GFrameCounter`.
  `GetKeyMenuRects()` returns the rects as stored (stamp not applied) and `GetKeyMenuRectsFrame()` the stamp, for
  verification. The overlay icon hits (`SetIconHits` / `ClearIconHits`) have the same hazard and are unchanged: a
  `TECH_DEBT.md` entry (2026-12-06, #61) records it with the same fix. The HUD's `EndPlay` also calls
  `ClearIconHits` now, next to `ClearKeyMenuRects`.
- **Coordinates:** the rects and the cursor are canvas px (= viewport px), the same space as `SetIconHits` (the 61b
  reviewer checked it at s = H / 720 and at 125 % / 150 % Windows DPI); 61c hands over the canvas-space rects as drawn,
  never Slate geometry.

### 4.6 Info card up (D8)

`SOL::Interact::INFO_CARD_TOP_PX` = **75** (from 120). Derivation at s = 1, with the smoke-measured small font height
15 px (the same figure `TargetZoomHudTest` uses): TARGET rect bottom = 16 + 20 + 16 + 15 + 8 = 75; info rect top =
75 + 8 = 83; content top = 83 + 8 = 91 = `HUD_MARGIN_PX` 16 + 75. Five-line info rect: 83-182 s (title Medium 20 +
three Small 16 + 15 + 8). The comment loses "and the key hints". The x range is unchanged (W - 254 s .. W - 16 s),
so the 8 s gap to the TARGET card (x from W - 274 s) is real. With the map open the info card can show (map list
menu Info); the map hint lines start at x = 16 s and end well left of W - 254 s at 1280 wide (checked by the smoke).

### 4.7 Zoom panel gap back to 16 (D9)

`SOL::TargetZoom::PANEL_GAP_PX` 14 -> **16**. Unrounded panel top = H - 492.5 s (was H - 490.5 s); the formula of
SDD 56 4.2 is unchanged. Recomputed (to be confirmed by `SOLTest.TargetZoom.PanelLayout` in the step):

| Canvas | s | Unrounded top | Panel (device px), gap 16 | Was (gap 14) |
|---|---|---|---|---|
| 1280x720 | 1.0 | 227.5 | (1054, 228)-(1264, 438) | (1054, 230)-(1264, 440) |
| 1600x900 | 1.25 | 284.375 | (1317, 285)-(1580, 548) | (1317, 287)-(1580, 550) |
| 1920x1080 | 1.5 | 341.25 | (1581, 342)-(1896, 657) | (1581, 345)-(1896, 660) |
| 2560x1440 | 2.0 | 455 | (2108, 455)-(2528, 875) | (2108, 459)-(2528, 879) |
| 3840x2160 | 3.0 | 682.5 | (3162, 683)-(3792, 1313) | (3162, 689)-(3792, 1319) |

Info card clearance (five lines, bottom 182 s = 182 / 273 / 364 / 546 px): after D8 with gap 14: 48 / 72 / 95 / 143
px; after D9 with gap 16: **46 / 69 / 91 / 137 px** (1280 / 1920 / 2560 / 3840). TARGET card clearance floor:
154.5 s -> **152.5 s** (227.5 - 75). **Order:** D8 lands in the same commit as the hint line's removal (at 83-182 s the
card would cross the old line, which reaches about 1143 UI px at 84-99 s, right of the card's left edge W - 254 s),
and before or with D9 (gap 16 against the old info card position leaves 0.5 s and fails `PanelClearance`'s 2 UI px
floor).

**Every pin of the gap** (part 61d): `SOLConstants.h` `PANEL_GAP_PX` and its comment; `SOLTargetZoomMath.h` comment
(~152-154); `TargetZoomTest.cpp` `PanelLayout` rows (~1199-1205) and the constant pin (~1551); `TargetZoomHudTest.cpp`
`PanelClearance` (~285 comment and floor reason, 289-298 rows, 309, 320); `SOLTargetZoomHudSmoke.cpp` `ZOOMHUD_TABLE`
(~87-89) and the Layout step's expected clearances (~977-1028); `Docs/Plans/56-target-zoom-overlay-contract.md`
constants table (~45) and Z9 (~294-307); SDD 56 3.1 D1 note, 4.2 text, formula comment and table, 4.11 "As built
(part 56g-2b)"; plan 56 (56g-2b notes, a new dated note). SDD 56 and plan 56 each get a dated line "gap returned to
16 under #61 (SDD 61 D9)"; this SDD links back.

### 4.8 Budgets (D12 risk settled)

**Glow text, menu layer** (its own `FSOLHudTextList`, 80 today). Lines added per frame, worst case, counted from the
`MenuText` / `BeginCardContent` call sites: date card 4, speed card 6 (Speed, Frame, AbsoluteSpeed, Cap, Assist,
GMeter), TARGET card 3, info card 5, radial menu 13 (title, reason, 11 items) = **31**; the open key card adds
**49** (48 entries + title) = **80 of 80, zero headroom**, and #56 part 56h's zoom readouts (planned on the panel) would
push it over, dropping lines silently except for the dropped count. **Settled by C4:** `MENU_LAYER_MAX_TEXTS` = 128
(reserved once: the menu layer's text storage is about 7.0 KB at 128 lines against about 4.4 KB at 80, +2.7 KB once
at construction, `FSOLHudTextItem` about 56 B; 128 - 80 = 48 lines of headroom). The smoke asserts zero dropped menu-layer texts and shapes with the
radial, the info card, the TARGET card and the key card all open.

**Glow text, HUD layer** (`HUD_MAX_TEXTS` 80): the hint line's slot is freed, the icon's "?" takes one: net zero.

**Shapes, menu layer** (`MENU_LAYER_MAX_SHAPES` 512; `CARD_MAX_SHAPES` 10 covers only a card's frame): the open card
adds 10 (frame) + 96 (24 keycaps x 4 lines) + 1 (separator) = 107. The smoke records the menu layer's peak shape
count with everything open and fails above 448 (one eighth headroom); if it binds, the keycaps become one faint box
each (24 shapes).

**Shapes, HUD layer** (`HUD_MAX_SHAPES` 4096): the icon adds 16 / 17 / 18 (idle / hover / open), if its arcs land
on the HUD layer (61c trap 1, 4.3; otherwise its 8 arcs count on the menu layer).

**Backings** (`HUD_MAX_PANELS` 32, per layer): the card adds one on the menu layer.

### 4.9 Frame flow (flight, HUD)

`DrawHUD`: reset (`ClearIconHits`, `ClearKeyMenuRects`), ..., `DrawInfoBlock` (date card, then the icon and, when its
anim is visible, the key card; `SetKeyMenuRects`), `AddHudAvoidBox(mLastHintsRect)` (map only, invalid in flight),
`DrawInteraction` (radial, info card at 75), ..., pilot block at 64 s, route marker, radar, zoom panel (gap 16). The
pawn's tick (before the next `DrawHUD`) runs `UpdateHover`, and `HandleFire` runs on input; both use the previous
frame's rects. Precisely: input is processed before the pawn's tick in a frame, so the icon flag `HandleFire` sees in
frame N was computed by the pawn tick of N - 1 against the rects of `DrawHUD` N - 2, while its classify call tests the
cursor against the rects of `DrawHUD` N - 1 (both must agree for an `Icon` press, as for the radial's "hovered at the
last update" rule). The rects carry a `GFrameCounter` stamp and count only in their frame and the next (4.5, "As built
in 61b").

### 4.10 Constants (`SOLConstants.h`)

New namespace `SOL::KeyMenu` (UI px at the 720 px canvas, x s): `ICON_SIZE_PX` 18, `ICON_GAP_PX` 6,
`ICON_CORNER_PX` 4 (proposed), `ICON_FACE_INSET_PX` 3 (proposed), `ICON_FACE_RAISE_PX` 1 (proposed),
`ICON_IDLE_INTENSITY` 0.7, `ICON_HOVER_FILL` 0.12 (proposed), `ICON_OPEN_FILL` 0.25 (proposed), `CONNECTOR_PX` 3,
`COLUMNS` 3, `ROWS` 8, `ENTRY_COUNT` 24 (= `COLUMNS x ROWS`, static_assert against the table), `TITLE_ROW_PX` 21,
`ROW_PX` 17, `CAP_HEIGHT_PX` 14, `CAP_PAD_PX` 4, `CAP_LABEL_GAP_PX` 5, `COLUMN_GAP_PX` 12, `CAP_INTENSITY` 0.35
(proposed), `MIN_LABEL_PX_1080` 10 (D20, 10 px at 1080p = 6.7 UI px, proposed by the 61a test author, confirmed by the user on
2026-12-06) with `MIN_LABEL_REFERENCE_HEIGHT_PX` 1080. `ORBIT_ENTRY` 19. Changed: `SOL::Interact::INFO_CARD_TOP_PX` 75, `SOL::TargetZoom::PANEL_GAP_PX` 16. New:
`SOL::HoloMenu::MENU_LAYER_MAX_TEXTS` 128. "Proposed" values are tuned in the 61c look check against the mockup and
reported. Reused: `HUD_MARGIN_PX`, `HUD_PANEL_PADDING_PX`, `SOL::Interact::ICON_HIT_SLACK_PX`.

## 5. Pure functions and test contract

`UI/SOLKeyMenu.{h,cpp}` (namespace `SOLKeyMenu`, plain C++, no UObject): `BuildEntryTexts`, `ComputeLayout`,
`IconRect`, `IconHitRect`, `CardContentOrigin`, `ClassifyPress`, `IconLook`, `FSOLKeyMenuState::Toggle`. Tests:
`Source/SOLTest/Tests/KeyMenuTest.cpp`, `SOLTest.KeyMenu.<Case>`, written by a separate spec-only author from this
section (no implementation shown). Supported sizes: 1280x720, 1920x1080, 2560x1440, 3840x2160, plus heights 540 and 900
(s = 0.75, 1.25) for the formulas.

| # | Case | Contract |
|---|---|---|
| K1 | `EntryTable` | 24 entries, `COLUMNS x ROWS`; the order, bindings, separators and labels of the 4.4 table; every `EBinding` named at most once; `ORBIT_ENTRY` is the ToggleOrbitLines row |
| K2 | `EntryTextsDefault` | From `SOLKeyBindings::DefaultKeys()`: the 24 default key texts of 4.4 (`T/R/F/X`, `[ ]`, `- =`, `Shift+M`, `RShift+O`, `LMB`, ...) and labels; the orbit labels `orbits ON` / `orbits OFF` |
| K3 | `EntryTextsRebind` | Fire rebound to `K` gives entry 10 key `K` and nothing else changes; a chord binding keeps its prefix; a short key array gives `BindingDisplayName`'s own result for the missing ones |
| K4 | `LayoutGrid` | With synthetic widths: column-major placement, equal cap widths per column (widest key + 2 x 4), key centred in its cap, label at cap right + 5, column gap 12, rows 17 under a 21 title row, content 157 tall (the 21 / 157 are mockup figures, to be re-measured in 61a, D16, no "click ? to close" line in them); every rect scales linearly with s; no two caps or labels overlap; all inside the content rect |
| K5 | `IconRect` | (16 s, B + 6 s) to (34 s, B + 24 s) for any date card bottom B, at the six heights; moves by exactly 20 s when B moves by 20 s |
| K6 | `CardRect` | Card content origin (16 s, icon bottom + 14 s), rect top = icon bottom + 6 s; the card's left rect edge 8 s; at the four sizes the open card does not intersect the speed card rect (8 s, H - 174 s)-(264 s, H - 9 s) and the icon does not intersect the date card rect |
| K7 | `HitTest` | Icon hit = the icon grown by 6 s: inside, on the edge, 1 px outside the slack; card hit = its rect, exclusive outside; invalid rects never hit; NaN cursor never hits |
| K8 | `ClassifyPress` | `Icon` only when the icon was hovered at the last update; icon wins over the card; `Card` only with a valid (open) card rect; `None` otherwise; a press in the slack ring between icon and card is `Icon` |
| K9 | `IconLook` | Idle 0.7 / no fill / no connector; hover 1.0 / hover fill; open 1.0 / open fill / connector (hover while open = open); the symbol builder adds 8 Line + 8 Arc outline primitives (outer arcs `ICON_CORNER_PX` s, face arcs `ICON_CORNER_PX - ICON_FACE_INSET_PX` s), 16 / 17 / 18 shapes (idle / hover / open) and one "?" text centred on the face (B = (0.5, 0.5), `UiScale` = s); an invalid scale or top-left appends nothing |
| K10 | `ToggleState` | Default closed; one toggle opens, two close; no other input changes it |
| K11 | `Constants` | Every `SOL::KeyMenu` value of 4.10 by name, `MENU_LAYER_MAX_TEXTS` >= 31 + 49 + 16 (the 4.8 sum with headroom), the wide-label minimum of D20 |
| K12 | `WideLabelShrinks` | D20: a key text wider than its key cell is drawn shrunk so it fits, the shrink never goes below `MIN_LABEL_PX_1080` (10 px at 1080p = about 6.7 UI px, confirmed, proportional to the viewport height at the six heights), a key text that fits is unscaled (factor 1), one that still does not fit at the minimum is clipped to its key cell, the exact boundary fit == floor is not clipped, and the card rect, every cell rect and every other key are identical to the default layout (card size unchanged) |
| K13 | `RectsFresh` | (61b review, test-after) `AreRectsFresh(stamp, now)`: true for `now - stamp` of 0 and 1, false from 2; unsigned, so a stamp at the counter's last value is fresh at 0 and stale at 1, and a stamp ahead of now is stale |

**As written by the 61a test author.** The exact signatures, the extra types and the constants are in the contract block
at the top of `Source/SOLTest/Tests/KeyMenuTest.cpp` (it is the contract the implementation follows). Additions beyond
4.10: `MIN_LABEL_REFERENCE_HEIGHT_PX` 1080; the `KEY_MENU_*` texts (`KEY_MENU_ENTRIES`, `KEY_MENU_TITLE`,
`KEY_MENU_ORBITS_ON`, `KEY_MENU_ORBITS_OFF`) and `KEY_MENU_MAX_BINDINGS` 4 in `SOLMenuText.h`; `IsInIconHit` and
`IsInCard` (the two hit tests `ClassifyPress` is built from); `ESOLKeyMenuIconState` (Idle, Hover, Open);
`FitTextToCell(textWidthPx, cellWidthPx, nativeFontPx)` with no UI-scale parameter (the scale cancels);
`ComputeLayout` taking both the default and the current key widths (`FSOLKeyMenuWidths::DefaultKeyPx` size the caps,
`KeyPx` are the drawn texts), which keeps the card fixed under D20, so the HUD measures 24 more texts on a rebuild: 73
measurements once per rebind (`FSlateFontMeasure`, 4.4), not per frame. The provisional choices of the author are
C10-C15 (3.3).

Not unit cases, on purpose: the default card size (461 x 173 UI px) depends on the real font, so `-SOLSmokeKeyMenu`
checks it within 1 UI px; the info card constant (`INFO_CARD_TOP_PX` 75, the 8 s relation to the TARGET card) is pinned
by the updated `SOLTest.TargetZoomHud.PanelClearance` rows in the commit that moves the card (D8). K4 and K12 encode decision D20
(fixed card, shrink then clip), answered on 2026-12-06; the minimum `MIN_LABEL_PX_1080` 10 px at 1080p (about 6.7 UI
px) was proposed by the 61a test author and confirmed by the user on 2026-12-06.
`HudFormatTest` `KeyHints` is deleted with `FormatFlightKeyHints`; its rebind coverage moves to K3.

## 6. Module edges and files

New: `UI/SOLKeyMenu.{h,cpp}` (pure), `UI/SOLKeyMenuSmoke.{h,cpp}` (C9), `Tests/KeyMenuTest.cpp`. Changed:
`UI/SOLFlightHud.{h,cpp}`, `UI/SOLHudFormat.{h,cpp}` (line removed), `UI/SOLHudSymbols.{h,cpp}`, `UI/SOLHudLines.h`
(`ESOLHudCard::KeyMenu`), `HudEvents/SOLHudBus.h` (`ToggleKeyMenu`), `Interaction/SOLInteractionSubsystem.{h,cpp}`
(rects, hover, `ClassifyKeyMenuPress`), `Ship/SOLShipPawn.cpp` (`HandleFire`), `Menu/SOLMenuText.h` (entry table,
glossary rows, deleted hint formats), `Menu/SOLGlossary.cpp`, `SOLConstants.h`, the #56 files of 4.7, the tests and
smokes of 9. Added by the 61a review (the 61c traps of 4.3): `UI/SOLHudTextList.{h,cpp}` (a clip rect per
`FSOLHudTextItem`), `UI/SOLHudShapeLayer.{h,cpp}` (the icon's arcs on the HUD layer, the face fill's shape),
`Menu/SOLHudSymbolView.cpp` (a Text path for the glossary "?"). **No new module edge:** UI -> Interaction, Interaction -> UI (`SOLOverlayIcons.h`, `SOLHudFormat.h`),
Ship -> Interaction, Ship -> HudEvents all exist. The pawn and the HUD still do not include each other.
As built in 61b (2026-12-06): `Interaction/SOLInteractionSubsystem.h` includes `UI/SOLKeyMenu.h`, needed for the
by-value `FSOLKeyMenuRects` member; it is light (`SOLConstants.h`, `CoreMinimal.h`) and adds no module edge (Interaction
-> UI already exists at header level: `SOLActionTable.h` includes `UI/SOLOverlayIcons.h`). `Ship/SOLShipPawn.cpp`
includes it too; `Tests/InteractMenusTest.cpp`, `HudEventBusTest.cpp`, `HudShapeLayerTest.cpp` (the latter now
includes `UI/SOLFlightHud.h` for `MakeMenuLayer`) and `KeyMenuTest.cpp` (K13) gained the 61b cases.

## 7. Performance

- **CPU, closed:** one rect function, about 18 shapes, one text, one rect hand-over and two box tests in the pawn
  tick. **Open:** 49 `FText` reference-count copies into a reserved list, about 107 menu-layer shapes, one backing.
  No allocation, no string building, no measurement after the first frame of a rebind. Proposed gate (reported, a miss
  goes to the user): `DrawHUD` open minus closed <= 0.02 ms game thread at 1920x1080 (stat or Insights, three-run
  median); closed vs the old hint line within noise.
- **GPU:** 49 extra glow-text runs and about 107 quads on the menu layer while open. Proposed gate: HUD + menu layer
  open minus closed <= 0.05 ms at 1920x1080; 3840x2160 and the XR-4 one-eye figure recorded only (VR deferred).
- **Rebind:** `BuildEntryTexts` and 73 width measurements (`FSlateFontMeasure`, 4.4) once per binding change (off the
  hot path); 25 if the default key and label widths are measured once per HUD life (61c option).

## 8. Risks

- **Glow-text capacity:** settled by C4 (4.8); the smoke still asserts zero dropped lines and shapes.
- **Click eating:** a wrong predicate stops the guns or fires through the card. Covered by K7 / K8 and the smoke
  (icon toggles, card swallows, outside fires, steering blocks). The "hovered at the last update" rule means a click
  in the first tick after the cursor reaches the icon fires (as the radial); accepted precedent.
- **Stale rects:** cleared at every `DrawHUD` start and set only when drawn (C1); `EndPlay` clears them too. A frame
  with no `DrawHUD` at all (`AHUD::PostRender` skips it without a canvas or with `bShowHUD` false, e.g. the dev
  `showhud` command, while the pawn keeps ticking) clears nothing, so the rects carry a `GFrameCounter` stamp
  (`SetKeyMenuRects`) and `UpdateHover` / `ClassifyKeyMenuPress` treat rects stamped more than one frame ago as absent
  (`SOLKeyMenu::AreRectsFresh`, K13; tested on the subsystem in `SOLTest.InteractMenus.KeyMenuStale`). 61c must
  therefore hand the rects over in every frame it draws the icon (a stamp older than one frame means "not drawn").
  The smoke also checks the "Show flight HUD" setting. The overlay icon hits have the same hazard and stay unchanged
  for now (`TECH_DEBT.md`, 2026-12-06).
- **No player ship:** the pawn's `Tick` returns before `UpdateInteraction` while `HasPlayerShip()` is false, so the
  hover flags and the cursor freeze, but `HandleFire` still runs. Harmless while the rects are cleared or stale then.
  Note for 61c: `DrawInfoBlock` runs before the HUD's own `HasPlayerShip()` return in `DrawHUD`, so if 61c draws the
  icon and hands over its rects without a player ship, a press at the frozen cursor with a frozen icon flag could still
  toggle the card; 61c hands the rects over only with a player ship (or `HandleFire` checks it).
- **The HUD never sees the cursor:** hover and press decisions live in the interaction subsystem; the HUD reads only
  the hover flags (one frame late, as the overlay icons).
- **Vacuous smoke checks:** the route-overlay check becomes "route marker clear of the key icon and the date card and
  at its no-hint place (y = 64 s or the autopilot block bottom)", which fails if the marker moved; the menu smoke checks
  the key menu's Fire entry text (`K`), not a removed string.
- **Overlap with centred top elements while open:** the top-centre autopilot / chase / route block (y 64 s down to
  about 148 s, centred) reaches the card's right edge (469 s) once it is wider than about 342 UI px at 1280x720; the
  one-time controls-changed notice at 0.2 H (about 935 UI px wide, centred) crosses it too. No dodge is designed
  (D17, accepted); the smoke measures and reports both, and a visible overlap in practice goes to `TECH_DEBT.md`.
- **#56 is in progress:** the D8 / D9 pins are in #56's files; parts 61c and 61d must not run while a #56 part is
  mid-flight (plan).
- **New card value:** code or smokes that loop over `ESOLHudCard::Count` and expect every card drawn (card stats,
  glossary, hologram smokes) see a fifth card that is usually not drawn; each loop is reviewed in 61c.
- **Commit coupling:** the new `ESOLHudSymbol` / `ESOLHudCard` values fail the glossary coverage tests until their
  glossary row exists, and any glossary row change fails `SOLTest.PlayerGuide.UpToDate` (its input hash covers every
  glossary entry) until the guide is regenerated; the enum values, the rows, the rewritten "Key hints and notices"
  text and the regenerated guide therefore land in one commit (61c).
- **Glossary pages:** a new Flight HUD row may add a page to the 8-entry stack (6 pages now), changing the
  `33-help-glossary-flight-hud*.png` set and the player guide.

## 9. Verification

- **Tests:** `SOLTest.KeyMenu.*` (K1-K12, red on stubs, then green; K13 added test-after by the 61b review); updated `SOLTest.TargetZoom.PanelLayout` and
  constant pin, `SOLTest.TargetZoomHud.PanelClearance`, `SOLTest.Glossary.*` coverage (`CoversHudCards`,
  `CoverageTable`, `EverySymbolBuilds`, `EveryRowHasArt`), `HudSymbolsTest`, `SOLTest.PlayerGuide.UpToDate`; the
  full suite green (`Tools\RunTests.bat`).
- **`-SOLSmokeKeyMenu`** (new, at 1280x720, 1920x1080, 2560x1440, 3840x2160 in one run, window size limit lifted):
  the icon rect = `IconRect(date card rect)` as drawn, with and without the surface-lock line; scripted cursor
  (`SetFlightCursorScripted(true)`): the default card is 461 x 173 UI px within 1 UI px; hover lights the icon; press on the icon opens (card drawn, rect handed over);
  press inside the card fires no bolt; press outside fires; press on the icon closes; with steering held the press
  fires and the card state does not change; rebind Fire to K and the entry shows `K`; Alt+O flips the orbit row;
  zero overlap of the icon with the date card and of the open card with the speed card; the steering-ring crossing,
  the top-centre block and controls-notice overlaps reported in px (D17, measured and reported, no dodge);
  the card size re-measured against the real font (D16: mockup figures, no "click ? to close" line);
  a rebound wide key text shrinks within its key cell and the fixed card (D20); the open cue requested exactly once per open
  and not on close, hover or the return from the map (D19: `GetCueRequestCount(ESOLHoloCue::Open)` before and after
  each step); the info card rect 8 UI px (within 1 px) under the
  TARGET card rect; zero dropped texts and shapes with radial, info, TARGET and key card open, with the menu layer's
  peak counts logged; with steering held (cursor hidden) the icon is still drawn in its idle look and the open state is unchanged (D15);
  with the map open no icon or card is drawn and a press at its place does nothing, and closing the map brings the
  card back as it was left (D18); **`ASOLFlightHud::IsKeyMenuOpen()` flips after a REAL press at the icon (the
  scripted cursor and the Fire input through `HandleFire`, not a bus command sent by the smoke) and does not flip after
  a press elsewhere** (61b review: the toggle case in `HandleHudCommand`, the clears in `DrawHUD` and `EndPlay` and the
  `HandleFire` branch have no automated coverage before 61e; `SOLTest.HudEventBus.KeyMenuCommand` only checks the
  bus); and an info card shown
  over the map does not overlap the map hint lines at 1280x720; with the HUD hidden no icon and no press either. Screenshots (closed and open) at 1920x1080 and 3840x2160 for the user.
- **Updated smokes:** `-SOLSmokeTargetZoom -SOLZoomHud` Layout (gap 16 numbers, info card at 75), `-SOLMenuSmoke` rebind
  check, `-SOLSmokeRouteOverlay` (non-vacuous), `-SOLSmokeInteract` (re-run: radial, Fire off icon), `-SOLSmokeHud`.
- **Performance:** section 7, measured and stated in the plan notes.

## 10. Persistence

None. `mKeyMenuState` (`FSOLKeyMenuState`) and the cached texts are plain members of the HUD actor (closed at construction, D7), the rects
live in the interaction subsystem for one frame. No settings field, no save field, no key binding:
`SAVE_VERSION` 13, `KEY_BINDING_LAYOUT_VERSION` 10. A part that finds it needs a saved value stops and reports.

## 11. Docs to sync

- `Docs/GAME_MECHANICS.md`: ~15 (the hint line follows the keys: now the key card), ~103 (Flight HUD row), ~193
  (route marker no longer moves below the key-hint lines in flight), ~206 (surface-lock row), ~240 (info card "top
  right under the target readout", at 75), ~408 (lane labels avoid list), a new HUD / controls row "Key card (#61)".
- In-game: `SOLMenuText.h` glossary row "Key hints and notices" rewritten (the contextual hints and the map hint
  lines), a new "Key card" row (Flight HUD tab, symbol `KeyMenuIcon`); `Docs/PLAYER_GUIDE.md` and the
  `33-help-glossary-flight-hud*.png` pages regenerated with `Tools\WritePlayerGuide.bat`.
- `Docs/ARCHITECTURE.md`: ~53 (mermaid label), ~125 (HUD commands list gains the key menu toggle), ~168, ~307, ~322,
  ~482 (`-SOLSmokeKeyMenu` in the flag table), the new `UI/SOLKeyMenu` file and the rect hand-over; mermaid rules
  (no `;` in sequence text, quoted labels), rendered or reviewed by eye and said which.
- `Docs/SDDs/8-hud-menus-settings.md`: **Amendment 5** (dated, issue #61): the flight key-hint line is replaced by the
  key icon and card; SDDs 21, 22, 42, 20, 4, 33, 49 and plans 19, 7, 4 stay as dated history.
- SDD 56 / plan 56 / contract 56: the D9 notes and numbers (4.7).
- `Docs/TECH_DEBT.md`: delete the "key-hints line cut off at 1000 px" item (~50); ~105 (lane labels avoid list:
  "the key-hint line" -> "the map hint lines, the key icon and the key card").
- `Docs/ToDo/centred-gui-layout.md`: one line: the #61 icon and card anchor rules (`SOLKeyMenu::IconRect`,
  `CardContentOrigin`) are the first things to move with the centred layout.
- `Docs/Plans/STATUS.md` (#61 to In progress, then Done), README gallery 2-3 shots (`Docs/Images/61-*`), metrics.

## 12. Open questions

**None open.** All seven were answered by the user on 2026-12-06 through the question tool. Resolved trail (the answers
are decisions D14-D20 in section 3.1; the 17 screenshots of (a) are `37-hud-glow-default`, `42-hologram-cards`,
`42-radial-hologram`, `42-overlay-menu-hologram`, `chase-down-hud-burst`, `chase-down-hud-cool`,
`chase-down-radial-menu`, `34-overlay-profile-tag`, `34-overlay-profile-tabs`, `36-radar-manual-1km-no-target`,
`50-lane-auto-hold`, `50-lane-merge-readout`, `50-lane-traffic-flow`, `49-lane-tunnel-inside`,
`51-thruster-flame-player-warpower`, `53-sun-safety-radial-menu`, `53-lane-network-earth-hub`):

| # | Question | Resolved as |
|---|---|---|
| (a) | Re-shoot the 17 screenshots that show the old hint line? | D14: leave as dated history, only `33-help` pages regenerate, 2-3 new shots in 61f |
| (b) | Icon dim or hide while it cannot be clicked? | D15: stays drawn in its idle look, state unchanged |
| (c) | Keep the "click ? to close" note? | D16: no note, layout numbers to be re-measured, not invented |
| (d) | Overlap with the top-centre block and the controls notice while open? | D17: accept, measure and report, no dodge, TECH_DEBT if it shows |
| (e) | Icon and card with the map open, in a warp, under the pause menu, HUD hidden? | D18: the flight HUD's own hide rules plus hidden while the jump map is open, state kept in memory |
| (f) | Sounds? | D19: reuse the info card's open cue on open only, no new assets |
| (g) | A rebound key text wider than its cell? | D20: shrink that label to fit, never below the minimum, card size unchanged, clip beyond that, test K12 |

## 13. Change log

- 2026-12-06: drafted from the grill-me decisions D1-D13 (user, 2026-12-06), the approved mockups (P1, design (f),
  3 x 8 card) and a code survey at `58ee5b6`. Open questions (a)-(c) deferred by the user, (d)-(g) added while drafting.
- 2026-12-06: the user answered all open questions (a)-(g) through the question tool. Recorded as D14-D20 (3.1), applied
  in 4.3-4.5, 4.10, 5 (new case K12, K4 and K11 updated), 8, 9, 12 (resolved trail). The card numbers that may have
  included the dropped "click ? to close" line (461 x 173, 21, 157) are marked "to be re-measured in 61a / 61e".
  `MIN_LABEL_PX` (default recommendation 10 px at 1080p = about 6.7 UI px) awaits the user's confirmation in the first
  61a report.
- 2026-12-06: the user confirmed `MIN_LABEL_PX_1080` = 10 (D20); the "recommendation / to be confirmed" wording is
  removed from 3.1, 4.4, 4.10, 5.
- 2026-12-06 (61a): the test author's `KeyMenuTest.cpp` exists, stubs built, red run recorded. Section 5 gains the
  "As written by the 61a test author" paragraph, 3.3 gains C10-C15, D15 / 4.3 clarified ("not clickable" = no hover
  look only), the menu layer headroom is 128 - 80 = 48 lines (was written 47).
- 2026-12-06 (61a, review fixes): implementation green (`SOLTest.KeyMenu` 12/12, full suite 2303/2303), fresh
  adversarial review done with no blocker, its fixes applied. 4.3: the icon's primitives and shape counts pinned
  (8 Line + 8 Arc, 16 / 17 / 18), a `Text` primitive's B is its alignment and the "?" is centre-aligned, the five 61c
  traps added; 4.4: the D20 floor formula corrected to (`MIN_LABEL_PX_1080` x 720 / 1080) / native font px (C11), the
  key text no longer called a "label", the measurement is `FSlateFontMeasure` with 73 measurements per rebind (25 with
  the default widths measured once per HUD life, a 61c option); 4.5 / 10: the HUD holds `FSOLKeyMenuState` instead of
  a raw bool; 4.8, 5 (K9), 6 and 7 updated to match. After the fixes: `SOLTest.KeyMenu` 12/12, full suite
  2303/2303.
- 2026-12-06 (61b): click and hover plumbing built, inert. 4.5 gains "As built in 61b" (hover flags kept by
  `ClearKeyMenuRects`, `UpdateInteraction`, `mIs…` flag names, `MakeMenuLayer`, the `EndPlay` clear, verification
  getters); 6 gains the 61b include note. Full suite 2308/2308, `-SOLSmokeInteract` 18/18 before and after.
- 2026-12-06 (61b, review fixes): fresh adversarial review, no blocker. Key menu rects now carry a `GFrameCounter` stamp
  and count only in their frame and the next (`SOLKeyMenu::AreRectsFresh`, K13; 4.5 As built, 4.9, 8); the overlay
  icon hits' same hazard went to `TECH_DEBT.md`; `EndPlay` also clears the icon hits; 4.1 and 4.5 step 3 say
  `UpdateInteraction`; 4.8 text storage figures corrected; 4.9 states which rects the press and the flag see; 6 header
  include reworded; 8 gains the frame stamp and the no-player-ship note; 9 requires the smoke to assert
  `IsKeyMenuOpen()` after a real press; the tautological bus test became `SOLTest.HudEventBus.KeyMenuCommand`; new
  subsystem cases `SOLTest.InteractMenus.KeyMenuStale` and `.KeyMenuRadialCancel`. Full suite 2311/2311, `-SOLSmokeInteract`
  18/18.
