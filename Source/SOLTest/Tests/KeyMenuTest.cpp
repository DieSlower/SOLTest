/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Menu/SOLKeyBindings.h"
#include "Menu/SOLMenuText.h"
#include "Npc/SOLNpcTierProcessor.h"
#include "SOLConstants.h"
#include "UI/SOLHoloMenuMath.h"
#include "UI/SOLHudShapeBatch.h"
#include "UI/SOLHudShapeMath.h"
#include "UI/SOLHudSymbols.h"
#include "UI/SOLKeyMenu.h"
#include "UI/SOLOverlayIconLayer.h"
#include "Universe/SOLAnchorSubsystem.h"
#include "Universe/SOLBodyRegistry.h"
#include "Universe/SOLBodyRegistrySubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/*
 * Tests for the issue #61 HUD key menu (Docs/SDDs/61-hud-key-menu.md sections 4.3-4.5, 4.10 and 5, cases K1-K12),
 * written against the spec before the production code existed; K13 (AreRectsFresh) was added test-after by the 61b
 * review, K14 (the key text draw position and clip) by the 61c look check and K15 (IsCardContinuous,
 * ShouldPlayOpenCue) by the 61c review. Part 61f (user answers 2026-12-09, written before the code): K9 and K11 follow
 * the keyboard glyph that replaces the keycap "?" (mockup row (d)); K16 (HiddenByCard) and K17 (OverlayIconsUnderCard)
 * hide the overlay icons under the open key card; K18 (CardFitsVertically) and K19 (IconDotsScale) close the
 * whole-ticket review's test nits. The 61f icon-look redo (user answer 2026-12-09 after the 720p / 1080p / 4K crops,
 * written before the code): the icon grows from 18 to 24 UI px with larger, wider spaced key dots (K9, K11, K19), the
 * hover / open fill becomes a rounded panel that follows the outline's corners (K9's coverage check), the open
 * connector sits on a whole device pixel (K9, K20 ConnectorOnPixel), and K5 / K6 pin the card 6 UI px lower. The 61f
 * look round 2 (user answers 2026-12-09 after the 24 px crops, written before the code): the key block's outline is ONE
 * RoundedOutline primitive instead of 4 Line + 4 Arc (K9; the 1 px side step, halo seam and join hot pixels go), and
 * the icon's halo scales with the UI scale (K21 IconGlowFactor, K11 its two constants). K21 was written before the
 * numbers were picked, so it pins the function's SHAPE with the constants read symbolically; the user then picked
 * candidate B (ICON_GLOW_FULL_SCALE 3, ICON_GLOW_MIN_FACTOR 0.2), which K11 pins with the factor at 720p, 1080p, 4K and
 * the floor. How the HUD applies it (SetGlowOverride(the HUD's glow scale x IconGlowFactor(s)) around the icon's
 * replay, then ClearGlowOverride) is not unit-testable here: the key menu smoke's a-icon-glow and
 * a-glow-override-cleared checks read the HUD batch with the card open (the icon's quads carry that g, the fill none,
 * and the batch's override is cleared after the icon), at the four smoke sizes.
 *
 * API CONTRACT USED BY THESE TESTS
 * ================================
 * Every size is in UI px at the 720 px canvas; s = SOLHoloMenu::UiScaleForHeight(viewport height) (height / 720, no
 * cap, no floor). Screen rects are FBox2D in canvas px (= viewport px). "Native" widths are text widths measured at the
 * font's native size, i.e. UI px at s = 1 (the HUD draws them x s).
 *
 * --- SOLConstants.h, namespace SOL::KeyMenu (values as built and tuned; the 61c look check tuned the fills, the
 *     connector and the cap and separator glows; 61f changed the icon to the keyboard glyph and its look redo grew it
 *     to 24 UI px) ---
 *     inline constexpr float ICON_SIZE_PX = 24.0f;               // Icon rect side (layout and hit rect; was 18)
 *     inline constexpr float ICON_GAP_PX = 6.0f;                 // Date card to icon, icon to card
 *     inline constexpr float ICON_BODY_HEIGHT_PX = 18.0f;        // The key block (4:3), full icon width, centred
 *     inline constexpr float ICON_CORNER_PX = 4.0f;              // The key block's corner radius
 *     inline constexpr float ICON_KEY_DOT_RADIUS_PX = 1.0f;      // One key dot (2 px across at 720p)
 *     inline constexpr float ICON_KEY_PITCH_PX = 4.0f;           // Key dot pitch along a row (2 px gaps at 720p)
 *     inline constexpr float ICON_KEY_ROW1_PX = 5.0f;            // The 5-dot row below the body top
 *     inline constexpr float ICON_KEY_ROW2_PX = 9.0f;            // The 4-dot row below the body top (rows 4 apart)
 *     inline constexpr float ICON_SPACE_BAR_Y_PX = 13.0f;        // The space bar below the body top
 *     inline constexpr float ICON_SPACE_BAR_HALF_PX = 5.0f;      // Half the space bar's length
 *     inline constexpr float ICON_IDLE_INTENSITY = 0.7f;         // Idle outline glow
 *     inline constexpr float ICON_HOVER_FILL = 0.05f;            // Hover fill glow
 *     inline constexpr float ICON_OPEN_FILL = 0.15f;             // Open fill glow
 *     inline constexpr float ICON_FILL_COVERAGE = 1.0f;          // The rounded-panel fill's Fill (coverage)
 *     inline constexpr float ICON_GLYPH_INTENSITY = 1.0f;        // Key dots and space bar in every state
 *     inline constexpr float ICON_GLOW_FULL_SCALE = 3.0f;        // Look round 2 (the user's pick, candidate B): the UI
 *                                                                // scale at and above which the icon gets the HUD's
 *                                                                // full glow (4K)
 *     inline constexpr float ICON_GLOW_MIN_FACTOR = 0.2f;        // Look round 2 (candidate B): IconGlowFactor's floor
 *     (K11 pins both, and IconGlowFactor at s = 0.1, 1, 1.5 and 3)
 *     inline constexpr float CONNECTOR_PX = ICON_GAP_PX;         // 6: the open connector reaches the card's top edge
 *     (removed by 61f: ICON_FACE_INSET_PX, ICON_FACE_RAISE_PX; SOLMenuText::KEY_MENU_ICON_GLYPH is no longer drawn)
 *     inline constexpr int32 COLUMNS = 3;
 *     inline constexpr int32 ROWS = 8;
 *     inline constexpr int32 ENTRY_COUNT = COLUMNS * ROWS;       // 24
 *     inline constexpr int32 ORBIT_ENTRY = 19;                   // The ToggleOrbitLines row
 *     inline constexpr float TITLE_ROW_PX = 21.0f;
 *     inline constexpr float ROW_PX = 17.0f;
 *     inline constexpr float CAP_HEIGHT_PX = 14.0f;
 *     inline constexpr float CAP_PAD_PX = 4.0f;
 *     inline constexpr float CAP_LABEL_GAP_PX = 5.0f;
 *     inline constexpr float COLUMN_GAP_PX = 12.0f;
 *     inline constexpr float CAP_INTENSITY = 0.18f;              // Keycap outline glow, fainter than the labels
 *     inline constexpr float SEPARATOR_INTENSITY = 0.3f;         // The faint line under the title
 *     inline constexpr float MIN_LABEL_PX_1080 = 10.0f;          // D20: smallest key text, screen px at a 1080 px
 *     inline constexpr float MIN_LABEL_REFERENCE_HEIGHT_PX = 1080.0f;  // high viewport (proportional to the height)
 * --- SOLConstants.h, namespace SOL::HoloMenu (new) ---
 *     inline constexpr int32 MENU_LAYER_MAX_TEXTS = 128;
 * Reused: SOL::HudGeometry::HUD_MARGIN_PX (16), SOL::Hologram::HUD_PANEL_PADDING_PX (8),
 * SOL::Hologram::HUD_REFERENCE_HEIGHT_PX (720), SOL::Interact::ICON_HIT_SLACK_PX (6.0, double).
 *
 * --- Menu/SOLMenuText.h, namespace SOLMenuText (new; bindings named by SOLKeyBindings id, as KEY_SHORT_LABELS) ---
 *     inline constexpr int32 KEY_MENU_MAX_BINDINGS = 4;
 *     struct FKeyMenuEntry
 *     {
 *         const TCHAR* BindingIds[KEY_MENU_MAX_BINDINGS];  // SOLKeyBindings::FBindingDef::Id in order; unused nullptr
 *         int32 BindingCount;                              // 1..KEY_MENU_MAX_BINDINGS
 *         const TCHAR* Separator;                          // Joins several bindings' key texts; TEXT("") for one
 *         const TCHAR* Label;                              // The action label (ORBIT_ENTRY: the "orbits ON" text)
 *     };
 *     inline constexpr FKeyMenuEntry KEY_MENU_ENTRIES[] = { the 24 rows of SDD 61 4.4, in its order };
 *     inline constexpr const TCHAR* KEY_MENU_TITLE = TEXT("KEYS");
 *     inline constexpr const TCHAR* KEY_MENU_ORBITS_ON = TEXT("orbits ON");
 *     inline constexpr const TCHAR* KEY_MENU_ORBITS_OFF = TEXT("orbits OFF");
 *
 * --- UI/SOLKeyMenu.h (new, plain C++, no UObject; types at global scope, functions in namespace SOLKeyMenu) ---
 *     enum class ESOLKeyMenuPress : uint8 { None, Icon, Card };
 *     enum class ESOLKeyMenuIconState : uint8 { Idle, Hover, Open };
 *     struct FSOLKeyMenuRects { FBox2D Icon = FBox2D(ForceInit); FBox2D Card = FBox2D(ForceInit);
 *         float UiScale = 1.0f; };   // Card invalid while the card is closed (SDD 61 4.5, C7)
 *     struct FSOLKeyMenuIconLook { ESOLKeyMenuIconState State = ESOLKeyMenuIconState::Idle; float Intensity = 0.0f;
 *         float Fill = 0.0f; bool bConnector = false; };
 *     struct FSOLKeyMenuTextFit { float Scale = 1.0f; bool bClipped = false; };
 *     struct FSOLKeyMenuTexts { FString Keys[ENTRY_COUNT]; FString Labels[ENTRY_COUNT]; FString OrbitsOn;
 *         FString OrbitsOff; };
 *     struct FSOLKeyMenuWidths            // Native widths (UI px at s = 1), all zero-initialised ({})
 *     {
 *         float DefaultKeyPx[ENTRY_COUNT];  // Key texts at SOLKeyBindings::DefaultKeys(): they size the caps (D20)
 *         float KeyPx[ENTRY_COUNT];         // Key texts at the current bindings: centred, shrunk, clipped
 *         float LabelPx[ENTRY_COUNT];       // Action labels; ORBIT_ENTRY = the wider of the ON / OFF labels
 *         float KeyFontPx;                  // Native pixel height of the key text font
 *     };
 *     struct FSOLKeyMenuLayout            // Every FBox2D member defaults to FBox2D(ForceInit), every array to {}
 *     {
 *         FBox2D Content;                   // Card content rect
 *         FBox2D Card;                      // Content grown by HUD_PANEL_PADDING_PX s (the DrawCard rect)
 *         FBox2D Caps[ENTRY_COUNT];         // Keycap outline rects
 *         FBox2D KeyCells[ENTRY_COUNT];     // Caps[i] inset by CAP_PAD_PX s left and right (same Y): the key text's
 *                                           // cell, as wide as the column's widest DEFAULT key text x s
 *         FBox2D LabelCells[ENTRY_COUNT];   // X: cap right + CAP_LABEL_GAP_PX s .. column right; Y: the whole row
 *         double KeyTextX[ENTRY_COUNT];     // Left X of the drawn key text
 *         FSOLKeyMenuTextFit KeyFit[ENTRY_COUNT];
 *     };
 *     struct FSOLKeyMenuState { bool IsOpen() const; void Toggle(); private: bool mIsOpen = false; };
 *     namespace SOLKeyMenu
 *     {
 *         // Fills out (overwriting it): Keys[i] = BindingDisplayName of each of the entry's bindings joined by its
 *         // Separator; Labels[i] = the entry's Label; OrbitsOn / OrbitsOff = KEY_MENU_ORBITS_ON / OFF
 *         SOLTEST_API void BuildEntryTexts(const TArray<FString>& keys, FSOLKeyMenuTexts& out);
 *         // (HUD_MARGIN_PX s, date.Max.Y + ICON_GAP_PX s) .. + (ICON_SIZE_PX s, ICON_SIZE_PX s); FBox2D(ForceInit)
 *         // for an invalid date rect, a non-finite date.Max.Y or a uiScale that is not finite and > 0
 *         SOLTEST_API FBox2D IconRect(const FBox2D& dateCardRect, float uiScale);
 *         // iconRect grown by ICON_HIT_SLACK_PX s on every side; FBox2D(ForceInit) for an invalid icon rect
 *         SOLTEST_API FBox2D IconHitRect(const FBox2D& iconRect, float uiScale);
 *         // (HUD_MARGIN_PX s, icon.Max.Y + (ICON_GAP_PX + HUD_PANEL_PADDING_PX) s); (0, 0) for invalid inputs
 *         SOLTEST_API FVector2D CardContentOrigin(const FBox2D& iconRect, float uiScale);
 *         // Column-major 3 x 8 grid (entry i: column i / ROWS, row i % ROWS) at CardContentOrigin; per column:
 *         // key cell = widest DefaultKeyPx, cap = key cell + 2 CAP_PAD_PX, column = cap + CAP_LABEL_GAP_PX + widest
 *         // LabelPx; columns COLUMN_GAP_PX apart; row r top = origin.Y + (TITLE_ROW_PX + r ROW_PX) s; cap
 *         // CAP_HEIGHT_PX tall centred in its row; content height TITLE_ROW_PX + ROWS ROW_PX; KeyFit[i] =
 *         // FitTextToCell(KeyPx[i], column key cell, KeyFontPx); KeyTextX[i] = KeyCells[i].Min.X when clipped, else
 *         // centred in the cap at the drawn width KeyPx[i] s KeyFit[i].Scale. A negative or non-finite width counts as
 *         // 0. Invalid icon rect or uiScale: Content and Card are FBox2D(ForceInit)
 *         SOLTEST_API void ComputeLayout(const FBox2D& iconRect, float uiScale, const FSOLKeyMenuWidths& widths,
 *             FSOLKeyMenuLayout& out);
 *         // D20 shrink, all native (UI px at s = 1, so s cancels): floor = min(1, (MIN_LABEL_PX_1080 x
 *         // HUD_REFERENCE_HEIGHT_PX / MIN_LABEL_REFERENCE_HEIGHT_PX) / nativeFontPx) (1 for a font height that is not
 *         // finite and > 0); fit = textWidth <= cellWidth ? 1 : cellWidth / textWidth; Scale = max(fit, floor);
 *         // bClipped = fit < floor. A text width that is not finite and > 0 gives { 1, false }; a cell width that is
 *         // not finite and >= 0 counts as 0
 *         SOLTEST_API FSOLKeyMenuTextFit FitTextToCell(float textWidthPx, float cellWidthPx, float nativeFontPx);
 *         // Valid rects.Icon, finite cursor, inside or on IconHitRect(rects.Icon, rects.UiScale)
 *         SOLTEST_API bool IsInIconHit(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx);
 *         // Valid rects.Card, finite cursor, inside or on rects.Card
 *         SOLTEST_API bool IsInCard(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx);
 *         // Icon if bIconHoveredAtLastUpdate && IsInIconHit; else Card if IsInCard; else None
 *         SOLTEST_API ESOLKeyMenuPress ClassifyPress(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx,
 *             bool bIconHoveredAtLastUpdate);
 *         // bOpen: { Open, 1, ICON_OPEN_FILL, true }; else bHovered: { Hover, 1, ICON_HOVER_FILL, false };
 *         // else { Idle, ICON_IDLE_INTENSITY, 0, false } (the HUD passes the interaction hover flag, false whenever
 *         // the cursor is not free, so a not-clickable icon is Idle unless the card is open)
 *         SOLTEST_API FSOLKeyMenuIconLook IconLook(bool bHovered, bool bOpen);
 *         // Look round 2, new: the factor the HUD multiplies its glow scale g by for the icon's glow-lit shapes (the
 *         // halo scaled to the icon): clamp(uiScale / ICON_GLOW_FULL_SCALE, ICON_GLOW_MIN_FACTOR, 1); 1 for a uiScale
 *         // that is not finite and > 0 (K21)
 *         SOLTEST_API float IconGlowFactor(float uiScale);
 *         // Also covered (see UI/SOLKeyMenu.h): KeyTextDrawX, KeyTextClip (K14), AreRectsFresh (K13),
 *         // IsCardContinuous, ShouldPlayOpenCue (K15), PickLabel
 *         // 61f, new: false for an openCardRect that is not valid or has zero area (the "card not open" sentinel: the
 *         // HUD hands the card rect over only while the card is open, C7, so during the 0.2 s close fade the icons are
 *         // drawn again at once); otherwise true exactly when drawCentre lies inside the rect, edges inclusive (a NaN
 *         // centre lies nowhere)
 *         SOLTEST_API bool IsHiddenByCard(const FVector2D& drawCentre, const FBox2D& openCardRect);
 *     }
 *
 * --- UI/SOLOverlayIconLayer.h, FSOLOverlayIconFrame (61f, one field added) ---
 *     FBox2D KeyCardRect = FBox2D(ForceInit);   // The open key card's rect (canvas px), the same rect the HUD hands
 *                                               // to SetKeyMenuRects (C7, C8); invalid while the card is closed or
 *                                               // fading out. FSOLOverlayIconLayer::Draw skips every icon (all
 *                                               // categories) and every edge arrow whose draw centre
 *                                               // SOLKeyMenu::IsHiddenByCard hides: not drawn, not counted in
 *                                               // GetLastIconCount / GetLastArrowCount. No other card (info, TARGET,
 *                                               // radial menu) is part of it
 *
 * --- UI/SOLHudSymbols.h (forward-declares enum class ESOLKeyMenuIconState : uint8) ---
 *     // Look round 2, new primitive kind (appended after RoundedPanel): a glow-lit rounded-rect stroke, centre A, half
 *     // size B, corner radius RadiusPx (as RoundedPanel: the struct has no spare field), Intensity, Role; it spans
 *     // A +- B; AddToBatch replays it as FSOLHudShapeBatch::AddRoundedOutline (shape kind 6)
 *     ESOLHudPrimKind::RoundedOutline
 *     // Appends (no reset) the keyboard glyph icon (61f, mockup row (d)) with its top-left at topLeft and returns the
 *     // primitives appended. The icon rect is topLeft .. + ICON_SIZE_PX s (24 s); inside it:
 *     //   body: ONE RoundedOutline (look round 2; the 4 Line + 4 Arc outline is gone): A = the body's centre (the icon
 *     //     centre), B = (ICON_SIZE_PX / 2 s, ICON_BODY_HEIGHT_PX / 2 s) = (12 s, 9 s), so the body is full icon width
 *     //     and vertically centred (3 s above and below), RadiusPx = ICON_CORNER_PX s (4 s), Primary, Intensity =
 *     //     IconLook's line intensity;
 *     //   keys: 9 Dot (Primary, ICON_GLYPH_INTENSITY, radius ICON_KEY_DOT_RADIUS_PX s): 5 at body.Min.Y +
 *     //     ICON_KEY_ROW1_PX s, x = centre.X + {-2, -1, 0, 1, 2} ICON_KEY_PITCH_PX s (= {-8, -4, 0, 4, 8} s); 4 at
 *     //     body.Min.Y + ICON_KEY_ROW2_PX s, x = centre.X + {-1.5, -0.5, 0.5, 1.5} ICON_KEY_PITCH_PX s (= {-6, -2, 2,
 *     //     6} s);
 *     //   space bar: 1 Line (Primary, ICON_GLYPH_INTENSITY) at body.Min.Y + ICON_SPACE_BAR_Y_PX s from centre.X -
 *     //     ICON_SPACE_BAR_HALF_PX s to centre.X + ICON_SPACE_BAR_HALF_PX s;
 *     //   fill (icon-look redo): Hover and Open add ONE RoundedPanel (a crisp rounded rect) with the body's centre and
 *     //     half size and the SAME corner radius as the outline primitive, Primary, Fill ICON_FILL_COVERAGE, Intensity
 *     //     = IconLook's Fill; AS DRAWN (SOLHudShapeMath::RoundedPanelDistancePx) it covers the ROUNDED body (every
 *     //     point inside the outline, including 0.8 ICON_CORNER_PX s from each corner arc's centre on the 45 degree
 *     //     diagonal) and leaves each corner outside its arc uncovered (1.2 ICON_CORNER_PX s on the same diagonal), so
 *     //     neither a dark notch nor a square fill corner shows at the rounded outline; Idle adds no fill primitive;
 *     //   connector: Open adds one vertical Line (A.X == B.X exactly; Primary, IconLook's Intensity) from the body's
 *     //     bottom edge (y = body.Max.Y) straight down to icon.Max.Y + CONNECTOR_PX s (the card's top edge), at an X
 *     //     on a whole device pixel (an integer canvas px) within 0.5 px of the body's centre X (icon centre X);
 *     //   no Text primitive, no Arc primitive; exactly one Line when Idle or Hover (the space bar), two when Open (the
 *     //     space bar and the connector).
 *     // 11 / 12 / 13 primitives and replayed shapes for Idle / Hover / Open (outline 1 + key dots 9 + space bar 1, +
 *     // the fill, + the connector); everything but the connector inside the icon rect; a uiScale that is not finite
 *     // and > 0 or a non-finite topLeft returns 0 and appends nothing
 *     SOLTEST_API int32 SOLHudSymbols::AppendKeyMenuIcon(const FVector2D& topLeft, float uiScale,
 *         ESOLKeyMenuIconState state, FSOLHudSymbolPrims& out);
 *     // Build(ESOLHudSymbol::KeyMenuIcon) (glossary, SOLTest.HudSymbols.KeyMenuIconGlossary): the 11 primitives of the
 *     // idle icon with the outline's corner radius max(ICON_CORNER_PX s, SOL::Help::GLOSSARY_MIN_FEATURE_PX); the key
 *     // dots and the space bar scale with s and are NOT raised to the glossary floor
 */

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    constexpr double KEYMENUTEST_TOLERANCE_PX = 1.0e-3;        // Pixel comparisons
    constexpr double KEYMENUTEST_FACTOR_TOLERANCE = 1.0e-6;    // Scale factors and intensities
    constexpr double KEYMENUTEST_EXACT = 0.0;                  // Values that must be identical
    constexpr double KEYMENUTEST_OUTSIDE_PX = 1.0;             // "1 px outside" a hit rect
    constexpr float KEYMENUTEST_FULL_INTENSITY = 1.0f;         // Hover and open line intensity (SDD 61 4.3)
    constexpr int32 KEYMENUTEST_CORNERS = 4;                   // The key block's 4 rounded corners
    constexpr int32 KEYMENUTEST_KEY_DOTS = 9;                  // 5 + 4 key dots
    constexpr int32 KEYMENUTEST_OUTLINES = 1;                  // Look round 2: the body is one RoundedOutline
    constexpr int32 KEYMENUTEST_SPACE_BARS = 1;
    constexpr int32 KEYMENUTEST_IDLE_SHAPES = KEYMENUTEST_OUTLINES + KEYMENUTEST_KEY_DOTS + KEYMENUTEST_SPACE_BARS;
    static_assert(KEYMENUTEST_IDLE_SHAPES == 11, "primitives = replayed shapes: outline 1, dots 9, space bar 1");
    constexpr int32 KEYMENUTEST_FILLS = 1;                     // Hover / open add one RoundedPanel fill, and open adds
    constexpr int32 KEYMENUTEST_CONNECTORS = 1;                // the connector
    constexpr int32 KEYMENUTEST_ICON_MAX_SHAPES = 13;          // Shape bound of one icon: the open glyph, 11 + 1 + 1
    static_assert(KEYMENUTEST_IDLE_SHAPES + KEYMENUTEST_FILLS + KEYMENUTEST_CONNECTORS
        == KEYMENUTEST_ICON_MAX_SHAPES, "the bound is the open icon");
    constexpr float KEYMENUTEST_PAD_PX = 2.0f;                 // Glow pad of the symbol replay

    // The rounded fill's coverage check (icon-look redo), on the fill as drawn (KeyMenuTestFillCovers): a grid of
    // sample points over the body, each kept when it lies inside the rounded outline by at least the inset; the 45
    // degree corner points inside (0.8 r from the arc centre, must be covered) and outside the arc (1.2 r, inside the
    // bounding rect at 1.414 r, must not be covered)
    constexpr int32 KEYMENUTEST_FILL_GRID_X = 48;              // Grid intervals across the body (half a UI px at 24)
    constexpr int32 KEYMENUTEST_FILL_GRID_Y = 36;              // ... and down it (half a UI px at 18)
    constexpr double KEYMENUTEST_FILL_SAMPLE_INSET_PX = 0.01;  // Samples lie this far inside the rounded outline
    constexpr double KEYMENUTEST_FILL_CORNER_IN = 0.8;         // Corner point inside the arc, in corner radii
    constexpr double KEYMENUTEST_FILL_CORNER_OUT = 1.2;        // Corner point outside the arc, in corner radii

    // The open connector's pixel snap (K9, K20): within half a device px of the body centre X, on a whole pixel
    constexpr double KEYMENUTEST_CONNECTOR_SNAP_PX = 0.5;
    constexpr float KEYMENUTEST_SNAP_SCALES[] = { 1.0f, 1.5f, 2.0f, 3.0f, 1.7777f };   // 720p, 1080p, 1440p, 4K, and
                                                                                        // one off-grid scale
    const FVector2D KEYMENUTEST_SNAP_TOP_LEFT(100.3, 200.6);   // A fractional icon top-left (off the pixel grid)

    // One literal anchor of the 24 UI px icon at s = 1 with the date card bottom 78.7 (K5, K6): the icon rect, and the
    // card's top 6 UI px lower than with the old 18 UI px icon (108.7)
    constexpr double KEYMENUTEST_ICON_LITERAL_MIN_X = 16.0;
    constexpr double KEYMENUTEST_ICON_LITERAL_MIN_Y = 84.7;
    constexpr double KEYMENUTEST_ICON_LITERAL_MAX_X = 40.0;
    constexpr double KEYMENUTEST_ICON_LITERAL_MAX_Y = 108.7;
    constexpr double KEYMENUTEST_CARD_TOP_LITERAL_PX = 114.7;
    constexpr int32 KEYMENUTEST_NO_BINDING = -1;

    // The key dots' X offsets from the icon centre in ICON_KEY_PITCH_PX (61f mockup row (d): 5 keys, then 4 between)
    constexpr double KEYMENUTEST_ROW1_PITCHES[] = { -2.0, -1.0, 0.0, 1.0, 2.0 };
    constexpr double KEYMENUTEST_ROW2_PITCHES[] = { -1.5, -0.5, 0.5, 1.5 };
    static_assert(UE_ARRAY_COUNT(KEYMENUTEST_ROW1_PITCHES) + UE_ARRAY_COUNT(KEYMENUTEST_ROW2_PITCHES)
        == KEYMENUTEST_KEY_DOTS, "one offset per key dot");

    // UI scales the glyph's dots are checked at (K19), the smallest dot radius and the smallest edge-to-edge gap
    // between two key dots from the 720p-equivalent scale 1 up (icon-look redo: the 0.8 px dots 2.5 px apart merged
    // into a comb at 1280 x 720)
    constexpr float KEYMENUTEST_DOT_SCALES[] = { 1.0f, 1.5f, 3.0f };
    constexpr double KEYMENUTEST_MIN_DOT_RADIUS_PX = 1.0;
    constexpr double KEYMENUTEST_MIN_DOT_GAP_PX = 2.0;

    // The six heights of the formulas (s = 0.75, 1, 1.25, 1.5, 2, 3) and the four supported sizes (SDD 61 5)
    constexpr float KEYMENUTEST_HEIGHTS[] = { 540.0f, 720.0f, 900.0f, 1080.0f, 1440.0f, 2160.0f };
    constexpr float KEYMENUTEST_REFERENCE_HEIGHT = 720.0f;
    struct FKeyMenuTestSize
    {
        float Width;
        float Height;
    };
    constexpr FKeyMenuTestSize KEYMENUTEST_SIZES[] = { { 1280.0f, 720.0f }, { 1920.0f, 1080.0f },
        { 2560.0f, 1440.0f }, { 3840.0f, 2160.0f } };

    // The date card rect bottom B (SDD 61 4.3: about 78.7 s with three lines, one Medium line of 20 s more with the
    // surface-lock line), its synthetic top-left and right edge (the rect is content + padding from 16 s)
    constexpr double KEYMENUTEST_DATE_BOTTOM_PX = 78.7;
    constexpr double KEYMENUTEST_SURFACE_LINE_PX = 20.0;
    constexpr double KEYMENUTEST_DATE_BOTTOM_LOCKED_PX = KEYMENUTEST_DATE_BOTTOM_PX + KEYMENUTEST_SURFACE_LINE_PX;
    constexpr double KEYMENUTEST_DATE_RIGHT_PX = 300.25;
    constexpr double KEYMENUTEST_ANY_BOTTOMS_PX[] = { 30.5, KEYMENUTEST_DATE_BOTTOM_PX,
        KEYMENUTEST_DATE_BOTTOM_LOCKED_PX, 250.25 };      // All below the date card top 8 s, even at s = 3

    // The speed card rect (SDD 61 K6): (8 s, H - 174 s) to (264 s, H - 9 s)
    constexpr double KEYMENUTEST_SPEED_LEFT_PX = 8.0;
    constexpr double KEYMENUTEST_SPEED_TOP_FROM_BOTTOM_PX = 174.0;
    constexpr double KEYMENUTEST_SPEED_RIGHT_PX = 264.0;
    constexpr double KEYMENUTEST_SPEED_BOTTOM_FROM_BOTTOM_PX = 9.0;

    // The SDD 61 4.8 menu-layer text sum: the other cards and the radial 31, the open key card 49, headroom 16
    constexpr int32 KEYMENUTEST_MENU_TEXTS_OTHERS = 31;
    constexpr int32 KEYMENUTEST_MENU_TEXTS_KEY_CARD = 49;
    constexpr int32 KEYMENUTEST_MENU_TEXTS_HEADROOM = 16;
    constexpr int32 KEYMENUTEST_MENU_LAYER_MAX_TEXTS = 128;

    // Synthetic native widths (UI px at s = 1, exact in float, distinct; each column's widest key and label sit
    // below its first row and the columns differ, so a row-major or global-maximum layout fails; rows counted from 1
    // as in the 4.4 table)
    constexpr float KEYMENUTEST_KEY_PX[] = {
        21.5f, 9.5f, 8.75f, 33.25f, 18.0f, 9.0f, 16.75f, 7.5f,          // Column 1: widest row 4 (33.25)
        40.5f, 9.75f, 22.25f, 10.25f, 19.5f, 52.75f, 8.25f, 9.25f,      // Column 2: widest row 6 (52.75)
        44.25f, 43.5f, 10.5f, 37.75f, 39.0f, 24.5f, 61.25f, 34.0f };    // Column 3: widest row 7 (61.25)
    constexpr float KEYMENUTEST_LABEL_PX[] = {
        66.5f, 30.25f, 34.5f, 50.75f, 51.25f, 49.5f, 70.75f, 64.0f,     // Column 1: widest row 7 (70.75)
        35.25f, 69.5f, 18.75f, 61.0f, 26.5f, 44.25f, 40.5f, 36.75f,     // Column 2: widest row 2 (69.5)
        20.5f, 49.25f, 50.0f, 55.75f, 72.25f, 38.5f, 59.0f, 57.5f };    // Column 3: widest row 5 (72.25)
    constexpr float KEYMENUTEST_KEY_FONT_PX = 15.0f;            // Synthetic native key font height
    constexpr float KEYMENUTEST_TINY_FONT_PX = 5.0f;            // A font already below the D20 minimum
    constexpr double KEYMENUTEST_KEY_FONT_FLOOR = 4.0 / 9.0;    // The 15 px font's floor: (10 x 720 / 1080) / 15
    constexpr float KEYMENUTEST_BOUNDARY_FONT_PX = 8.0f;        // Floor (20 / 3) / 8 = 5 / 6 (a power of two: exact)
    constexpr float KEYMENUTEST_BOUNDARY_CELL_PX = 5.0f;        // With a 6 px text: fit 5 / 6 = the floor
    constexpr float KEYMENUTEST_BOUNDARY_TEXT_PX = 6.0f;
    constexpr float KEYMENUTEST_BOUNDARY_WIDER_TEXT_PX = 6.25f; // Fit 0.8, below the floor
    static_assert(UE_ARRAY_COUNT(KEYMENUTEST_KEY_PX) == SOL::KeyMenu::ENTRY_COUNT, "one key width per entry");
    static_assert(UE_ARRAY_COUNT(KEYMENUTEST_LABEL_PX) == SOL::KeyMenu::ENTRY_COUNT, "one label width per entry");

    // The D20 cases on the Fire entry (column 2): a rebound key that fits, one 1.25 x its cell (shrunk, above the
    // floor) and one 4 x its cell (at the floor, clipped)
    constexpr int32 KEYMENUTEST_FIRE_ENTRY = 10;

    // Entry indices of the SDD 61 4.4 table used by the rebind cases, and the column-1 widest key of the synthetic
    // widths (entry 3, 33.25)
    constexpr int32 KEYMENUTEST_TARGET_ENTRY = 8;
    constexpr int32 KEYMENUTEST_MAP_ENTRY = 16;
    constexpr int32 KEYMENUTEST_PROFILE_ENTRY = 21;
    constexpr int32 KEYMENUTEST_RADAR_ZOOM_ENTRY = 22;
    constexpr int32 KEYMENUTEST_WIDEST_KEY_ENTRY = 3;
    constexpr int32 KEYMENUTEST_WIDEST_LABEL_ENTRY = 6;         // Column 1's widest label (70.75)
    constexpr double KEYMENUTEST_CONTENT_WIDTH_PX = 422.75;     // The synthetic widths' content width, worked by hand
    const TCHAR* const KEYMENUTEST_SENTINEL = TEXT("SENTINEL");
    constexpr float KEYMENUTEST_FITTING_KEY_PX = 30.0f;
    constexpr float KEYMENUTEST_SHRINK_RATIO = 1.25f;
    constexpr float KEYMENUTEST_CLIP_RATIO = 4.0f;
    constexpr float KEYMENUTEST_SWEEP_MAX_RATIO = 10.0f;
    constexpr int32 KEYMENUTEST_SWEEP_STEPS = 64;

    // One row of the SDD 61 4.4 entry table
    struct FKeyMenuTestEntry
    {
        SOLKeyBindings::EBinding Bindings[SOLMenuText::KEY_MENU_MAX_BINDINGS];
        int32 Count;
        const TCHAR* Separator;
        const TCHAR* DefaultKey;
        const TCHAR* Label;
    };

    // The SDD 61 4.4 table (column-major: entries 0-7 column 1, 8-15 column 2, 16-23 column 3)
    constexpr SOLKeyBindings::EBinding KEYMENUTEST_NONE = SOLKeyBindings::EBinding::Count;
    constexpr FKeyMenuTestEntry KEYMENUTEST_ENTRIES[] = {
        { { SOLKeyBindings::EBinding::SteerHold, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Space"), TEXT("steer (hold)") },
        { { SOLKeyBindings::EBinding::Boost, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Tab"), TEXT("boost") },
        { { SOLKeyBindings::EBinding::ToggleAssist, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("C"), TEXT("assist") },
        { { SOLKeyBindings::EBinding::StopSpin, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Z"), TEXT("stop spin") },
        { { SOLKeyBindings::EBinding::FreeLook, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Alt"), TEXT("free look") },
        { { SOLKeyBindings::EBinding::RecenterStick, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("B"), TEXT("recenter") },
        { { SOLKeyBindings::EBinding::SpeedPanel, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("F3"), TEXT("speed panel") },
        { { SOLKeyBindings::EBinding::SurfaceLock, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("L"), TEXT("surface-lock") },
        { { SOLKeyBindings::EBinding::SelectTarget, SOLKeyBindings::EBinding::NextTarget,
            SOLKeyBindings::EBinding::PreviousTarget, SOLKeyBindings::EBinding::ClearTarget }, 4, TEXT("/"),
            TEXT("T/R/F/X"), TEXT("target") },
        { { SOLKeyBindings::EBinding::MatchLock, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("M"), TEXT("match frame") },
        { { SOLKeyBindings::EBinding::Fire, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("LMB"), TEXT("fire") },
        { { SOLKeyBindings::EBinding::DropTarget, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("G"), TEXT("drop target") },
        { { SOLKeyBindings::EBinding::WarpDown, SOLKeyBindings::EBinding::WarpUp, KEYMENUTEST_NONE,
            KEYMENUTEST_NONE }, 2, TEXT(" "), TEXT("[ ]"), TEXT("warp") },
        { { SOLKeyBindings::EBinding::WarpReset, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Backspace"), TEXT("warp 1x") },
        { { SOLKeyBindings::EBinding::Resume, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("V"), TEXT("resume") },
        { { SOLKeyBindings::EBinding::ToggleRouteOverlay, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("P"), TEXT("routes") },
        { { SOLKeyBindings::EBinding::OpenMap, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Shift+M"), TEXT("map") },
        { { SOLKeyBindings::EBinding::OpenMapJump, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("Shift+J"), TEXT("jump map") },
        { { SOLKeyBindings::EBinding::OverlayMaster, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("O"), TEXT("overlays") },
        { { SOLKeyBindings::EBinding::ToggleOrbitLines, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("Alt+O"), TEXT("orbits ON") },
        { { SOLKeyBindings::EBinding::OverlayMenu, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("Ctrl+O"), TEXT("overlay menu") },
        { { SOLKeyBindings::EBinding::CycleOverlayProfile, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1,
            TEXT(""), TEXT("RShift+O"), TEXT("profile") },
        { { SOLKeyBindings::EBinding::RadarZoomIn, SOLKeyBindings::EBinding::RadarZoomOut, KEYMENUTEST_NONE,
            KEYMENUTEST_NONE }, 2, TEXT(" "), TEXT("- ="), TEXT("radar zoom") },
        { { SOLKeyBindings::EBinding::RadarAuto, KEYMENUTEST_NONE, KEYMENUTEST_NONE, KEYMENUTEST_NONE }, 1, TEXT(""),
            TEXT("Home"), TEXT("radar auto") },
    };
    static_assert(UE_ARRAY_COUNT(KEYMENUTEST_ENTRIES) == SOL::KeyMenu::ENTRY_COUNT, "the 4.4 table has 24 rows");
    const TCHAR* const KEYMENUTEST_ORBITS_ON = TEXT("orbits ON");
    const TCHAR* const KEYMENUTEST_ORBITS_OFF = TEXT("orbits OFF");
    const TCHAR* const KEYMENUTEST_TITLE = TEXT("KEYS");

    // Rebinds used by K3
    const TCHAR* const KEYMENUTEST_FIRE_KEY = TEXT("K");
    const TCHAR* const KEYMENUTEST_CHORD_KEY = TEXT("N");
    const TCHAR* const KEYMENUTEST_SHIFT_CHORD_TEXT = TEXT("Shift+N");
    const TCHAR* const KEYMENUTEST_RSHIFT_CHORD_KEY = TEXT("Y");
    const TCHAR* const KEYMENUTEST_RSHIFT_CHORD_TEXT = TEXT("RShift+Y");
    const TCHAR* const KEYMENUTEST_TARGET_REBOUND_TEXT = TEXT("T/Y/F/X");
    const TCHAR* const KEYMENUTEST_RADAR_OUT_KEY = TEXT("Add");
    const TCHAR* const KEYMENUTEST_RADAR_REBOUND_TEXT = TEXT("- +");
    const TCHAR* const KEYMENUTEST_GARBAGE = TEXT("stale text");

    //////////////////////////////////////////////////////////////////////////
    // Returns an entry's column (column-major grid)
    int32 KeyMenuTestColumn(const int32 entry)
    {
        return entry / SOL::KeyMenu::ROWS;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns an entry's row (column-major grid)
    int32 KeyMenuTestRow(const int32 entry)
    {
        return entry % SOL::KeyMenu::ROWS;
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts a number is within a tolerance of the expected value (a NaN never passes)
    void KeyMenuTestNear(FAutomationTestBase& test, const FString& what, const double actual, const double expected,
        const double tolerance = KEYMENUTEST_TOLERANCE_PX)
    {
        test.TestTrue(FString::Printf(TEXT("%s: %.6f (expected %.6f)"), *what, actual, expected),
            FMath::Abs(actual - expected) <= tolerance);
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts a rect is valid and its corners are within a tolerance of the expected rect's
    void KeyMenuTestBox(FAutomationTestBase& test, const FString& what, const FBox2D& actual, const FBox2D& expected,
        const double tolerance = KEYMENUTEST_TOLERANCE_PX)
    {
        test.TestTrue(what + TEXT(": valid"), actual.bIsValid);
        KeyMenuTestNear(test, what + TEXT(" min x"), actual.Min.X, expected.Min.X, tolerance);
        KeyMenuTestNear(test, what + TEXT(" min y"), actual.Min.Y, expected.Min.Y, tolerance);
        KeyMenuTestNear(test, what + TEXT(" max x"), actual.Max.X, expected.Max.X, tolerance);
        KeyMenuTestNear(test, what + TEXT(" max y"), actual.Max.Y, expected.Max.Y, tolerance);
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts a string equals the expected text, case-sensitive
    void KeyMenuTestText(FAutomationTestBase& test, const FString& what, const FString& actual, const TCHAR* expected)
    {
        const bool bSame = expected != nullptr && actual.Equals(expected, ESearchCase::CaseSensitive);
        test.TestTrue(FString::Printf(TEXT("%s: '%s' (expected '%s')"), *what, *actual,
            expected != nullptr ? expected : TEXT("<null>")), bSame);
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts a press classification equals the expected one
    void KeyMenuTestPress(FAutomationTestBase& test, const FString& what, const ESOLKeyMenuPress actual,
        const ESOLKeyMenuPress expected)
    {
        test.TestTrue(FString::Printf(TEXT("%s: press %d (expected %d)"), *what, static_cast<int32>(actual),
            static_cast<int32>(expected)), actual == expected);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether two table strings are equal, case-sensitive (two nullptrs are equal)
    bool KeyMenuTestSameText(const TCHAR* a, const TCHAR* b)
    {
        if (a == nullptr || b == nullptr)
        {
            return a == b;
        }
        return FCString::Strcmp(a, b) == 0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether two rects overlap with a positive area (touching edges do not count)
    bool KeyMenuTestOverlaps(const FBox2D& a, const FBox2D& b)
    {
        const double overlapX = FMath::Min(a.Max.X, b.Max.X) - FMath::Max(a.Min.X, b.Min.X);
        const double overlapY = FMath::Min(a.Max.Y, b.Max.Y) - FMath::Max(a.Min.Y, b.Min.Y);
        return overlapX > KEYMENUTEST_TOLERANCE_PX && overlapY > KEYMENUTEST_TOLERANCE_PX;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether inner lies inside outer within the pixel tolerance
    bool KeyMenuTestContains(const FBox2D& outer, const FBox2D& inner)
    {
        return inner.Min.X >= outer.Min.X - KEYMENUTEST_TOLERANCE_PX
            && inner.Min.Y >= outer.Min.Y - KEYMENUTEST_TOLERANCE_PX
            && inner.Max.X <= outer.Max.X + KEYMENUTEST_TOLERANCE_PX
            && inner.Max.Y <= outer.Max.Y + KEYMENUTEST_TOLERANCE_PX;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a rect with every coordinate multiplied by a factor
    FBox2D KeyMenuTestScaled(const FBox2D& box, const double factor)
    {
        return FBox2D(box.Min * factor, box.Max * factor);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a synthetic date card rect with its bottom at bottomPx: from (8 s, 8 s), as content + padding from 16 s
    FBox2D KeyMenuTestDateCard(const double bottomPx, const double s)
    {
        const double left = (SOL::HudGeometry::HUD_MARGIN_PX - SOL::Hologram::HUD_PANEL_PADDING_PX) * s;
        return FBox2D(FVector2D(left, left), FVector2D(KEYMENUTEST_DATE_RIGHT_PX * s, bottomPx));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the speed card rect of SDD 61 K6 for a viewport height
    FBox2D KeyMenuTestSpeedCard(const double heightPx, const double s)
    {
        return FBox2D(FVector2D(KEYMENUTEST_SPEED_LEFT_PX * s, heightPx - KEYMENUTEST_SPEED_TOP_FROM_BOTTOM_PX * s),
            FVector2D(KEYMENUTEST_SPEED_RIGHT_PX * s, heightPx - KEYMENUTEST_SPEED_BOTTOM_FROM_BOTTOM_PX * s));
    }

    //////////////////////////////////////////////////////////////////////////
    // Fills the synthetic widths: current keys equal to the defaults
    void KeyMenuTestFillWidths(FSOLKeyMenuWidths& widths)
    {
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            widths.DefaultKeyPx[entry] = KEYMENUTEST_KEY_PX[entry];
            widths.KeyPx[entry] = KEYMENUTEST_KEY_PX[entry];
            widths.LabelPx[entry] = KEYMENUTEST_LABEL_PX[entry];
        }
        widths.KeyFontPx = KEYMENUTEST_KEY_FONT_PX;
    }

    // The expected per-column metrics of the synthetic widths, in UI px at s = 1
    struct FKeyMenuTestColumns
    {
        double KeyCellPx[SOL::KeyMenu::COLUMNS];
        double CapPx[SOL::KeyMenu::COLUMNS];
        double WidthPx[SOL::KeyMenu::COLUMNS];
        double LeftPx[SOL::KeyMenu::COLUMNS];   // Offset of the column's left edge from the content left
        double ContentWidthPx;
    };

    //////////////////////////////////////////////////////////////////////////
    // Returns the spec's column metrics (SDD 61 4.4) for a set of default key and label widths
    FKeyMenuTestColumns KeyMenuTestColumnsOf(const FSOLKeyMenuWidths& widths)
    {
        FKeyMenuTestColumns columns;
        double left = 0.0;
        for (int32 column = 0; column < SOL::KeyMenu::COLUMNS; ++column)
        {
            // Widest default key text and widest label of the column
            double widestKey = 0.0;
            double widestLabel = 0.0;
            for (int32 row = 0; row < SOL::KeyMenu::ROWS; ++row)
            {
                const int32 entry = column * SOL::KeyMenu::ROWS + row;
                widestKey = FMath::Max(widestKey, static_cast<double>(widths.DefaultKeyPx[entry]));
                widestLabel = FMath::Max(widestLabel, static_cast<double>(widths.LabelPx[entry]));
            }
            columns.KeyCellPx[column] = widestKey;
            columns.CapPx[column] = widestKey + 2.0 * SOL::KeyMenu::CAP_PAD_PX;
            columns.WidthPx[column] = columns.CapPx[column] + SOL::KeyMenu::CAP_LABEL_GAP_PX + widestLabel;
            columns.LeftPx[column] = left;
            left += columns.WidthPx[column] + SOL::KeyMenu::COLUMN_GAP_PX;
        }
        columns.ContentWidthPx = left - SOL::KeyMenu::COLUMN_GAP_PX;
        return columns;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the content height of the card in UI px (SDD 61 4.4: the title row and ROWS rows)
    double KeyMenuTestContentHeightPx()
    {
        return SOL::KeyMenu::TITLE_ROW_PX + SOL::KeyMenu::ROWS * static_cast<double>(SOL::KeyMenu::ROW_PX);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the D20 minimum key text height in UI px (the 1080p screen-pixel minimum on the 720 px canvas)
    double KeyMenuTestMinLabelUiPx()
    {
        return static_cast<double>(SOL::KeyMenu::MIN_LABEL_PX_1080) * SOL::Hologram::HUD_REFERENCE_HEIGHT_PX
            / SOL::KeyMenu::MIN_LABEL_REFERENCE_HEIGHT_PX;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the icon rect at a height for a date card bottom of bottomUiPx x s, and writes the scale
    FBox2D KeyMenuTestIconAt(const float heightPx, const double bottomUiPx, float& outScale)
    {
        outScale = SOLHoloMenu::UiScaleForHeight(heightPx);
        return SOLKeyMenu::IconRect(KeyMenuTestDateCard(bottomUiPx * outScale, outScale), outScale);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the expected key text of an entry from the 4.4 table: its bindings' BindingDisplayName joined
    FString KeyMenuTestJoinedKey(const int32 entry, const TArray<FString>& keys)
    {
        const FKeyMenuTestEntry& row = KEYMENUTEST_ENTRIES[entry];
        FString joined;
        for (int32 index = 0; index < row.Count; ++index)
        {
            if (index > 0)
            {
                joined += row.Separator;
            }
            joined += SOLKeyBindings::BindingDisplayName(static_cast<int32>(row.Bindings[index]), keys);
        }
        return joined;
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts two texts sets are identical except for the key text of one entry (INDEX_NONE: identical)
    void KeyMenuTestSameTexts(FAutomationTestBase& test, const FString& what, const FSOLKeyMenuTexts& actual,
        const FSOLKeyMenuTexts& reference, const int32 exceptEntry)
    {
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            if (entry != exceptEntry)
            {
                KeyMenuTestText(test, FString::Printf(TEXT("%s: entry %d key unchanged"), *what, entry),
                    actual.Keys[entry], *reference.Keys[entry]);
            }
            KeyMenuTestText(test, FString::Printf(TEXT("%s: entry %d label unchanged"), *what, entry),
                actual.Labels[entry], *reference.Labels[entry]);
        }
        KeyMenuTestText(test, what + TEXT(": orbits ON unchanged"), actual.OrbitsOn, *reference.OrbitsOn);
        KeyMenuTestText(test, what + TEXT(": orbits OFF unchanged"), actual.OrbitsOff, *reference.OrbitsOff);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the box a symbol primitive's points and sizes span (glow pad excluded; a Text is its anchor point)
    FBox2D KeyMenuTestPrimExtent(const FSOLHudSymbolPrim& prim)
    {
        const FVector2D a(prim.A);
        const FVector2D b(prim.B);
        const FVector2D radius(prim.RadiusPx, prim.RadiusPx);
        switch (prim.Kind)
        {
        case ESOLHudPrimKind::Line:
        case ESOLHudPrimKind::DashedLine:
            return FBox2D(FVector2D::Min(a, b), FVector2D::Max(a, b));
        case ESOLHudPrimKind::Ring:
        case ESOLHudPrimKind::Arc:
        case ESOLHudPrimKind::Dot:
            return FBox2D(a - radius, a + radius);
        case ESOLHudPrimKind::Box:
            return FBox2D(FVector2D::Min(a, a + b), FVector2D::Max(a, a + b));
        case ESOLHudPrimKind::Panel:
        case ESOLHudPrimKind::RoundedPanel:
        case ESOLHudPrimKind::RoundedOutline:
            return FBox2D(a - b, a + b);
        default:
            return FBox2D(a, a);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the keyboard glyph's body rect (61f): the full icon width, ICON_BODY_HEIGHT_PX s tall, vertically centred
    FBox2D KeyMenuTestBodyRect(const FBox2D& icon, const double s)
    {
        const double margin = 0.5 * (SOL::KeyMenu::ICON_SIZE_PX - SOL::KeyMenu::ICON_BODY_HEIGHT_PX) * s;
        return FBox2D(FVector2D(icon.Min.X, icon.Min.Y + margin), FVector2D(icon.Max.X, icon.Max.Y - margin));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a value is within the pixel tolerance of another
    bool KeyMenuTestSamePx(const double a, const double b)
    {
        return FMath::Abs(a - b) <= KEYMENUTEST_TOLERANCE_PX;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a primitive is the open connector: a vertical Line (A.X == B.X exactly) from the body's bottom
    // edge straight down to icon.Max.Y + CONNECTOR_PX s (the card's top edge), within half a device px of the body's
    // centre X (it is snapped to the pixel grid, K20)
    bool KeyMenuTestIsConnector(const FSOLHudSymbolPrim& prim, const FBox2D& icon, const double s)
    {
        if (prim.Kind != ESOLHudPrimKind::Line || prim.A.X != prim.B.X)
        {
            return false;
        }
        const FBox2D extent = KeyMenuTestPrimExtent(prim);
        return FMath::Abs(extent.Min.X - icon.GetCenter().X) <= KEYMENUTEST_CONNECTOR_SNAP_PX + KEYMENUTEST_TOLERANCE_PX
            && KeyMenuTestSamePx(extent.Min.Y, KeyMenuTestBodyRect(icon, s).Max.Y)
            && KeyMenuTestSamePx(extent.Max.Y, icon.Max.Y + SOL::KeyMenu::CONNECTOR_PX * s);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a primitive is the space bar: a horizontal Line at body.Min.Y + ICON_SPACE_BAR_Y_PX s from the
    // icon centre - ICON_SPACE_BAR_HALF_PX s to + ICON_SPACE_BAR_HALF_PX s
    bool KeyMenuTestIsSpaceBar(const FSOLHudSymbolPrim& prim, const FBox2D& icon, const double s)
    {
        if (prim.Kind != ESOLHudPrimKind::Line)
        {
            return false;
        }
        const FBox2D extent = KeyMenuTestPrimExtent(prim);
        const double barY = KeyMenuTestBodyRect(icon, s).Min.Y + SOL::KeyMenu::ICON_SPACE_BAR_Y_PX * s;
        const double half = SOL::KeyMenu::ICON_SPACE_BAR_HALF_PX * s;
        const double centreX = icon.GetCenter().X;
        return KeyMenuTestSamePx(extent.Min.Y, barY) && KeyMenuTestSamePx(extent.Max.Y, barY)
            && KeyMenuTestSamePx(extent.Min.X, centreX - half) && KeyMenuTestSamePx(extent.Max.X, centreX + half);
    }

    //////////////////////////////////////////////////////////////////////////
    // Writes the nine key dot centres of the keyboard glyph (61f): row 1's five, then row 2's four
    void KeyMenuTestKeyDotCentres(const FBox2D& icon, const double s, FVector2D (&out)[KEYMENUTEST_KEY_DOTS])
    {
        const FBox2D body = KeyMenuTestBodyRect(icon, s);
        const double centreX = icon.GetCenter().X;
        const double pitch = SOL::KeyMenu::ICON_KEY_PITCH_PX * s;
        int32 next = 0;
        for (const double pitches : KEYMENUTEST_ROW1_PITCHES)
        {
            out[next++] = FVector2D(centreX + pitches * pitch, body.Min.Y + SOL::KeyMenu::ICON_KEY_ROW1_PX * s);
        }
        for (const double pitches : KEYMENUTEST_ROW2_PITCHES)
        {
            out[next++] = FVector2D(centreX + pitches * pitch, body.Min.Y + SOL::KeyMenu::ICON_KEY_ROW2_PX * s);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Writes the centres of a rounded square's four corner arcs: each corner moved one radius into the rect
    void KeyMenuTestCornerCentres(const FBox2D& rect, const double radius, FVector2D (&out)[KEYMENUTEST_CORNERS])
    {
        out[0] = FVector2D(rect.Min.X + radius, rect.Min.Y + radius);
        out[1] = FVector2D(rect.Max.X - radius, rect.Min.Y + radius);
        out[2] = FVector2D(rect.Max.X - radius, rect.Max.Y - radius);
        out[3] = FVector2D(rect.Min.X + radius, rect.Max.Y - radius);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the key dot a Dot primitive sits on, by position only (so a wrong radius or intensity is still reported
    // against that dot), or INDEX_NONE for any other primitive (a Dot off the key dot centres is unexpected)
    int32 KeyMenuTestKeyDotIndex(const FSOLHudSymbolPrim& prim, const FVector2D (&centres)[KEYMENUTEST_KEY_DOTS])
    {
        if (prim.Kind != ESOLHudPrimKind::Dot)
        {
            return INDEX_NONE;
        }
        for (int32 dot = 0; dot < KEYMENUTEST_KEY_DOTS; ++dot)
        {
            if (FVector2D::Distance(FVector2D(prim.A), centres[dot]) <= KEYMENUTEST_TOLERANCE_PX)
            {
                return dot;
            }
        }
        return INDEX_NONE;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a point lies inside a rounded rect (corner radius radius) by at least inset px: within
    // radius - inset of the rect shrunk by the radius on every side
    bool KeyMenuTestInsideRounded(const FVector2D& point, const FBox2D& rect, const double radius, const double inset)
    {
        const FVector2D nearest(FMath::Clamp(point.X, rect.Min.X + radius, rect.Max.X - radius),
            FMath::Clamp(point.Y, rect.Min.Y + radius, rect.Max.Y - radius));
        return FVector2D::Distance(point, nearest) <= radius - inset;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a point is covered by one of the fill primitives AS DRAWN, to the pixel tolerance: a Box is the
    // shape renderer's horizontal capsule filling it (SOLHudShapeMath::BoxCapsule, as GlowBox draws it: "a capsule as
    // tall as the box") with its glow core reaching SOL::Hologram::HUD_GLOW_CORE_HALF_PX past the capsule, NOT its
    // rect; a Dot is a disc of its radius; a RoundedPanel is a crisp rounded rect (centre A, half size B, its own
    // corner radius RadiusPx as the shape renderer clamps it, no feather: SOLHudShapeMath::RoundedPanelDistancePx); a
    // fill primitive of any other kind covers nothing
    bool KeyMenuTestFillCovers(const TArray<FSOLHudSymbolPrim>& fills, const FVector2D& point)
    {
        const float core = static_cast<float>(SOL::Hologram::HUD_GLOW_CORE_HALF_PX);
        for (const FSOLHudSymbolPrim& fill : fills)
        {
            if (fill.Kind == ESOLHudPrimKind::Box)
            {
                // The capsule's segment and half width; within half width + core of the segment is drawn
                const FBox2D extent = KeyMenuTestPrimExtent(fill);
                const FVector2D size = extent.GetSize();
                FVector2f start = FVector2f::ZeroVector;
                FVector2f end = FVector2f::ZeroVector;
                float halfWidth = 0.0f;
                if (SOLHudShapeMath::BoxCapsule(static_cast<float>(extent.Min.X), static_cast<float>(extent.Min.Y),
                    static_cast<float>(size.X), static_cast<float>(size.Y), core, start, end, halfWidth)
                    && FVector2D::Distance(point, FMath::ClosestPointOnSegment2D(point, FVector2D(start),
                        FVector2D(end))) <= halfWidth + core + KEYMENUTEST_TOLERANCE_PX)
                {
                    return true;
                }
            }
            if (fill.Kind == ESOLHudPrimKind::Dot
                && FVector2D::Distance(FVector2D(fill.A), point) <= fill.RadiusPx + KEYMENUTEST_TOLERANCE_PX)
            {
                return true;
            }
            if (fill.Kind == ESOLHudPrimKind::RoundedPanel
                && SOLHudShapeMath::RoundedPanelDistancePx(FVector2f(point) - fill.A, fill.B, fill.RadiusPx)
                    <= KEYMENUTEST_TOLERANCE_PX)
            {
                return true;
            }
        }
        return false;
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts the fill primitives make a rounded panel over the body (corner radius radius): every grid sample inside
    // the rounded outline and the four 45 degree corner points inside the arcs are covered; the four corner points
    // outside the arcs (still inside the bounding rect) are not, so no square fill corner shows past the outline
    void KeyMenuTestCheckRoundedFill(FAutomationTestBase& test, const FString& what,
        const TArray<FSOLHudSymbolPrim>& fills, const FBox2D& body, const double radius)
    {
        // The grid, from the inset on one side to the inset on the other, kept where it lies inside the outline
        const double inset = KEYMENUTEST_FILL_SAMPLE_INSET_PX;
        const FVector2D first = body.Min + FVector2D(inset, inset);
        const FVector2D span = body.GetSize() - FVector2D(2.0 * inset, 2.0 * inset);
        int32 samples = 0;
        int32 uncovered = 0;
        FVector2D firstUncovered = FVector2D::ZeroVector;
        for (int32 column = 0; column <= KEYMENUTEST_FILL_GRID_X; ++column)
        {
            for (int32 row = 0; row <= KEYMENUTEST_FILL_GRID_Y; ++row)
            {
                const FVector2D point(first.X + span.X * column / KEYMENUTEST_FILL_GRID_X,
                    first.Y + span.Y * row / KEYMENUTEST_FILL_GRID_Y);
                if (!KeyMenuTestInsideRounded(point, body, radius, inset))
                {
                    continue;
                }
                ++samples;
                if (!KeyMenuTestFillCovers(fills, point))
                {
                    firstUncovered = uncovered == 0 ? point : firstUncovered;
                    ++uncovered;
                }
            }
        }
        test.TestTrue(what + TEXT(": the grid samples the rounded body"),
            samples > (KEYMENUTEST_FILL_GRID_X + 1) * (KEYMENUTEST_FILL_GRID_Y + 1) / 2);
        test.TestEqual(FString::Printf(TEXT("%s: rounded body points the fill misses (first at (%.3f, %.3f))"), *what,
            firstUncovered.X, firstUncovered.Y), uncovered, 0);

        // The corners on their 45 degree diagonals (top-left, top-right, bottom-right, bottom-left)
        FVector2D centres[KEYMENUTEST_CORNERS];
        KeyMenuTestCornerCentres(body, radius, centres);
        const FVector2D outward[KEYMENUTEST_CORNERS] = { FVector2D(-1.0, -1.0).GetSafeNormal(),
            FVector2D(1.0, -1.0).GetSafeNormal(), FVector2D(1.0, 1.0).GetSafeNormal(),
            FVector2D(-1.0, 1.0).GetSafeNormal() };
        for (int32 corner = 0; corner < KEYMENUTEST_CORNERS; ++corner)
        {
            const FVector2D inside = centres[corner] + outward[corner] * (KEYMENUTEST_FILL_CORNER_IN * radius);
            const FVector2D outside = centres[corner] + outward[corner] * (KEYMENUTEST_FILL_CORNER_OUT * radius);
            const FString item = FString::Printf(TEXT("%s: corner %d"), *what, corner);
            test.TestTrue(item + TEXT(" setup: the outside point lies in the bounding rect"),
                body.IsInsideOrOn(outside));
            test.TestTrue(item + TEXT(" inside the arc (0.8 r) covered: no dark notch"),
                KeyMenuTestFillCovers(fills, inside));
            test.TestFalse(item + TEXT(" outside the arc (1.2 r) not covered: no square fill corner"),
                KeyMenuTestFillCovers(fills, outside));
        }
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuEntryTableTest, "SOLTest.KeyMenu.EntryTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K1: 24 entries in the SDD 61 4.4 order with their bindings, separators and labels; each binding named at most
// once; ORBIT_ENTRY is the ToggleOrbitLines row; the title and the two orbit labels
bool FSOLKeyMenuEntryTableTest::RunTest(const FString& /*parameters*/)
{
    TestEqual(TEXT("ENTRY_COUNT is COLUMNS x ROWS"), SOL::KeyMenu::ENTRY_COUNT,
        SOL::KeyMenu::COLUMNS * SOL::KeyMenu::ROWS);
    if (!TestEqual(TEXT("KEY_MENU_ENTRIES has ENTRY_COUNT rows"),
        static_cast<int32>(UE_ARRAY_COUNT(SOLMenuText::KEY_MENU_ENTRIES)), SOL::KeyMenu::ENTRY_COUNT))
    {
        return false;
    }

    // Every row against the 4.4 table: binding ids in order (by SOLKeyBindings id), unused slots empty
    int32 namedCount[SOLKeyBindings::BINDING_COUNT] = {};
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        const SOLMenuText::FKeyMenuEntry& actual = SOLMenuText::KEY_MENU_ENTRIES[entry];
        const FKeyMenuTestEntry& expected = KEYMENUTEST_ENTRIES[entry];
        const FString what = FString::Printf(TEXT("entry %d ('%s')"), entry, expected.Label);
        TestEqual(what + TEXT(": binding count"), actual.BindingCount, expected.Count);
        for (int32 slot = 0; slot < SOLMenuText::KEY_MENU_MAX_BINDINGS; ++slot)
        {
            if (slot < expected.Count)
            {
                const int32 binding = static_cast<int32>(expected.Bindings[slot]);
                TestTrue(FString::Printf(TEXT("%s: binding %d is %s"), *what, slot,
                    SOLKeyBindings::GetDef(binding).Id),
                    KeyMenuTestSameText(actual.BindingIds[slot], SOLKeyBindings::GetDef(binding).Id));
                const int32 found = actual.BindingIds[slot] != nullptr
                    ? SOLKeyBindings::FindById(actual.BindingIds[slot]) : KEYMENUTEST_NO_BINDING;
                TestEqual(FString::Printf(TEXT("%s: binding %d id resolves"), *what, slot), found, binding);
                if (found >= 0 && found < SOLKeyBindings::BINDING_COUNT)
                {
                    ++namedCount[found];
                }
            }
            else
            {
                TestTrue(FString::Printf(TEXT("%s: slot %d unused"), *what, slot), actual.BindingIds[slot] == nullptr);
            }
        }
        TestTrue(what + TEXT(": separator"), KeyMenuTestSameText(actual.Separator, expected.Separator));
        TestTrue(what + TEXT(": label"), KeyMenuTestSameText(actual.Label, expected.Label));
    }

    // Each binding at most once; the mouse steer toggle is not listed (SDD 61 4.4)
    for (int32 binding = 0; binding < SOLKeyBindings::BINDING_COUNT; ++binding)
    {
        TestTrue(FString::Printf(TEXT("%s named at most once"), SOLKeyBindings::GetDef(binding).Id),
            namedCount[binding] <= 1);
    }
    TestEqual(TEXT("SteerToggle is not in the menu"),
        namedCount[static_cast<int32>(SOLKeyBindings::EBinding::SteerToggle)], 0);

    // ORBIT_ENTRY is the ToggleOrbitLines row, whose table label is the ON text
    const SOLMenuText::FKeyMenuEntry& orbit = SOLMenuText::KEY_MENU_ENTRIES[SOL::KeyMenu::ORBIT_ENTRY];
    TestEqual(TEXT("orbit entry has one binding"), orbit.BindingCount, 1);
    TestTrue(TEXT("orbit entry is ToggleOrbitLines"), KeyMenuTestSameText(orbit.BindingIds[0],
        SOLKeyBindings::GetDef(static_cast<int32>(SOLKeyBindings::EBinding::ToggleOrbitLines)).Id));
    TestTrue(TEXT("orbit entry label is KEY_MENU_ORBITS_ON"),
        KeyMenuTestSameText(orbit.Label, SOLMenuText::KEY_MENU_ORBITS_ON));
    TestTrue(TEXT("orbits ON text"), KeyMenuTestSameText(SOLMenuText::KEY_MENU_ORBITS_ON, KEYMENUTEST_ORBITS_ON));
    TestTrue(TEXT("orbits OFF text"), KeyMenuTestSameText(SOLMenuText::KEY_MENU_ORBITS_OFF, KEYMENUTEST_ORBITS_OFF));
    TestTrue(TEXT("title text"), KeyMenuTestSameText(SOLMenuText::KEY_MENU_TITLE, KEYMENUTEST_TITLE));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuEntryTextsDefaultTest, "SOLTest.KeyMenu.EntryTextsDefault",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K2: from SOLKeyBindings::DefaultKeys() the 24 default key texts of 4.4 (each also the table's bindings'
// BindingDisplayName joined by the separator), the labels and the two orbit labels
bool FSOLKeyMenuEntryTextsDefaultTest::RunTest(const FString& /*parameters*/)
{
    const TArray<FString> defaults = SOLKeyBindings::DefaultKeys();
    FSOLKeyMenuTexts texts;
    SOLKeyMenu::BuildEntryTexts(defaults, texts);
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        const FKeyMenuTestEntry& expected = KEYMENUTEST_ENTRIES[entry];
        const FString what = FString::Printf(TEXT("entry %d"), entry);
        KeyMenuTestText(*this, what + TEXT(" default key"), texts.Keys[entry], expected.DefaultKey);
        KeyMenuTestText(*this, what + TEXT(" key is BindingDisplayName joined"), texts.Keys[entry],
            *KeyMenuTestJoinedKey(entry, defaults));
        KeyMenuTestText(*this, what + TEXT(" label"), texts.Labels[entry], expected.Label);
    }
    KeyMenuTestText(*this, TEXT("orbit entry label is the ON label"), texts.Labels[SOL::KeyMenu::ORBIT_ENTRY],
        KEYMENUTEST_ORBITS_ON);
    KeyMenuTestText(*this, TEXT("orbits ON"), texts.OrbitsOn, KEYMENUTEST_ORBITS_ON);
    KeyMenuTestText(*this, TEXT("orbits OFF"), texts.OrbitsOff, KEYMENUTEST_ORBITS_OFF);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuEntryTextsRebindTest, "SOLTest.KeyMenu.EntryTextsRebind",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K3: Fire on K changes only entry 10's key; chords keep their prefix; one binding of a multi-binding entry changes
// its part only; a short key array reads BindingDisplayName's own result (unbound, no prefix); out is overwritten
bool FSOLKeyMenuEntryTextsRebindTest::RunTest(const FString& /*parameters*/)
{
    const TArray<FString> defaults = SOLKeyBindings::DefaultKeys();
    FSOLKeyMenuTexts reference;
    SOLKeyMenu::BuildEntryTexts(defaults, reference);

    // Fire rebound to K: entry 10 reads K, nothing else changes
    TArray<FString> keys = defaults;
    keys[static_cast<int32>(SOLKeyBindings::EBinding::Fire)] = KEYMENUTEST_FIRE_KEY;
    FSOLKeyMenuTexts texts;
    SOLKeyMenu::BuildEntryTexts(keys, texts);
    KeyMenuTestText(*this, TEXT("Fire on K: entry 10"), texts.Keys[KEYMENUTEST_FIRE_ENTRY], KEYMENUTEST_FIRE_KEY);
    KeyMenuTestSameTexts(*this, TEXT("Fire on K"), texts, reference, KEYMENUTEST_FIRE_ENTRY);

    // Chords keep their prefix: OpenMap (Shift) on N, CycleOverlayProfile (Right Shift) on Y
    struct FKeyMenuTestChordCase
    {
        SOLKeyBindings::EBinding Binding;
        int32 Entry;
        const TCHAR* Key;
        const TCHAR* Expected;
    };
    const FKeyMenuTestChordCase chordCases[] = {
        { SOLKeyBindings::EBinding::OpenMap, KEYMENUTEST_MAP_ENTRY, KEYMENUTEST_CHORD_KEY,
            KEYMENUTEST_SHIFT_CHORD_TEXT },
        { SOLKeyBindings::EBinding::CycleOverlayProfile, KEYMENUTEST_PROFILE_ENTRY, KEYMENUTEST_RSHIFT_CHORD_KEY,
            KEYMENUTEST_RSHIFT_CHORD_TEXT },
        { SOLKeyBindings::EBinding::NextTarget, KEYMENUTEST_TARGET_ENTRY, KEYMENUTEST_RSHIFT_CHORD_KEY,
            KEYMENUTEST_TARGET_REBOUND_TEXT },
        { SOLKeyBindings::EBinding::RadarZoomOut, KEYMENUTEST_RADAR_ZOOM_ENTRY, KEYMENUTEST_RADAR_OUT_KEY,
            KEYMENUTEST_RADAR_REBOUND_TEXT },
    };
    for (const FKeyMenuTestChordCase& chordCase : chordCases)
    {
        keys = defaults;
        keys[static_cast<int32>(chordCase.Binding)] = chordCase.Key;
        SOLKeyMenu::BuildEntryTexts(keys, texts);
        const FString what = FString::Printf(TEXT("%s on %s"),
            SOLKeyBindings::GetDef(static_cast<int32>(chordCase.Binding)).Id, chordCase.Key);
        KeyMenuTestText(*this, what, texts.Keys[chordCase.Entry], chordCase.Expected);
        KeyMenuTestText(*this, what + TEXT(" is BindingDisplayName joined"), texts.Keys[chordCase.Entry],
            *KeyMenuTestJoinedKey(chordCase.Entry, keys));
        KeyMenuTestSameTexts(*this, what, texts, reference, chordCase.Entry);
    }

    // A short array: every missing binding reads BindingDisplayName's own result (unbound, no chord prefix)
    const TArray<FString> empty;
    KeyMenuTestText(*this, TEXT("an unbound chord binding reads KEY_UNBOUND without a prefix"),
        SOLKeyBindings::BindingDisplayName(static_cast<int32>(SOLKeyBindings::EBinding::ToggleOrbitLines), empty),
        SOLMenuText::KEY_UNBOUND);
    TArray<FString> truncated = defaults;
    truncated.SetNum(static_cast<int32>(SOLKeyBindings::EBinding::WarpDown) + 1);
    const TArray<FString>* const shortArrays[] = { &empty, &truncated };
    for (const TArray<FString>* shortKeys : shortArrays)
    {
        SOLKeyMenu::BuildEntryTexts(*shortKeys, texts);
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            KeyMenuTestText(*this, FString::Printf(TEXT("%d keys: entry %d"), shortKeys->Num(), entry),
                texts.Keys[entry], *KeyMenuTestJoinedKey(entry, *shortKeys));
            KeyMenuTestText(*this, FString::Printf(TEXT("%d keys: entry %d label"), shortKeys->Num(), entry),
                texts.Labels[entry], KEYMENUTEST_ENTRIES[entry].Label);
        }
    }
    KeyMenuTestText(*this, TEXT("truncated keys: the orbit (Alt chord) entry reads unbound, no prefix"),
        texts.Keys[SOL::KeyMenu::ORBIT_ENTRY], SOLMenuText::KEY_UNBOUND);

    // Rebuilding into a used struct overwrites every text (nothing appended or kept)
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        texts.Keys[entry] = KEYMENUTEST_GARBAGE;
        texts.Labels[entry] = KEYMENUTEST_GARBAGE;
    }
    texts.OrbitsOn = KEYMENUTEST_GARBAGE;
    texts.OrbitsOff = KEYMENUTEST_GARBAGE;
    SOLKeyMenu::BuildEntryTexts(defaults, texts);
    KeyMenuTestSameTexts(*this, TEXT("rebuilt over stale texts"), texts, reference, INDEX_NONE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuLayoutGridTest, "SOLTest.KeyMenu.LayoutGrid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K4: column-major 3 x 8 grid from synthetic widths: equal caps per column (widest default key + 2 CAP_PAD_PX), key
// centred, label at cap right + CAP_LABEL_GAP_PX, COLUMN_GAP_PX between columns, ROW_PX rows under a TITLE_ROW_PX
// title row, content TITLE_ROW_PX + ROWS x ROW_PX tall, card = content + padding; linear in s; no overlaps; all
// inside the content; one literal content width; invalid inputs give no card; a non-finite or negative default key,
// label or current key width counts as 0; a bad key font height floors the fit at 1
bool FSOLKeyMenuLayoutGridTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    const FKeyMenuTestColumns columns = KeyMenuTestColumnsOf(widths);
    const double pad = SOL::Hologram::HUD_PANEL_PADDING_PX;

    float s1 = 1.0f;
    const FBox2D unitIcon = KeyMenuTestIconAt(KEYMENUTEST_REFERENCE_HEIGHT, KEYMENUTEST_DATE_BOTTOM_PX, s1);
    FSOLKeyMenuLayout unit;
    SOLKeyMenu::ComputeLayout(unitIcon, s1, widths, unit);

    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        float s = 1.0f;
        const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
        FSOLKeyMenuLayout layout;
        SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
        const FVector2D origin = SOLKeyMenu::CardContentOrigin(icon, s);
        const FString at = FString::Printf(TEXT("H %.0f"), height);

        // Content and card rects
        const FBox2D content(origin, FVector2D(origin.X + columns.ContentWidthPx * s,
            origin.Y + KeyMenuTestContentHeightPx() * s));
        KeyMenuTestBox(*this, at + TEXT(" content"), layout.Content, content);
        KeyMenuTestBox(*this, at + TEXT(" card"), layout.Card, content.ExpandBy(pad * s));
        KeyMenuTestNear(*this, at + TEXT(" content width = columns + 2 gaps"), layout.Content.GetSize().X,
            (columns.WidthPx[0] + columns.WidthPx[1] + columns.WidthPx[2]
                + (SOL::KeyMenu::COLUMNS - 1) * static_cast<double>(SOL::KeyMenu::COLUMN_GAP_PX)) * s);
        KeyMenuTestNear(*this, at + TEXT(" card height = content + 2 padding"), layout.Card.GetSize().Y,
            (KeyMenuTestContentHeightPx() + 2.0 * pad) * s);

        // Every entry's cap, key cell, label cell, key position and fit
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            const int32 column = KeyMenuTestColumn(entry);
            const int32 row = KeyMenuTestRow(entry);
            const FString what = FString::Printf(TEXT("%s entry %d (column %d row %d)"), *at, entry, column, row);
            const double left = origin.X + columns.LeftPx[column] * s;
            const double rowTop = origin.Y
                + (SOL::KeyMenu::TITLE_ROW_PX + row * static_cast<double>(SOL::KeyMenu::ROW_PX)) * s;
            const double capTop = rowTop + 0.5 * (SOL::KeyMenu::ROW_PX - SOL::KeyMenu::CAP_HEIGHT_PX) * s;
            const FBox2D cap(FVector2D(left, capTop),
                FVector2D(left + columns.CapPx[column] * s, capTop + SOL::KeyMenu::CAP_HEIGHT_PX * s));
            KeyMenuTestBox(*this, what + TEXT(" cap"), layout.Caps[entry], cap);
            KeyMenuTestBox(*this, what + TEXT(" key cell"), layout.KeyCells[entry],
                FBox2D(FVector2D(cap.Min.X + SOL::KeyMenu::CAP_PAD_PX * s, cap.Min.Y),
                    FVector2D(cap.Max.X - SOL::KeyMenu::CAP_PAD_PX * s, cap.Max.Y)));
            KeyMenuTestNear(*this, what + TEXT(" key cell width = widest default key"),
                layout.KeyCells[entry].GetSize().X, columns.KeyCellPx[column] * s);
            KeyMenuTestBox(*this, what + TEXT(" label cell"), layout.LabelCells[entry],
                FBox2D(FVector2D(cap.Max.X + SOL::KeyMenu::CAP_LABEL_GAP_PX * s, rowTop),
                    FVector2D(left + columns.WidthPx[column] * s, rowTop + SOL::KeyMenu::ROW_PX * s)));
            TestTrue(what + TEXT(" default key fits (factor exactly 1)"), layout.KeyFit[entry].Scale == 1.0f);
            TestFalse(what + TEXT(" default key not clipped"), layout.KeyFit[entry].bClipped);
            KeyMenuTestNear(*this, what + TEXT(" key centred in its cap"),
                layout.KeyTextX[entry] + 0.5 * widths.KeyPx[entry] * s, cap.GetCenter().X);
            TestTrue(what + TEXT(" cap inside the content"), KeyMenuTestContains(layout.Content, layout.Caps[entry]));
            TestTrue(what + TEXT(" label inside the content"),
                KeyMenuTestContains(layout.Content, layout.LabelCells[entry]));
            TestTrue(what + TEXT(" below the title row"),
                layout.Caps[entry].Min.Y >= origin.Y + SOL::KeyMenu::TITLE_ROW_PX * s - KEYMENUTEST_TOLERANCE_PX);
        }

        // Column-major: entry r and entry ROWS + r share a row, the second one in the next column to the right
        for (int32 row = 0; row < SOL::KeyMenu::ROWS; ++row)
        {
            for (int32 column = 1; column < SOL::KeyMenu::COLUMNS; ++column)
            {
                const int32 entry = column * SOL::KeyMenu::ROWS + row;
                const int32 leftEntry = entry - SOL::KeyMenu::ROWS;
                KeyMenuTestNear(*this, FString::Printf(TEXT("%s entries %d and %d share a row"), *at, leftEntry, entry),
                    layout.Caps[entry].Min.Y, layout.Caps[leftEntry].Min.Y);
                KeyMenuTestNear(*this, FString::Printf(TEXT("%s column %d starts a column gap after column %d"), *at,
                    column, column - 1), layout.Caps[entry].Min.X,
                    layout.LabelCells[leftEntry].Max.X + SOL::KeyMenu::COLUMN_GAP_PX * s);
            }
        }

        // No two caps or label cells overlap
        int32 overlaps = 0;
        for (int32 a = 0; a < 2 * SOL::KeyMenu::ENTRY_COUNT; ++a)
        {
            const FBox2D& boxA = a < SOL::KeyMenu::ENTRY_COUNT ? layout.Caps[a]
                : layout.LabelCells[a - SOL::KeyMenu::ENTRY_COUNT];
            for (int32 b = a + 1; b < 2 * SOL::KeyMenu::ENTRY_COUNT; ++b)
            {
                const FBox2D& boxB = b < SOL::KeyMenu::ENTRY_COUNT ? layout.Caps[b]
                    : layout.LabelCells[b - SOL::KeyMenu::ENTRY_COUNT];
                overlaps += KeyMenuTestOverlaps(boxA, boxB) ? 1 : 0;
            }
        }
        TestEqual(at + TEXT(" no two caps or labels overlap"), overlaps, 0);

        // Linear in s: every rect is the 720 px layout's x s (the date card bottom scales with s too)
        KeyMenuTestBox(*this, at + TEXT(" card linear in s"), layout.Card, KeyMenuTestScaled(unit.Card, s));
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            const FString what = FString::Printf(TEXT("%s entry %d linear in s"), *at, entry);
            KeyMenuTestBox(*this, what + TEXT(" cap"), layout.Caps[entry], KeyMenuTestScaled(unit.Caps[entry], s));
            KeyMenuTestBox(*this, what + TEXT(" label"), layout.LabelCells[entry],
                KeyMenuTestScaled(unit.LabelCells[entry], s));
            KeyMenuTestNear(*this, what + TEXT(" key x"), layout.KeyTextX[entry], unit.KeyTextX[entry] * s);
        }
    }

    // Invalid inputs overwrite a valid layout with no card and no content
    FSOLKeyMenuLayout invalid = unit;
    SOLKeyMenu::ComputeLayout(FBox2D(ForceInit), 1.0f, widths, invalid);
    TestFalse(TEXT("invalid icon rect: no card"), invalid.Card.bIsValid);
    TestFalse(TEXT("invalid icon rect: no content"), invalid.Content.bIsValid);
    for (const float badScale : { 0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        invalid = unit;
        SOLKeyMenu::ComputeLayout(unitIcon, badScale, widths, invalid);
        TestFalse(FString::Printf(TEXT("scale %f: no card"), badScale), invalid.Card.bIsValid);
        TestFalse(FString::Printf(TEXT("scale %f: no content"), badScale), invalid.Content.bIsValid);
    }

    // One literal anchor, worked by hand from the synthetic widths: column 1 (33.25 + 2 x 4) + 5 + 70.75 = 117,
    // column 2 (52.75 + 8) + 5 + 69.5 = 135.25, column 3 (61.25 + 8) + 5 + 72.25 = 146.5, plus two 12 px gaps
    KeyMenuTestNear(*this, TEXT("content width at s = 1 is 117 + 135.25 + 146.5 + 24 = 422.75 UI px"),
        unit.Content.GetSize().X, KEYMENUTEST_CONTENT_WIDTH_PX);

    // A non-finite or negative width counts as 0: a column's widest default key, then a column's widest label
    const float badWidthValues[] = { std::numeric_limits<float>::quiet_NaN(), -40.0f,
        std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() };
    const FBox2D icon = unitIcon;
    FSOLKeyMenuWidths zeroed = widths;
    zeroed.DefaultKeyPx[KEYMENUTEST_WIDEST_KEY_ENTRY] = 0.0f;
    FSOLKeyMenuLayout zeroLayout;
    SOLKeyMenu::ComputeLayout(icon, s1, zeroed, zeroLayout);
    TestTrue(TEXT("zeroing a column's widest key narrows the card (the case is not vacuous)"),
        zeroLayout.Card.Max.X < unit.Card.Max.X - KEYMENUTEST_TOLERANCE_PX);
    FSOLKeyMenuWidths zeroedLabel = widths;
    zeroedLabel.LabelPx[KEYMENUTEST_WIDEST_LABEL_ENTRY] = 0.0f;
    FSOLKeyMenuLayout zeroLabelLayout;
    SOLKeyMenu::ComputeLayout(icon, s1, zeroedLabel, zeroLabelLayout);
    TestTrue(TEXT("zeroing a column's widest label narrows the card (the case is not vacuous)"),
        zeroLabelLayout.Card.Max.X < unit.Card.Max.X - KEYMENUTEST_TOLERANCE_PX);
    for (const float bad : badWidthValues)
    {
        FSOLKeyMenuWidths poisoned = widths;
        poisoned.DefaultKeyPx[KEYMENUTEST_WIDEST_KEY_ENTRY] = bad;
        FSOLKeyMenuLayout badLayout;
        SOLKeyMenu::ComputeLayout(icon, s1, poisoned, badLayout);
        const FString key = FString::Printf(TEXT("default key width %f"), bad);
        KeyMenuTestBox(*this, key + TEXT(": card as with 0"), badLayout.Card, zeroLayout.Card);
        KeyMenuTestBox(*this, key + TEXT(": cap as with 0"), badLayout.Caps[KEYMENUTEST_WIDEST_KEY_ENTRY],
            zeroLayout.Caps[KEYMENUTEST_WIDEST_KEY_ENTRY]);

        poisoned = widths;
        poisoned.LabelPx[KEYMENUTEST_WIDEST_LABEL_ENTRY] = bad;
        SOLKeyMenu::ComputeLayout(icon, s1, poisoned, badLayout);
        const FString label = FString::Printf(TEXT("label width %f"), bad);
        KeyMenuTestBox(*this, label + TEXT(": card as with 0"), badLayout.Card, zeroLabelLayout.Card);
        KeyMenuTestBox(*this, label + TEXT(": label cell as with 0"),
            badLayout.LabelCells[KEYMENUTEST_WIDEST_LABEL_ENTRY],
            zeroLabelLayout.LabelCells[KEYMENUTEST_WIDEST_LABEL_ENTRY]);

        // A bad current key width: the text counts as 0 wide, so factor 1, not clipped, centred on its cap
        poisoned = widths;
        poisoned.KeyPx[KEYMENUTEST_FIRE_ENTRY] = bad;
        SOLKeyMenu::ComputeLayout(icon, s1, poisoned, badLayout);
        const FString current = FString::Printf(TEXT("current key width %f"), bad);
        KeyMenuTestBox(*this, current + TEXT(": card unchanged"), badLayout.Card, unit.Card);
        TestTrue(current + TEXT(": factor 1, not clipped"), badLayout.KeyFit[KEYMENUTEST_FIRE_ENTRY].Scale == 1.0f
            && !badLayout.KeyFit[KEYMENUTEST_FIRE_ENTRY].bClipped);
        KeyMenuTestNear(*this, current + TEXT(": at the cap centre (0 wide)"),
            badLayout.KeyTextX[KEYMENUTEST_FIRE_ENTRY], badLayout.Caps[KEYMENUTEST_FIRE_ENTRY].GetCenter().X);
    }

    // A bad key font height floors at factor 1 (contract): a key 4 x its cell is then drawn unshrunk and clipped at the
    // cell's left; with the valid font the same key sits at the D20 floor below 1 (the case is not vacuous)
    const double fireCellPx = columns.KeyCellPx[KeyMenuTestColumn(KEYMENUTEST_FIRE_ENTRY)];
    FSOLKeyMenuWidths wide = widths;
    wide.KeyPx[KEYMENUTEST_FIRE_ENTRY] = static_cast<float>(KEYMENUTEST_CLIP_RATIO * fireCellPx);
    FSOLKeyMenuLayout wideLayout;
    SOLKeyMenu::ComputeLayout(icon, s1, wide, wideLayout);
    TestTrue(TEXT("valid font: the wide key is shrunk below 1"),
        wideLayout.KeyFit[KEYMENUTEST_FIRE_ENTRY].Scale < 1.0f);
    for (const float badFont : { 0.0f, -15.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        FSOLKeyMenuWidths poisoned = wide;
        poisoned.KeyFontPx = badFont;
        FSOLKeyMenuLayout badLayout;
        SOLKeyMenu::ComputeLayout(icon, s1, poisoned, badLayout);
        const FString font = FString::Printf(TEXT("key font %f"), badFont);
        TestTrue(font + TEXT(": factor 1, clipped"), badLayout.KeyFit[KEYMENUTEST_FIRE_ENTRY].Scale == 1.0f
            && badLayout.KeyFit[KEYMENUTEST_FIRE_ENTRY].bClipped);
        KeyMenuTestNear(*this, font + TEXT(": clipped text at the cell's left"),
            badLayout.KeyTextX[KEYMENUTEST_FIRE_ENTRY], badLayout.KeyCells[KEYMENUTEST_FIRE_ENTRY].Min.X);
        KeyMenuTestBox(*this, font + TEXT(": card unchanged"), badLayout.Card, unit.Card);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuIconRectTest, "SOLTest.KeyMenu.IconRect",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K5: icon (HUD_MARGIN_PX s, B + ICON_GAP_PX s) to + ICON_SIZE_PX s for any date card bottom B at the six heights;
// it moves by exactly 20 s when B does; linear in s; one literal 24 UI px icon at s = 1; invalid inputs give an invalid
// rect
bool FSOLKeyMenuIconRectTest::RunTest(const FString& /*parameters*/)
{
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        const double s = SOLHoloMenu::UiScaleForHeight(height);
        const FBox2D unit = SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX, 1.0), 1.0f);
        for (const double bottomUiPx : KEYMENUTEST_ANY_BOTTOMS_PX)
        {
            // B in canvas px: a UI value x s, and the same value unscaled (any B)
            for (const double bottom : { bottomUiPx * s, bottomUiPx })
            {
                const FString what = FString::Printf(TEXT("H %.0f B %.3f"), height, bottom);
                const FBox2D icon = SOLKeyMenu::IconRect(KeyMenuTestDateCard(bottom, s), static_cast<float>(s));
                const FVector2D min(SOL::HudGeometry::HUD_MARGIN_PX * s, bottom + SOL::KeyMenu::ICON_GAP_PX * s);
                KeyMenuTestBox(*this, what + TEXT(" icon"), icon,
                    FBox2D(min, min + FVector2D(SOL::KeyMenu::ICON_SIZE_PX * s, SOL::KeyMenu::ICON_SIZE_PX * s)));

                // The surface-lock line moves B by 20 s: the icon follows exactly
                const FBox2D moved = SOLKeyMenu::IconRect(
                    KeyMenuTestDateCard(bottom + KEYMENUTEST_SURFACE_LINE_PX * s, s), static_cast<float>(s));
                KeyMenuTestBox(*this, what + TEXT(" icon after B + 20 s"), moved,
                    FBox2D(icon.Min + FVector2D(0.0, KEYMENUTEST_SURFACE_LINE_PX * s),
                        icon.Max + FVector2D(0.0, KEYMENUTEST_SURFACE_LINE_PX * s)));
            }
        }

        // Linear in s when B scales with s
        const FBox2D scaled = SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX * s, s),
            static_cast<float>(s));
        KeyMenuTestBox(*this, FString::Printf(TEXT("H %.0f icon linear in s"), height), scaled,
            KeyMenuTestScaled(unit, s));
    }

    // One literal anchor (61f icon-look redo): at s = 1 with B = 78.7 the 24 UI px icon is (16, 84.7)-(40, 108.7)
    KeyMenuTestBox(*this, TEXT("s 1 B 78.7: the 24 UI px icon"),
        SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX, 1.0), 1.0f),
        FBox2D(FVector2D(KEYMENUTEST_ICON_LITERAL_MIN_X, KEYMENUTEST_ICON_LITERAL_MIN_Y),
            FVector2D(KEYMENUTEST_ICON_LITERAL_MAX_X, KEYMENUTEST_ICON_LITERAL_MAX_Y)));

    // Invalid date card rect, non-finite bottom or scale: invalid
    TestFalse(TEXT("invalid date card: invalid icon"), SOLKeyMenu::IconRect(FBox2D(ForceInit), 1.0f).bIsValid);
    const FBox2D nanBottom(FVector2D(8.0, 8.0), FVector2D(KEYMENUTEST_DATE_RIGHT_PX,
        std::numeric_limits<double>::quiet_NaN()));
    TestFalse(TEXT("NaN date card bottom: invalid icon"), SOLKeyMenu::IconRect(nanBottom, 1.0f).bIsValid);
    for (const float badScale : { 0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        TestFalse(FString::Printf(TEXT("scale %f: invalid icon"), badScale),
            SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX, 1.0), badScale).bIsValid);
    }
    TestFalse(TEXT("invalid icon: invalid hit rect"), SOLKeyMenu::IconHitRect(FBox2D(ForceInit), 1.0f).bIsValid);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuCardRectTest, "SOLTest.KeyMenu.CardRect",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K6: content origin (HUD_MARGIN_PX s, icon bottom + (ICON_GAP_PX + padding) s), card rect top icon bottom +
// ICON_GAP_PX s, left edge (margin - padding) s; at the four sizes and both date card bottoms the open card misses
// the speed card, the icon misses the date card and the icon's hit rect reaches the date card edge, not into it; one
// literal card top at s = 1 (114.7 UI px with the 24 UI px icon)
bool FSOLKeyMenuCardRectTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    const double pad = SOL::Hologram::HUD_PANEL_PADDING_PX;
    for (const FKeyMenuTestSize& size : KEYMENUTEST_SIZES)
    {
        const double s = SOLHoloMenu::UiScaleForHeight(size.Height);
        for (const double bottomUiPx : { KEYMENUTEST_DATE_BOTTOM_PX, KEYMENUTEST_DATE_BOTTOM_LOCKED_PX })
        {
            const FString at = FString::Printf(TEXT("%.0fx%.0f B %.1f s"), size.Width, size.Height, bottomUiPx);
            const FBox2D dateCard = KeyMenuTestDateCard(bottomUiPx * s, s);
            const FBox2D icon = SOLKeyMenu::IconRect(dateCard, static_cast<float>(s));
            const FVector2D origin = SOLKeyMenu::CardContentOrigin(icon, static_cast<float>(s));
            KeyMenuTestNear(*this, at + TEXT(" content origin x"), origin.X, SOL::HudGeometry::HUD_MARGIN_PX * s);
            KeyMenuTestNear(*this, at + TEXT(" content origin y"), origin.Y,
                icon.Max.Y + (SOL::KeyMenu::ICON_GAP_PX + pad) * s);

            FSOLKeyMenuLayout layout;
            SOLKeyMenu::ComputeLayout(icon, static_cast<float>(s), widths, layout);
            KeyMenuTestNear(*this, at + TEXT(" content starts at the origin x"), layout.Content.Min.X, origin.X);
            KeyMenuTestNear(*this, at + TEXT(" content starts at the origin y"), layout.Content.Min.Y, origin.Y);
            KeyMenuTestNear(*this, at + TEXT(" card top = icon bottom + gap"), layout.Card.Min.Y,
                icon.Max.Y + SOL::KeyMenu::ICON_GAP_PX * s);
            KeyMenuTestNear(*this, at + TEXT(" card left edge"), layout.Card.Min.X,
                (SOL::HudGeometry::HUD_MARGIN_PX - pad) * s);

            // Clearances: open card vs speed card, icon vs date card, hit rect top on the date card edge
            const FBox2D speedCard = KeyMenuTestSpeedCard(size.Height, s);
            TestFalse(at + TEXT(" open card misses the speed card"), layout.Card.Intersect(speedCard));
            TestTrue(at + TEXT(" open card above the speed card"), layout.Card.Max.Y < speedCard.Min.Y);
            TestFalse(at + TEXT(" icon misses the date card"), icon.Intersect(dateCard));
            const FBox2D hit = SOLKeyMenu::IconHitRect(icon, static_cast<float>(s));
            KeyMenuTestNear(*this, at + TEXT(" hit rect reaches the date card edge"), hit.Min.Y, dateCard.Max.Y);
            TestTrue(at + TEXT(" card inside the viewport width"), layout.Card.Max.X <= size.Width);
        }
    }

    // One literal anchor (61f icon-look redo): at s = 1 with B = 78.7 the card's top is 78.7 + 6 + 24 + 6 = 114.7 UI
    // px, 6 UI px lower than with the 18 UI px icon
    const FBox2D unitIcon = SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX, 1.0), 1.0f);
    FSOLKeyMenuLayout unitLayout;
    SOLKeyMenu::ComputeLayout(unitIcon, 1.0f, widths, unitLayout);
    KeyMenuTestNear(*this, TEXT("s 1 B 78.7: card top 114.7"), unitLayout.Card.Min.Y, KEYMENUTEST_CARD_TOP_LITERAL_PX);

    // An invalid icon gives the (0, 0) origin
    const FVector2D none = SOLKeyMenu::CardContentOrigin(FBox2D(ForceInit), 1.0f);
    TestTrue(TEXT("invalid icon: origin (0, 0)"), none.IsZero());
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuHitTestTest, "SOLTest.KeyMenu.HitTest",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K7: the icon hit is the icon grown by ICON_HIT_SLACK_PX s (inside and on the edge hit, 1 px outside misses); the
// card hit is its rect (on the edge hits, 1 px outside misses); invalid rects, an invalid UI scale and a NaN cursor
// never hit
bool FSOLKeyMenuHitTestTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        float s = 1.0f;
        const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
        FSOLKeyMenuLayout layout;
        SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
        FSOLKeyMenuRects rects;
        rects.Icon = icon;
        rects.Card = layout.Card;
        rects.UiScale = s;
        const FString at = FString::Printf(TEXT("H %.0f"), height);

        // The hit rect and its corners, a point in the slack ring, and 1 px outside each side
        const double slack = SOL::Interact::ICON_HIT_SLACK_PX * s;
        const FBox2D hit = SOLKeyMenu::IconHitRect(icon, s);
        KeyMenuTestBox(*this, at + TEXT(" hit rect"), hit, icon.ExpandBy(slack));
        const FVector2D centre = icon.GetCenter();
        TestTrue(at + TEXT(" icon centre hits"), SOLKeyMenu::IsInIconHit(rects, centre));
        TestTrue(at + TEXT(" slack ring hits"),
            SOLKeyMenu::IsInIconHit(rects, FVector2D(icon.Min.X - 0.5 * slack, centre.Y)));
        for (const FVector2D& corner : { hit.Min, hit.Max, FVector2D(hit.Min.X, hit.Max.Y),
            FVector2D(hit.Max.X, hit.Min.Y) })
        {
            TestTrue(at + TEXT(" hit rect corner (on the edge) hits"), SOLKeyMenu::IsInIconHit(rects, corner));
        }
        for (const FVector2D& outside : { FVector2D(hit.Min.X - KEYMENUTEST_OUTSIDE_PX, centre.Y),
            FVector2D(hit.Max.X + KEYMENUTEST_OUTSIDE_PX, centre.Y),
            FVector2D(centre.X, hit.Min.Y - KEYMENUTEST_OUTSIDE_PX),
            FVector2D(centre.X, hit.Max.Y + KEYMENUTEST_OUTSIDE_PX) })
        {
            TestFalse(at + TEXT(" 1 px outside the slack misses the icon"), SOLKeyMenu::IsInIconHit(rects, outside));
        }

        // The card: inside and on the edge hit, 1 px outside misses
        const FBox2D& card = layout.Card;
        TestTrue(at + TEXT(" card centre hits"), SOLKeyMenu::IsInCard(rects, card.GetCenter()));
        TestTrue(at + TEXT(" card corner (on the edge) hits"), SOLKeyMenu::IsInCard(rects, card.Max));
        const FVector2D cardCentre = card.GetCenter();
        for (const FVector2D& outside : { FVector2D(card.Min.X - KEYMENUTEST_OUTSIDE_PX, cardCentre.Y),
            FVector2D(card.Max.X + KEYMENUTEST_OUTSIDE_PX, cardCentre.Y),
            FVector2D(cardCentre.X, card.Min.Y - KEYMENUTEST_OUTSIDE_PX),
            FVector2D(cardCentre.X, card.Max.Y + KEYMENUTEST_OUTSIDE_PX) })
        {
            TestFalse(at + TEXT(" 1 px outside misses the card"), SOLKeyMenu::IsInCard(rects, outside));
        }

        // NaN cursor never hits
        for (const FVector2D& bad : { FVector2D(nan, centre.Y), FVector2D(centre.X, nan), FVector2D(nan, nan),
            FVector2D(nan, cardCentre.Y) })
        {
            TestFalse(at + TEXT(" NaN cursor misses the icon"), SOLKeyMenu::IsInIconHit(rects, bad));
            TestFalse(at + TEXT(" NaN cursor misses the card"), SOLKeyMenu::IsInCard(rects, bad));
        }

        // Invalid rects never hit (ForceInit is a zero rect at the origin: the origin must miss too)
        FSOLKeyMenuRects closed = rects;
        closed.Card = FBox2D(ForceInit);
        TestFalse(at + TEXT(" invalid card misses its old centre"), SOLKeyMenu::IsInCard(closed, cardCentre));
        TestTrue(at + TEXT(" the icon still hits with the card closed"), SOLKeyMenu::IsInIconHit(closed, centre));
        const FSOLKeyMenuRects empty;
        for (const FVector2D& point : { FVector2D::ZeroVector, centre, cardCentre })
        {
            TestFalse(at + TEXT(" default rects: no icon hit"), SOLKeyMenu::IsInIconHit(empty, point));
            TestFalse(at + TEXT(" default rects: no card hit"), SOLKeyMenu::IsInCard(empty, point));
        }

        // A valid icon with a UI scale that is not finite and > 0 has no hit rect, so never hits
        for (const float badScale : { 0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity() })
        {
            FSOLKeyMenuRects badScaleRects = rects;
            badScaleRects.UiScale = badScale;
            TestFalse(FString::Printf(TEXT("%s scale %f: the icon centre misses"), *at, badScale),
                SOLKeyMenu::IsInIconHit(badScaleRects, centre));
        }
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuClassifyPressTest, "SOLTest.KeyMenu.ClassifyPress",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K8: Icon only when the icon was hovered at the last update and the cursor is in its hit rect; the icon wins over
// the card; Card only with a valid card rect; None otherwise; the slack ring between icon and card is Icon
bool FSOLKeyMenuClassifyPressTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        float s = 1.0f;
        const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
        FSOLKeyMenuLayout layout;
        SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
        FSOLKeyMenuRects openRects;
        openRects.Icon = icon;
        openRects.Card = layout.Card;
        openRects.UiScale = s;
        FSOLKeyMenuRects closed = openRects;
        closed.Card = FBox2D(ForceInit);
        const FString at = FString::Printf(TEXT("H %.0f"), height);
        const FVector2D centre = icon.GetCenter();
        const FVector2D ring(centre.X, icon.Max.Y + 0.5 * SOL::KeyMenu::ICON_GAP_PX * s);
        const FVector2D cardTop(centre.X, layout.Card.Min.Y + 0.5 * KEYMENUTEST_OUTSIDE_PX);
        const FVector2D cardInside(layout.Card.GetCenter().X, layout.Card.Max.Y - SOL::KeyMenu::ROW_PX * s);
        const FVector2D away(layout.Card.Max.X + 100.0 * s, centre.Y);

        // The icon: only when hovered at the last update
        KeyMenuTestPress(*this, at + TEXT(" hovered icon, closed: Icon"),
            SOLKeyMenu::ClassifyPress(closed, centre, true), ESOLKeyMenuPress::Icon);
        KeyMenuTestPress(*this, at + TEXT(" hovered icon, open: Icon"),
            SOLKeyMenu::ClassifyPress(openRects, centre, true), ESOLKeyMenuPress::Icon);
        KeyMenuTestPress(*this, at + TEXT(" icon not hovered at the last update, closed: None"),
            SOLKeyMenu::ClassifyPress(closed, centre, false), ESOLKeyMenuPress::None);
        KeyMenuTestPress(*this, at + TEXT(" icon not hovered at the last update, open: None"),
            SOLKeyMenu::ClassifyPress(openRects, centre, false), ESOLKeyMenuPress::None);

        // The slack ring between the icon and the card (Icon), the edge they share, just inside the card (Card)
        TestTrue(at + TEXT(" the ring point is outside the card"), !layout.Card.IsInsideOrOn(ring));
        KeyMenuTestPress(*this, at + TEXT(" slack ring between icon and card: Icon"),
            SOLKeyMenu::ClassifyPress(openRects, ring, true), ESOLKeyMenuPress::Icon);
        KeyMenuTestPress(*this, at + TEXT(" slack ring, not hovered: None"),
            SOLKeyMenu::ClassifyPress(openRects, ring, false), ESOLKeyMenuPress::None);
        KeyMenuTestNear(*this, at + TEXT(" the hit rect's bottom is the card's top"),
            SOLKeyMenu::IconHitRect(icon, s).Max.Y, layout.Card.Min.Y);
        KeyMenuTestPress(*this, at + TEXT(" just inside the card top, not hovered: Card"),
            SOLKeyMenu::ClassifyPress(openRects, cardTop, false), ESOLKeyMenuPress::Card);

        // The card: only while its rect is valid (open)
        KeyMenuTestPress(*this, at + TEXT(" inside the open card: Card"),
            SOLKeyMenu::ClassifyPress(openRects, cardInside, false), ESOLKeyMenuPress::Card);
        KeyMenuTestPress(*this, at + TEXT(" inside the open card, stale hover: Card"),
            SOLKeyMenu::ClassifyPress(openRects, cardInside, true), ESOLKeyMenuPress::Card);
        KeyMenuTestPress(*this, at + TEXT(" where the closed card was: None"),
            SOLKeyMenu::ClassifyPress(closed, cardInside, false), ESOLKeyMenuPress::None);
        KeyMenuTestPress(*this, at + TEXT(" outside both, hovered: None"),
            SOLKeyMenu::ClassifyPress(openRects, away, true), ESOLKeyMenuPress::None);
        KeyMenuTestPress(*this, at + TEXT(" outside both: None"),
            SOLKeyMenu::ClassifyPress(openRects, away, false), ESOLKeyMenuPress::None);
        KeyMenuTestPress(*this, at + TEXT(" NaN cursor: None"),
            SOLKeyMenu::ClassifyPress(openRects, FVector2D(nan, nan), true), ESOLKeyMenuPress::None);
        KeyMenuTestPress(*this, at + TEXT(" no rects: None"),
            SOLKeyMenu::ClassifyPress(FSOLKeyMenuRects(), centre, true), ESOLKeyMenuPress::None);

        // A card rect that covers the icon entirely: the hovered icon still wins
        FSOLKeyMenuRects covering = openRects;
        covering.Card = icon.ExpandBy(4.0 * SOL::Interact::ICON_HIT_SLACK_PX * s);
        KeyMenuTestPress(*this, at + TEXT(" covering card, icon hovered: Icon"),
            SOLKeyMenu::ClassifyPress(covering, centre, true), ESOLKeyMenuPress::Icon);
        KeyMenuTestPress(*this, at + TEXT(" covering card, not hovered: Card"),
            SOLKeyMenu::ClassifyPress(covering, centre, false), ESOLKeyMenuPress::Card);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuIconLookTest, "SOLTest.KeyMenu.IconLook",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K9 (61f: the keyboard glyph, 24 UI px after the icon-look redo, one-stroke outline after look round 2): idle 0.7 /
// no fill / no connector; hover 1 / hover fill; open 1 / open fill / connector (hover while open is open); the shared
// symbol builder appends and replays 11 / 12 / 13 primitives (idle / hover / open): the key block as ONE
// RoundedOutline (centre the body's, half size 12 s x 9 s, corner ICON_CORNER_PX s) at the look's intensity, 9 key
// dots and the space bar at ICON_GLYPH_INTENSITY, the fill as one RoundedPanel with the outline's centre, half size
// and corner radius at the look's fill intensity that, as drawn, covers the ROUNDED body and not the corners outside
// its arcs, the connector (vertical, within half a device px of the body's centre X) from the body's bottom edge only
// when open, everything else inside the icon rect; no Text, no Arc, one Line (two when open); an invalid scale or
// top-left appends nothing
bool FSOLKeyMenuIconLookTest::RunTest(const FString& /*parameters*/)
{
    // The looks
    const FSOLKeyMenuIconLook idle = SOLKeyMenu::IconLook(false, false);
    TestTrue(TEXT("idle state"), idle.State == ESOLKeyMenuIconState::Idle);
    KeyMenuTestNear(*this, TEXT("idle intensity"), idle.Intensity, SOL::KeyMenu::ICON_IDLE_INTENSITY,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("idle: no fill"), idle.Fill, 0.0, KEYMENUTEST_EXACT);
    TestFalse(TEXT("idle: no connector"), idle.bConnector);

    const FSOLKeyMenuIconLook hover = SOLKeyMenu::IconLook(true, false);
    TestTrue(TEXT("hover state"), hover.State == ESOLKeyMenuIconState::Hover);
    KeyMenuTestNear(*this, TEXT("hover intensity"), hover.Intensity, KEYMENUTEST_FULL_INTENSITY,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("hover fill"), hover.Fill, SOL::KeyMenu::ICON_HOVER_FILL,
        KEYMENUTEST_FACTOR_TOLERANCE);
    TestFalse(TEXT("hover: no connector"), hover.bConnector);

    for (const bool bHovered : { false, true })
    {
        const FSOLKeyMenuIconLook openLook = SOLKeyMenu::IconLook(bHovered, true);
        const FString what = bHovered ? TEXT("hover while open") : TEXT("open");
        TestTrue(what + TEXT(" state"), openLook.State == ESOLKeyMenuIconState::Open);
        KeyMenuTestNear(*this, what + TEXT(" intensity"), openLook.Intensity, KEYMENUTEST_FULL_INTENSITY,
            KEYMENUTEST_FACTOR_TOLERANCE);
        KeyMenuTestNear(*this, what + TEXT(" fill"), openLook.Fill, SOL::KeyMenu::ICON_OPEN_FILL,
            KEYMENUTEST_FACTOR_TOLERANCE);
        TestTrue(what + TEXT(" connector"), openLook.bConnector);
    }

    // The symbol builder at each scale and state
    FSOLHudSymbolPrims prims;
    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Help::GLOSSARY_MAX_SHAPES);
    const FSOLHudSymbolPalette palette = SOLHudSymbols::HudPalette();
    const FVector2D topLeft(100.25, 200.5);
    struct FKeyMenuTestState
    {
        ESOLKeyMenuIconState State;
        bool bHovered;
        bool bOpen;
    };
    const FKeyMenuTestState states[] = { { ESOLKeyMenuIconState::Idle, false, false },
        { ESOLKeyMenuIconState::Hover, true, false }, { ESOLKeyMenuIconState::Open, false, true } };
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        const double s = SOLHoloMenu::UiScaleForHeight(height);
        const FBox2D icon(topLeft, topLeft + FVector2D(SOL::KeyMenu::ICON_SIZE_PX * s, SOL::KeyMenu::ICON_SIZE_PX * s));

        // The key block: full icon width, ICON_BODY_HEIGHT_PX s tall and centred (half size 12 s x 9 s), corner radius
        // ICON_CORNER_PX s; the nine key dot centres
        const FBox2D body = KeyMenuTestBodyRect(icon, s);
        const FVector2D bodyCentre = body.GetCenter();
        const FVector2D bodyHalf(0.5 * SOL::KeyMenu::ICON_SIZE_PX * s, 0.5 * SOL::KeyMenu::ICON_BODY_HEIGHT_PX * s);
        const double cornerRadius = SOL::KeyMenu::ICON_CORNER_PX * s;
        FVector2D dotCentres[KEYMENUTEST_KEY_DOTS];
        KeyMenuTestKeyDotCentres(icon, s, dotCentres);
        for (const FKeyMenuTestState& state : states)
        {
            const FSOLKeyMenuIconLook look = SOLKeyMenu::IconLook(state.bHovered, state.bOpen);
            const FString what = FString::Printf(TEXT("icon state %d at s %.2f"), static_cast<int32>(state.State), s);
            const bool bIdle = state.State == ESOLKeyMenuIconState::Idle;
            const bool bOpenState = state.State == ESOLKeyMenuIconState::Open;

            // Appended after a sentinel, nothing dropped
            prims.Reset();
            FSOLHudSymbolPrim sentinel;
            sentinel.Kind = ESOLHudPrimKind::Text;
            sentinel.A = FVector2f(-7.0f, -9.0f);
            sentinel.Text = KEYMENUTEST_SENTINEL;
            prims.Add(sentinel);
            const int32 added = SOLHudSymbols::AppendKeyMenuIcon(topLeft, static_cast<float>(s), state.State, prims);
            TestEqual(what + TEXT(": returns the primitives appended"), added, prims.Count - 1);
            TestEqual(what + TEXT(": nothing dropped"), prims.DroppedCount, 0);
            TestTrue(what + TEXT(": sentinel kept"), prims.Prims[0].Kind == ESOLHudPrimKind::Text
                && KeyMenuTestSameText(prims.Prims[0].Text, KEYMENUTEST_SENTINEL));

            // One shape per primitive when replayed (the sentinel Text adds none), never past the bound
            batch.Reset();
            const int32 shapes = SOLHudSymbols::AddToBatch(prims, batch, palette, KEYMENUTEST_PAD_PX);
            TestEqual(what + TEXT(": one shape replayed per primitive"), shapes, added);
            TestTrue(what + TEXT(": within the shape bound (13)"), shapes <= KEYMENUTEST_ICON_MAX_SHAPES);

            // Classify every primitive by its kind and geometry (a key dot is a Dot on a key dot centre, the space bar
            // and the connector are Lines told apart by their span; any other primitive is unexpected), then check its
            // role, intensity and extent
            bool bDotMatched[KEYMENUTEST_KEY_DOTS] = {};
            TArray<FSOLHudSymbolPrim> fills;
            int32 texts = 0;
            int32 connectors = 0;
            int32 spaceBars = 0;
            int32 outlines = 0;
            int32 lines = 0;
            int32 arcs = 0;
            int32 dots = 0;
            int32 unexpected = 0;
            float outlineRadius = -1.0f;
            for (int32 index = 1; index < prims.Count; ++index)
            {
                const FSOLHudSymbolPrim& prim = prims.Prims[index];
                const FBox2D extent = KeyMenuTestPrimExtent(prim);
                const FString item = FString::Printf(TEXT("%s: primitive %d (kind %d)"), *what, index,
                    static_cast<int32>(prim.Kind));
                TestTrue(item + TEXT(" role Primary"), prim.Role == ESOLHudPaletteRole::Primary);
                lines += prim.Kind == ESOLHudPrimKind::Line ? 1 : 0;
                arcs += prim.Kind == ESOLHudPrimKind::Arc ? 1 : 0;
                if (KeyMenuTestIsConnector(prim, icon, s))
                {
                    // From the body's bottom edge to the card's top edge, at the look's line intensity
                    ++connectors;
                    KeyMenuTestNear(*this, item + TEXT(" connector intensity"), prim.Intensity, look.Intensity,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    continue;
                }
                TestTrue(item + TEXT(" inside the icon rect"), KeyMenuTestContains(icon, extent));
                const int32 keyDot = KeyMenuTestKeyDotIndex(prim, dotCentres);
                if (prim.Kind == ESOLHudPrimKind::Text)
                {
                    ++texts;
                }
                else if (keyDot != INDEX_NONE)
                {
                    // One of the nine key dots, each drawn once, at the glyph intensity and radius
                    ++dots;
                    TestFalse(item + TEXT(" key dot drawn only once"), bDotMatched[keyDot]);
                    bDotMatched[keyDot] = true;
                    KeyMenuTestNear(*this, item + TEXT(" key dot radius"), prim.RadiusPx,
                        SOL::KeyMenu::ICON_KEY_DOT_RADIUS_PX * s);
                    KeyMenuTestNear(*this, item + TEXT(" key dot intensity"), prim.Intensity,
                        SOL::KeyMenu::ICON_GLYPH_INTENSITY, KEYMENUTEST_FACTOR_TOLERANCE);
                    TestTrue(item + TEXT(" key dot inside the body"), KeyMenuTestContains(body, extent));
                }
                else if (prim.Kind == ESOLHudPrimKind::RoundedOutline)
                {
                    // The key block's one-stroke outline: the body's centre and half size, corner ICON_CORNER_PX s,
                    // at the look's line intensity
                    ++outlines;
                    outlineRadius = prim.RadiusPx;
                    KeyMenuTestNear(*this, item + TEXT(" outline centre x"), prim.A.X, bodyCentre.X);
                    KeyMenuTestNear(*this, item + TEXT(" outline centre y"), prim.A.Y, bodyCentre.Y);
                    KeyMenuTestNear(*this, item + TEXT(" outline half width (12 s)"), prim.B.X, bodyHalf.X);
                    KeyMenuTestNear(*this, item + TEXT(" outline half height (9 s)"), prim.B.Y, bodyHalf.Y);
                    KeyMenuTestNear(*this, item + TEXT(" outline corner ICON_CORNER_PX s"), prim.RadiusPx,
                        cornerRadius);
                    KeyMenuTestNear(*this, item + TEXT(" outline intensity"), prim.Intensity, look.Intensity,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    KeyMenuTestBox(*this, item + TEXT(" outline spans the body"), extent, body);
                }
                else if (prim.Kind == ESOLHudPrimKind::RoundedPanel)
                {
                    // The rounded fill: over the body (its centre and half size) at the look's fill intensity
                    fills.Add(prim);
                    KeyMenuTestNear(*this, item + TEXT(" fill intensity"), prim.Intensity, look.Fill,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    KeyMenuTestNear(*this, item + TEXT(" fill coverage"), prim.Fill, SOL::KeyMenu::ICON_FILL_COVERAGE,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    KeyMenuTestBox(*this, item + TEXT(" fill spans the body"), extent, body);
                }
                else if (KeyMenuTestIsSpaceBar(prim, icon, s))
                {
                    ++spaceBars;
                    TestTrue(item + TEXT(" space bar inside the body"), KeyMenuTestContains(body, extent));
                    KeyMenuTestNear(*this, item + TEXT(" space bar intensity"), prim.Intensity,
                        SOL::KeyMenu::ICON_GLYPH_INTENSITY, KEYMENUTEST_FACTOR_TOLERANCE);
                }
                else
                {
                    ++unexpected;
                }
            }
            TestEqual(what + TEXT(": no text (the \"?\" is gone)"), texts, 0);
            TestEqual(what + TEXT(": no arc (the 4 corner arcs are gone)"), arcs, 0);
            TestEqual(what + TEXT(": lines: the space bar, + the connector when open"), lines,
                KEYMENUTEST_SPACE_BARS + (bOpenState ? KEYMENUTEST_CONNECTORS : 0));
            TestEqual(what + TEXT(": connectors"), connectors, bOpenState ? KEYMENUTEST_CONNECTORS : 0);
            TestEqual(what + TEXT(": one rounded outline"), outlines, KEYMENUTEST_OUTLINES);
            TestEqual(what + TEXT(": key dots"), dots, KEYMENUTEST_KEY_DOTS);
            TestEqual(what + TEXT(": one space bar"), spaceBars, KEYMENUTEST_SPACE_BARS);
            TestEqual(what + TEXT(": no other primitive"), unexpected, 0);
            for (int32 dot = 0; dot < KEYMENUTEST_KEY_DOTS; ++dot)
            {
                TestTrue(FString::Printf(TEXT("%s: key dot %d drawn"), *what, dot), bDotMatched[dot]);
            }

            // The fill: none when idle; otherwise one RoundedPanel with the outline's corner radius that makes a
            // rounded panel over the body
            const int32 fillCount = fills.Num();
            TestEqual(what + TEXT(": fill primitives (none idle, one hovered or open)"), fillCount,
                bIdle ? 0 : KEYMENUTEST_FILLS);
            if (!bIdle && fillCount == KEYMENUTEST_FILLS)
            {
                KeyMenuTestNear(*this, what + TEXT(": the fill's corner radius is the outline's"), fills[0].RadiusPx,
                    outlineRadius);
                KeyMenuTestCheckRoundedFill(*this, what, fills, body, cornerRadius);
            }

            // The total: 11, 12 when hovered, 13 when open
            TestEqual(what + TEXT(": 11 / 12 / 13 primitives"), added,
                KEYMENUTEST_IDLE_SHAPES + (bIdle ? 0 : KEYMENUTEST_FILLS) + (bOpenState ? KEYMENUTEST_CONNECTORS : 0));
        }
    }

    // A UI scale that is not finite and > 0, or a non-finite top-left: 0 returned and nothing appended
    const float nanF = std::numeric_limits<float>::quiet_NaN();
    const float infF = std::numeric_limits<float>::infinity();
    for (const float badScale : { 0.0f, -1.0f, nanF, infF })
    {
        prims.Reset();
        prims.Add(FSOLHudSymbolPrim());
        const int32 added = SOLHudSymbols::AppendKeyMenuIcon(topLeft, badScale, ESOLKeyMenuIconState::Open, prims);
        TestEqual(FString::Printf(TEXT("scale %f: returns 0"), badScale), added, 0);
        TestEqual(FString::Printf(TEXT("scale %f: nothing appended"), badScale), prims.Count, 1);
    }
    for (const FVector2D& badTopLeft : { FVector2D(nanF, topLeft.Y), FVector2D(topLeft.X, nanF),
        FVector2D(infF, topLeft.Y), FVector2D(topLeft.X, -infF) })
    {
        prims.Reset();
        prims.Add(FSOLHudSymbolPrim());
        const int32 added = SOLHudSymbols::AppendKeyMenuIcon(badTopLeft, 1.0f, ESOLKeyMenuIconState::Open, prims);
        const FString what = FString::Printf(TEXT("top-left (%f, %f)"), badTopLeft.X, badTopLeft.Y);
        TestEqual(what + TEXT(": returns 0"), added, 0);
        TestEqual(what + TEXT(": nothing appended"), prims.Count, 1);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuToggleStateTest, "SOLTest.KeyMenu.ToggleState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K10: closed by default; one Toggle opens, two close; reading it or copying it changes nothing
bool FSOLKeyMenuToggleStateTest::RunTest(const FString& /*parameters*/)
{
    constexpr int32 toggles = 9;
    FSOLKeyMenuState state;
    TestFalse(TEXT("closed by default"), state.IsOpen());
    for (int32 readIndex = 0; readIndex < toggles; ++readIndex)
    {
        TestFalse(TEXT("reading keeps it closed"), state.IsOpen());
    }
    state.Toggle();
    TestTrue(TEXT("one toggle opens"), state.IsOpen());
    const FSOLKeyMenuState copy = state;
    TestTrue(TEXT("a copy keeps it open"), copy.IsOpen());
    TestTrue(TEXT("reading keeps it open"), state.IsOpen());
    state.Toggle();
    TestFalse(TEXT("two toggles close"), state.IsOpen());
    TestTrue(TEXT("the copy is independent"), copy.IsOpen());

    // Each further toggle flips it
    for (int32 index = 0; index < toggles; ++index)
    {
        const bool bWasOpen = state.IsOpen();
        state.Toggle();
        TestTrue(FString::Printf(TEXT("toggle %d flips"), index), state.IsOpen() != bWasOpen);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuRectsFreshTest, "SOLTest.KeyMenu.RectsFresh",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K13 (61b review, test-after): rects count in the frame they were stamped and the next only (DrawHUD in F, input and
// the pawn tick in F + 1); two or more frames old they are stale; the unsigned difference keeps a counter wrap fresh
// and a stamp ahead of now stale
bool FSOLKeyMenuRectsFreshTest::RunTest(const FString& /*parameters*/)
{
    constexpr uint64 stamp = 1000;
    TestTrue(TEXT("same frame"), SOLKeyMenu::AreRectsFresh(stamp, stamp));
    TestTrue(TEXT("next frame"), SOLKeyMenu::AreRectsFresh(stamp, stamp + 1));
    TestFalse(TEXT("two frames later"), SOLKeyMenu::AreRectsFresh(stamp, stamp + 2));
    TestFalse(TEXT("long after"), SOLKeyMenu::AreRectsFresh(stamp, stamp + 100000));
    TestTrue(TEXT("frame 0, same frame"), SOLKeyMenu::AreRectsFresh(0, 0));
    TestTrue(TEXT("frame 0, next frame"), SOLKeyMenu::AreRectsFresh(0, 1));

    // Wrap-around: stamped at the counter's last value, read after it wrapped to 0 (fresh) and 1 (stale)
    constexpr uint64 last = std::numeric_limits<uint64>::max();
    TestTrue(TEXT("wrap: same frame"), SOLKeyMenu::AreRectsFresh(last, last));
    TestTrue(TEXT("wrap: next frame is 0"), SOLKeyMenu::AreRectsFresh(last, 0));
    TestFalse(TEXT("wrap: two frames later is 1"), SOLKeyMenu::AreRectsFresh(last, 1));
    TestTrue(TEXT("wrap: one before the last, read at the last"), SOLKeyMenu::AreRectsFresh(last - 1, last));

    // A stamp ahead of now (never in the game) is stale, not fresh
    TestFalse(TEXT("stamp one ahead"), SOLKeyMenu::AreRectsFresh(stamp + 1, stamp));
    TestFalse(TEXT("stamp far ahead"), SOLKeyMenu::AreRectsFresh(stamp + 100000, stamp));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuOpenCueTest, "SOLTest.KeyMenu.OpenCue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K15 (61c review, test-after): the card runs on only when drawn this frame or the one before (never drawn: frame 0,
// a gap of two or more frames: not continuous); the open cue (D19) plays only for an open its toggle armed with no
// frame gap, so a toggle in a frame that also opens the map or a menu never plays a cue on the later return
bool FSOLKeyMenuOpenCueTest::RunTest(const FString& /*parameters*/)
{
    constexpr uint64 frame = 5000;
    TestFalse(TEXT("never drawn"), SOLKeyMenu::IsCardContinuous(0, frame));
    TestFalse(TEXT("never drawn, frame 1"), SOLKeyMenu::IsCardContinuous(0, 1));
    TestTrue(TEXT("drawn this frame"), SOLKeyMenu::IsCardContinuous(frame, frame));
    TestTrue(TEXT("drawn the frame before"), SOLKeyMenu::IsCardContinuous(frame, frame + 1));
    TestFalse(TEXT("two frames gap"), SOLKeyMenu::IsCardContinuous(frame, frame + 2));
    TestFalse(TEXT("long gap (the map)"), SOLKeyMenu::IsCardContinuous(frame, frame + 600));

    // Every combination: the cue only when all three hold
    for (int32 bits = 0; bits < 8; ++bits)
    {
        const bool bOpened = (bits & 1) != 0;
        const bool bArmed = (bits & 2) != 0;
        const bool bContinuous = (bits & 4) != 0;
        TestEqual(FString::Printf(TEXT("opened %d armed %d continuous %d"), bOpened, bArmed, bContinuous),
            SOLKeyMenu::ShouldPlayOpenCue(bOpened, bArmed, bContinuous), bits == 7);
    }

    // The map case: armed and opened, but the first draw after the map follows a gap, so no cue
    TestFalse(TEXT("return from the map: no stray cue"), SOLKeyMenu::ShouldPlayOpenCue(true, true,
        SOLKeyMenu::IsCardContinuous(frame, frame + 120)));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuConstantsTest, "SOLTest.KeyMenu.Constants",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K11: every SOL::KeyMenu value of SDD 61 4.10 as built (the look values tuned by the 61c look check, the keyboard
// glyph's by 61f and its 24 UI px icon-look redo; the look round 2 glow factor constants by sanity only), the glyph's
// proportions, the grid counts, the menu-layer text capacity and the D20 minimum; and every cap lies inside its row in
// a computed layout (the behaviour the old "a cap fits in its row" assert only restated)
bool FSOLKeyMenuConstantsTest::RunTest(const FString& /*parameters*/)
{
    // Icon geometry (UI px at the 720 px canvas): the 61f keyboard glyph after the icon-look redo (user answer
    // 2026-12-09: "make the icon a bit larger, try 24px"; larger dots and rows 4 apart for 720p legibility)
    KeyMenuTestNear(*this, TEXT("ICON_SIZE_PX (was 18)"), SOL::KeyMenu::ICON_SIZE_PX, 24.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_GAP_PX"), SOL::KeyMenu::ICON_GAP_PX, 6.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_BODY_HEIGHT_PX (4:3)"), SOL::KeyMenu::ICON_BODY_HEIGHT_PX, 18.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_CORNER_PX"), SOL::KeyMenu::ICON_CORNER_PX, 4.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_KEY_DOT_RADIUS_PX"), SOL::KeyMenu::ICON_KEY_DOT_RADIUS_PX, 1.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_KEY_PITCH_PX"), SOL::KeyMenu::ICON_KEY_PITCH_PX, 4.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_KEY_ROW1_PX"), SOL::KeyMenu::ICON_KEY_ROW1_PX, 5.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_KEY_ROW2_PX"), SOL::KeyMenu::ICON_KEY_ROW2_PX, 9.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_SPACE_BAR_Y_PX"), SOL::KeyMenu::ICON_SPACE_BAR_Y_PX, 13.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_SPACE_BAR_HALF_PX"), SOL::KeyMenu::ICON_SPACE_BAR_HALF_PX, 5.0,
        KEYMENUTEST_EXACT);

    // The glyph's proportions: the body centred in the icon, the dot rows and the bar inside it, and neighbouring key
    // dots apart by more than a dot (a 2 UI px gap: no comb at 720p)
    TestTrue(TEXT("the body fits the icon square"), SOL::KeyMenu::ICON_BODY_HEIGHT_PX <= SOL::KeyMenu::ICON_SIZE_PX);
    TestTrue(TEXT("rows and bar inside the body, top to bottom"), SOL::KeyMenu::ICON_KEY_ROW1_PX
        < SOL::KeyMenu::ICON_KEY_ROW2_PX && SOL::KeyMenu::ICON_KEY_ROW2_PX < SOL::KeyMenu::ICON_SPACE_BAR_Y_PX
        && SOL::KeyMenu::ICON_SPACE_BAR_Y_PX < SOL::KeyMenu::ICON_BODY_HEIGHT_PX);
    KeyMenuTestNear(*this, TEXT("gap between neighbouring dots in a row"), SOL::KeyMenu::ICON_KEY_PITCH_PX
        - 2.0 * SOL::KeyMenu::ICON_KEY_DOT_RADIUS_PX, KEYMENUTEST_MIN_DOT_GAP_PX, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("dot rows ICON_KEY_PITCH_PX apart"), SOL::KeyMenu::ICON_KEY_ROW2_PX
        - SOL::KeyMenu::ICON_KEY_ROW1_PX, SOL::KeyMenu::ICON_KEY_PITCH_PX, KEYMENUTEST_EXACT);

    // Icon look (approved by the user 2026-12-09): low fills with open clearly above hover, the glyph at full Primary,
    // the connector reaching the card's top edge
    KeyMenuTestNear(*this, TEXT("ICON_IDLE_INTENSITY"), SOL::KeyMenu::ICON_IDLE_INTENSITY, 0.7,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("ICON_HOVER_FILL"), SOL::KeyMenu::ICON_HOVER_FILL, 0.05, KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("ICON_OPEN_FILL"), SOL::KeyMenu::ICON_OPEN_FILL, 0.15, KEYMENUTEST_FACTOR_TOLERANCE);
    TestTrue(TEXT("the open fill is brighter than the hover fill"),
        SOL::KeyMenu::ICON_OPEN_FILL > SOL::KeyMenu::ICON_HOVER_FILL);
    KeyMenuTestNear(*this, TEXT("ICON_GLYPH_INTENSITY"), SOL::KeyMenu::ICON_GLYPH_INTENSITY, 1.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CONNECTOR_PX = ICON_GAP_PX"), SOL::KeyMenu::CONNECTOR_PX, 6.0, KEYMENUTEST_EXACT);

    // The icon's halo scale (look round 2, the user's pick: candidate B), and the factor it gives at 720p (1/3), 1080p
    // (1/2), 4K (full) and below the knee (the floor)
    KeyMenuTestNear(*this, TEXT("ICON_GLOW_FULL_SCALE (candidate B)"), SOL::KeyMenu::ICON_GLOW_FULL_SCALE, 3.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_GLOW_MIN_FACTOR (candidate B)"), SOL::KeyMenu::ICON_GLOW_MIN_FACTOR, 0.2,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("IconGlowFactor(1.0) = 1/3 (720p)"), SOLKeyMenu::IconGlowFactor(1.0f), 1.0 / 3.0,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("IconGlowFactor(1.5) = 1/2 (1080p)"), SOLKeyMenu::IconGlowFactor(1.5f), 0.5,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("IconGlowFactor(3.0) = 1 (4K)"), SOLKeyMenu::IconGlowFactor(3.0f), 1.0,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("IconGlowFactor(0.1) = 0.2 (the floor)"), SOLKeyMenu::IconGlowFactor(0.1f), 0.2,
        KEYMENUTEST_FACTOR_TOLERANCE);

    // Card geometry and look
    KeyMenuTestNear(*this, TEXT("TITLE_ROW_PX (mockup figure, D16)"), SOL::KeyMenu::TITLE_ROW_PX, 21.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ROW_PX"), SOL::KeyMenu::ROW_PX, 17.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_HEIGHT_PX"), SOL::KeyMenu::CAP_HEIGHT_PX, 14.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_PAD_PX"), SOL::KeyMenu::CAP_PAD_PX, 4.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_LABEL_GAP_PX"), SOL::KeyMenu::CAP_LABEL_GAP_PX, 5.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("COLUMN_GAP_PX"), SOL::KeyMenu::COLUMN_GAP_PX, 12.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_INTENSITY"), SOL::KeyMenu::CAP_INTENSITY, 0.18, KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("SEPARATOR_INTENSITY"), SOL::KeyMenu::SEPARATOR_INTENSITY, 0.3,
        KEYMENUTEST_FACTOR_TOLERANCE);

    // The grid
    TestEqual(TEXT("COLUMNS"), SOL::KeyMenu::COLUMNS, 3);
    TestEqual(TEXT("ROWS"), SOL::KeyMenu::ROWS, 8);
    TestEqual(TEXT("ENTRY_COUNT"), SOL::KeyMenu::ENTRY_COUNT, 24);
    TestEqual(TEXT("ORBIT_ENTRY"), SOL::KeyMenu::ORBIT_ENTRY, 19);

    // Every cap lies inside its row in a computed layout (the content height TITLE_ROW_PX + ROWS x ROW_PX is checked
    // by LayoutGrid)
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    float s = 1.0f;
    const FBox2D icon = KeyMenuTestIconAt(KEYMENUTEST_REFERENCE_HEIGHT, KEYMENUTEST_DATE_BOTTOM_PX, s);
    FSOLKeyMenuLayout layout;
    SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        const double rowTop = layout.Content.Min.Y
            + (SOL::KeyMenu::TITLE_ROW_PX + KeyMenuTestRow(entry) * SOL::KeyMenu::ROW_PX) * s;
        TestTrue(FString::Printf(TEXT("entry %d: cap inside its row"), entry),
            layout.Caps[entry].Min.Y >= rowTop - KEYMENUTEST_TOLERANCE_PX
            && layout.Caps[entry].Max.Y <= rowTop + SOL::KeyMenu::ROW_PX * s + KEYMENUTEST_TOLERANCE_PX);
    }

    // Menu layer text capacity: the SDD 61 4.8 sum with headroom, and the spec value
    TestTrue(TEXT("MENU_LAYER_MAX_TEXTS >= 31 + 49 + 16"), SOL::HoloMenu::MENU_LAYER_MAX_TEXTS
        >= KEYMENUTEST_MENU_TEXTS_OTHERS + KEYMENUTEST_MENU_TEXTS_KEY_CARD + KEYMENUTEST_MENU_TEXTS_HEADROOM);
    TestEqual(TEXT("MENU_LAYER_MAX_TEXTS"), SOL::HoloMenu::MENU_LAYER_MAX_TEXTS, KEYMENUTEST_MENU_LAYER_MAX_TEXTS);

    // The D20 minimum: 10 screen px at a 1080 px high viewport, about 6.67 UI px
    KeyMenuTestNear(*this, TEXT("MIN_LABEL_PX_1080"), SOL::KeyMenu::MIN_LABEL_PX_1080, 10.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("MIN_LABEL_REFERENCE_HEIGHT_PX"), SOL::KeyMenu::MIN_LABEL_REFERENCE_HEIGHT_PX,
        1080.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("minimum in UI px = 10 x 720 / 1080"), KeyMenuTestMinLabelUiPx(),
        10.0 * 720.0 / 1080.0, KEYMENUTEST_FACTOR_TOLERANCE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuWideLabelShrinksTest, "SOLTest.KeyMenu.WideLabelShrinks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K12 (D20): a rebound key text wider than its cell shrinks to fit, never below MIN_LABEL_PX_1080 x H / 1080 screen
// px, and is clipped to its cell (anchored at the cell's left) beyond that; a text that fits keeps factor 1; bad font,
// cell and text inputs per the contract; the exact boundary fit == floor is not clipped; the card, every cell and
// every other key are identical to the default layout
bool FSOLKeyMenuWideLabelShrinksTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths defaults;
    KeyMenuTestFillWidths(defaults);
    const FKeyMenuTestColumns columns = KeyMenuTestColumnsOf(defaults);
    const int32 fireColumn = KeyMenuTestColumn(KEYMENUTEST_FIRE_ENTRY);
    const float cellPx = static_cast<float>(columns.KeyCellPx[fireColumn]);
    const double floorFactor = KeyMenuTestMinLabelUiPx() / KEYMENUTEST_KEY_FONT_PX;

    // The direct rule: fits, exact fit, shrink above the floor, the floor with clipping, a tiny font, bad input
    FSOLKeyMenuTextFit fit = SOLKeyMenu::FitTextToCell(0.5f * cellPx, cellPx, KEYMENUTEST_KEY_FONT_PX);
    TestTrue(TEXT("narrower: factor exactly 1, not clipped"), fit.Scale == 1.0f && !fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(cellPx, cellPx, KEYMENUTEST_KEY_FONT_PX);
    TestTrue(TEXT("exact fit: factor exactly 1, not clipped"), fit.Scale == 1.0f && !fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_SHRINK_RATIO * cellPx, cellPx, KEYMENUTEST_KEY_FONT_PX);
    KeyMenuTestNear(*this, TEXT("1.25 x the cell: shrunk to fit"), fit.Scale, 1.0 / KEYMENUTEST_SHRINK_RATIO,
        KEYMENUTEST_FACTOR_TOLERANCE);
    TestFalse(TEXT("1.25 x the cell: not clipped"), fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_CLIP_RATIO * cellPx, cellPx, KEYMENUTEST_KEY_FONT_PX);
    KeyMenuTestNear(*this, TEXT("4 x the cell: at the floor"), fit.Scale, floorFactor, KEYMENUTEST_FACTOR_TOLERANCE);
    TestTrue(TEXT("4 x the cell: clipped"), fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_CLIP_RATIO * cellPx, cellPx, KEYMENUTEST_TINY_FONT_PX);
    TestTrue(TEXT("font already below the minimum: never enlarged (1), clipped"), fit.Scale == 1.0f && fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(0.5f * cellPx, cellPx, KEYMENUTEST_TINY_FONT_PX);
    TestTrue(TEXT("font below the minimum, text fits: 1, not clipped"), fit.Scale == 1.0f && !fit.bClipped);
    for (const float bad : { 0.0f, -5.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        fit = SOLKeyMenu::FitTextToCell(bad, cellPx, KEYMENUTEST_KEY_FONT_PX);
        TestTrue(FString::Printf(TEXT("text width %f: 1, not clipped"), bad), fit.Scale == 1.0f && !fit.bClipped);
    }

    // The floor of the synthetic font, a literal: (10 x 720 / 1080) / 15 = 4 / 9
    KeyMenuTestNear(*this, TEXT("the 15 px font's floor is 4 / 9"), floorFactor, KEYMENUTEST_KEY_FONT_FLOOR,
        KEYMENUTEST_FACTOR_TOLERANCE);

    // A font height that is not finite and > 0 floors at 1: a wide text is drawn unshrunk and clipped, one that fits
    // is unscaled and not clipped
    for (const float badFont : { 0.0f, -15.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_CLIP_RATIO * cellPx, cellPx, badFont);
        TestTrue(FString::Printf(TEXT("font %f, 4 x the cell: 1, clipped"), badFont),
            fit.Scale == 1.0f && fit.bClipped);
        fit = SOLKeyMenu::FitTextToCell(0.5f * cellPx, cellPx, badFont);
        TestTrue(FString::Printf(TEXT("font %f, text fits: 1, not clipped"), badFont),
            fit.Scale == 1.0f && !fit.bClipped);
    }

    // A cell width that is not finite and >= 0 counts as 0: any text is at the floor and clipped
    for (const float badCell : { -1.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_FITTING_KEY_PX, badCell, KEYMENUTEST_KEY_FONT_PX);
        KeyMenuTestNear(*this, FString::Printf(TEXT("cell %f: at the floor"), badCell), fit.Scale,
            KEYMENUTEST_KEY_FONT_FLOOR, KEYMENUTEST_FACTOR_TOLERANCE);
        TestTrue(FString::Printf(TEXT("cell %f: clipped"), badCell), fit.bClipped);
    }

    // The exact boundary fit == floor is not clipped. An 8 px font (a power of two) gives the floor (20 / 3) / 8, the
    // nearest double to 5 / 6, and a 6 px text in a 5 px cell fits at 5 / 6, the same double; a 6.25 px text (fit 0.8)
    // is below the floor and clipped
    const double boundaryFloor = KeyMenuTestMinLabelUiPx() / KEYMENUTEST_BOUNDARY_FONT_PX;
    const double boundaryFit = static_cast<double>(KEYMENUTEST_BOUNDARY_CELL_PX) / KEYMENUTEST_BOUNDARY_TEXT_PX;
    TestTrue(TEXT("the boundary case is exact (fit == floor)"), boundaryFit == boundaryFloor);
    fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_BOUNDARY_TEXT_PX, KEYMENUTEST_BOUNDARY_CELL_PX,
        KEYMENUTEST_BOUNDARY_FONT_PX);
    KeyMenuTestNear(*this, TEXT("fit == floor: factor 5 / 6"), fit.Scale, 5.0 / 6.0, KEYMENUTEST_FACTOR_TOLERANCE);
    TestFalse(TEXT("fit == floor: not clipped"), fit.bClipped);
    fit = SOLKeyMenu::FitTextToCell(KEYMENUTEST_BOUNDARY_WIDER_TEXT_PX, KEYMENUTEST_BOUNDARY_CELL_PX,
        KEYMENUTEST_BOUNDARY_FONT_PX);
    KeyMenuTestNear(*this, TEXT("just below the floor: factor 5 / 6"), fit.Scale, 5.0 / 6.0,
        KEYMENUTEST_FACTOR_TOLERANCE);
    TestTrue(TEXT("just below the floor: clipped"), fit.bClipped);

    // A sweep of widths: never below the floor, clipped exactly when the plain fit would go below it
    for (int32 step = 0; step <= KEYMENUTEST_SWEEP_STEPS; ++step)
    {
        const float ratio = 1.0f + (KEYMENUTEST_SWEEP_MAX_RATIO - 1.0f) * step / KEYMENUTEST_SWEEP_STEPS;
        fit = SOLKeyMenu::FitTextToCell(ratio * cellPx, cellPx, KEYMENUTEST_KEY_FONT_PX);
        const double plain = 1.0 / ratio;
        TestTrue(FString::Printf(TEXT("ratio %.3f: never below the floor"), ratio),
            fit.Scale >= floorFactor - KEYMENUTEST_FACTOR_TOLERANCE);
        KeyMenuTestNear(*this, FString::Printf(TEXT("ratio %.3f: max(fit, floor)"), ratio), fit.Scale,
            FMath::Max(plain, floorFactor), KEYMENUTEST_FACTOR_TOLERANCE);
        if (FMath::Abs(plain - floorFactor) > KEYMENUTEST_FACTOR_TOLERANCE)
        {
            TestTrue(FString::Printf(TEXT("ratio %.3f: clipped only below the floor"), ratio),
                fit.bClipped == (plain < floorFactor));
        }
    }

    // In the layout at the six heights: the rebound Fire key, everything else identical to the default layout
    struct FKeyMenuTestWideCase
    {
        float KeyPx;
        const TCHAR* Name;
        double ExpectedScale;   // Worked out independently: 1, 1 / 1.25, the 15 px font's floor 4 / 9
        bool bExpectClipped;
    };
    const FKeyMenuTestWideCase cases[] = { { KEYMENUTEST_FITTING_KEY_PX, TEXT("fitting"), 1.0, false },
        { KEYMENUTEST_SHRINK_RATIO * cellPx, TEXT("shrunk"), 1.0 / KEYMENUTEST_SHRINK_RATIO, false },
        { KEYMENUTEST_CLIP_RATIO * cellPx, TEXT("clipped"), KEYMENUTEST_KEY_FONT_FLOOR, true } };
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        float s = 1.0f;
        const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
        FSOLKeyMenuLayout reference;
        SOLKeyMenu::ComputeLayout(icon, s, defaults, reference);
        for (const FKeyMenuTestWideCase& wide : cases)
        {
            const FString at = FString::Printf(TEXT("H %.0f %s key"), height, wide.Name);
            FSOLKeyMenuWidths widths = defaults;
            widths.KeyPx[KEYMENUTEST_FIRE_ENTRY] = wide.KeyPx;
            FSOLKeyMenuLayout layout;
            SOLKeyMenu::ComputeLayout(icon, s, widths, layout);

            // The card and every cell are identical; every other key keeps its fit and position
            KeyMenuTestBox(*this, at + TEXT(": card unchanged"), layout.Card, reference.Card, KEYMENUTEST_EXACT);
            KeyMenuTestBox(*this, at + TEXT(": content unchanged"), layout.Content, reference.Content,
                KEYMENUTEST_EXACT);
            for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
            {
                const FString what = FString::Printf(TEXT("%s: entry %d"), *at, entry);
                KeyMenuTestBox(*this, what + TEXT(" cap unchanged"), layout.Caps[entry], reference.Caps[entry],
                    KEYMENUTEST_EXACT);
                KeyMenuTestBox(*this, what + TEXT(" key cell unchanged"), layout.KeyCells[entry],
                    reference.KeyCells[entry], KEYMENUTEST_EXACT);
                KeyMenuTestBox(*this, what + TEXT(" label cell unchanged"), layout.LabelCells[entry],
                    reference.LabelCells[entry], KEYMENUTEST_EXACT);
                if (entry != KEYMENUTEST_FIRE_ENTRY)
                {
                    TestTrue(what + TEXT(" fit unchanged"), layout.KeyFit[entry].Scale == reference.KeyFit[entry].Scale
                        && layout.KeyFit[entry].bClipped == reference.KeyFit[entry].bClipped);
                    KeyMenuTestNear(*this, what + TEXT(" key x unchanged"), layout.KeyTextX[entry],
                        reference.KeyTextX[entry], KEYMENUTEST_EXACT);
                }
            }

            // The rebound key: the expected fit, in its cell, centred when it fits, at the cell's left when clipped
            const FSOLKeyMenuTextFit& keyFit = layout.KeyFit[KEYMENUTEST_FIRE_ENTRY];
            KeyMenuTestNear(*this, at + TEXT(": layout fit"), keyFit.Scale, wide.ExpectedScale,
                KEYMENUTEST_FACTOR_TOLERANCE);
            TestTrue(at + TEXT(": layout clip flag"), keyFit.bClipped == wide.bExpectClipped);
            const FBox2D& cell = layout.KeyCells[KEYMENUTEST_FIRE_ENTRY];
            const double drawnPx = static_cast<double>(wide.KeyPx) * s * keyFit.Scale;
            if (keyFit.bClipped)
            {
                KeyMenuTestNear(*this, at + TEXT(": clipped text starts at the cell"),
                    layout.KeyTextX[KEYMENUTEST_FIRE_ENTRY], cell.Min.X);
                KeyMenuTestNear(*this, at + TEXT(": text height at the minimum (screen px)"),
                    keyFit.Scale * KEYMENUTEST_KEY_FONT_PX * s,
                    SOL::KeyMenu::MIN_LABEL_PX_1080 * height / SOL::KeyMenu::MIN_LABEL_REFERENCE_HEIGHT_PX);
                TestTrue(at + TEXT(": wider than its cell (so clipped)"), drawnPx > cell.GetSize().X);
            }
            else
            {
                TestTrue(at + TEXT(": fits its cell"), drawnPx <= cell.GetSize().X + KEYMENUTEST_TOLERANCE_PX);
                KeyMenuTestNear(*this, at + TEXT(": centred in its cap"),
                    layout.KeyTextX[KEYMENUTEST_FIRE_ENTRY] + 0.5 * drawnPx,
                    layout.Caps[KEYMENUTEST_FIRE_ENTRY].GetCenter().X);
            }
            TestTrue(at + TEXT(": never below the minimum (screen px)"),
                keyFit.Scale * KEYMENUTEST_KEY_FONT_PX * s >= SOL::KeyMenu::MIN_LABEL_PX_1080 * height
                    / SOL::KeyMenu::MIN_LABEL_REFERENCE_HEIGHT_PX - KEYMENUTEST_TOLERANCE_PX);
        }
    }
    TestTrue(TEXT("the cases cover a fit, a shrink above the floor and a clip at the floor"),
        KEYMENUTEST_FITTING_KEY_PX <= cellPx && 1.0 / KEYMENUTEST_SHRINK_RATIO > floorFactor
        && 1.0 / KEYMENUTEST_CLIP_RATIO < floorFactor);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuPickLabelTest, "SOLTest.KeyMenu.PickLabel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (61c, test-after) D6: only the orbit entry follows the orbit lines' state (ON / OFF); every other entry, and an
// entry out of range, shows its table label in either state
bool FSOLKeyMenuPickLabelTest::RunTest(const FString& /*parameters*/)
{
    using SOL::KeyMenu::ORBIT_ENTRY;
    TestTrue(TEXT("orbit entry, lines on"), SOLKeyMenu::PickLabel(ORBIT_ENTRY, true) == ESOLKeyMenuLabel::OrbitsOn);
    TestTrue(TEXT("orbit entry, lines off"), SOLKeyMenu::PickLabel(ORBIT_ENTRY, false) == ESOLKeyMenuLabel::OrbitsOff);
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        if (entry == ORBIT_ENTRY)
        {
            continue;
        }
        TestTrue(FString::Printf(TEXT("entry %d table label (on)"), entry),
            SOLKeyMenu::PickLabel(entry, true) == ESOLKeyMenuLabel::Table);
        TestTrue(FString::Printf(TEXT("entry %d table label (off)"), entry),
            SOLKeyMenu::PickLabel(entry, false) == ESOLKeyMenuLabel::Table);
    }
    TestTrue(TEXT("out of range below"), SOLKeyMenu::PickLabel(-1, true) == ESOLKeyMenuLabel::Table);
    TestTrue(TEXT("out of range above"), SOLKeyMenu::PickLabel(SOL::KeyMenu::ENTRY_COUNT, false)
        == ESOLKeyMenuLabel::Table);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuKeyTextDrawTest, "SOLTest.KeyMenu.KeyTextDraw",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K14 (61c look check, test-after): the glow text layer's outline draw shift (round(outline x font scale), 0 without
// an outline or a usable scale); a key text that fits or shrinks is handed over left of KeyTextX by that shift, so its
// drawn ink (measured width plus the shift on each side) is centred in its cap; a text drawn at its full size is not
// clipped, a shrunk one is clipped to its key cell widened by the shift on each side, inside its cap (Slate rounds
// each glyph advance per font size, so a shrunk text can draw wider than its measured width); a key text rebound to a
// long name that is clipped at the D20 floor keeps KeyTextX (the cell's left) and is clipped to its key cell; default
// keys get no clip; entries out of range give 0 and no clip
bool FSOLKeyMenuKeyTextDrawTest::RunTest(const FString& /*parameters*/)
{
    // The shift (the literals assume the one-unit glow outline): 720 px 1, 1080 px 2 (1.5 rounds up), 1440 px 2,
    // 2160 px 3; none without an outline or with a scale that is not finite > 0
    TestEqual(TEXT("a one-unit glow outline"), SOL::Hologram::HUD_TEXT_GLOW_OUTLINE, 1);
    const float shiftCases[][2] = { { 1.0f, 1.0f }, { 1.5f, 2.0f }, { 2.0f, 2.0f }, { 3.0f, 3.0f }, { 0.4f, 0.0f } };
    for (const float* shiftCase : shiftCases)
    {
        KeyMenuTestNear(*this, FString::Printf(TEXT("shift at scale %.2f"), shiftCase[0]),
            SOLHudShapeMath::TextOutlineShiftPx(shiftCase[0], true), shiftCase[1], KEYMENUTEST_EXACT);
        KeyMenuTestNear(*this, FString::Printf(TEXT("no outline at scale %.2f"), shiftCase[0]),
            SOLHudShapeMath::TextOutlineShiftPx(shiftCase[0], false), 0.0, KEYMENUTEST_EXACT);
    }
    for (const float bad : { 0.0f, -1.5f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity() })
    {
        KeyMenuTestNear(*this, FString::Printf(TEXT("scale %f: no shift"), bad),
            SOLHudShapeMath::TextOutlineShiftPx(bad, true), 0.0, KEYMENUTEST_EXACT);
    }

    // The rebind: Fire on a long key name reaches its entry's key text unchanged
    const TCHAR* const longKey = TEXT("LongTestKeyName");
    TArray<FString> keys = SOLKeyBindings::DefaultKeys();
    keys[static_cast<int32>(SOLKeyBindings::EBinding::Fire)] = longKey;
    FSOLKeyMenuTexts texts;
    SOLKeyMenu::BuildEntryTexts(keys, texts);
    KeyMenuTestText(*this, TEXT("Fire on a long key: entry 10"), texts.Keys[KEYMENUTEST_FIRE_ENTRY], longKey);

    // Its measured width (synthetic: 4 x the column's key cell, so it is clipped at the floor) and a shrunk one, in
    // the layout at every height with the shift of that height's scale
    FSOLKeyMenuWidths defaults;
    KeyMenuTestFillWidths(defaults);
    const FKeyMenuTestColumns columns = KeyMenuTestColumnsOf(defaults);
    const float cellPx = static_cast<float>(columns.KeyCellPx[KeyMenuTestColumn(KEYMENUTEST_FIRE_ENTRY)]);
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        for (const float ratio : { KEYMENUTEST_SHRINK_RATIO, KEYMENUTEST_CLIP_RATIO })
        {
            float s = 1.0f;
            const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
            FSOLKeyMenuWidths widths = defaults;
            widths.KeyPx[KEYMENUTEST_FIRE_ENTRY] = ratio * cellPx;
            FSOLKeyMenuLayout layout;
            SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
            for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
            {
                const FString what = FString::Printf(TEXT("H %.0f ratio %.2f entry %d"), height, ratio, entry);
                const FSOLKeyMenuTextFit& fit = layout.KeyFit[entry];
                const float keyScale = s * fit.Scale;
                const float shift = SOLHudShapeMath::TextOutlineShiftPx(keyScale, true);
                const double drawX = SOLKeyMenu::KeyTextDrawX(layout, entry, shift);
                const FBox2D clip = SOLKeyMenu::KeyTextClip(layout, entry, shift);
                TestTrue(what + TEXT(": clipped only the long rebound key at the floor"),
                    fit.bClipped == (entry == KEYMENUTEST_FIRE_ENTRY && ratio == KEYMENUTEST_CLIP_RATIO));
                if (fit.bClipped)
                {
                    KeyMenuTestNear(*this, what + TEXT(": clipped text at KeyTextX (the cell's left)"), drawX,
                        layout.KeyCells[entry].Min.X);
                    KeyMenuTestBox(*this, what + TEXT(": clipped to its key cell"), clip, layout.KeyCells[entry],
                        KEYMENUTEST_EXACT);
                }
                else
                {
                    // A shrunk text (only the rebound key) is clipped to its cell, a full-size one gets no clip state
                    const bool bShrunk = fit.Scale < 1.0f;
                    TestTrue(what + TEXT(": shrunk only the long rebound key"),
                        bShrunk == (entry == KEYMENUTEST_FIRE_ENTRY && ratio == KEYMENUTEST_SHRINK_RATIO));
                    if (bShrunk)
                    {
                        // The key cell widened by the shift on each side: the outline ink kept, inside the cap
                        const FBox2D& cell = layout.KeyCells[entry];
                        const FBox2D widened(FVector2D(cell.Min.X - shift, cell.Min.Y),
                            FVector2D(cell.Max.X + shift, cell.Max.Y));
                        KeyMenuTestBox(*this, what + TEXT(": shrunk text clipped to its key cell plus the shift"),
                            clip, widened, KEYMENUTEST_EXACT);
                        TestTrue(what + TEXT(": shrunk text's clip inside its cap"),
                            clip.Min.X >= layout.Caps[entry].Min.X && clip.Max.X <= layout.Caps[entry].Max.X);
                        KeyMenuTestBox(*this, what + TEXT(": no shift: the key cell"),
                            SOLKeyMenu::KeyTextClip(layout, entry, 0.0f), cell, KEYMENUTEST_EXACT);
                    }
                    else
                    {
                        TestFalse(what + TEXT(": no clip"), clip.bIsValid != 0);
                    }
                    KeyMenuTestNear(*this, what + TEXT(": handed over the shift left of KeyTextX"), drawX,
                        layout.KeyTextX[entry] - shift);
                    // The ink: the core drawn the shift right of drawX, the outline the shift around the core
                    const double drawnInkPx = widths.KeyPx[entry] * static_cast<double>(keyScale) + 2.0 * shift;
                    KeyMenuTestNear(*this, what + TEXT(": drawn ink centred in its cap"), drawX + 0.5 * drawnInkPx,
                        layout.Caps[entry].GetCenter().X);
                    TestTrue(what + TEXT(": drawn ink inside its cap"), drawX >= layout.Caps[entry].Min.X
                        && drawX + drawnInkPx <= layout.Caps[entry].Max.X + KEYMENUTEST_TOLERANCE_PX);
                }
            }
        }
    }

    // No shift (Canvas fallback, glow off) hands over KeyTextX itself; a shift that is not finite > 0 counts as none
    FSOLKeyMenuLayout reference;
    float s = 1.0f;
    SOLKeyMenu::ComputeLayout(KeyMenuTestIconAt(KEYMENUTEST_HEIGHTS[0], KEYMENUTEST_DATE_BOTTOM_PX, s), s, defaults,
        reference);
    for (const float badShift : { 0.0f, -2.0f, std::numeric_limits<float>::quiet_NaN() })
    {
        KeyMenuTestNear(*this, FString::Printf(TEXT("shift %f: KeyTextX"), badShift),
            SOLKeyMenu::KeyTextDrawX(reference, 0, badShift), reference.KeyTextX[0], KEYMENUTEST_EXACT);
    }

    // Entries out of range
    for (const int32 bad : { -1, SOL::KeyMenu::ENTRY_COUNT })
    {
        KeyMenuTestNear(*this, FString::Printf(TEXT("entry %d: x 0"), bad), SOLKeyMenu::KeyTextDrawX(reference, bad,
            1.0f), 0.0, KEYMENUTEST_EXACT);
        TestFalse(FString::Printf(TEXT("entry %d: no clip"), bad), SOLKeyMenu::KeyTextClip(reference, bad,
            1.0f).bIsValid != 0);
    }
    return true;
}

// Helpers of the 61f cases K16-K19 (names unique across the test files so unity builds do not collide)
namespace
{
    constexpr double KEYMENUTEST_JUST_OUTSIDE_PX = 0.01;        // Just past a rect edge

    // K18: the viewport heights the open card must fit at, and the native key font heights the review measured
    // (16 to 17 px with the glow outline) against ROW_PX 17
    constexpr float KEYMENUTEST_FIT_HEIGHTS[] = { 900.0f, 1200.0f, 1800.0f, 4320.0f };
    constexpr float KEYMENUTEST_NATIVE_FONT_PX[] = { 16.0f, 17.0f };

    // K17: the overlay scene, a 1920 x 1080 view at s = 1.5 with a 90 degree horizontal field of view (focal = half
    // the width), the camera unrotated (camera-local X forward, Y right, Z up are the render axes)
    constexpr double KEYMENUTEST_VIEW_WIDTH_PX = 1920.0;
    constexpr double KEYMENUTEST_VIEW_HEIGHT_PX = 1080.0;
    constexpr double KEYMENUTEST_VIEW_FOCAL_PX = 960.0;
    constexpr float KEYMENUTEST_VIEW_SCALE = 1.5f;
    constexpr double KEYMENUTEST_VIEWPOINT_X_M = 1.5e11;        // An arbitrary universe viewpoint, far from the Sun
    constexpr double KEYMENUTEST_VIEWPOINT_Y_M = 2.0e10;
    constexpr double KEYMENUTEST_VIEWPOINT_Z_M = -3.0e9;
    constexpr double KEYMENUTEST_TARGET_RADIUS_M = 5.0;         // Well under a pixel at these distances: no size fade
    constexpr int32 KEYMENUTEST_SCENE_MAX_SHAPES = 2048;
    constexpr double KEYMENUTEST_LEFT_STRIP_PX = 200.0;         // Holds the left edge arrow and no icon
    constexpr double KEYMENUTEST_MIN_ICON_SPACING_PX = 60.0;    // The scene's icons sit far apart: no crowding skip
    constexpr double KEYMENUTEST_PICK_HALF_PX = 4.0;            // A card rect around one icon centre
    constexpr double KEYMENUTEST_EDGE_RECT_PX = 40.0;           // A card rect ending exactly on an icon centre

    // One object of the K17 scene: its camera-local direction (X forward, Y right, Z up) and distance in render cm
    struct FKeyMenuTestScenePoint
    {
        double Forward;
        double Right;
        double Up;
        double DistanceCm;
    };

    // Dropped targets: three on screen, spread out right of the left strip (projected about (1248, 348), (480, 828)
    // and (1536, 876) px), and one off screen to the left whose edge arrow sits on the left edge
    constexpr FKeyMenuTestScenePoint KEYMENUTEST_SCENE_TARGETS[] = {
        { 1.0, 0.3, 0.2, 1.0e6 },
        { 1.0, -0.5, -0.3, 1.2e6 },
        { 1.0, 0.6, -0.35, 1.4e6 },
        { 1.0, -3.0, 0.0, 1.1e6 },
    };
    constexpr int32 KEYMENUTEST_SCENE_ON_SCREEN_TARGETS = 3;
    constexpr int32 KEYMENUTEST_SCENE_ARROWS = 1;

    // NPC ships, both on screen (projected about (672, 204) and (1056, 684) px)
    constexpr FKeyMenuTestScenePoint KEYMENUTEST_SCENE_SHIPS[] = {
        { 1.0, -0.3, 0.35, 0.8e6 },
        { 1.0, 0.1, -0.15, 1.6e6 },
    };
    constexpr int32 KEYMENUTEST_SCENE_SHIP_ICONS = static_cast<int32>(UE_ARRAY_COUNT(KEYMENUTEST_SCENE_SHIPS));
    constexpr int32 KEYMENUTEST_SCENE_ICONS = KEYMENUTEST_SCENE_ON_SCREEN_TARGETS + KEYMENUTEST_SCENE_SHIP_ICONS;

    // K17 faded targets: a radius that makes every target's disc far larger than ICON_FADE_END_PX on screen (about
    // 9600 px at 10 km), so each on-screen target is only a faded pointer hit (SDD 22 Amendment 2), and its arrow fades
    constexpr double KEYMENUTEST_FADED_TARGET_RADIUS_M = 1.0e5;

    // K22 edge arrow slots: KEYMENUTEST_ARROW_LEFT off-screen targets nearest the camera pinned to the left edge
    // (inside the left strip), then KEYMENUTEST_ARROW_RIGHT (MAX_EDGE_ARROWS - 2) more, farther, pinned to the right
    // edge (targets, then ships), all off screen; the arrow budget takes the nearest MAX_EDGE_ARROWS. With the left
    // ones under the card the three outcomes differ: all KEYMENUTEST_ARROW_RIGHT drawn (hidden arrows claim no slot),
    // MAX_EDGE_ARROWS - LEFT (they claim slots) or MAX_EDGE_ARROWS (they are not hidden)
    constexpr int32 KEYMENUTEST_ARROW_LEFT = 4;
    constexpr int32 KEYMENUTEST_ARROW_RIGHT = SOL::Overlay::MAX_EDGE_ARROWS - 2;
    constexpr int32 KEYMENUTEST_ARROW_RIGHT_TARGETS = SOL::Overlay::MAX_TARGET_ICONS - KEYMENUTEST_ARROW_LEFT;
    constexpr int32 KEYMENUTEST_ARROW_RIGHT_SHIPS = KEYMENUTEST_ARROW_RIGHT - KEYMENUTEST_ARROW_RIGHT_TARGETS;
    static_assert(KEYMENUTEST_ARROW_RIGHT_TARGETS > 0 && KEYMENUTEST_ARROW_RIGHT_SHIPS > 0
        && KEYMENUTEST_ARROW_RIGHT_SHIPS <= SOL::Overlay::MAX_SHIP_ICONS
        && KEYMENUTEST_ARROW_LEFT + KEYMENUTEST_ARROW_RIGHT > SOL::Overlay::MAX_EDGE_ARROWS
        && KEYMENUTEST_ARROW_RIGHT > SOL::Overlay::MAX_EDGE_ARROWS - KEYMENUTEST_ARROW_LEFT,
        "K22 needs more off-screen objects than arrow slots, within the target and ship icon budgets");
    constexpr double KEYMENUTEST_ARROW_LEFT_RIGHTWARD = -3.0;      // Camera-local Y / X: far off the left edge
    constexpr double KEYMENUTEST_ARROW_RIGHT_RIGHTWARD = 3.0;      // ... and off the right edge
    constexpr double KEYMENUTEST_ARROW_UP_FIRST = -0.3;            // Camera-local Z / X of the first, then stepped
    constexpr double KEYMENUTEST_ARROW_UP_STEP = 0.025;
    constexpr double KEYMENUTEST_ARROW_LEFT_CM = 1.0e6;            // Nearest: the left ones, then the right targets,
    constexpr double KEYMENUTEST_ARROW_TARGETS_CM = 2.0e6;         // then the right ships, each stepped farther
    constexpr double KEYMENUTEST_ARROW_SHIPS_CM = 3.0e6;
    constexpr double KEYMENUTEST_ARROW_STEP_CM = 1.0e4;

    // K23 body icons: Earth seen from far enough to be a small dot (a drawn icon) and from near enough that its disc
    // fills well past ICON_FADE_END_PX (a faded pointer hit); only the Planet category is shown
    constexpr double KEYMENUTEST_BODY_DRAWN_RANGE_M = 3.0e9;       // Earth's radius about 2 px at focal 960
    constexpr double KEYMENUTEST_BODY_FADED_RANGE_M = 3.0e7;       // About 200 px

    // The K17 scene: an empty body registry (no body icons: a bare anchor subsystem has no body registry to place
    // bodies with, so the body categories stay with the key menu smoke), a bare anchor at the viewpoint, the layer, its
    // batch, the object arrays the frame views point into, and the frame
    struct FKeyMenuTestOverlayScene
    {
        TStrongObjectPtr<USOLAnchorSubsystem> Anchor;
        FSOLBodyRegistry Registry;
        FSOLOverlayIconLayer Layer;
        FSOLHudShapeBatch Batch;
        TArray<bool> TargetActive;
        TArray<FVector3d> TargetPositionsM;
        TArray<FSOLNpcCpuShip> Ships;
        FSOLOverlayIconFrame Frame;
    };

    // The icons and arrows the layer drew last frame
    struct FKeyMenuTestOverlayCounts
    {
        int32 Icons = 0;
        int32 Targets = 0;
        int32 Ships = 0;
        int32 Arrows = 0;
    };

    //////////////////////////////////////////////////////////////////////////
    // Returns a scene point's universe position: its camera-local offset from the (unrotated) camera, converted back
    FVector3d KeyMenuTestSceneUniverseM(const USOLAnchorSubsystem& anchor, const FVector& cameraCm,
        const FKeyMenuTestScenePoint& point)
    {
        const FVector local = FVector(point.Forward, point.Right, point.Up).GetSafeNormal() * point.DistanceCm;
        return anchor.RenderToUniverseM(cameraCm + local);
    }

    //////////////////////////////////////////////////////////////////////////
    // Builds a K17-style scene in place from its targets and ships: the anchor at the viewpoint, the objects, the frame
    // (Target and Ship icons shown, every other category off, darkening off, no key card rect)
    void KeyMenuTestBuildOverlaySceneFrom(FKeyMenuTestOverlayScene& scene,
        const TConstArrayView<FKeyMenuTestScenePoint> targets, const TConstArrayView<FKeyMenuTestScenePoint> ships)
    {
        const FVector3d viewpointM(KEYMENUTEST_VIEWPOINT_X_M, KEYMENUTEST_VIEWPOINT_Y_M, KEYMENUTEST_VIEWPOINT_Z_M);
        scene.Anchor.Reset(NewObject<USOLAnchorSubsystem>());
        scene.Anchor->SetObserverPositionM(viewpointM);
        const FVector cameraCm = scene.Anchor->UniverseToRenderCm(viewpointM);
        scene.Layer.Initialize(scene.Registry);
        scene.Batch.Initialize(KEYMENUTEST_SCENE_MAX_SHAPES);

        // The dropped targets and the NPC ships, from their camera-local directions
        for (const FKeyMenuTestScenePoint& point : targets)
        {
            scene.TargetActive.Add(true);
            scene.TargetPositionsM.Add(KeyMenuTestSceneUniverseM(*scene.Anchor, cameraCm, point));
        }
        for (const FKeyMenuTestScenePoint& point : ships)
        {
            FSOLNpcCpuShip ship;
            ship.NpcIndex = scene.Ships.Num();      // A distinct object per ship, so its hit can be told apart
            ship.PositionM = KeyMenuTestSceneUniverseM(*scene.Anchor, cameraCm, point);
            ship.PrevPositionM = ship.PositionM;
            scene.Ships.Add(ship);
        }

        // The frame
        FSOLOverlayIconFrame& frame = scene.Frame;
        frame.LocationCm = cameraCm;
        frame.Rotation = FQuat::Identity;
        frame.SizePx = FVector2D(KEYMENUTEST_VIEW_WIDTH_PX, KEYMENUTEST_VIEW_HEIGHT_PX);
        frame.CenterPx = frame.SizePx * 0.5;
        frame.FocalPx = KEYMENUTEST_VIEW_FOCAL_PX;
        frame.UiScale = KEYMENUTEST_VIEW_SCALE;
        frame.ViewpointM = viewpointM;
        frame.bCategoryShown[static_cast<int32>(SOLOverlayIcons::EIconCategory::Target)] = true;
        frame.bCategoryShown[static_cast<int32>(SOLOverlayIcons::EIconCategory::Ship)] = true;
        frame.bDarkening = false;
        frame.TargetActive = scene.TargetActive;
        frame.TargetPositionsM = scene.TargetPositionsM;
        frame.TargetRadiusM = KEYMENUTEST_TARGET_RADIUS_M;
        frame.Ships = scene.Ships;
        frame.KeyCardRect = FBox2D(ForceInit);
    }

    //////////////////////////////////////////////////////////////////////////
    // Builds the K17 scene in place (its three on-screen targets, one off-screen target and two ships)
    void KeyMenuTestBuildOverlayScene(FKeyMenuTestOverlayScene& scene)
    {
        KeyMenuTestBuildOverlaySceneFrom(scene, KEYMENUTEST_SCENE_TARGETS, KEYMENUTEST_SCENE_SHIPS);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether an object is among a list of pointer hits
    bool KeyMenuTestHasHit(const TConstArrayView<FSOLIconHit> hits, const FSOLObjectRef& object)
    {
        return hits.ContainsByPredicate([&object](const FSOLIconHit& hit) { return hit.Object == object; });
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts the hits of the last draw against the baseline: every baseline hit centred under the rect is gone (an
    // icon hidden under the card is no pointer hit either), every other one is still there; returns the hits gone
    int32 KeyMenuTestCheckHits(FAutomationTestBase& test, const FString& what, const TConstArrayView<FSOLIconHit> hits,
        const FBox2D& rect, const TArray<FSOLIconHit>& baselineHits)
    {
        int32 gone = 0;
        for (const FSOLIconHit& base : baselineHits)
        {
            const bool bUnder = rect.bIsValid && rect.Max.X > rect.Min.X && rect.Max.Y > rect.Min.Y
                && base.CenterPx.X >= rect.Min.X && base.CenterPx.X <= rect.Max.X && base.CenterPx.Y >= rect.Min.Y
                && base.CenterPx.Y <= rect.Max.Y;
            const bool bHit = KeyMenuTestHasHit(hits, base.Object);
            test.TestTrue(FString::Printf(TEXT("%s: object kind %d index %d %s"), *what,
                static_cast<int32>(base.Object.Kind), base.Object.Index, bUnder ? TEXT("under the card: no hit")
                : TEXT("outside the card: still a hit")), bHit != bUnder);
            gone += bHit ? 0 : 1;
        }
        return gone;
    }

    //////////////////////////////////////////////////////////////////////////
    // Draws one frame of the scene with a key card rect and returns what the layer drew
    FKeyMenuTestOverlayCounts KeyMenuTestDrawOverlay(FKeyMenuTestOverlayScene& scene, const FBox2D& keyCardRect)
    {
        scene.Frame.KeyCardRect = keyCardRect;
        scene.Batch.Reset();
        scene.Layer.SelectShips(scene.Frame);
        scene.Layer.Draw(scene.Batch, scene.Frame, scene.Registry, *scene.Anchor);
        FKeyMenuTestOverlayCounts counts;
        counts.Icons = scene.Layer.GetLastIconCount();
        counts.Targets = scene.Layer.GetLastIconCount(SOLOverlayIcons::EIconCategory::Target);
        counts.Ships = scene.Layer.GetLastIconCount(SOLOverlayIcons::EIconCategory::Ship);
        counts.Arrows = scene.Layer.GetLastArrowCount();
        return counts;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a point lies inside or on a rect with an area (the spec's rule, written out independently)
    bool KeyMenuTestUnderCard(const FVector2D& point, const FBox2D& rect)
    {
        return rect.bIsValid && rect.Max.X > rect.Min.X && rect.Max.Y > rect.Min.Y && point.X >= rect.Min.X
            && point.X <= rect.Max.X && point.Y >= rect.Min.Y && point.Y <= rect.Max.Y;
    }

    //////////////////////////////////////////////////////////////////////////
    // Draws the scene with a card rect and asserts the layer drew the baseline less exactly the icons whose baseline
    // centre lies under the rect (per category) and less hiddenArrows edge arrows, and that exactly the baseline
    // pointer hits under the rect are gone (KeyMenuTestCheckHits); returns the icons expected hidden
    int32 KeyMenuTestCheckOverlay(FAutomationTestBase& test, const FString& what, FKeyMenuTestOverlayScene& scene,
        const FBox2D& rect, const TArray<FSOLIconHit>& baselineHits, const FKeyMenuTestOverlayCounts& baseline,
        const int32 hiddenArrows)
    {
        // The icons the rule hides, from the baseline frame's draw centres
        int32 hiddenTargets = 0;
        int32 hiddenShips = 0;
        for (const FSOLIconHit& hit : baselineHits)
        {
            if (KeyMenuTestUnderCard(hit.CenterPx, rect))
            {
                hiddenTargets += hit.Object.Kind == ESOLObjectKind::DroppedTarget ? 1 : 0;
                hiddenShips += hit.Object.Kind == ESOLObjectKind::Ship ? 1 : 0;
            }
        }

        // What the layer drew with the rect
        const FKeyMenuTestOverlayCounts counts = KeyMenuTestDrawOverlay(scene, rect);
        test.TestEqual(what + TEXT(": target icons"), counts.Targets, baseline.Targets - hiddenTargets);
        test.TestEqual(what + TEXT(": ship icons"), counts.Ships, baseline.Ships - hiddenShips);
        test.TestEqual(what + TEXT(": all icons"), counts.Icons, baseline.Icons - hiddenTargets - hiddenShips);
        test.TestEqual(what + TEXT(": edge arrows"), counts.Arrows, baseline.Arrows - hiddenArrows);
        KeyMenuTestCheckHits(test, what, scene.Layer.GetHits(), rect, baselineHits);
        return hiddenTargets + hiddenShips;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the baseline hit of an object, or nullptr
    const FSOLIconHit* KeyMenuTestFindHit(const TArray<FSOLIconHit>& hits, const ESOLObjectKind kind,
        const int32 index)
    {
        for (const FSOLIconHit& hit : hits)
        {
            if (hit.Object.Kind == kind && (index == INDEX_NONE || hit.Object.Index == index))
            {
                return &hit;
            }
        }
        return nullptr;
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuHiddenByCardTest, "SOLTest.KeyMenu.HiddenByCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K16 (61f, user answer 2026-12-09): IsHiddenByCard hides a draw centre inside the open key card's rect, edges and
// corners inclusive, and nothing just outside it; a rect that is not valid or has zero area is the "card not open"
// sentinel and hides nothing (C7: the card rect is handed over only while the card is open, so the icons come back at
// once when it starts to fade out); a NaN centre is never hidden; with the real card layout at the six heights the
// card's centre is hidden and the icon above the card is not
bool FSOLKeyMenuHiddenByCardTest::RunTest(const FString& /*parameters*/)
{
    const FBox2D card(FVector2D(100.25, 200.5), FVector2D(300.75, 400.25));
    const FVector2D centre = card.GetCenter();
    TestTrue(TEXT("centre hidden"), SOLKeyMenu::IsHiddenByCard(centre, card));

    // On each edge and corner: hidden (inclusive)
    for (const FVector2D& onEdge : { FVector2D(card.Min.X, centre.Y), FVector2D(card.Max.X, centre.Y),
        FVector2D(centre.X, card.Min.Y), FVector2D(centre.X, card.Max.Y), card.Min, card.Max,
        FVector2D(card.Min.X, card.Max.Y), FVector2D(card.Max.X, card.Min.Y) })
    {
        TestTrue(FString::Printf(TEXT("on the edge (%.2f, %.2f) hidden"), onEdge.X, onEdge.Y),
            SOLKeyMenu::IsHiddenByCard(onEdge, card));
    }

    // Just outside each edge, and far away: drawn
    for (const FVector2D& outside : { FVector2D(card.Min.X - KEYMENUTEST_JUST_OUTSIDE_PX, centre.Y),
        FVector2D(card.Max.X + KEYMENUTEST_JUST_OUTSIDE_PX, centre.Y),
        FVector2D(centre.X, card.Min.Y - KEYMENUTEST_JUST_OUTSIDE_PX),
        FVector2D(centre.X, card.Max.Y + KEYMENUTEST_JUST_OUTSIDE_PX),
        FVector2D(card.Min.X - KEYMENUTEST_JUST_OUTSIDE_PX, card.Min.Y - KEYMENUTEST_JUST_OUTSIDE_PX),
        FVector2D::ZeroVector, FVector2D(1000.0, 1000.0) })
    {
        TestFalse(FString::Printf(TEXT("outside (%.2f, %.2f) drawn"), outside.X, outside.Y),
            SOLKeyMenu::IsHiddenByCard(outside, card));
    }

    // The sentinel: an invalid rect (the default, and one with real corners but not valid) hides nothing
    for (const FVector2D& point : { FVector2D::ZeroVector, centre })
    {
        TestFalse(TEXT("FBox2D(ForceInit) hides nothing"), SOLKeyMenu::IsHiddenByCard(point, FBox2D(ForceInit)));
    }
    FBox2D notValid = card;
    notValid.bIsValid = false;
    TestFalse(TEXT("a rect that is not valid hides nothing"), SOLKeyMenu::IsHiddenByCard(centre, notValid));

    // A valid rect with zero area hides nothing, not even the point it is made of
    TestFalse(TEXT("zero rect (a point) hides nothing"), SOLKeyMenu::IsHiddenByCard(centre, FBox2D(centre, centre)));
    TestFalse(TEXT("zero width hides nothing"), SOLKeyMenu::IsHiddenByCard(centre,
        FBox2D(FVector2D(centre.X, card.Min.Y), FVector2D(centre.X, card.Max.Y))));
    TestFalse(TEXT("zero height hides nothing"), SOLKeyMenu::IsHiddenByCard(centre,
        FBox2D(FVector2D(card.Min.X, centre.Y), FVector2D(card.Max.X, centre.Y))));

    // A NaN centre lies nowhere
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const FVector2D& bad : { FVector2D(nan, centre.Y), FVector2D(centre.X, nan), FVector2D(nan, nan) })
    {
        TestFalse(TEXT("NaN centre drawn"), SOLKeyMenu::IsHiddenByCard(bad, card));
    }

    // The real open card at the six heights: its centre and its corners hidden, the icon above it and a point 1 px
    // below it drawn
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    for (const float height : KEYMENUTEST_HEIGHTS)
    {
        float s = 1.0f;
        const FBox2D icon = KeyMenuTestIconAt(height, KEYMENUTEST_DATE_BOTTOM_PX, s);
        FSOLKeyMenuLayout layout;
        SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
        const FString at = FString::Printf(TEXT("H %.0f"), height);
        TestTrue(at + TEXT(" card centre hidden"), SOLKeyMenu::IsHiddenByCard(layout.Card.GetCenter(), layout.Card));
        TestTrue(at + TEXT(" card corner hidden"), SOLKeyMenu::IsHiddenByCard(layout.Card.Max, layout.Card));
        TestFalse(at + TEXT(" key icon above the card drawn"), SOLKeyMenu::IsHiddenByCard(icon.GetCenter(),
            layout.Card));
        TestFalse(at + TEXT(" 1 px below the card drawn"), SOLKeyMenu::IsHiddenByCard(FVector2D(
            layout.Card.GetCenter().X, layout.Card.Max.Y + KEYMENUTEST_OUTSIDE_PX), layout.Card));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuOverlayIconsUnderCardTest, "SOLTest.KeyMenu.OverlayIconsUnderCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K17 (61f, user answer 2026-12-09): FSOLOverlayIconLayer::Draw with FSOLOverlayIconFrame::KeyCardRect drops exactly
// the icons (target and ship categories here) whose draw centre lies inside the open key card and the edge arrows
// under it, and keeps all others; a dropped icon is no pointer hit either, every other baseline hit stays; a faded
// icon (its object large on screen: only a pointer hit) under the card gives no hit; with the sentinel rect (invalid,
// or zero area) nothing is dropped and dropped icons come back on the next frame without it. The frame carries the key
// card's rect only: the info card, TARGET card and radial menu are not part of the rule, so a new frame (no key card
// rect) draws everything. Body icons need a world with the body registry: K23 covers them, K22 the arrow slots
bool FSOLKeyMenuOverlayIconsUnderCardTest::RunTest(const FString& /*parameters*/)
{
    TestFalse(TEXT("a new frame has no key card rect"), FSOLOverlayIconFrame().KeyCardRect.bIsValid != 0);
    FKeyMenuTestOverlayScene scene;
    KeyMenuTestBuildOverlayScene(scene);

    // The baseline (no key card rect): every icon and the arrow, and their draw centres from the pointer hits
    const FKeyMenuTestOverlayCounts baseline = KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit));
    TArray<FSOLIconHit> baselineHits;
    const TConstArrayView<FSOLIconHit> hits = scene.Layer.GetHits();
    baselineHits.Append(hits.GetData(), hits.Num());
    const bool bSetup = TestEqual(TEXT("setup: target icons drawn"), baseline.Targets,
        KEYMENUTEST_SCENE_ON_SCREEN_TARGETS)
        & TestEqual(TEXT("setup: ship icons drawn"), baseline.Ships, KEYMENUTEST_SCENE_SHIP_ICONS)
        & TestEqual(TEXT("setup: all icons drawn"), baseline.Icons, KEYMENUTEST_SCENE_ICONS)
        & TestEqual(TEXT("setup: one edge arrow"), baseline.Arrows, KEYMENUTEST_SCENE_ARROWS)
        & TestEqual(TEXT("setup: one hit per icon"), baselineHits.Num(), KEYMENUTEST_SCENE_ICONS);
    if (!bSetup)
    {
        return false;
    }

    // The icons sit right of the left strip and far apart, so neither the strip nor the crowding skip mixes them up
    for (int32 first = 0; first < baselineHits.Num(); ++first)
    {
        TestTrue(FString::Printf(TEXT("setup: icon %d right of the left strip"), first),
            baselineHits[first].CenterPx.X > KEYMENUTEST_LEFT_STRIP_PX);
        for (int32 second = first + 1; second < baselineHits.Num(); ++second)
        {
            TestTrue(FString::Printf(TEXT("setup: icons %d and %d far apart"), first, second), FVector2D::Distance(
                baselineHits[first].CenterPx, baselineHits[second].CenterPx) > KEYMENUTEST_MIN_ICON_SPACING_PX);
        }
    }
    const FSOLIconHit* const nearTarget = KeyMenuTestFindHit(baselineHits, ESOLObjectKind::DroppedTarget, 0);
    const FSOLIconHit* const anyShip = KeyMenuTestFindHit(baselineHits, ESOLObjectKind::Ship, INDEX_NONE);
    if (!TestTrue(TEXT("setup: target 0 and a ship drawn"), nearTarget != nullptr && anyShip != nullptr))
    {
        return false;
    }
    const FVector2D targetPx = nearTarget->CenterPx;
    const FVector2D shipPx = anyShip->CenterPx;
    const FVector2D pick(KEYMENUTEST_PICK_HALF_PX, KEYMENUTEST_PICK_HALF_PX);
    const FVector2D edge(KEYMENUTEST_EDGE_RECT_PX, KEYMENUTEST_EDGE_RECT_PX);

    // One target icon under the card: only it goes
    TestEqual(TEXT("card over target 0: one icon expected hidden"), KeyMenuTestCheckOverlay(*this,
        TEXT("card over target 0"), scene, FBox2D(targetPx - pick, targetPx + pick), baselineHits, baseline, 0), 1);

    // One ship icon under the card: only it goes
    TestEqual(TEXT("card over a ship: one icon expected hidden"), KeyMenuTestCheckOverlay(*this,
        TEXT("card over a ship"), scene, FBox2D(shipPx - pick, shipPx + pick), baselineHits, baseline, 0), 1);

    // The right half of the screen: icons of both categories go, the others and the left edge arrow stay
    const FBox2D rightHalf(FVector2D(0.5 * KEYMENUTEST_VIEW_WIDTH_PX, 0.0),
        FVector2D(KEYMENUTEST_VIEW_WIDTH_PX, KEYMENUTEST_VIEW_HEIGHT_PX));
    const int32 hiddenRight = KeyMenuTestCheckOverlay(*this, TEXT("card over the right half"), scene, rightHalf,
        baselineHits, baseline, 0);
    TestTrue(TEXT("setup: the right half holds some icons, not all"), hiddenRight > 0
        && hiddenRight < KEYMENUTEST_SCENE_ICONS);
    int32 shipsRight = 0;
    for (const FSOLIconHit& hit : baselineHits)
    {
        shipsRight += hit.Object.Kind == ESOLObjectKind::Ship && KeyMenuTestUnderCard(hit.CenterPx, rightHalf) ? 1 : 0;
    }
    TestTrue(TEXT("setup: the right half holds a target and a ship"), KeyMenuTestUnderCard(targetPx, rightHalf)
        && shipsRight > 0);

    // The left strip: the edge arrow goes (base and chevron both inside), every icon stays
    const FBox2D leftStrip(FVector2D::ZeroVector, FVector2D(KEYMENUTEST_LEFT_STRIP_PX, KEYMENUTEST_VIEW_HEIGHT_PX));
    TestEqual(TEXT("card over the left edge arrow: no icon expected hidden"), KeyMenuTestCheckOverlay(*this,
        TEXT("card over the left edge arrow"), scene, leftStrip, baselineHits, baseline, KEYMENUTEST_SCENE_ARROWS), 0);

    // Near the edge: a rect ending just past the target's centre hides it, one ending just short of it does not (the
    // exact edge is K16's; here the layer may test a float copy of the centre)
    const FVector2D justPast(KEYMENUTEST_JUST_OUTSIDE_PX, KEYMENUTEST_JUST_OUTSIDE_PX);
    TestEqual(TEXT("rect just past target 0: hidden"), KeyMenuTestCheckOverlay(*this, TEXT("rect just past target 0"),
        scene, FBox2D(targetPx - edge, targetPx + justPast), baselineHits, baseline, 0), 1);
    TestEqual(TEXT("rect just short of target 0: drawn"), KeyMenuTestCheckOverlay(*this,
        TEXT("rect just short of target 0"), scene, FBox2D(targetPx - edge,
        targetPx - FVector2D(KEYMENUTEST_JUST_OUTSIDE_PX, 0.0)), baselineHits, baseline, 0), 0);

    // The sentinel hides nothing: a zero rect on the target's centre, a zero-width strip through it, and an invalid
    // rect with real corners
    TestEqual(TEXT("zero rect on target 0: drawn"), KeyMenuTestCheckOverlay(*this, TEXT("zero rect on target 0"),
        scene, FBox2D(targetPx, targetPx), baselineHits, baseline, 0), 0);
    TestEqual(TEXT("zero-width rect through target 0: drawn"), KeyMenuTestCheckOverlay(*this,
        TEXT("zero-width rect through target 0"), scene, FBox2D(FVector2D(targetPx.X, 0.0),
        FVector2D(targetPx.X, KEYMENUTEST_VIEW_HEIGHT_PX)), baselineHits, baseline, 0), 0);
    FBox2D notValid = rightHalf;
    notValid.bIsValid = false;
    TestEqual(TEXT("invalid rect: drawn"), KeyMenuTestCheckOverlay(*this, TEXT("invalid rect"), scene, notValid,
        baselineHits, baseline, 0), 0);

    // A card over the whole screen hides every icon and the arrow; the next frame without it draws them all again
    const FBox2D wholeScreen(FVector2D::ZeroVector, FVector2D(KEYMENUTEST_VIEW_WIDTH_PX, KEYMENUTEST_VIEW_HEIGHT_PX));
    TestEqual(TEXT("whole screen: every icon expected hidden"), KeyMenuTestCheckOverlay(*this, TEXT("whole screen"),
        scene, wholeScreen, baselineHits, baseline, KEYMENUTEST_SCENE_ARROWS), KEYMENUTEST_SCENE_ICONS);
    const FKeyMenuTestOverlayCounts after = KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit));
    TestEqual(TEXT("card closed again: every icon back"), after.Icons, baseline.Icons);
    TestEqual(TEXT("card closed again: the arrow back"), after.Arrows, baseline.Arrows);

    // Faded targets (discs far larger than ICON_FADE_END_PX): no target icon, each on-screen target still a pointer hit
    // at its centre; under the card that faded hit goes too, every other hit stays
    scene.Frame.TargetRadiusM = KEYMENUTEST_FADED_TARGET_RADIUS_M;
    const FKeyMenuTestOverlayCounts faded = KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit));
    TArray<FSOLIconHit> fadedHits;
    fadedHits.Append(scene.Layer.GetHits().GetData(), scene.Layer.GetHits().Num());
    const FSOLIconHit* const fadedTarget = KeyMenuTestFindHit(fadedHits, ESOLObjectKind::DroppedTarget, 0);
    TestEqual(TEXT("faded: no target icon drawn"), faded.Targets, 0);
    TestEqual(TEXT("faded: the ship icons still drawn"), faded.Ships, KEYMENUTEST_SCENE_SHIP_ICONS);
    if (TestTrue(TEXT("faded: target 0 is a pointer hit (the faded-icon path)"), fadedTarget != nullptr)
        && TestEqual(TEXT("faded: one hit per on-screen target and ship"), fadedHits.Num(), KEYMENUTEST_SCENE_ICONS))
    {
        const FVector2D fadedPx = fadedTarget->CenterPx;
        const FBox2D overFaded(fadedPx - pick, fadedPx + pick);
        const FKeyMenuTestOverlayCounts fadedUnder = KeyMenuTestDrawOverlay(scene, overFaded);
        TestFalse(TEXT("faded target under the card: no hit"), KeyMenuTestHasHit(scene.Layer.GetHits(),
            fadedTarget->Object));
        TestEqual(TEXT("faded target under the card: only its hit gone"), KeyMenuTestCheckHits(*this,
            TEXT("faded target under the card"), scene.Layer.GetHits(), overFaded, fadedHits), 1);
        TestEqual(TEXT("faded target under the card: the icons unchanged"), fadedUnder.Icons, faded.Icons);
        KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit));
        TestTrue(TEXT("faded target, card closed: its hit back"), KeyMenuTestHasHit(scene.Layer.GetHits(),
            fadedTarget->Object));
    }
    scene.Frame.TargetRadiusM = KEYMENUTEST_TARGET_RADIUS_M;
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuOverlayArrowSlotsUnderCardTest,
    "SOLTest.KeyMenu.OverlayArrowSlotsUnderCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K22 (61f review, test-after): an edge arrow centred under the open key card claims no arrow slot, as a hidden icon
// claims no icon slot: with the nearest KEYMENUTEST_ARROW_LEFT off-screen objects pinned inside a card over the left
// strip and KEYMENUTEST_ARROW_RIGHT (MAX_EDGE_ARROWS - 2) more beyond them on the right edge, the baseline draws
// MAX_EDGE_ARROWS arrows (the left ones and the nearest right ones) and the card draws all KEYMENUTEST_ARROW_RIGHT (not
// MAX_EDGE_ARROWS - LEFT, the slots kept by hidden arrows, nor MAX_EDGE_ARROWS, the left ones not hidden); without the
// card the baseline comes back
bool FSOLKeyMenuOverlayArrowSlotsUnderCardTest::RunTest(const FString& /*parameters*/)
{
    // The scene: every object off screen, the left ones nearest
    TArray<FKeyMenuTestScenePoint> targets;
    TArray<FKeyMenuTestScenePoint> ships;
    for (int32 index = 0; index < KEYMENUTEST_ARROW_LEFT; ++index)
    {
        targets.Add({ 1.0, KEYMENUTEST_ARROW_LEFT_RIGHTWARD, KEYMENUTEST_ARROW_UP_FIRST + index
            * KEYMENUTEST_ARROW_UP_STEP, KEYMENUTEST_ARROW_LEFT_CM + index * KEYMENUTEST_ARROW_STEP_CM });
    }
    for (int32 index = 0; index < KEYMENUTEST_ARROW_RIGHT_TARGETS; ++index)
    {
        targets.Add({ 1.0, KEYMENUTEST_ARROW_RIGHT_RIGHTWARD, KEYMENUTEST_ARROW_UP_FIRST + index
            * KEYMENUTEST_ARROW_UP_STEP, KEYMENUTEST_ARROW_TARGETS_CM + index * KEYMENUTEST_ARROW_STEP_CM });
    }
    for (int32 index = 0; index < KEYMENUTEST_ARROW_RIGHT_SHIPS; ++index)
    {
        ships.Add({ 1.0, KEYMENUTEST_ARROW_RIGHT_RIGHTWARD, KEYMENUTEST_ARROW_UP_FIRST + index
            * KEYMENUTEST_ARROW_UP_STEP, KEYMENUTEST_ARROW_SHIPS_CM + index * KEYMENUTEST_ARROW_STEP_CM });
    }
    FKeyMenuTestOverlayScene scene;
    KeyMenuTestBuildOverlaySceneFrom(scene, targets, ships);

    // The baseline: no icon, the arrow budget full
    const FKeyMenuTestOverlayCounts baseline = KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit));
    const bool bSetup = TestEqual(TEXT("setup: no icon on screen"), baseline.Icons, 0)
        & TestEqual(TEXT("setup: the arrow budget full"), baseline.Arrows, SOL::Overlay::MAX_EDGE_ARROWS);
    if (!bSetup)
    {
        return false;
    }

    // The card over the left strip hides the left arrows; the right ones behind them in distance take their slots
    const FBox2D leftStrip(FVector2D::ZeroVector, FVector2D(KEYMENUTEST_LEFT_STRIP_PX, KEYMENUTEST_VIEW_HEIGHT_PX));
    const FKeyMenuTestOverlayCounts under = KeyMenuTestDrawOverlay(scene, leftStrip);
    TestEqual(TEXT("card over the left arrows: still no icon"), under.Icons, 0);
    TestEqual(FString::Printf(TEXT("card over the left arrows: every right arrow drawn (%d, not %d with the hidden "
        "ones keeping slots nor %d with none hidden)"), KEYMENUTEST_ARROW_RIGHT, SOL::Overlay::MAX_EDGE_ARROWS
        - KEYMENUTEST_ARROW_LEFT, SOL::Overlay::MAX_EDGE_ARROWS), under.Arrows, KEYMENUTEST_ARROW_RIGHT);

    // A card over the right edge hides more arrows than the budget leaves after them: only the left ones remain
    const FBox2D rightStrip(FVector2D(KEYMENUTEST_VIEW_WIDTH_PX - KEYMENUTEST_LEFT_STRIP_PX, 0.0),
        FVector2D(KEYMENUTEST_VIEW_WIDTH_PX, KEYMENUTEST_VIEW_HEIGHT_PX));
    TestEqual(TEXT("card over the right arrows: only the left ones"), KeyMenuTestDrawOverlay(scene, rightStrip).Arrows,
        KEYMENUTEST_ARROW_LEFT);

    // Closed again: the baseline
    TestEqual(TEXT("card closed again: the baseline arrows"), KeyMenuTestDrawOverlay(scene, FBox2D(ForceInit)).Arrows,
        baseline.Arrows);
    return true;
}

namespace
{
    // K23: a temporary game world (its universe subsystems: the anchor and the body registry), destroyed at scope exit
    struct FKeyMenuTestBodyWorld
    {
        UWorld* World = nullptr;

        //////////////////////////////////////////////////////////////////////////
        // Creates the world and its context
        FKeyMenuTestBodyWorld()
        {
            World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SOLKeyMenuOverlayBodyTestWorld"));
            FWorldContext& context = GEngine->CreateNewWorldContext(EWorldType::Game);
            context.SetCurrentWorld(World);
        }

        //////////////////////////////////////////////////////////////////////////
        // Destroys the world and its context
        ~FKeyMenuTestBodyWorld()
        {
            GEngine->DestroyWorldContext(World);
            World->DestroyWorld(false);
        }
    };

    //////////////////////////////////////////////////////////////////////////
    // Places the observer rangeM from a body, looking straight at it, and fills the frame (only the Planet category
    // shown, darkening off, no key card rect); the body then sits at the screen centre
    void KeyMenuTestAimAtBody(USOLAnchorSubsystem& anchor, const FSOLBodyRegistry& registry, const int32 body,
        const double rangeM, FSOLOverlayIconFrame& frame)
    {
        const FVector3d bodyM = registry.GetPositionM(body);
        const FVector3d viewpointM = bodyM + FVector3d(0.6, -0.8, 0.0) * rangeM;
        anchor.SetObserverPositionM(viewpointM);
        const FVector cameraCm = anchor.UniverseToRenderCm(viewpointM);
        const FVector towardCm = anchor.ComputeBodyRenderPlacement(body).LocationCm - cameraCm;
        frame = FSOLOverlayIconFrame();
        frame.LocationCm = cameraCm;
        frame.Rotation = towardCm.ToOrientationQuat();
        frame.SizePx = FVector2D(KEYMENUTEST_VIEW_WIDTH_PX, KEYMENUTEST_VIEW_HEIGHT_PX);
        frame.CenterPx = frame.SizePx * 0.5;
        frame.FocalPx = KEYMENUTEST_VIEW_FOCAL_PX;
        frame.UiScale = KEYMENUTEST_VIEW_SCALE;
        frame.ViewpointM = viewpointM;
        frame.bCategoryShown[static_cast<int32>(SOLOverlayIcons::EIconCategory::Planet)] = true;
        frame.bDarkening = false;
        frame.KeyCardRect = FBox2D(ForceInit);
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuOverlayBodyIconsUnderCardTest, "SOLTest.KeyMenu.OverlayBodyIconsUnderCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K23 (61f review, test-after): body icons follow the K17 rule in a game world with the real body registry. Earth seen
// from far (a small dot): its Planet icon and pointer hit at the screen centre, gone under a card over it while every
// other baseline hit stays, back without the card. Earth seen from near (its disc far past ICON_FADE_END_PX): no Earth
// icon but a faded pointer hit at its centre (SDD 22 Amendment 2), which the card hides too
bool FSOLKeyMenuOverlayBodyIconsUnderCardTest::RunTest(const FString& /*parameters*/)
{
    FKeyMenuTestBodyWorld world;
    USOLAnchorSubsystem* anchor = world.World->GetSubsystem<USOLAnchorSubsystem>();
    const USOLBodyRegistrySubsystem* registrySubsystem = world.World->GetSubsystem<USOLBodyRegistrySubsystem>();
    if (!TestTrue(TEXT("setup: the anchor and the body registry exist"), anchor != nullptr
        && registrySubsystem != nullptr))
    {
        return false;
    }
    const FSOLBodyRegistry& registry = registrySubsystem->GetRegistry();
    const int32 earth = registry.FindByName(FName(TEXT("Earth")));
    if (!TestTrue(TEXT("setup: Earth is in the registry"), earth != INDEX_NONE))
    {
        return false;
    }
    const FSOLObjectRef earthRef{ ESOLObjectKind::Body, earth };
    FSOLOverlayIconLayer layer;
    layer.Initialize(registry);
    FSOLHudShapeBatch batch;
    batch.Initialize(KEYMENUTEST_SCENE_MAX_SHAPES);
    FSOLOverlayIconFrame frame;
    const FVector2D pick(KEYMENUTEST_PICK_HALF_PX, KEYMENUTEST_PICK_HALF_PX);

    // Draws one frame with a key card rect into the layer (its hits and counts then read the frame)
    const auto draw = [&](const FBox2D& rect)
    {
        frame.KeyCardRect = rect;
        batch.Reset();
        layer.Draw(batch, frame, registry, *anchor);
    };

    for (const double rangeM : { KEYMENUTEST_BODY_DRAWN_RANGE_M, KEYMENUTEST_BODY_FADED_RANGE_M })
    {
        const bool bFaded = rangeM == KEYMENUTEST_BODY_FADED_RANGE_M;
        const FString what = bFaded ? TEXT("Earth faded") : TEXT("Earth a dot");
        KeyMenuTestAimAtBody(*anchor, registry, earth, rangeM, frame);

        // The baseline: Earth a hit at the screen centre; drawn as an icon from far, only a faded hit from near
        draw(FBox2D(ForceInit));
        TArray<FSOLIconHit> baselineHits;
        baselineHits.Append(layer.GetHits().GetData(), layer.GetHits().Num());
        const int32 baselinePlanets = layer.GetLastIconCount(SOLOverlayIcons::EIconCategory::Planet);
        int32 planetHits = 0;
        for (const FSOLIconHit& hit : baselineHits)
        {
            planetHits += hit.Object.Kind == ESOLObjectKind::Body ? 1 : 0;
        }
        const FSOLIconHit* const earthHit = KeyMenuTestFindHit(baselineHits, ESOLObjectKind::Body, earth);
        if (!TestTrue(what + TEXT(": setup: Earth is a pointer hit"), earthHit != nullptr))
        {
            continue;
        }
        const FVector2D earthPx = earthHit->CenterPx;
        TestTrue(what + TEXT(": setup: Earth at the screen centre"), FVector2D::Distance(earthPx, frame.CenterPx)
            <= KEYMENUTEST_PICK_HALF_PX);
        TestEqual(what + TEXT(": setup: Earth drawn as an icon (dot) or only a faded hit (near)"),
            planetHits - baselinePlanets, bFaded ? 1 : 0);

        // The card over Earth: its hit (and from far its icon) gone, every other hit stays
        const FBox2D overEarth(earthPx - pick, earthPx + pick);
        draw(overEarth);
        TestFalse(what + TEXT(": under the card, no Earth hit"), KeyMenuTestHasHit(layer.GetHits(), earthRef));
        int32 hiddenPlanetIcons = 0;
        for (const FSOLIconHit& hit : baselineHits)
        {
            hiddenPlanetIcons += hit.Object.Kind == ESOLObjectKind::Body && KeyMenuTestUnderCard(hit.CenterPx,
                overEarth) ? 1 : 0;
        }
        TestEqual(what + TEXT(": under the card, the Planet icons less the hidden"),
            layer.GetLastIconCount(SOLOverlayIcons::EIconCategory::Planet),
            baselinePlanets - (bFaded ? 0 : hiddenPlanetIcons));
        KeyMenuTestCheckHits(*this, what + TEXT(" under the card"), layer.GetHits(), overEarth, baselineHits);

        // Closed again: Earth back
        draw(FBox2D(ForceInit));
        TestTrue(what + TEXT(": card closed, Earth a hit again"), KeyMenuTestHasHit(layer.GetHits(), earthRef));
        TestEqual(what + TEXT(": card closed, the Planet icons back"),
            layer.GetLastIconCount(SOLOverlayIcons::EIconCategory::Planet), baselinePlanets);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuCardFitsVerticallyTest, "SOLTest.KeyMenu.CardFitsVertically",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K18 (61f, whole-ticket review): at viewport heights 900, 1200, 1800 and 4320, with both date card bottoms and a
// native key font of 16 or 17 px (the measured font with its glow outline against ROW_PX 17), the open card lies
// under the icon, above the speed card and inside the screen; every row is at least one font line high, so a line
// centred in its row stays inside the row and the content; the font height never changes the card
bool FSOLKeyMenuCardFitsVerticallyTest::RunTest(const FString& /*parameters*/)
{
    FSOLKeyMenuWidths widths;
    KeyMenuTestFillWidths(widths);
    for (const float height : KEYMENUTEST_FIT_HEIGHTS)
    {
        for (const double bottomUiPx : { KEYMENUTEST_DATE_BOTTOM_PX, KEYMENUTEST_DATE_BOTTOM_LOCKED_PX })
        {
            float s = 1.0f;
            const FBox2D icon = KeyMenuTestIconAt(height, bottomUiPx, s);
            FSOLKeyMenuLayout reference;
            for (const float fontPx : KEYMENUTEST_NATIVE_FONT_PX)
            {
                const FString at = FString::Printf(TEXT("H %.0f B %.1f s font %.0f"), height, bottomUiPx, fontPx);
                widths.KeyFontPx = fontPx;
                FSOLKeyMenuLayout layout;
                SOLKeyMenu::ComputeLayout(icon, s, widths, layout);
                if (!TestTrue(at + TEXT(": card valid"), layout.Card.bIsValid != 0))
                {
                    continue;
                }

                // The card under the icon, above the speed card, inside the screen
                TestTrue(at + TEXT(": card under the icon"),
                    layout.Card.Min.Y >= icon.Max.Y - KEYMENUTEST_TOLERANCE_PX);
                TestTrue(at + TEXT(": card inside the screen"), layout.Card.Max.Y <= height);
                TestTrue(at + TEXT(": card above the speed card"),
                    layout.Card.Max.Y < KeyMenuTestSpeedCard(height, s).Min.Y);

                // A line of the font, centred in each row, fits the row and the content
                const double lineHalf = 0.5 * fontPx * s;
                for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
                {
                    const FBox2D& row = layout.LabelCells[entry];
                    const double middle = row.GetCenter().Y;
                    TestTrue(FString::Printf(TEXT("%s: entry %d row holds a font line"), *at, entry),
                        row.GetSize().Y >= 2.0 * lineHalf - KEYMENUTEST_TOLERANCE_PX);
                    TestTrue(FString::Printf(TEXT("%s: entry %d line inside the content"), *at, entry),
                        middle - lineHalf >= layout.Content.Min.Y - KEYMENUTEST_TOLERANCE_PX
                        && middle + lineHalf <= layout.Content.Max.Y + KEYMENUTEST_TOLERANCE_PX);
                }
                TestTrue(at + TEXT(": content inside the card"), KeyMenuTestContains(layout.Card, layout.Content));

                // The font height never moves or grows the card (fixed rows)
                if (reference.Card.bIsValid)
                {
                    KeyMenuTestBox(*this, at + TEXT(": card independent of the font height"), layout.Card,
                        reference.Card);
                }
                else
                {
                    reference.Card = layout.Card;
                }
            }
        }
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuIconDotsScaleTest, "SOLTest.KeyMenu.IconDotsScale",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K19 (61f, whole-ticket review; icon-look redo): the keyboard glyph's nine key dots (the Dots on the key dot
// centres) at UI scales 1, 1.5 and 3 in every state have a
// positive radius proportional to s (ICON_KEY_DOT_RADIUS_PX s = 1.0 s), at least 1 px from the 720p-equivalent scale 1
// up, and every two key dots are at least 2 px apart edge to edge. The user saw the old 0.8 px dots 2.5 px apart merge
// into a comb-shaped band at 1280 x 720 (2026-12-09), so the radius and the gap are both pinned now
bool FSOLKeyMenuIconDotsScaleTest::RunTest(const FString& /*parameters*/)
{
    FSOLHudSymbolPrims prims;
    const FVector2D topLeft(40.5, 120.25);
    for (const ESOLKeyMenuIconState state : { ESOLKeyMenuIconState::Idle, ESOLKeyMenuIconState::Hover,
        ESOLKeyMenuIconState::Open })
    {
        for (const float s : KEYMENUTEST_DOT_SCALES)
        {
            const FString what = FString::Printf(TEXT("state %d at s %.2f"), static_cast<int32>(state), s);
            const double side = SOL::KeyMenu::ICON_SIZE_PX * s;
            const FBox2D icon(topLeft, topLeft + FVector2D(side, side));
            FVector2D dotCentres[KEYMENUTEST_KEY_DOTS];
            KeyMenuTestKeyDotCentres(icon, s, dotCentres);
            prims.Reset();
            SOLHudSymbols::AppendKeyMenuIcon(topLeft, s, state, prims);

            // The key dots by position, each radius checked
            TArray<const FSOLHudSymbolPrim*> keyDots;
            for (int32 index = 0; index < prims.Count; ++index)
            {
                const FSOLHudSymbolPrim& prim = prims.Prims[index];
                if (KeyMenuTestKeyDotIndex(prim, dotCentres) == INDEX_NONE)
                {
                    continue;
                }
                keyDots.Add(&prim);
                const FString item = FString::Printf(TEXT("%s: dot %d"), *what, index);
                TestTrue(item + TEXT(" radius positive"), prim.RadiusPx > 0.0f);
                KeyMenuTestNear(*this, item + TEXT(" radius / s"), prim.RadiusPx / s,
                    SOL::KeyMenu::ICON_KEY_DOT_RADIUS_PX, KEYMENUTEST_FACTOR_TOLERANCE);
                TestTrue(item + TEXT(" radius at least 1 px from scale 1"), prim.RadiusPx
                    >= KEYMENUTEST_MIN_DOT_RADIUS_PX - KEYMENUTEST_FACTOR_TOLERANCE);
            }
            TestEqual(what + TEXT(": nine key dots"), keyDots.Num(), KEYMENUTEST_KEY_DOTS);

            // The smallest edge-to-edge gap between two key dots (in a row: pitch - 2 radii = 2 s)
            double smallestGap = std::numeric_limits<double>::max();
            for (int32 first = 0; first < keyDots.Num(); ++first)
            {
                for (int32 second = first + 1; second < keyDots.Num(); ++second)
                {
                    const double gap = FVector2D::Distance(FVector2D(keyDots[first]->A), FVector2D(keyDots[second]->A))
                        - keyDots[first]->RadiusPx - keyDots[second]->RadiusPx;
                    smallestGap = FMath::Min(smallestGap, gap);
                }
            }
            TestTrue(FString::Printf(TEXT("%s: key dots at least 2 px apart (smallest gap %.3f px)"), *what,
                smallestGap), smallestGap >= KEYMENUTEST_MIN_DOT_GAP_PX - KEYMENUTEST_TOLERANCE_PX);
        }
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuConnectorOnPixelTest, "SOLTest.KeyMenu.ConnectorOnPixel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K20 (61f icon-look redo, written after the user saw a 1 px jog halfway down the open connector at 1080p): at UI
// scales 1, 1.5 (1080p), 2, 3 (4K) and 1.7777, for the real icon rect (both date card bottoms) and a fractional
// top-left, the open icon has exactly one connector Line from the body's bottom edge to icon.Max.Y + CONNECTOR_PX s;
// it is perfectly vertical (A.X == B.X) and its X is on a whole device pixel (an integer canvas px) within half a
// device px of the body's vertical centre line. A vertical line has one X, so the snap cannot be what removes a jog,
// and the real icon's centre X is 28 s, already whole at 1, 1.5, 2 and 3 (720p, 1080p, 1440p, 4K), so there the
// connector lies exactly on it unsnapped; the snap only puts the line on a whole device pixel at other UI scales (at
// 1.7777, centre 49.78, it is snapped to 50) and the fractional top-left
bool FSOLKeyMenuConnectorOnPixelTest::RunTest(const FString& /*parameters*/)
{
    FSOLHudSymbolPrims prims;
    for (const float s : KEYMENUTEST_SNAP_SCALES)
    {
        // The icon rects: from the date card at both bottoms (x s, as the HUD lays it out), and a fractional top-left
        const double side = SOL::KeyMenu::ICON_SIZE_PX * s;
        const FBox2D icons[] = {
            SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_PX * s, s), s),
            SOLKeyMenu::IconRect(KeyMenuTestDateCard(KEYMENUTEST_DATE_BOTTOM_LOCKED_PX * s, s), s),
            FBox2D(KEYMENUTEST_SNAP_TOP_LEFT, KEYMENUTEST_SNAP_TOP_LEFT + FVector2D(side, side)) };
        for (int32 iconIndex = 0; iconIndex < static_cast<int32>(UE_ARRAY_COUNT(icons)); ++iconIndex)
        {
            const FBox2D& icon = icons[iconIndex];
            const FString what = FString::Printf(TEXT("s %.4f icon %d"), s, iconIndex);
            if (!TestTrue(what + TEXT(": icon rect valid"), icon.bIsValid != 0))
            {
                continue;
            }
            prims.Reset();
            SOLHudSymbols::AppendKeyMenuIcon(icon.Min, s, ESOLKeyMenuIconState::Open, prims);

            // The connector, found by its vertical span alone: a Line from the body's bottom edge to the card's top
            const double bodyBottom = KeyMenuTestBodyRect(icon, s).Max.Y;
            const double cardTop = icon.Max.Y + SOL::KeyMenu::CONNECTOR_PX * s;
            const double centreX = icon.GetCenter().X;
            int32 connectors = 0;
            for (int32 index = 0; index < prims.Count; ++index)
            {
                const FSOLHudSymbolPrim& prim = prims.Prims[index];
                const FBox2D extent = KeyMenuTestPrimExtent(prim);
                if (prim.Kind != ESOLHudPrimKind::Line || !KeyMenuTestSamePx(extent.Min.Y, bodyBottom)
                    || !KeyMenuTestSamePx(extent.Max.Y, cardTop))
                {
                    continue;
                }
                ++connectors;
                const double x = prim.A.X;
                TestTrue(FString::Printf(TEXT("%s: connector vertical (A.X %.4f == B.X %.4f)"), *what, prim.A.X,
                    prim.B.X), prim.A.X == prim.B.X);
                TestTrue(FString::Printf(TEXT("%s: connector X %.4f within 0.5 px of the body centre X %.4f"), *what, x,
                    centreX), FMath::Abs(x - centreX) <= KEYMENUTEST_CONNECTOR_SNAP_PX + KEYMENUTEST_TOLERANCE_PX);
                TestTrue(FString::Printf(TEXT("%s: connector X %.4f on a whole device pixel"), *what, x),
                    FMath::Abs(x - FMath::RoundToDouble(x)) <= KEYMENUTEST_TOLERANCE_PX);
            }
            TestEqual(what + TEXT(": one connector from the body's bottom edge to the card's top edge"), connectors,
                KEYMENUTEST_CONNECTORS);
        }
    }
    return true;
}

namespace
{
    // K21 IconGlowFactor: the sweep over UI scales 0.5 to 6.0 in 0.01 steps (by integer index, so no float drift;
    // only 1280 x 720 to 3840 x 2160 are supported UI sizes, so nothing below 0.5 is tested), the supported scales
    // (720p, 1080p, 4K) and the tolerances
    constexpr int32 KEYMENUTEST_GLOW_SWEEP_FIRST = 50;
    constexpr int32 KEYMENUTEST_GLOW_SWEEP_LAST = 600;
    constexpr float KEYMENUTEST_GLOW_SWEEP_STEP = 0.01f;
    constexpr float KEYMENUTEST_GLOW_SMALLEST_SCALE = KEYMENUTEST_GLOW_SWEEP_FIRST * KEYMENUTEST_GLOW_SWEEP_STEP;
    constexpr float KEYMENUTEST_GLOW_SUPPORTED_SCALES[] = { 1.0f, 1.5f, 3.0f };
    constexpr double KEYMENUTEST_GLOW_RATIO_TOLERANCE = 1.0e-5;     // f(a) / f(b) against a / b
    constexpr double KEYMENUTEST_GLOW_KNEE_TOLERANCE = 1.0e-6;      // At the knee MIN x FULL (float rounding)
    constexpr float KEYMENUTEST_GLOW_KNEE_MARGIN = 1.0e-3f;         // "Well below / above" the knee, in UI scale
    constexpr float KEYMENUTEST_GLOW_RAMP_FRACTIONS[] = { 0.05f, 0.25f, 0.5f, 0.75f, 0.95f };  // Points on the ramp
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLKeyMenuIconGlowFactorTest, "SOLTest.KeyMenu.IconGlowFactor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// K21 (61f look round 2, user answer 2026-12-09: "scale the halo to the icon at small sizes"; written before the code):
// the factor the HUD multiplies its glow scale by for the icon is clamp(s / ICON_GLOW_FULL_SCALE, ICON_GLOW_MIN_FACTOR,
// 1). Only its SHAPE is pinned here (the constants are read symbolically, as written before the pick; K11 pins the
// picked values, candidate B): within
// [ICON_GLOW_MIN_FACTOR, 1]; non-decreasing over 0.5 to 6.0; exactly 1 at and above the full scale; the floor at and
// below the knee ICON_GLOW_MIN_FACTOR x ICON_GLOW_FULL_SCALE; proportional to s between the knee and the full scale;
// strictly increasing over 720p, 1080p and 4K; 1 for a scale that is not finite and > 0
bool FSOLKeyMenuIconGlowFactorTest::RunTest(const FString& /*parameters*/)
{
    using SOLKeyMenu::IconGlowFactor;
    const float minFactor = SOL::KeyMenu::ICON_GLOW_MIN_FACTOR;
    const float fullScale = SOL::KeyMenu::ICON_GLOW_FULL_SCALE;
    const float knee = minFactor * fullScale;
    TestTrue(TEXT("setup: the knee lies below the full scale"), knee < fullScale);

    // Within [min, 1] and non-decreasing over the sweep; the floor below the knee, 1 from the full scale up
    float previous = IconGlowFactor(KEYMENUTEST_GLOW_SMALLEST_SCALE);
    int32 outOfRange = 0;
    int32 decreases = 0;
    int32 offFloor = 0;
    int32 offOne = 0;
    float firstBad = 0.0f;
    for (int32 index = KEYMENUTEST_GLOW_SWEEP_FIRST; index <= KEYMENUTEST_GLOW_SWEEP_LAST; ++index)
    {
        const float s = index * KEYMENUTEST_GLOW_SWEEP_STEP;
        const float factor = IconGlowFactor(s);
        const bool bInRange = factor >= minFactor && factor <= 1.0f;
        const bool bNonDecreasing = factor >= previous;
        const bool bFloor = s > knee - KEYMENUTEST_GLOW_KNEE_MARGIN || factor == minFactor;
        const bool bOne = s < fullScale || factor == 1.0f;
        firstBad = (!bInRange || !bNonDecreasing || !bFloor || !bOne)
            && outOfRange + decreases + offFloor + offOne == 0 ? s : firstBad;
        outOfRange += bInRange ? 0 : 1;
        decreases += bNonDecreasing ? 0 : 1;
        offFloor += bFloor ? 0 : 1;
        offOne += bOne ? 0 : 1;
        previous = factor;
    }
    const FString sweep = FString::Printf(TEXT("sweep 0.5 to 6.0 (first failure at s %.2f)"), firstBad);
    TestEqual(sweep + TEXT(": within [ICON_GLOW_MIN_FACTOR, 1]"), outOfRange, 0);
    TestEqual(sweep + TEXT(": non-decreasing"), decreases, 0);
    TestEqual(sweep + TEXT(": the floor below the knee"), offFloor, 0);
    TestEqual(sweep + TEXT(": exactly 1 from the full scale up"), offOne, 0);

    // Exactly 1 at and above the full scale
    for (const float s : { fullScale, fullScale + KEYMENUTEST_GLOW_SWEEP_STEP, 2.0f * fullScale, 100.0f })
    {
        TestTrue(FString::Printf(TEXT("s %.4f (at or above the full scale): exactly 1 (%.7f)"), s, IconGlowFactor(s)),
            IconGlowFactor(s) == 1.0f);
    }

    // The floor at the knee, and well below it (only from the smallest supported-range scale up)
    KeyMenuTestNear(*this, TEXT("at the knee: the floor"), IconGlowFactor(knee), minFactor,
        KEYMENUTEST_GLOW_KNEE_TOLERANCE);
    for (const float s : { knee - KEYMENUTEST_GLOW_KNEE_MARGIN, KEYMENUTEST_GLOW_SMALLEST_SCALE })
    {
        if (s >= KEYMENUTEST_GLOW_SMALLEST_SCALE && s < knee)
        {
            TestTrue(FString::Printf(TEXT("s %.4f (below the knee): exactly the floor (%.7f)"), s, IconGlowFactor(s)),
                IconGlowFactor(s) == minFactor);
        }
    }

    // Proportional between the knee and the full scale: f(a) / f(b) = a / b, and strictly increasing there
    for (const float fa : KEYMENUTEST_GLOW_RAMP_FRACTIONS)
    {
        for (const float fb : KEYMENUTEST_GLOW_RAMP_FRACTIONS)
        {
            const float a = knee + fa * (fullScale - knee);
            const float b = knee + fb * (fullScale - knee);
            const double ratio = static_cast<double>(IconGlowFactor(a)) / IconGlowFactor(b);
            KeyMenuTestNear(*this, FString::Printf(TEXT("ramp: f(%.4f) / f(%.4f) = %.4f / %.4f"), a, b, a, b), ratio,
                static_cast<double>(a) / b, KEYMENUTEST_GLOW_RATIO_TOLERANCE);
            if (fa < fb)
            {
                TestTrue(FString::Printf(TEXT("ramp: f(%.4f) < f(%.4f)"), a, b), IconGlowFactor(a) < IconGlowFactor(b));
            }
        }
    }

    // Strictly increasing over the supported sizes: 1280 x 720 (1), 1920 x 1080 (1.5), 3840 x 2160 (3)
    for (int32 index = 1; index < static_cast<int32>(UE_ARRAY_COUNT(KEYMENUTEST_GLOW_SUPPORTED_SCALES)); ++index)
    {
        const float lower = KEYMENUTEST_GLOW_SUPPORTED_SCALES[index - 1];
        const float upper = KEYMENUTEST_GLOW_SUPPORTED_SCALES[index];
        TestTrue(FString::Printf(TEXT("supported scales: f(%.1f) %.6f < f(%.1f) %.6f"), lower, IconGlowFactor(lower),
            upper, IconGlowFactor(upper)), IconGlowFactor(lower) < IconGlowFactor(upper));
    }

    // A scale that is not finite and > 0: the full glow
    const float nanF = std::numeric_limits<float>::quiet_NaN();
    const float infF = std::numeric_limits<float>::infinity();
    for (const float bad : { nanF, infF, -infF, 0.0f, -0.0f, -1.0f, -1.0e-6f })
    {
        TestTrue(FString::Printf(TEXT("invalid scale %f: 1"), bad), IconGlowFactor(bad) == 1.0f);
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
