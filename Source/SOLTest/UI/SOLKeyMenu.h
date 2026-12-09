/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "SOLConstants.h"

#include "CoreMinimal.h"

// What a press landed on: nothing, the key menu icon or the open card
enum class ESOLKeyMenuPress : uint8
{
    None,
    Icon,
    Card,
};

// How the key menu icon looks: resting, hovered by the free cursor, or with the card open
enum class ESOLKeyMenuIconState : uint8
{
    Idle,
    Hover,
    Open,
};

// Which text an entry's label shows: its table label, or (the orbit entry, D6) the live ON / OFF label
enum class ESOLKeyMenuLabel : uint8
{
    Table,
    OrbitsOn,
    OrbitsOff,
};

// The key menu's screen rects in canvas px (= viewport px), as the HUD drew them: the icon, the card (invalid while the
// card is closed) and the UI scale
struct FSOLKeyMenuRects
{
    FBox2D Icon = FBox2D(ForceInit);
    FBox2D Card = FBox2D(ForceInit);
    float UiScale = 1.0f;
};

// The icon's look in a state: line state, glow factor of its lines (the RoundedOutline and the connector), fill glow of
// its rounded fill and whether the connector shows
struct FSOLKeyMenuIconLook
{
    ESOLKeyMenuIconState State = ESOLKeyMenuIconState::Idle;
    float Intensity = 0.0f;
    float Fill = 0.0f;
    bool bConnector = false;
};

// How a key text fits its cell: the factor it is drawn at and whether it is still too wide at the D20 floor (clipped
// to the cell there; a shrunk text is clipped too, see SOLKeyMenu::KeyTextClip)
struct FSOLKeyMenuTextFit
{
    float Scale = 1.0f;
    bool bClipped = false;
};

// The card's texts: the key and label of every entry, and the orbit entry's two labels
struct FSOLKeyMenuTexts
{
    FString Keys[SOL::KeyMenu::ENTRY_COUNT];
    FString Labels[SOL::KeyMenu::ENTRY_COUNT];
    FString OrbitsOn;
    FString OrbitsOff;
};

// Native text widths (UI px at s = 1) the layout is computed from
struct FSOLKeyMenuWidths
{
    float DefaultKeyPx[SOL::KeyMenu::ENTRY_COUNT] = {};     // Key texts at SOLKeyBindings::DefaultKeys(): they size
                                                            // the caps
    float KeyPx[SOL::KeyMenu::ENTRY_COUNT] = {};            // Key texts at the current bindings: centred, shrunk,
                                                            // clipped
    float LabelPx[SOL::KeyMenu::ENTRY_COUNT] = {};          // Action labels; ORBIT_ENTRY = the wider of the ON / OFF
                                                            // labels
    float KeyFontPx = 0.0f;                                 // Native pixel height of the key text font
};

// The card's computed layout in canvas px (= viewport px). About 3.3 KB: hold one as a member and recompute it only
// when the UI scale, the icon rect or the widths change, never build one per frame in a hot path
struct FSOLKeyMenuLayout
{
    FBox2D Content = FBox2D(ForceInit);                     // Card content rect
    FBox2D Card = FBox2D(ForceInit);                        // Content grown by the panel padding (the DrawCard rect)
    FBox2D Caps[SOL::KeyMenu::ENTRY_COUNT] = {};            // Keycap outline rects
    FBox2D KeyCells[SOL::KeyMenu::ENTRY_COUNT] = {};        // Caps inset by CAP_PAD_PX s left and right: the key
                                                            // text's cell
    FBox2D LabelCells[SOL::KeyMenu::ENTRY_COUNT] = {};      // Cap right + gap to column right, the whole row high
    double KeyTextX[SOL::KeyMenu::ENTRY_COUNT] = {};        // Left X of the drawn key text
    FSOLKeyMenuTextFit KeyFit[SOL::KeyMenu::ENTRY_COUNT] = {};
};
static_assert(sizeof(FSOLKeyMenuLayout) <= 3584,
    "FSOLKeyMenuLayout outgrew 3.5 KB: revisit SOL::KeyMenu::ENTRY_COUNT or FSOLKeyMenuLayout's fields");

// Whether the key menu card is open (closed by default)
struct FSOLKeyMenuState
{
    // Returns whether the card is open
    SOLTEST_API bool IsOpen() const;

    // Opens a closed card and closes an open one
    SOLTEST_API void Toggle();

private:
    bool mIsOpen = false;
};

/**
 * The HUD key menu's pure layer (issue #61, SDD 61 sections 4.3-4.5 and 5): texts, icon and card rects, the 3 x 8 grid
 * layout, key text fitting, hit tests and the icon look. Plain C++, no UObject, no Slate: the flight HUD measures the
 * texts, calls these and draws the result. Sizes are UI px at the 720 px canvas times the UI scale.
 */
namespace SOLKeyMenu
{
    // Fills out (overwriting it): Keys[i] = BindingDisplayName of each of the entry's bindings joined by its Separator;
    // Labels[i] = the entry's Label; OrbitsOn / OrbitsOff = KEY_MENU_ORBITS_ON / OFF
    SOLTEST_API void BuildEntryTexts(const TArray<FString>& keys, FSOLKeyMenuTexts& out);

    // Returns the icon rect under the date card: (HUD_MARGIN_PX s, date.Max.Y + ICON_GAP_PX s) plus the icon size;
    // FBox2D(ForceInit) for an invalid date rect, a non-finite date.Max.Y or a uiScale that is not finite and > 0
    SOLTEST_API FBox2D IconRect(const FBox2D& dateCardRect, float uiScale);

    // Returns the icon rect grown by ICON_HIT_SLACK_PX s on every side; FBox2D(ForceInit) for an invalid icon rect
    SOLTEST_API FBox2D IconHitRect(const FBox2D& iconRect, float uiScale);

    // Returns the card content's top-left: (HUD_MARGIN_PX s, icon.Max.Y + (ICON_GAP_PX + HUD_PANEL_PADDING_PX) s);
    // (0, 0) for invalid inputs
    SOLTEST_API FVector2D CardContentOrigin(const FBox2D& iconRect, float uiScale);

    // Computes the column-major 3 x 8 grid at CardContentOrigin into out (overwriting it in place, no temporary);
    // every rect is FBox2D(ForceInit) for an invalid icon rect or uiScale. See SDD 61 4.4 for the column, cap and key
    // cell widths
    SOLTEST_API void ComputeLayout(const FBox2D& iconRect, float uiScale, const FSOLKeyMenuWidths& widths,
        FSOLKeyMenuLayout& out);

    // Returns how a key text fits its cell (D20), all native widths (the UI scale cancels): the factor
    // max(fit, floor) and whether fit < floor (clipped)
    SOLTEST_API FSOLKeyMenuTextFit FitTextToCell(float textWidthPx, float cellWidthPx, float nativeFontPx);

    // Returns the X to hand the glow text layer for an entry's key text: KeyTextX, minus the outline's draw shift
    // (SOLHudShapeMath::TextOutlineShiftPx at the key's drawn scale) for a centred text so its drawn ink is centred in
    // the cap; a clipped text keeps KeyTextX (its ink starts at the cell's left); 0 for an entry out of range
    SOLTEST_API double KeyTextDrawX(const FSOLKeyMenuLayout& layout, int32 entry, float outlineShiftPx);

    // Returns the rect an entry's key text is clipped to: its key cell when clipped at the D20 floor; when shrunk
    // (Scale < 1: Slate rounds each glyph advance per font size, so a shrunk text can draw wider than its measured
    // width) the key cell widened by outlineShiftPx (the outline's draw shift at the key's drawn scale; not finite > 0
    // counts as 0) on each side, so its outline ink is kept and stays inside its cap (CAP_PAD_PX s > the shift); else
    // FBox2D(ForceInit) (no clip: a text at full size fits and needs no clip state); invalid for an entry out of
    // range
    SOLTEST_API FBox2D KeyTextClip(const FSOLKeyMenuLayout& layout, int32 entry, float outlineShiftPx);

    // Returns whether the cursor is inside or on the icon's hit rect (false for an invalid icon rect or a non-finite
    // cursor)
    SOLTEST_API bool IsInIconHit(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx);

    // Returns whether the cursor is inside or on the card rect (false for an invalid card rect or a non-finite cursor)
    SOLTEST_API bool IsInCard(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx);

    // Returns Icon if the icon was hovered at the last update and the cursor is in its hit rect, else Card if the
    // cursor is in the card, else None
    SOLTEST_API ESOLKeyMenuPress ClassifyPress(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx,
        bool bIconHoveredAtLastUpdate);

    // Returns the icon's look: open wins over hovered, which wins over idle
    SOLTEST_API FSOLKeyMenuIconLook IconLook(bool bHovered, bool bOpen);

    // Returns whether rects stamped at stampFrame still count at nowFrame: drawn this frame or the last (nowFrame -
    // stampFrame of 0 or 1, unsigned, so a wrap of the counter stays fresh and a stamp ahead of now is stale). DrawHUD
    // stamps them in frame F after the world tick; input and the pawn tick read them in F + 1
    SOLTEST_API bool AreRectsFresh(uint64 stampFrame, uint64 nowFrame);

    // Returns whether the key card, last drawn at lastDrawFrame (0 = never drawn), runs on at nowFrame: drawn in this
    // frame or the one before. A gap (the map, a menu, warp, a hidden HUD, no DrawHUD) breaks it: an open card is then
    // shown open with no draw-in replay
    SOLTEST_API bool IsCardContinuous(uint64 lastDrawFrame, uint64 nowFrame);

    // Returns whether the key card's open cue plays (D19): its anim reported an open, a toggle that opened it armed the
    // cue since the last DrawHUD start, and the card was drawn without a frame gap (a toggle in a frame that also opens
    // the map or a menu, or with the HUD not drawn, never plays a stray cue later)
    SOLTEST_API bool ShouldPlayOpenCue(bool bOpened, bool bArmed, bool bContinuous);

    // Returns which label an entry shows: Table for every entry but ORBIT_ENTRY, which shows OrbitsOn or OrbitsOff by
    // the orbit lines' live state (D6; an entry out of range is Table)
    SOLTEST_API ESOLKeyMenuLabel PickLabel(int32 entry, bool bOrbitLinesOn);

    // Returns whether an overlay icon or edge arrow drawn at drawCentre is hidden by the open key card (61f): true when
    // the centre lies inside or on openCardRect; false for a rect that is not valid or has zero area (the "card not
    // open" sentinel: the HUD hands the rect over only while the card is open, C7) and for a non-finite centre
    SOLTEST_API bool IsHiddenByCard(const FVector2D& drawCentre, const FBox2D& openCardRect);

    // Returns the icon's glow factor at a UI scale (61f look round 2): clamp(uiScale / ICON_GLOW_FULL_SCALE,
    // ICON_GLOW_MIN_FACTOR, 1), 1 for a non-finite or non-positive scale. The flight HUD multiplies its glow scale by
    // it around the icon's replay (the halo shrinks with the icon); the Help glossary's picture keeps the default glow
    SOLTEST_API float IconGlowFactor(float uiScale);
}
