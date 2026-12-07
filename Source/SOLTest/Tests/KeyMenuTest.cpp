/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Menu/SOLKeyBindings.h"
#include "Menu/SOLMenuText.h"
#include "SOLConstants.h"
#include "UI/SOLHoloMenuMath.h"
#include "UI/SOLHudShapeBatch.h"
#include "UI/SOLHudShapeMath.h"
#include "UI/SOLHudSymbols.h"
#include "UI/SOLKeyMenu.h"

#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

/*
 * Tests for the issue #61 HUD key menu (Docs/SDDs/61-hud-key-menu.md sections 4.3-4.5, 4.10 and 5, cases K1-K12),
 * written against the spec before the production code existed; K13 (AreRectsFresh) was added test-after by the 61b
 * review, K14 (the key text draw position and clip) by the 61c look check and K15 (IsCardContinuous,
 * ShouldPlayOpenCue) by the 61c review.
 *
 * API CONTRACT USED BY THESE TESTS
 * ================================
 * Every size is in UI px at the 720 px canvas; s = SOLHoloMenu::UiScaleForHeight(viewport height) (height / 720, no
 * cap, no floor). Screen rects are FBox2D in canvas px (= viewport px). "Native" widths are text widths measured at the
 * font's native size, i.e. UI px at s = 1 (the HUD draws them x s).
 *
 * --- SOLConstants.h, namespace SOL::KeyMenu (new) ---
 *     inline constexpr float ICON_SIZE_PX = 18.0f;
 *     inline constexpr float ICON_GAP_PX = 6.0f;
 *     inline constexpr float ICON_CORNER_PX = 4.0f;              // proposed (tuned in 61c)
 *     inline constexpr float ICON_FACE_INSET_PX = 3.0f;          // proposed
 *     inline constexpr float ICON_FACE_RAISE_PX = 1.0f;          // proposed
 *     inline constexpr float ICON_IDLE_INTENSITY = 0.7f;
 *     inline constexpr float ICON_HOVER_FILL = 0.05f;            // 61c look check (proposed 0.12)
 *     inline constexpr float ICON_OPEN_FILL = 0.15f;             // 61c look check (proposed 0.25)
 *     inline constexpr float ICON_GLYPH_INTENSITY = 1.0f;        // 61c look check (new)
 *     inline constexpr float CONNECTOR_PX = ICON_GAP_PX;         // 61c look check (proposed 3)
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
 *     inline constexpr float CAP_INTENSITY = 0.18f;              // 61c look check (proposed 0.35)
 *     inline constexpr float SEPARATOR_INTENSITY = 0.3f;         // 61c look check (new)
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
 *     }
 *
 * --- UI/SOLHudSymbols.h (added; forward-declares enum class ESOLKeyMenuIconState : uint8) ---
 *     // Appends (no reset) the keycap icon with its top-left at topLeft, returns the primitives appended: 8 Line + 8
 *     // Arc outline primitives (Primary, Intensity = IconLook's; 4 + 4 for the outer rounded square, arcs of radius
 *     // ICON_CORNER_PX s, 4 + 4 for the face inset ICON_FACE_INSET_PX s and raised ICON_FACE_RAISE_PX s, arcs of
 *     // radius max(ICON_CORNER_PX - ICON_FACE_INSET_PX, 0) s), Hover and Open add one Box (Primary, Intensity =
 *     // IconLook's Fill), Open adds the connector Line from the icon's bottom centre CONNECTOR_PX s down, exactly one
 *     // Text "?" centred on the face (A = icon centre - (0, ICON_FACE_RAISE_PX s), B = (0.5, 0.5) centre alignment,
 *     // UiScale = uiScale); everything but the connector inside the icon rect; 16 / 17 / 18 shapes when replayed
 *     // (AddToBatch) for Idle / Hover / Open; a uiScale that is not finite and > 0 or a non-finite topLeft returns 0
 *     // and appends nothing
 *     SOLTEST_API int32 SOLHudSymbols::AppendKeyMenuIcon(const FVector2D& topLeft, float uiScale,
 *         ESOLKeyMenuIconState state, FSOLHudSymbolPrims& out);
 * --- UI/SOLHudSymbols.h, ESOLHudPrimKind::Text: B is the alignment, (0, 0) = A is the top-left (the default),
 *     (0.5, 0.5) = A is the centre ---
 */

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    constexpr double KEYMENUTEST_TOLERANCE_PX = 1.0e-3;        // Pixel comparisons
    constexpr double KEYMENUTEST_FACTOR_TOLERANCE = 1.0e-6;    // Scale factors and intensities
    constexpr double KEYMENUTEST_EXACT = 0.0;                  // Values that must be identical
    constexpr double KEYMENUTEST_OUTSIDE_PX = 1.0;             // "1 px outside" a hit rect
    constexpr float KEYMENUTEST_FULL_INTENSITY = 1.0f;         // Hover and open line intensity (SDD 61 4.3)
    constexpr int32 KEYMENUTEST_ICON_MAX_SHAPES = 18;          // Shape bound of one icon (SDD 61 4.3, 4.8)
    constexpr int32 KEYMENUTEST_OUTLINE_LINES = 8;             // The outer square's and the face's 4 straight edges
    constexpr int32 KEYMENUTEST_OUTLINE_ARCS = 8;              // Their 4 corner arcs each
    constexpr int32 KEYMENUTEST_CORNERS = 4;                   // Corners of one rounded square
    constexpr int32 KEYMENUTEST_IDLE_SHAPES = 16;              // Replayed shapes: the outline (idle), + the fill box
    constexpr int32 KEYMENUTEST_HOVER_SHAPES = 17;             // (hover), + the connector (open); the Text adds none
    constexpr int32 KEYMENUTEST_OPEN_SHAPES = 18;
    constexpr float KEYMENUTEST_TEXT_CENTRE_ALIGN = 0.5f;      // A Text prim's B for centre alignment
    constexpr float KEYMENUTEST_PAD_PX = 2.0f;                 // Glow pad of the symbol replay
    constexpr int32 KEYMENUTEST_NO_BINDING = -1;
    const TCHAR* const KEYMENUTEST_ICON_GLYPH = TEXT("?");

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
            return FBox2D(a - b, a + b);
        default:
            return FBox2D(a, a);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a primitive is the open connector: a Line from the icon's bottom centre CONNECTOR_PX s down
    bool KeyMenuTestIsConnector(const FSOLHudSymbolPrim& prim, const FBox2D& icon, const double s)
    {
        if (prim.Kind != ESOLHudPrimKind::Line)
        {
            return false;
        }
        const FBox2D extent = KeyMenuTestPrimExtent(prim);
        const double centreX = icon.GetCenter().X;
        return FMath::Abs(extent.Min.X - centreX) <= KEYMENUTEST_TOLERANCE_PX
            && FMath::Abs(extent.Max.X - centreX) <= KEYMENUTEST_TOLERANCE_PX
            && FMath::Abs(extent.Min.Y - icon.Max.Y) <= KEYMENUTEST_TOLERANCE_PX
            && FMath::Abs(extent.Max.Y - (icon.Max.Y + SOL::KeyMenu::CONNECTOR_PX * s)) <= KEYMENUTEST_TOLERANCE_PX;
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
    // Returns whether a primitive is an Arc of a radius centred on one of four corner centres
    bool KeyMenuTestIsCornerArc(const FSOLHudSymbolPrim& prim, const FVector2D (&centres)[KEYMENUTEST_CORNERS],
        const double radius)
    {
        if (prim.Kind != ESOLHudPrimKind::Arc || FMath::Abs(prim.RadiusPx - radius) > KEYMENUTEST_TOLERANCE_PX)
        {
            return false;
        }
        for (const FVector2D& centre : centres)
        {
            if (FVector2D::Distance(FVector2D(prim.A), centre) <= KEYMENUTEST_TOLERANCE_PX)
            {
                return true;
            }
        }
        return false;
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
// it moves by exactly 20 s when B does; linear in s; invalid inputs give an invalid rect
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
// the speed card, the icon misses the date card and the icon's hit rect reaches the date card edge, not into it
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
// K9: idle 0.7 / no fill / no connector; hover 1 / hover fill; open 1 / open fill / connector (hover while open is
// open); the shared symbol builder replays to 16 / 17 / 18 shapes (idle / hover / open): 8 Line + 8 Arc outline
// primitives (outer arcs at ICON_CORNER_PX s, face arcs at ICON_CORNER_PX - ICON_FACE_INSET_PX, x s), the fill as one
// Box, the connector only when open, everything else inside the icon rect, and exactly one "?" text centred on the
// raised face (centre alignment, the UI scale); an invalid scale or top-left appends nothing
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

        // The outline's corner arcs: the outer square's at radius ICON_CORNER_PX s, the face's (inset, then raised) at
        // ICON_CORNER_PX - ICON_FACE_INSET_PX (not below 0) x s, each centred one radius in from its corner
        const double inset = SOL::KeyMenu::ICON_FACE_INSET_PX * s;
        const FVector2D raise(0.0, SOL::KeyMenu::ICON_FACE_RAISE_PX * s);
        const FBox2D face(icon.Min + FVector2D(inset, inset) - raise, icon.Max - FVector2D(inset, inset) - raise);
        const double outerRadius = SOL::KeyMenu::ICON_CORNER_PX * s;
        const double faceRadius = FMath::Max(SOL::KeyMenu::ICON_CORNER_PX - SOL::KeyMenu::ICON_FACE_INSET_PX, 0.0f) * s;
        FVector2D outerCorners[KEYMENUTEST_CORNERS];
        FVector2D faceCorners[KEYMENUTEST_CORNERS];
        KeyMenuTestCornerCentres(icon, outerRadius, outerCorners);
        KeyMenuTestCornerCentres(face, faceRadius, faceCorners);
        for (const FKeyMenuTestState& state : states)
        {
            const FSOLKeyMenuIconLook look = SOLKeyMenu::IconLook(state.bHovered, state.bOpen);
            const FString what = FString::Printf(TEXT("icon state %d at s %.2f"), static_cast<int32>(state.State), s);

            // Appended after a sentinel, nothing dropped
            prims.Reset();
            FSOLHudSymbolPrim sentinel;
            sentinel.Kind = ESOLHudPrimKind::Text;
            sentinel.A = FVector2f(-7.0f, -9.0f);
            sentinel.Text = KEYMENUTEST_SENTINEL;
            prims.Add(sentinel);
            const int32 added = SOLHudSymbols::AppendKeyMenuIcon(topLeft, static_cast<float>(s), state.State, prims);
            TestEqual(what + TEXT(": returns the primitives appended"), added, prims.Count - 1);
            TestTrue(what + TEXT(": appended something"), added > 0);
            TestEqual(what + TEXT(": nothing dropped"), prims.DroppedCount, 0);
            TestTrue(what + TEXT(": sentinel kept"), prims.Prims[0].Kind == ESOLHudPrimKind::Text
                && KeyMenuTestSameText(prims.Prims[0].Text, KEYMENUTEST_SENTINEL));

            // 16 / 17 / 18 shapes when replayed (the Texts add none), never past the bound
            batch.Reset();
            const int32 shapes = SOLHudSymbols::AddToBatch(prims, batch, palette, KEYMENUTEST_PAD_PX);
            const int32 expectedShapes = state.State == ESOLKeyMenuIconState::Idle ? KEYMENUTEST_IDLE_SHAPES
                : state.State == ESOLKeyMenuIconState::Hover ? KEYMENUTEST_HOVER_SHAPES : KEYMENUTEST_OPEN_SHAPES;
            TestEqual(what + TEXT(": shapes replayed"), shapes, expectedShapes);
            TestTrue(what + TEXT(": within the shape bound"), shapes <= KEYMENUTEST_ICON_MAX_SHAPES);

            // One "?" text, the fill box, the connector, the outline's lines and arcs, the intensities, the extents
            int32 texts = 0;
            int32 boxes = 0;
            int32 connectors = 0;
            int32 outlineLines = 0;
            int32 outerArcs = 0;
            int32 faceArcs = 0;
            for (int32 index = 1; index < prims.Count; ++index)
            {
                const FSOLHudSymbolPrim& prim = prims.Prims[index];
                const FBox2D extent = KeyMenuTestPrimExtent(prim);
                const FString item = FString::Printf(TEXT("%s: primitive %d (kind %d)"), *what, index,
                    static_cast<int32>(prim.Kind));
                if (KeyMenuTestIsConnector(prim, icon, s))
                {
                    ++connectors;
                    KeyMenuTestNear(*this, item + TEXT(" connector intensity"), prim.Intensity, look.Intensity,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    continue;
                }
                TestTrue(item + TEXT(" inside the icon rect"), KeyMenuTestContains(icon, extent));
                if (prim.Kind == ESOLHudPrimKind::Text)
                {
                    // Centred on the raised face: the icon centre moved up by the raise, centre alignment, the scale
                    ++texts;
                    TestTrue(item + TEXT(" is the ? glyph"), KeyMenuTestSameText(prim.Text, KEYMENUTEST_ICON_GLYPH));
                    KeyMenuTestNear(*this, item + TEXT(" glyph x at the face centre"), prim.A.X, icon.GetCenter().X);
                    KeyMenuTestNear(*this, item + TEXT(" glyph y at the face centre"), prim.A.Y,
                        icon.GetCenter().Y - SOL::KeyMenu::ICON_FACE_RAISE_PX * s);
                    TestTrue(item + TEXT(" glyph centre-aligned (B = (0.5, 0.5))"),
                        prim.B.X == KEYMENUTEST_TEXT_CENTRE_ALIGN && prim.B.Y == KEYMENUTEST_TEXT_CENTRE_ALIGN);
                    KeyMenuTestNear(*this, item + TEXT(" glyph UI scale"), prim.UiScale, s,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    // The same full glyph intensity in every state (idle, hover and open)
                    KeyMenuTestNear(*this, item + TEXT(" glyph intensity"), prim.Intensity,
                        SOL::KeyMenu::ICON_GLYPH_INTENSITY, KEYMENUTEST_FACTOR_TOLERANCE);
                }
                else if (prim.Kind == ESOLHudPrimKind::Box)
                {
                    ++boxes;
                    TestTrue(item + TEXT(" fill role"), prim.Role == ESOLHudPaletteRole::Primary);
                    KeyMenuTestNear(*this, item + TEXT(" fill intensity"), prim.Intensity, look.Fill,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                }
                else if (prim.Kind == ESOLHudPrimKind::Line || prim.Kind == ESOLHudPrimKind::Arc)
                {
                    TestTrue(item + TEXT(" line role"), prim.Role == ESOLHudPaletteRole::Primary);
                    KeyMenuTestNear(*this, item + TEXT(" line intensity"), prim.Intensity, look.Intensity,
                        KEYMENUTEST_FACTOR_TOLERANCE);
                    if (prim.Kind == ESOLHudPrimKind::Line)
                    {
                        ++outlineLines;
                    }
                    else if (KeyMenuTestIsCornerArc(prim, outerCorners, outerRadius))
                    {
                        ++outerArcs;
                    }
                    else if (KeyMenuTestIsCornerArc(prim, faceCorners, faceRadius))
                    {
                        ++faceArcs;
                    }
                }
            }
            TestEqual(what + TEXT(": exactly one text"), texts, 1);
            TestEqual(what + TEXT(": fill boxes"), boxes, state.State == ESOLKeyMenuIconState::Idle ? 0 : 1);
            TestEqual(what + TEXT(": connectors"), connectors, state.State == ESOLKeyMenuIconState::Open ? 1 : 0);
            TestEqual(what + TEXT(": outline lines"), outlineLines, KEYMENUTEST_OUTLINE_LINES);
            TestEqual(what + TEXT(": outer corner arcs (radius ICON_CORNER_PX s)"), outerArcs, KEYMENUTEST_CORNERS);
            TestEqual(what + TEXT(": face corner arcs (radius ICON_CORNER_PX - ICON_FACE_INSET_PX, x s)"), faceArcs,
                KEYMENUTEST_CORNERS);
            TestEqual(what + TEXT(": outline arcs"), outerArcs + faceArcs, KEYMENUTEST_OUTLINE_ARCS);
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
// K11: every SOL::KeyMenu value of SDD 61 4.10 (proposed values pinned at their current number; the 61c look check
// may tune them and update this pin), the grid counts, the menu-layer text capacity and the D20 minimum
bool FSOLKeyMenuConstantsTest::RunTest(const FString& /*parameters*/)
{
    // Geometry and look (UI px at the 720 px canvas)
    KeyMenuTestNear(*this, TEXT("ICON_SIZE_PX"), SOL::KeyMenu::ICON_SIZE_PX, 18.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_GAP_PX"), SOL::KeyMenu::ICON_GAP_PX, 6.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_CORNER_PX (proposed)"), SOL::KeyMenu::ICON_CORNER_PX, 4.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_FACE_INSET_PX (proposed)"), SOL::KeyMenu::ICON_FACE_INSET_PX, 3.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_FACE_RAISE_PX (proposed)"), SOL::KeyMenu::ICON_FACE_RAISE_PX, 1.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ICON_IDLE_INTENSITY"), SOL::KeyMenu::ICON_IDLE_INTENSITY, 0.7,
        KEYMENUTEST_FACTOR_TOLERANCE);
    // (61c look check: low fills, as the line halo already tints the face, with open clearly above hover; the "?" at
    // full Primary; the connector reaching the card's top edge)
    KeyMenuTestNear(*this, TEXT("ICON_HOVER_FILL (61c look check)"), SOL::KeyMenu::ICON_HOVER_FILL, 0.05,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("ICON_OPEN_FILL (61c look check)"), SOL::KeyMenu::ICON_OPEN_FILL, 0.15,
        KEYMENUTEST_FACTOR_TOLERANCE);
    TestTrue(TEXT("the open fill is brighter than the hover fill"),
        SOL::KeyMenu::ICON_OPEN_FILL > SOL::KeyMenu::ICON_HOVER_FILL);
    KeyMenuTestNear(*this, TEXT("ICON_GLYPH_INTENSITY (61c look check)"), SOL::KeyMenu::ICON_GLYPH_INTENSITY, 1.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CONNECTOR_PX = ICON_GAP_PX (61c look check)"), SOL::KeyMenu::CONNECTOR_PX, 6.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("TITLE_ROW_PX (mockup figure, D16)"), SOL::KeyMenu::TITLE_ROW_PX, 21.0,
        KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("ROW_PX"), SOL::KeyMenu::ROW_PX, 17.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_HEIGHT_PX"), SOL::KeyMenu::CAP_HEIGHT_PX, 14.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_PAD_PX"), SOL::KeyMenu::CAP_PAD_PX, 4.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_LABEL_GAP_PX"), SOL::KeyMenu::CAP_LABEL_GAP_PX, 5.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("COLUMN_GAP_PX"), SOL::KeyMenu::COLUMN_GAP_PX, 12.0, KEYMENUTEST_EXACT);
    KeyMenuTestNear(*this, TEXT("CAP_INTENSITY (61c look check)"), SOL::KeyMenu::CAP_INTENSITY, 0.18,
        KEYMENUTEST_FACTOR_TOLERANCE);
    KeyMenuTestNear(*this, TEXT("SEPARATOR_INTENSITY (61c look check)"), SOL::KeyMenu::SEPARATOR_INTENSITY, 0.3,
        KEYMENUTEST_FACTOR_TOLERANCE);

    // The grid
    TestEqual(TEXT("COLUMNS"), SOL::KeyMenu::COLUMNS, 3);
    TestEqual(TEXT("ROWS"), SOL::KeyMenu::ROWS, 8);
    TestEqual(TEXT("ENTRY_COUNT = COLUMNS x ROWS"), SOL::KeyMenu::ENTRY_COUNT,
        SOL::KeyMenu::COLUMNS * SOL::KeyMenu::ROWS);
    TestEqual(TEXT("ENTRY_COUNT"), SOL::KeyMenu::ENTRY_COUNT, 24);
    TestEqual(TEXT("ORBIT_ENTRY"), SOL::KeyMenu::ORBIT_ENTRY, 19);
    TestTrue(TEXT("ORBIT_ENTRY inside the table"), SOL::KeyMenu::ORBIT_ENTRY >= 0
        && SOL::KeyMenu::ORBIT_ENTRY < SOL::KeyMenu::ENTRY_COUNT);

    // A cap fits in its row (the content height TITLE_ROW_PX + ROWS x ROW_PX is checked by LayoutGrid)
    TestTrue(TEXT("a cap fits in its row"), SOL::KeyMenu::CAP_HEIGHT_PX <= SOL::KeyMenu::ROW_PX);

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

#endif // WITH_DEV_AUTOMATION_TESTS
