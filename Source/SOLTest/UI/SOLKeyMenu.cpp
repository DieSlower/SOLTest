/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "UI/SOLKeyMenu.h"

#include "Menu/SOLKeyBindings.h"
#include "Menu/SOLMenuText.h"

namespace
{
    // The icon and card geometry the layout and the icon builder rely on
    static_assert(SOL::KeyMenu::ICON_BODY_HEIGHT_PX <= SOL::KeyMenu::ICON_SIZE_PX,
        "SOL::KeyMenu: the keyboard glyph's key block must fit in the icon");
    static_assert(2.0f * SOL::KeyMenu::ICON_CORNER_PX <= SOL::KeyMenu::ICON_BODY_HEIGHT_PX,
        "SOL::KeyMenu: the key block's two corner arcs must fit along its short side");
    static_assert(2.0f * SOL::KeyMenu::ICON_KEY_PITCH_PX + SOL::KeyMenu::ICON_KEY_DOT_RADIUS_PX
        <= 0.5f * SOL::KeyMenu::ICON_SIZE_PX, "SOL::KeyMenu: the outer key dots must stay inside the key block");
    static_assert(SOL::KeyMenu::ICON_SPACE_BAR_Y_PX < SOL::KeyMenu::ICON_BODY_HEIGHT_PX,
        "SOL::KeyMenu: the space bar must lie inside the key block");
    static_assert(SOL::KeyMenu::CAP_HEIGHT_PX <= SOL::KeyMenu::ROW_PX, "SOL::KeyMenu: a keycap must fit in its row");
    static_assert(SOL::KeyMenu::ORBIT_ENTRY >= 0 && SOL::KeyMenu::ORBIT_ENTRY < SOL::KeyMenu::ENTRY_COUNT,
        "SOL::KeyMenu: ORBIT_ENTRY must be an entry of the table");

    //////////////////////////////////////////////////////////////////////////
    // Returns whether every key menu entry names 1 to KEY_MENU_MAX_BINDINGS bindings, each used slot non-null
    constexpr bool KeyMenuEntriesValid()
    {
        for (const SOLMenuText::FKeyMenuEntry& entry : SOLMenuText::KEY_MENU_ENTRIES)
        {
            if (entry.BindingCount < 1 || entry.BindingCount > SOLMenuText::KEY_MENU_MAX_BINDINGS)
            {
                return false;
            }
            for (int32 slot = 0; slot < entry.BindingCount; ++slot)
            {
                if (entry.BindingIds[slot] == nullptr)
                {
                    return false;
                }
            }
        }
        return true;
    }
    static_assert(KeyMenuEntriesValid(),
        "SOLMenuText::KEY_MENU_ENTRIES: every entry names 1 to KEY_MENU_MAX_BINDINGS bindings, none of them null");

    //////////////////////////////////////////////////////////////////////////
    // Resets a layout in place: every rect invalid, every key at x 0 with the default fit
    void KeyMenuResetLayout(FSOLKeyMenuLayout& out)
    {
        out.Content = FBox2D(ForceInit);
        out.Card = FBox2D(ForceInit);
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            out.Caps[entry] = FBox2D(ForceInit);
            out.KeyCells[entry] = FBox2D(ForceInit);
            out.LabelCells[entry] = FBox2D(ForceInit);
            out.KeyTextX[entry] = 0.0;
            out.KeyFit[entry] = FSOLKeyMenuTextFit();
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a UI scale is a positive finite number
    bool KeyMenuIsValidScale(const float uiScale)
    {
        return uiScale > 0.0f && FMath::IsFinite(uiScale);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether a rect is valid and every corner coordinate is finite
    bool KeyMenuIsUsableBox(const FBox2D& box)
    {
        return box.bIsValid && FMath::IsFinite(box.Min.X) && FMath::IsFinite(box.Min.Y) && FMath::IsFinite(box.Max.X)
            && FMath::IsFinite(box.Max.Y);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether both coordinates of a cursor are finite
    bool KeyMenuIsFinitePoint(const FVector2D& point)
    {
        return FMath::IsFinite(point.X) && FMath::IsFinite(point.Y);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a native text width as used by the layout: the width when finite and positive, else 0
    double KeyMenuCleanWidth(const float widthPx)
    {
        return FMath::IsFinite(widthPx) && widthPx > 0.0f ? static_cast<double>(widthPx) : 0.0;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the card is open
bool FSOLKeyMenuState::IsOpen() const
{
    return mIsOpen;
}

//////////////////////////////////////////////////////////////////////////
// Opens a closed card and closes an open one
void FSOLKeyMenuState::Toggle()
{
    mIsOpen = !mIsOpen;
}

//////////////////////////////////////////////////////////////////////////
// Fills the card's texts from a key array: each entry's bindings' shown keys joined by its separator, its label, and
// the two orbit labels (every string overwritten, its buffer reused)
void SOLKeyMenu::BuildEntryTexts(const TArray<FString>& keys, FSOLKeyMenuTexts& out)
{
    for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
    {
        // The entry's key text: each binding's BindingDisplayName (an id that resolves to nothing reads as unbound;
        // the binding count and the used slots are checked at compile time by KeyMenuEntriesValid)
        const SOLMenuText::FKeyMenuEntry& def = SOLMenuText::KEY_MENU_ENTRIES[entry];
        FString& key = out.Keys[entry];
        key.Reset();
        for (int32 slot = 0; slot < def.BindingCount; ++slot)
        {
            if (slot > 0 && def.Separator != nullptr)
            {
                key += def.Separator;
            }
            const int32 binding = SOLKeyBindings::FindById(def.BindingIds[slot]);
            if (binding == INDEX_NONE)
            {
                key += SOLMenuText::KEY_UNBOUND;
                continue;
            }
            key += SOLKeyBindings::BindingDisplayName(binding, keys);
        }
        out.Labels[entry] = def.Label != nullptr ? def.Label : TEXT("");
    }
    out.OrbitsOn = SOLMenuText::KEY_MENU_ORBITS_ON;
    out.OrbitsOff = SOLMenuText::KEY_MENU_ORBITS_OFF;
}

//////////////////////////////////////////////////////////////////////////
// Returns the icon rect under the date card rect, or an invalid rect for an unusable date rect or UI scale
FBox2D SOLKeyMenu::IconRect(const FBox2D& dateCardRect, const float uiScale)
{
    if (!dateCardRect.bIsValid || !FMath::IsFinite(dateCardRect.Max.Y) || !KeyMenuIsValidScale(uiScale))
    {
        return FBox2D(ForceInit);
    }
    const double s = uiScale;
    const FVector2D min(SOL::HudGeometry::HUD_MARGIN_PX * s, dateCardRect.Max.Y + SOL::KeyMenu::ICON_GAP_PX * s);
    const double size = SOL::KeyMenu::ICON_SIZE_PX * s;
    return FBox2D(min, min + FVector2D(size, size));
}

//////////////////////////////////////////////////////////////////////////
// Returns the icon rect grown by the hover slack, or an invalid rect for an unusable icon rect or UI scale
FBox2D SOLKeyMenu::IconHitRect(const FBox2D& iconRect, const float uiScale)
{
    if (!KeyMenuIsUsableBox(iconRect) || !KeyMenuIsValidScale(uiScale))
    {
        return FBox2D(ForceInit);
    }
    return iconRect.ExpandBy(SOL::Interact::ICON_HIT_SLACK_PX * static_cast<double>(uiScale));
}

//////////////////////////////////////////////////////////////////////////
// Returns the card content's top-left below the icon, or (0, 0) for an unusable icon rect or UI scale
FVector2D SOLKeyMenu::CardContentOrigin(const FBox2D& iconRect, const float uiScale)
{
    if (!KeyMenuIsUsableBox(iconRect) || !KeyMenuIsValidScale(uiScale))
    {
        return FVector2D::ZeroVector;
    }
    const double s = uiScale;
    return FVector2D(SOL::HudGeometry::HUD_MARGIN_PX * s,
        iconRect.Max.Y + (SOL::KeyMenu::ICON_GAP_PX + SOL::Hologram::HUD_PANEL_PADDING_PX) * s);
}

//////////////////////////////////////////////////////////////////////////
// Computes the column-major grid: per column the caps sized by the widest default key, the labels after them, the
// rows under the title row; each key's fit and drawn left edge; the content and card rects (no snapping)
void SOLKeyMenu::ComputeLayout(const FBox2D& iconRect, const float uiScale, const FSOLKeyMenuWidths& widths,
    FSOLKeyMenuLayout& out)
{
    using namespace SOL::KeyMenu;
    if (!KeyMenuIsUsableBox(iconRect) || !KeyMenuIsValidScale(uiScale))
    {
        KeyMenuResetLayout(out);
        return;
    }
    const double s = uiScale;
    const FVector2D origin = CardContentOrigin(iconRect, uiScale);

    // Per column, in native UI px: the widest default key text (the key cell) and the widest label
    float keyCellPx[COLUMNS];
    double labelPx[COLUMNS];
    for (int32 column = 0; column < COLUMNS; ++column)
    {
        double widestKey = 0.0;
        double widestLabel = 0.0;
        for (int32 row = 0; row < ROWS; ++row)
        {
            const int32 entry = column * ROWS + row;
            widestKey = FMath::Max(widestKey, KeyMenuCleanWidth(widths.DefaultKeyPx[entry]));
            widestLabel = FMath::Max(widestLabel, KeyMenuCleanWidth(widths.LabelPx[entry]));
        }
        keyCellPx[column] = static_cast<float>(widestKey);
        labelPx[column] = widestLabel;
    }

    // Each column from its left edge (native UI px from the content left), each row from the title row down
    double columnLeftPx = 0.0;
    for (int32 column = 0; column < COLUMNS; ++column)
    {
        const double capPx = keyCellPx[column] + 2.0 * CAP_PAD_PX;
        const double columnPx = capPx + CAP_LABEL_GAP_PX + labelPx[column];
        const double left = origin.X + columnLeftPx * s;
        const double capRight = left + capPx * s;
        const double columnRight = left + columnPx * s;
        for (int32 row = 0; row < ROWS; ++row)
        {
            const int32 entry = column * ROWS + row;
            const double rowTop = origin.Y + (TITLE_ROW_PX + row * static_cast<double>(ROW_PX)) * s;
            const double capTop = rowTop + 0.5 * (ROW_PX - CAP_HEIGHT_PX) * s;
            const double capBottom = capTop + CAP_HEIGHT_PX * s;
            out.Caps[entry] = FBox2D(FVector2D(left, capTop), FVector2D(capRight, capBottom));
            out.KeyCells[entry] = FBox2D(FVector2D(left + CAP_PAD_PX * s, capTop),
                FVector2D(capRight - CAP_PAD_PX * s, capBottom));
            out.LabelCells[entry] = FBox2D(FVector2D(capRight + CAP_LABEL_GAP_PX * s, rowTop),
                FVector2D(columnRight, rowTop + ROW_PX * s));

            // The current key text: shrunk or clipped against the column's key cell; clipped text starts at the
            // cell's left, otherwise it is centred in the cap at its drawn width
            const FSOLKeyMenuTextFit fit = FitTextToCell(widths.KeyPx[entry], keyCellPx[column], widths.KeyFontPx);
            out.KeyFit[entry] = fit;
            out.KeyTextX[entry] = fit.bClipped ? out.KeyCells[entry].Min.X
                : 0.5 * (left + capRight) - 0.5 * KeyMenuCleanWidth(widths.KeyPx[entry]) * s * fit.Scale;
        }
        columnLeftPx += columnPx + COLUMN_GAP_PX;
    }

    // Content: the columns and the gaps between them, the title row and the rows; the card adds the panel padding
    const double contentWidthPx = columnLeftPx - COLUMN_GAP_PX;
    const double contentHeightPx = TITLE_ROW_PX + ROWS * static_cast<double>(ROW_PX);
    out.Content = FBox2D(origin, FVector2D(origin.X + contentWidthPx * s, origin.Y + contentHeightPx * s));
    out.Card = out.Content.ExpandBy(SOL::Hologram::HUD_PANEL_PADDING_PX * s);
}

//////////////////////////////////////////////////////////////////////////
// Returns how a key text fits its cell (D20): factor max(fit, floor), clipped when the plain fit is below the floor
FSOLKeyMenuTextFit SOLKeyMenu::FitTextToCell(const float textWidthPx, const float cellWidthPx,
    const float nativeFontPx)
{
    FSOLKeyMenuTextFit result;
    if (!FMath::IsFinite(textWidthPx) || textWidthPx <= 0.0f)
    {
        return result;
    }
    const double text = textWidthPx;
    const double cell = FMath::IsFinite(cellWidthPx) && cellWidthPx >= 0.0f ? static_cast<double>(cellWidthPx) : 0.0;

    // The smallest factor: the D20 minimum (screen px at the reference height, on the 720 px canvas) over the native
    // font height, never above 1 (a font already below the minimum is not enlarged)
    const double minLabelPx = static_cast<double>(SOL::KeyMenu::MIN_LABEL_PX_1080)
        * SOL::Hologram::HUD_REFERENCE_HEIGHT_PX / SOL::KeyMenu::MIN_LABEL_REFERENCE_HEIGHT_PX;
    const double floorFactor = FMath::IsFinite(nativeFontPx) && nativeFontPx > 0.0f
        ? FMath::Min(1.0, minLabelPx / nativeFontPx) : 1.0;
    const double fit = text <= cell ? 1.0 : cell / text;
    result.Scale = static_cast<float>(FMath::Max(fit, floorFactor));
    result.bClipped = fit < floorFactor;
    return result;
}

//////////////////////////////////////////////////////////////////////////
// Returns the key text's X for the glow text layer: a centred text moved left by the outline's draw shift
double SOLKeyMenu::KeyTextDrawX(const FSOLKeyMenuLayout& layout, const int32 entry, const float outlineShiftPx)
{
    if (entry < 0 || entry >= SOL::KeyMenu::ENTRY_COUNT)
    {
        return 0.0;
    }
    const double shift = FMath::IsFinite(outlineShiftPx) && outlineShiftPx > 0.0f ? outlineShiftPx : 0.0;
    return layout.KeyFit[entry].bClipped ? layout.KeyTextX[entry] : layout.KeyTextX[entry] - shift;
}

//////////////////////////////////////////////////////////////////////////
// Returns the key text's clip rect: its key cell when clipped at the floor (D20), the cell widened by the outline's
// draw shift on each side when shrunk (its outline ink kept, a rounding overflow cut), else none
FBox2D SOLKeyMenu::KeyTextClip(const FSOLKeyMenuLayout& layout, const int32 entry, const float outlineShiftPx)
{
    if (entry < 0 || entry >= SOL::KeyMenu::ENTRY_COUNT)
    {
        return FBox2D(ForceInit);
    }
    const FSOLKeyMenuTextFit& fit = layout.KeyFit[entry];
    if (fit.bClipped)
    {
        return layout.KeyCells[entry];
    }
    if (fit.Scale >= 1.0f)
    {
        return FBox2D(ForceInit);
    }
    const double shift = FMath::IsFinite(outlineShiftPx) && outlineShiftPx > 0.0f ? outlineShiftPx : 0.0;
    const FBox2D& cell = layout.KeyCells[entry];
    return FBox2D(FVector2D(cell.Min.X - shift, cell.Min.Y), FVector2D(cell.Max.X + shift, cell.Max.Y));
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a finite cursor is inside or on the icon's hit rect
bool SOLKeyMenu::IsInIconHit(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx)
{
    if (!KeyMenuIsFinitePoint(cursorPx))
    {
        return false;
    }
    const FBox2D hit = IconHitRect(rects.Icon, rects.UiScale);
    return hit.bIsValid && hit.IsInsideOrOn(cursorPx);
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a finite cursor is inside or on the (open) card rect
bool SOLKeyMenu::IsInCard(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx)
{
    return KeyMenuIsFinitePoint(cursorPx) && KeyMenuIsUsableBox(rects.Card) && rects.Card.IsInsideOrOn(cursorPx);
}

//////////////////////////////////////////////////////////////////////////
// Returns what a press lands on: the icon (hovered at the last update and in its hit rect) before the card
ESOLKeyMenuPress SOLKeyMenu::ClassifyPress(const FSOLKeyMenuRects& rects, const FVector2D& cursorPx,
    const bool bIconHoveredAtLastUpdate)
{
    if (bIconHoveredAtLastUpdate && IsInIconHit(rects, cursorPx))
    {
        return ESOLKeyMenuPress::Icon;
    }
    return IsInCard(rects, cursorPx) ? ESOLKeyMenuPress::Card : ESOLKeyMenuPress::None;
}

//////////////////////////////////////////////////////////////////////////
// Returns the icon's look: open (full lines, open fill, connector) over hover (full lines, hover fill) over idle
FSOLKeyMenuIconLook SOLKeyMenu::IconLook(const bool bHovered, const bool bOpen)
{
    FSOLKeyMenuIconLook look;
    if (bOpen)
    {
        look.State = ESOLKeyMenuIconState::Open;
        look.Intensity = 1.0f;
        look.Fill = SOL::KeyMenu::ICON_OPEN_FILL;
        look.bConnector = true;
    }
    else if (bHovered)
    {
        look.State = ESOLKeyMenuIconState::Hover;
        look.Intensity = 1.0f;
        look.Fill = SOL::KeyMenu::ICON_HOVER_FILL;
    }
    else
    {
        look.State = ESOLKeyMenuIconState::Idle;
        look.Intensity = SOL::KeyMenu::ICON_IDLE_INTENSITY;
    }
    return look;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether rects stamped at stampFrame were drawn this frame or the last (unsigned difference, wrap safe)
bool SOLKeyMenu::AreRectsFresh(const uint64 stampFrame, const uint64 nowFrame)
{
    return nowFrame - stampFrame <= 1;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a card drawn at lastDrawFrame (0 = never) runs on at nowFrame: drawn this frame or the one before
bool SOLKeyMenu::IsCardContinuous(const uint64 lastDrawFrame, const uint64 nowFrame)
{
    return lastDrawFrame != 0 && nowFrame <= lastDrawFrame + 1;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the key card's open cue plays: an open began, a toggle armed it and no frame gap came between
bool SOLKeyMenu::ShouldPlayOpenCue(const bool bOpened, const bool bArmed, const bool bContinuous)
{
    return bOpened && bArmed && bContinuous;
}

//////////////////////////////////////////////////////////////////////////
// Returns the orbit entry's live ON / OFF label, the table label for every other entry
ESOLKeyMenuLabel SOLKeyMenu::PickLabel(const int32 entry, const bool bOrbitLinesOn)
{
    if (entry != SOL::KeyMenu::ORBIT_ENTRY)
    {
        return ESOLKeyMenuLabel::Table;
    }
    return bOrbitLinesOn ? ESOLKeyMenuLabel::OrbitsOn : ESOLKeyMenuLabel::OrbitsOff;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a draw centre lies inside or on the open key card's rect (a rect without area hides nothing)
bool SOLKeyMenu::IsHiddenByCard(const FVector2D& drawCentre, const FBox2D& openCardRect)
{
    // The comparisons are false for a NaN centre, so it lies nowhere
    return openCardRect.bIsValid && openCardRect.Max.X > openCardRect.Min.X && openCardRect.Max.Y > openCardRect.Min.Y
        && drawCentre.X >= openCardRect.Min.X && drawCentre.X <= openCardRect.Max.X
        && drawCentre.Y >= openCardRect.Min.Y && drawCentre.Y <= openCardRect.Max.Y;
}

//////////////////////////////////////////////////////////////////////////
// Returns the icon's glow factor at a UI scale: the scale over the full-glow scale, floored and capped at 1
float SOLKeyMenu::IconGlowFactor(const float uiScale)
{
    using namespace SOL::KeyMenu;
    if (!FMath::IsFinite(uiScale) || uiScale <= 0.0f)
    {
        return 1.0f;
    }
    return FMath::Clamp(uiScale / ICON_GLOW_FULL_SCALE, ICON_GLOW_MIN_FACTOR, 1.0f);
}
