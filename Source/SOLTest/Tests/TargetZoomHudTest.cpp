/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "SOLConstants.h"
#include "TargetZoom/SOLTargetZoomCapture.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "UI/SOLHoloFrameBuild.h"
#include "UI/SOLHoloMenuMath.h"
#include "UI/SOLRadarLayout.h"

#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Spec-first (issue #56 part 56g, written before the helpers' bodies, from SDD 56 4.2, 4.10 / Q3, user decision D2 and
// the plan's 56g draw rule): when the HUD panel is live, the "capture exists for the current key" flag of the capture
// actor, the card content whose frameless card is exactly the panel rect and (the 56g review fixes) the panel's
// frame-by-frame memory: when the draw-in replays, when the picture is drawn, and the backdrop under the picture.
// Helpers here carry a ZoomHud / ZOOM_HUD prefix so unity builds do not collide
namespace
{
    constexpr double ZOOM_HUD_PX_TOL = 1.0e-3;          // Card rect against the panel rect (float card maths)
    constexpr float ZOOM_HUD_ALPHA_TOL = 1.0e-6f;       // Backdrop alpha (float maths)
    constexpr int32 ZOOM_HUD_A_INDEX = 3;               // Target A: registry body 3, targeting candidate 0
    constexpr int32 ZOOM_HUD_A_CANDIDATE = 0;
    constexpr int32 ZOOM_HUD_B_INDEX = 12;              // Target B: NPC ship 12, targeting candidate 4
    constexpr int32 ZOOM_HUD_B_CANDIDATE = 4;

    //////////////////////////////////////////////////////////////////////////
    // Returns a panel target id for an object kind and index and a targeting candidate
    FSOLZoomPanelTargetId ZoomHudId(const ESOLObjectKind kind, const int32 index, const int32 candidate)
    {
        FSOLZoomPanelTargetId id;
        id.Object.Kind = kind;
        id.Object.Index = index;
        id.CandidateIndex = candidate;
        return id;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns target A, built anew on every call (as the HUD builds it each frame, whatever the pass plan)
    FSOLZoomPanelTargetId ZoomHudA()
    {
        return ZoomHudId(ESOLObjectKind::Body, ZOOM_HUD_A_INDEX, ZOOM_HUD_A_CANDIDATE);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns target B, built anew on every call
    FSOLZoomPanelTargetId ZoomHudB()
    {
        return ZoomHudId(ESOLObjectKind::Ship, ZOOM_HUD_B_INDEX, ZOOM_HUD_B_CANDIDATE);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a live frame after a drawn HUD frame (continuous), the frame visible, with the capture's state
    FSOLZoomPanelFrame ZoomHudLive(const FSOLZoomPanelTargetId& selected, const FSOLZoomPanelTargetId& held,
        const bool bCaptureShown, const bool bCaptureCurrent)
    {
        FSOLZoomPanelFrame frame;
        frame.bContinuous = true;
        frame.bLive = true;
        frame.bFrameVisible = true;
        frame.bCaptureShown = bCaptureShown;
        frame.bCaptureCurrent = bCaptureCurrent;
        frame.Selected = selected;
        frame.Held = held;
        return frame;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a not-live frame after a drawn HUD frame: nothing selected, the capture not answering, the render targets
    // holding held; bFrameVisible true while the frame draws out, false once it is closed
    FSOLZoomPanelFrame ZoomHudDrawOut(const FSOLZoomPanelTargetId& held, const bool bFrameVisible)
    {
        FSOLZoomPanelFrame frame;
        frame.bContinuous = true;
        frame.bLive = false;
        frame.bFrameVisible = bFrameVisible;
        frame.Held = held;
        return frame;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the frame with a gap in the HUD frames before it (map, menu, warp or HUD hidden last frame)
    FSOLZoomPanelFrame ZoomHudAfterGap(FSOLZoomPanelFrame frame)
    {
        frame.bContinuous = false;
        return frame;
    }

    //////////////////////////////////////////////////////////////////////////
    // Runs one HUD frame the HUD's way (StepPanelDrawIn, then StepPanelPicture) and asserts both results and what the
    // memory recorded: the drawn target (unset when not drawn), the selected target as the live one while live, and
    // that a live panel only ever draws the selected target's picture
    void ZoomHudStep(FAutomationTestBase& test, const FString& label, FSOLZoomPanelMemory& memory,
        const FSOLZoomPanelFrame& frame, const bool bWantDrawIn, const bool bWantPicture)
    {
        const bool bDrawIn = SOLTargetZoom::StepPanelDrawIn(memory, frame.bLive, frame.bContinuous, frame.Selected);
        const bool bPicture = SOLTargetZoom::StepPanelPicture(memory, frame);
        test.TestEqual(label + TEXT(": draw-in replays"), bDrawIn, bWantDrawIn);
        test.TestEqual(label + TEXT(": picture drawn"), bPicture, bWantPicture);
        if (bPicture)
        {
            test.TestTrue(label + TEXT(": memory records the drawn target"), memory.Picture == frame.Held);
        }
        else
        {
            test.TestFalse(label + TEXT(": memory records no picture"), memory.Picture.IsSet());
        }
        if (frame.bLive)
        {
            test.TestTrue(label + TEXT(": memory records the live target"), memory.LiveTarget == frame.Selected);
            if (bPicture)
            {
                test.TestTrue(label + TEXT(": a live panel draws only the selected target"),
                    memory.Picture == frame.Selected);
            }
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Runs StepPanelPicture once from a memory whose last drawn picture is lastPicture; returns whether it drew
    bool ZoomHudPictureFrom(const FSOLZoomPanelTargetId& lastPicture, const FSOLZoomPanelFrame& frame,
        FSOLZoomPanelMemory& outMemory)
    {
        outMemory = FSOLZoomPanelMemory();
        outMemory.LiveTarget = lastPicture;
        outMemory.Picture = lastPicture;
        return SOLTargetZoom::StepPanelPicture(outMemory, frame);
    }
}

//////////////////////////////////////////////////////////////////////////
// The panel is live only while the flight HUD draws, the map is closed, sol.TargetZoom is on and a target is selected.
// The HUD calls IsPanelLive only after its flight-view early returns (map open, menu, warp and HUD hidden return before
// it), so at the only call site bFlightHudDrawn is always true and bMapOpen always false. This test is honest contract
// coverage of the stated predicate; Q3 (hidden on the map, in menus, in the warp and with the HUD hidden) is enforced
// by the call site's position and covered by the HUD smoke, not by this test
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudLiveTest, "SOLTest.TargetZoomHud.PanelLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudLiveTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoom::IsPanelLive;
    TestTrue(TEXT("flight HUD, map closed, enabled, selected: live"), IsPanelLive(true, false, true, true));
    TestFalse(TEXT("flight HUD not drawn (menu, warp, HUD hidden): not live"), IsPanelLive(false, false, true, true));
    TestFalse(TEXT("map open: not live"), IsPanelLive(true, true, true, true));
    TestFalse(TEXT("sol.TargetZoom 0: not live"), IsPanelLive(true, false, false, true));
    TestFalse(TEXT("no target selected: not live"), IsPanelLive(true, false, true, false));

    // Every combination: live exactly when all four allow it
    int32 liveCount = 0;
    for (int32 bits = 0; bits < 16; ++bits)
    {
        const bool bHud = (bits & 1) != 0;
        const bool bMap = (bits & 2) != 0;
        const bool bOn = (bits & 4) != 0;
        const bool bSel = (bits & 8) != 0;
        const bool bLive = IsPanelLive(bHud, bMap, bOn, bSel);
        liveCount += bLive ? 1 : 0;
        TestEqual(FString::Printf(TEXT("combination %d"), bits), bLive, bHud && !bMap && bOn && bSel);
    }
    TestEqual(TEXT("one live combination of sixteen"), liveCount, 1);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// The capture actor's "a capture exists for the current key" flag: set by a capture, kept on a rate-limited frame of
// the same key, cleared when the key changed without a capture (and by the actor on release, no target and a degenerate
// render distance, which never reach this rule)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudCaptureCurrentTest, "SOLTest.TargetZoomHud.CaptureCurrent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudCaptureCurrentTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoomCapture::NextCaptureCurrent;
    TestTrue(TEXT("captured this frame: current (from none)"), NextCaptureCurrent(false, false, true));
    TestTrue(TEXT("captured on a forced frame: current"), NextCaptureCurrent(false, true, true));
    TestTrue(TEXT("captured, was current: current"), NextCaptureCurrent(true, false, true));
    TestTrue(TEXT("rate-limited frame, same key, was current: kept"), NextCaptureCurrent(true, false, false));
    TestFalse(TEXT("rate-limited frame, same key, none yet: still none"), NextCaptureCurrent(false, false, false));
    TestFalse(TEXT("key changed without a capture: the old picture is stale"), NextCaptureCurrent(true, true, false));

    // A sequence: first capture, rate-limited frames, a stale change, then the next capture
    bool bCurrent = NextCaptureCurrent(false, true, true);
    TestTrue(TEXT("sequence: first forced capture"), bCurrent);
    for (int32 frame = 0; frame < 3; ++frame)
    {
        bCurrent = NextCaptureCurrent(bCurrent, false, false);
    }
    TestTrue(TEXT("sequence: kept over rate-limited frames"), bCurrent);
    bCurrent = NextCaptureCurrent(bCurrent, true, false);
    TestFalse(TEXT("sequence: a change without a capture clears it"), bCurrent);
    bCurrent = NextCaptureCurrent(bCurrent, false, false);
    TestFalse(TEXT("sequence: stays clear until a capture"), bCurrent);
    bCurrent = NextCaptureCurrent(bCurrent, false, true);
    TestTrue(TEXT("sequence: the next capture sets it"), bCurrent);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// The card content whose frameless card (SOLHoloFrameBuild::CardRect, grown by HUD_PANEL_PADDING_PX x the UI scale) is
// exactly the panel rect, at the three supported canvases, at 4K (scale 3) and below 720 px (960x540, scale 0.75: the
// automatic scale has no floor, SDD 8 Amendment 4); too small or invalid gives invalid
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudCardContentTest, "SOLTest.TargetZoomHud.CardContent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudCardContentTest::RunTest(const FString& /*parameters*/)
{
    struct FZoomHudRow
    {
        double WidthPx;
        double HeightPx;
        double Scale;
    };
    const FZoomHudRow rows[] = { { 1280.0, 720.0, 1.0 }, { 1920.0, 1080.0, 1.5 }, { 2560.0, 1440.0, 2.0 },
        { 3840.0, 2160.0, 3.0 }, { 960.0, 540.0, 0.75 } };
    for (const FZoomHudRow& row : rows)
    {
        const FBox2D panel = SOLTargetZoom::PanelRect(row.WidthPx, row.HeightPx, row.Scale);
        const double padPx = SOL::Hologram::HUD_PANEL_PADDING_PX * SOLHoloMenu::UiScale(static_cast<float>(row.Scale));
        const FBox2D content = SOLTargetZoom::PanelCardContent(panel, padPx);
        const FString label = FString::Printf(TEXT("%gx%g at %g"), row.WidthPx, row.HeightPx, row.Scale);
        TestTrue(label + TEXT(": content valid"), content.bIsValid != 0);
        const FBox2f card = SOLHoloFrameBuild::CardRect(FBox2f(FVector2f(content.Min), FVector2f(content.Max)),
            static_cast<float>(row.Scale));
        TestNearlyEqual(label + TEXT(": card min x"), static_cast<double>(card.Min.X), panel.Min.X, ZOOM_HUD_PX_TOL);
        TestNearlyEqual(label + TEXT(": card min y"), static_cast<double>(card.Min.Y), panel.Min.Y, ZOOM_HUD_PX_TOL);
        TestNearlyEqual(label + TEXT(": card max x"), static_cast<double>(card.Max.X), panel.Max.X, ZOOM_HUD_PX_TOL);
        TestNearlyEqual(label + TEXT(": card max y"), static_cast<double>(card.Max.Y), panel.Max.Y, ZOOM_HUD_PX_TOL);
    }

    // A pad of half the side or more leaves nothing; an invalid panel, a negative or NaN pad give an invalid box
    const FBox2D square(FVector2D(0.0, 0.0), FVector2D(100.0, 100.0));
    TestTrue(TEXT("zero pad: the panel itself"), SOLTargetZoom::PanelCardContent(square, 0.0).Equals(square));
    TestTrue(TEXT("pad = half the side: invalid"), SOLTargetZoom::PanelCardContent(square, 50.0).bIsValid == 0);
    TestTrue(TEXT("negative pad: invalid"), SOLTargetZoom::PanelCardContent(square, -1.0).bIsValid == 0);
    TestTrue(TEXT("NaN pad: invalid"), SOLTargetZoom::PanelCardContent(square,
        std::numeric_limits<double>::quiet_NaN()).bIsValid == 0);
    TestTrue(TEXT("invalid panel: invalid"), SOLTargetZoom::PanelCardContent(FBox2D(ForceInit), 1.0).bIsValid == 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Part 56g-2b, written before PanelRect moved and before RectClearancePx had a body.) The clearance between two rects:
// the widest gap along x or y, 0 when touching, negative by the overlap depth, NaN for an invalid rect
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudRectClearanceTest, "SOLTest.TargetZoomHud.RectClearance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudRectClearanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoom::RectClearancePx;
    const FBox2D a(FVector2D(0.0, 0.0), FVector2D(10.0, 10.0));
    TestEqual(TEXT("5 px right of it"), RectClearancePx(a, FBox2D(FVector2D(15.0, 2.0), FVector2D(20.0, 8.0))), 5.0);
    TestEqual(TEXT("5 px left of it (order free)"), RectClearancePx(FBox2D(FVector2D(15.0, 2.0),
        FVector2D(20.0, 8.0)), a), 5.0);
    TestEqual(TEXT("3 px below it"), RectClearancePx(a, FBox2D(FVector2D(2.0, 13.0), FVector2D(8.0, 20.0))), 3.0);
    TestEqual(TEXT("diagonal: the wider gap (4 px in y, 2 px in x)"), RectClearancePx(a, FBox2D(FVector2D(12.0, 14.0),
        FVector2D(20.0, 20.0))), 4.0);
    TestEqual(TEXT("touching edges: 0"), RectClearancePx(a, FBox2D(FVector2D(10.0, 0.0), FVector2D(20.0, 10.0))), 0.0);
    TestEqual(TEXT("overlap 2 px in x (6 px in y): -2"), RectClearancePx(a, FBox2D(FVector2D(8.0, 4.0),
        FVector2D(20.0, 20.0))), -2.0);
    TestEqual(TEXT("0.5 px apart"), RectClearancePx(a, FBox2D(FVector2D(0.0, 10.5), FVector2D(10.0, 20.0))), 0.5);
    TestTrue(TEXT("invalid rect: NaN"), FMath::IsNaN(RectClearancePx(a, FBox2D(ForceInit))));
    TestTrue(TEXT("invalid rect first: NaN"), FMath::IsNaN(RectClearancePx(FBox2D(ForceInit), a)));
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Part 56g-2b, written before PanelRect moved; the info card rows updated by #61 part 61c, SDD 61 D8.) The panel
// directly above the radar clears every HUD card at the four supported canvases at s = H / 720, the five-line info
// card by at least 2 UI px, and the info card's rect starts 8 UI px under the TARGET card's. The cards' rects are
// content plus HUD_PANEL_PADDING_PX 8 s around text lines at the HUD's line pitches (Medium 20 s, Small
// HUD_LINE_SMALL_PX 16 s) whose last line is the engine small font's Canvas StrLen height as the zoom HUD smoke
// measured it (15 px at s = 1).
// Still re-typed here because the HUD keeps them file-local (UI/SOLFlightHud.cpp) or measures them: that font height,
// the Medium pitch (HUD_LINE_MEDIUM_PX) and the target card's width (HUD_TARGET_PANEL_WIDTH_PX 250). Only the smoke
// pins those to the real drawing; the x ranges here are the widest the cards can take
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudPanelClearanceTest, "SOLTest.TargetZoomHud.PanelClearance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudPanelClearanceTest::RunTest(const FString& /*parameters*/)
{
    constexpr double fontPx = 15.0;           // Small font StrLen height at s = 1 (smoke-measured, no constant)
    constexpr double mediumPitchPx = 20.0;    // The HUD's file-local HUD_LINE_MEDIUM_PX
    constexpr double targetWidthPx = 250.0;   // The HUD's file-local HUD_TARGET_PANEL_WIDTH_PX
    constexpr double smallPitchPx = static_cast<double>(SOL::HudGeometry::HUD_LINE_SMALL_PX);
    constexpr double minInfoClearanceUiPx = 2.0;   // The floor kept from part 56g-2b, when the info card sat at 120
                                                   // and nearly met the panel; at 75 (SDD 61 D8) with the panel gap
                                                   // back at 16 (D9) it clears by 46+ s, so the floor only guards a
                                                   // later move of either
    constexpr double padPx = static_cast<double>(SOL::Hologram::HUD_PANEL_PADDING_PX);
    constexpr double marginPx = static_cast<double>(SOL::HudGeometry::HUD_MARGIN_PX);
    // Canvas and the five-line info card's clearance in device px: the card ends at 182 s (content top 91 s, SDD 61
    // D8), the unsnapped panel top at 227.5 s, rounded down the screen to a whole pixel (227.5 / 341.25 / 455 / 682.5
    // to 228 / 342 / 455 / 683): 46 / 69 / 91 / 137 px (SDD 61 D9, panel gap 16)
    struct FZoomHudCanvasRow
    {
        double WidthPx;
        double HeightPx;
        double InfoClearancePx;
    };
    const FZoomHudCanvasRow rows[] = { { 1280.0, 720.0, 46.0 }, { 1920.0, 1080.0, 69.0 }, { 2560.0, 1440.0, 91.0 },
        { 3840.0, 2160.0, 137.0 } };
    for (const FZoomHudCanvasRow& row : rows)
    {
        const double w = row.WidthPx;
        const double h = row.HeightPx;
        const double s = static_cast<double>(SOLHoloMenu::UiScaleForHeight(static_cast<float>(h)));
        const FString label = FString::Printf(TEXT("%gx%g"), w, h);
        const FBox2D panel = SOLTargetZoom::PanelRect(w, h, s);
        TestTrue(label + TEXT(": panel valid"), panel.bIsValid != 0);
        TestEqual(label + TEXT(": full size (210 s)"), panel.GetSize().X, 210.0 * s, ZOOM_HUD_PX_TOL);

        // The radar's avoid box: one gap (16 s) below the panel, less up to 1.5 px or plus up to 0.5 px of snap
        const FBox2D radar = SOLRadar::ScreenLayout(static_cast<float>(w), static_cast<float>(h),
            static_cast<float>(s)).AvoidBox;
        const double radarClearancePx = SOLTargetZoom::RectClearancePx(panel, radar);
        TestTrue(FString::Printf(TEXT("%s: radar box clearance %g px = the gap less under 1.5 px or plus under 0.5"),
            *label, radarClearancePx), radarClearancePx < SOL::TargetZoom::PANEL_GAP_PX * s + 0.5
            && radarClearancePx > SOL::TargetZoom::PANEL_GAP_PX * s - 1.5);

        // The target card: x from W - (16 + 250) s, three lines from the top margin (Medium, Small, Small)
        const FBox2D target(FVector2D(w - (marginPx + targetWidthPx + padPx) * s, (marginPx - padPx) * s),
            FVector2D(w - marginPx * s, (marginPx + mediumPitchPx + smallPitchPx + fontPx + padPx) * s));
        TestTrue(label + TEXT(": target card clearance at least 152.5 s (the unrounded top 227.5 s less 75 s)"),
            SOLTargetZoom::RectClearancePx(panel, target) >= 152.5 * s - ZOOM_HUD_PX_TOL);

        // The info card with five lines (title Medium, four Small): x from W - (16 + 230) s, content top (16 + 75) s
        const double infoTopPx = marginPx + static_cast<double>(SOL::Interact::INFO_CARD_TOP_PX);
        const FBox2D info(FVector2D(w - (marginPx + static_cast<double>(SOL::Interact::INFO_CARD_WIDTH_PX) + padPx) * s,
            (infoTopPx - padPx) * s), FVector2D(w - marginPx * s,
            (infoTopPx + mediumPitchPx + 3.0 * smallPitchPx + fontPx + padPx) * s));
        const double infoClearancePx = SOLTargetZoom::RectClearancePx(panel, info);
        TestTrue(FString::Printf(TEXT("%s: five-line info card at least 2 UI px clear (%g UI px)"), *label,
            infoClearancePx / s), infoClearancePx >= minInfoClearanceUiPx * s - ZOOM_HUD_PX_TOL);
        TestEqual(label + TEXT(": five-line info card clearance"), infoClearancePx, row.InfoClearancePx,
            ZOOM_HUD_PX_TOL);

        // SDD 61 D8: the info card's rect top is 8 UI px under the TARGET card's rect bottom (75 s and 83 s)
        TestEqual(label + TEXT(": info card 8 s under the TARGET card"), info.Min.Y - target.Max.Y,
            SOL::Hologram::HUD_PANEL_PADDING_PX * s, ZOOM_HUD_PX_TOL);
        TestEqual(label + TEXT(": TARGET card rect bottom 75 s"), target.Max.Y, 75.0 * s, ZOOM_HUD_PX_TOL);
        TestEqual(label + TEXT(": info card rect top 83 s"), info.Min.Y, 83.0 * s, ZOOM_HUD_PX_TOL);
        TestEqual(label + TEXT(": five-line info card rect bottom 182 s"), info.Max.Y, 182.0 * s, ZOOM_HUD_PX_TOL);

        // The speed card at the bottom left, as drawn at 720p scaled: (8 s, H - 174 s)-(264 s, H - 9 s)
        const FBox2D speed(FVector2D(8.0 * s, h - 174.0 * s), FVector2D(264.0 * s, h - 9.0 * s));
        TestTrue(label + TEXT(": speed card far clear"), SOLTargetZoom::RectClearancePx(panel, speed) > 100.0 * s);

        // The reticle (arms out to 18 s from the centre)
        const double reticlePx = (SOL::HudGeometry::RETICLE_GAP_PX + SOL::HudGeometry::RETICLE_ARM_PX) * s;
        const FBox2D reticle(FVector2D(0.5 * w - reticlePx, 0.5 * h - reticlePx),
            FVector2D(0.5 * w + reticlePx, 0.5 * h + reticlePx));
        TestTrue(label + TEXT(": reticle far clear"), SOLTargetZoom::RectClearancePx(panel, reticle) > 100.0 * s);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) Target ids compare by object and candidate only; StepPanelDrawIn replays
// the draw-in when live after a gap, with no live target remembered, or on another target than the last live one;
// never when not live; a re-select of the same target (also during the draw-out) does not replay; a gap forgets the
// live target and the picture
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudDrawInStepTest, "SOLTest.TargetZoomHud.DrawInStep",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudDrawInStepTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoom::StepPanelDrawIn;
    const FSOLZoomPanelTargetId targetA = ZoomHudA();
    const FSOLZoomPanelTargetId targetB = ZoomHudB();
    const FSOLZoomPanelTargetId unset;

    // Ids: unset by default, set for any candidate, equal exactly when the object and the candidate match (nothing
    // else is in them, so crossing the split builds an equal id)
    TestFalse(TEXT("default id: unset"), unset.IsSet());
    TestTrue(TEXT("candidate 0: set"), ZoomHudId(ESOLObjectKind::Body, 0, 0).IsSet());
    TestTrue(TEXT("same object and candidate, built apart: equal"), ZoomHudA() == targetA);
    TestTrue(TEXT("same index, another kind: different"),
        ZoomHudId(ESOLObjectKind::Asteroid, ZOOM_HUD_A_INDEX, ZOOM_HUD_A_CANDIDATE) != targetA);
    TestTrue(TEXT("same object, another candidate: different"),
        ZoomHudId(ESOLObjectKind::Body, ZOOM_HUD_A_INDEX, ZOOM_HUD_A_CANDIDATE + 1) != targetA);
    TestTrue(TEXT("A and B differ"), targetA != targetB);

    // Live frames on continuous HUD frames
    FSOLZoomPanelMemory memory;
    TestTrue(TEXT("first live frame (nothing remembered): replays"), StepPanelDrawIn(memory, true, true, targetA));
    TestTrue(TEXT("first live frame: records A"), memory.LiveTarget == targetA);
    TestFalse(TEXT("same target, continuous: no replay"), StepPanelDrawIn(memory, true, true, targetA));
    TestFalse(TEXT("an equal id built anew (the split crossed): no replay"),
        StepPanelDrawIn(memory, true, true, ZoomHudA()));
    TestTrue(TEXT("another target: replays"), StepPanelDrawIn(memory, true, true, targetB));
    TestTrue(TEXT("another target: records B"), memory.LiveTarget == targetB);

    // Not live (the draw-out) keeps the live target, so a re-select of the same target reverses
    TestFalse(TEXT("not live: no replay"), StepPanelDrawIn(memory, false, true, unset));
    TestTrue(TEXT("not live: B kept"), memory.LiveTarget == targetB);
    TestFalse(TEXT("re-select of B during the draw-out: reverses, no replay"),
        StepPanelDrawIn(memory, true, true, targetB));
    TestFalse(TEXT("cleared again: no replay"), StepPanelDrawIn(memory, false, true, unset));
    TestTrue(TEXT("select of A during the draw-out: replays"), StepPanelDrawIn(memory, true, true, targetA));
    TestTrue(TEXT("select of A during the draw-out: records A"), memory.LiveTarget == targetA);

    // A live frame after a gap replays even on the same target, and forgets the picture
    memory.Picture = targetA;
    TestTrue(TEXT("live after a gap, same target: replays"), StepPanelDrawIn(memory, true, false, targetA));
    TestTrue(TEXT("live after a gap: records A"), memory.LiveTarget == targetA);
    TestFalse(TEXT("live after a gap: the picture forgotten"), memory.Picture.IsSet());

    // A not-live frame after a gap does not replay but forgets both, so the next live frame replays
    memory.Picture = targetA;
    TestFalse(TEXT("not live after a gap: no replay"), StepPanelDrawIn(memory, false, false, unset));
    TestFalse(TEXT("not live after a gap: the live target forgotten"), memory.LiveTarget.IsSet());
    TestFalse(TEXT("not live after a gap: the picture forgotten"), memory.Picture.IsSet());
    TestTrue(TEXT("then live on A (nothing remembered): replays"), StepPanelDrawIn(memory, true, true, targetA));

    // Not live never replays, from any memory and either continuity
    for (int32 bits = 0; bits < 4; ++bits)
    {
        FSOLZoomPanelMemory notLive;
        if ((bits & 1) != 0)
        {
            notLive.LiveTarget = targetB;
            notLive.Picture = targetB;
        }
        const bool bContinuous = (bits & 2) != 0;
        TestFalse(FString::Printf(TEXT("not live, case %d: no replay"), bits),
            StepPanelDrawIn(notLive, false, bContinuous, unset));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) StepPanelPicture rule by rule from a given last-drawn picture: never with
// the frame closed or after a gap; live with the capture answering only with a current capture; in the draw-out only
// when the render targets still hold the picture drawn last frame (the capture's state ignored); live with the capture
// not answering only when that picture is also the selected target. The memory records the drawn target, else unset
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudPictureStepTest, "SOLTest.TargetZoomHud.PictureStep",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudPictureStepTest::RunTest(const FString& /*parameters*/)
{
    const FSOLZoomPanelTargetId targetA = ZoomHudA();
    const FSOLZoomPanelTargetId targetB = ZoomHudB();
    const FSOLZoomPanelTargetId unset;
    FSOLZoomPanelMemory memory;

    // (1) The frame closed: never, and the memory is cleared
    TestFalse(TEXT("closed frame, A held and drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudDrawOut(targetA, false), memory));
    TestFalse(TEXT("closed frame: memory unset"), memory.Picture.IsSet());
    FSOLZoomPanelFrame closedLive = ZoomHudLive(targetA, targetA, true, true);
    closedLive.bFrameVisible = false;
    TestFalse(TEXT("frame not visible, even live with a current capture: no picture"),
        ZoomHudPictureFrom(targetA, closedLive, memory));

    // (1) A gap: never
    TestFalse(TEXT("gap, live with a current capture: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudAfterGap(ZoomHudLive(targetA, targetA, true, true)), memory));
    TestFalse(TEXT("gap, live, capture not answering, A held and drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudAfterGap(ZoomHudLive(targetA, targetA, false, false)), memory));
    TestFalse(TEXT("gap, draw-out, A held and drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudAfterGap(ZoomHudDrawOut(targetA, true)), memory));
    TestFalse(TEXT("gap: memory unset"), memory.Picture.IsSet());

    // (2) Live with the capture answering: exactly when the capture is current
    TestTrue(TEXT("live, current capture, nothing drawn last: picture"),
        ZoomHudPictureFrom(unset, ZoomHudLive(targetA, targetA, true, true), memory));
    TestTrue(TEXT("live, current capture: memory A"), memory.Picture == targetA);
    TestTrue(TEXT("live, current capture, A drawn last: picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetA, targetA, true, true), memory));
    TestTrue(TEXT("live, current capture of B, A drawn last: picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetB, targetB, true, true), memory));
    TestTrue(TEXT("live, current capture of B: memory B"), memory.Picture == targetB);
    TestFalse(TEXT("live, capture not current (degenerate distance), A held and drawn last: frame alone"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetA, targetA, true, false), memory));
    TestFalse(TEXT("live, capture not current: memory unset"), memory.Picture.IsSet());
    TestFalse(TEXT("live, B selected, not captured yet (A held, drawn last): frame alone"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetB, targetA, true, false), memory));
    TestFalse(TEXT("live, capture not current, nothing held: frame alone"),
        ZoomHudPictureFrom(unset, ZoomHudLive(targetA, unset, true, false), memory));

    // (3) The draw-out: only the picture drawn last frame, while the render targets still hold it
    TestTrue(TEXT("draw-out, A held and drawn last: picture"),
        ZoomHudPictureFrom(targetA, ZoomHudDrawOut(targetA, true), memory));
    TestTrue(TEXT("draw-out: memory A"), memory.Picture == targetA);
    TestFalse(TEXT("draw-out, B held, A drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudDrawOut(targetB, true), memory));
    TestFalse(TEXT("draw-out, A held, nothing drawn last: no picture"),
        ZoomHudPictureFrom(unset, ZoomHudDrawOut(targetA, true), memory));
    TestFalse(TEXT("draw-out, nothing held, nothing drawn last (unset == unset): no picture"),
        ZoomHudPictureFrom(unset, ZoomHudDrawOut(unset, true), memory));
    TestFalse(TEXT("draw-out, nothing held, A drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudDrawOut(unset, true), memory));
    FSOLZoomPanelFrame answeringDrawOut = ZoomHudDrawOut(targetA, true);
    answeringDrawOut.bCaptureShown = true;
    TestTrue(TEXT("draw-out with the capture still answering (not current), A held and drawn last: picture"),
        ZoomHudPictureFrom(targetA, answeringDrawOut, memory));

    // (4) Live, the capture not answering yet (a re-select during the draw-out)
    TestTrue(TEXT("re-select of A, A held and drawn last: picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetA, targetA, false, false), memory));
    TestTrue(TEXT("re-select of A: memory A"), memory.Picture == targetA);
    TestFalse(TEXT("select of B, A held and drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetB, targetA, false, false), memory));
    TestFalse(TEXT("select of B, B held, A drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetB, targetB, false, false), memory));
    TestFalse(TEXT("select of A, A held, nothing drawn last: no picture"),
        ZoomHudPictureFrom(unset, ZoomHudLive(targetA, targetA, false, false), memory));
    TestFalse(TEXT("select of A, A held, B drawn last: no picture"),
        ZoomHudPictureFrom(targetB, ZoomHudLive(targetA, targetA, false, false), memory));
    TestFalse(TEXT("select of A, nothing held, A drawn last: no picture"),
        ZoomHudPictureFrom(targetA, ZoomHudLive(targetA, unset, false, false), memory));
    TestFalse(TEXT("no picture: memory unset"), memory.Picture.IsSet());
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) HUD frames in sequence: first select (frame alone until the capture
// answers), steady open (a fresh equal id each frame, as when the plan crosses the split), a degenerate frame and back,
// then clear: the picture keeps drawing through the draw-out, stops when the frame closes and never comes back on a
// later not-live frame; a degenerate last live frame before a clear shows nothing in the draw-out
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudSelectClearSequenceTest, "SOLTest.TargetZoomHud.SequenceSelectClear",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudSelectClearSequenceTest::RunTest(const FString& /*parameters*/)
{
    const FSOLZoomPanelTargetId unset;
    FSOLZoomPanelMemory memory;

    // First select: the capture is requested during this draw and runs next frame
    ZoomHudStep(*this, TEXT("select A, capture not answering"), memory, ZoomHudLive(ZoomHudA(), unset, false, false),
        true, false);
    ZoomHudStep(*this, TEXT("capture answers with A"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
        false, true);

    // Steady open
    for (int32 frame = 0; frame < 3; ++frame)
    {
        ZoomHudStep(*this, FString::Printf(TEXT("steady frame %d"), frame), memory,
            ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true), false, true);
    }

    // A degenerate frame (capture answering, not current): the frame alone, then back
    ZoomHudStep(*this, TEXT("degenerate frame"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, false),
        false, false);
    ZoomHudStep(*this, TEXT("back from degenerate"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
        false, true);

    // Clear: the draw-out keeps the picture while the render targets hold A, the closed frame stops it
    ZoomHudStep(*this, TEXT("clear, draw-out frame 1"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
    ZoomHudStep(*this, TEXT("draw-out frame 2"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
    ZoomHudStep(*this, TEXT("frame closed"), memory, ZoomHudDrawOut(ZoomHudA(), false), false, false);
    ZoomHudStep(*this, TEXT("closed again"), memory, ZoomHudDrawOut(ZoomHudA(), false), false, false);
    ZoomHudStep(*this, TEXT("a later not-live visible frame, A still held"), memory, ZoomHudDrawOut(ZoomHudA(), true),
        false, false);

    // Re-select of A after the frame fully closed: per the contract no replay (live on the same target as the last live
    // one, continuous frames), and no picture until the capture answers (the closed frame cleared the picture)
    ZoomHudStep(*this, TEXT("re-select A after close, capture not answering"), memory,
        ZoomHudLive(ZoomHudA(), ZoomHudA(), false, false), false, false);
    ZoomHudStep(*this, TEXT("capture answers with A again"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
        false, true);

    // A degenerate last live frame, then clear: nothing to keep in the draw-out though A is held
    ZoomHudStep(*this, TEXT("degenerate before clear"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, false),
        false, false);
    ZoomHudStep(*this, TEXT("clear after degenerate, draw-out"), memory, ZoomHudDrawOut(ZoomHudA(), true),
        false, false);
    ZoomHudStep(*this, TEXT("draw-out continues"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, false);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) A target switch A -> B while live and continuous replays the draw-in and
// never draws A's picture once B is selected: B's picture appears on the very frame the capture answers with a current
// capture of B (the switch frame itself when it answers then); while B is not captured (capture not answering, or
// answering but not current) the frame is drawn alone; a clear before B is captured never shows A's held picture
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudSwitchSequenceTest, "SOLTest.TargetZoomHud.SequenceSwitch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudSwitchSequenceTest::RunTest(const FString& /*parameters*/)
{
    const FSOLZoomPanelTargetId unset;

    // The capture answers with B on the switch frame
    {
        FSOLZoomPanelMemory memory;
        ZoomHudStep(*this, TEXT("same-frame: select A"), memory, ZoomHudLive(ZoomHudA(), unset, false, false),
            true, false);
        ZoomHudStep(*this, TEXT("same-frame: A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
            false, true);
        ZoomHudStep(*this, TEXT("same-frame: switch to B, B captured on it"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudB(), true, true), true, true);
        ZoomHudStep(*this, TEXT("same-frame: B steady"), memory, ZoomHudLive(ZoomHudB(), ZoomHudB(), true, true),
            false, true);
    }

    // The capture is late: not answering on the switch frame, then answering but not current, then current
    {
        FSOLZoomPanelMemory memory;
        ZoomHudStep(*this, TEXT("late: select A"), memory, ZoomHudLive(ZoomHudA(), unset, false, false), true, false);
        ZoomHudStep(*this, TEXT("late: A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
            false, true);
        ZoomHudStep(*this, TEXT("late: switch to B, capture not answering, A held"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudA(), false, false), true, false);
        ZoomHudStep(*this, TEXT("late: B not captured yet, A held"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudA(), true, false), false, false);
        ZoomHudStep(*this, TEXT("late: B captured"), memory, ZoomHudLive(ZoomHudB(), ZoomHudB(), true, true),
            false, true);

        // Back to A, answering but not current on the switch frame (B held)
        ZoomHudStep(*this, TEXT("late: switch back to A, not current, B held"), memory,
            ZoomHudLive(ZoomHudA(), ZoomHudB(), true, false), true, false);
        ZoomHudStep(*this, TEXT("late: A captured again"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
            false, true);
    }

    // A switch to B not yet captured, then clear: A is still held, but its picture is never shown again
    {
        FSOLZoomPanelMemory memory;
        ZoomHudStep(*this, TEXT("clear-before-capture: select A"), memory,
            ZoomHudLive(ZoomHudA(), unset, false, false), true, false);
        ZoomHudStep(*this, TEXT("clear-before-capture: A captured"), memory,
            ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true), false, true);
        ZoomHudStep(*this, TEXT("clear-before-capture: switch to B, A held"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudA(), true, false), true, false);
        ZoomHudStep(*this, TEXT("clear-before-capture: clear, A held, draw-out 1"), memory,
            ZoomHudDrawOut(ZoomHudA(), true), false, false);
        ZoomHudStep(*this, TEXT("clear-before-capture: draw-out 2"), memory, ZoomHudDrawOut(ZoomHudA(), true),
            false, false);
        ZoomHudStep(*this, TEXT("clear-before-capture: closed"), memory, ZoomHudDrawOut(ZoomHudA(), false),
            false, false);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) Selecting during the draw-out: the same target reverses (no replay) and
// keeps its picture on the re-select frame though the capture is not answering yet; a different target replays and
// shows no picture until a current capture of it
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudReselectSequenceTest, "SOLTest.TargetZoomHud.SequenceReselect",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudReselectSequenceTest::RunTest(const FString& /*parameters*/)
{
    const FSOLZoomPanelTargetId unset;

    // The same target
    {
        FSOLZoomPanelMemory memory;
        ZoomHudStep(*this, TEXT("same: select A"), memory, ZoomHudLive(ZoomHudA(), unset, false, false), true, false);
        ZoomHudStep(*this, TEXT("same: A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
            false, true);
        ZoomHudStep(*this, TEXT("same: clear, draw-out 1"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
        ZoomHudStep(*this, TEXT("same: draw-out 2"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
        ZoomHudStep(*this, TEXT("same: re-select A, capture not answering"), memory,
            ZoomHudLive(ZoomHudA(), ZoomHudA(), false, false), false, true);
        ZoomHudStep(*this, TEXT("same: capture answers with A"), memory,
            ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true), false, true);
    }

    // A different target
    {
        FSOLZoomPanelMemory memory;
        ZoomHudStep(*this, TEXT("other: select A"), memory, ZoomHudLive(ZoomHudA(), unset, false, false), true, false);
        ZoomHudStep(*this, TEXT("other: A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
            false, true);
        ZoomHudStep(*this, TEXT("other: clear, draw-out 1"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
        ZoomHudStep(*this, TEXT("other: draw-out 2"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
        ZoomHudStep(*this, TEXT("other: select B, capture not answering, A held"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudA(), false, false), true, false);
        ZoomHudStep(*this, TEXT("other: B not captured yet, A held"), memory,
            ZoomHudLive(ZoomHudB(), ZoomHudA(), true, false), false, false);
        ZoomHudStep(*this, TEXT("other: B captured"), memory, ZoomHudLive(ZoomHudB(), ZoomHudB(), true, true),
            false, true);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) A gap in the HUD frames (map, menu, warp, HUD hidden) forgets everything:
// the first frame back replays the draw-in when live and draws no picture even if the render targets hold the
// selected target or the capture answers with a current one; a draw-out interrupted by a gap does not resume its
// picture; a draw-out with nothing held never draws
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudGapSequenceTest, "SOLTest.TargetZoomHud.SequenceGap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudGapSequenceTest::RunTest(const FString& /*parameters*/)
{
    const FSOLZoomPanelTargetId unset;
    FSOLZoomPanelMemory memory;
    ZoomHudStep(*this, TEXT("select A"), memory, ZoomHudLive(ZoomHudA(), unset, false, false), true, false);
    ZoomHudStep(*this, TEXT("A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true), false, true);

    // Back after a gap, the capture not answering though A is held and was drawn
    ZoomHudStep(*this, TEXT("gap, capture not answering, A held"), memory,
        ZoomHudAfterGap(ZoomHudLive(ZoomHudA(), ZoomHudA(), false, false)), true, false);
    ZoomHudStep(*this, TEXT("after the gap: A captured"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
        false, true);

    // Back after a gap with the capture answering and current: still no picture on that frame
    ZoomHudStep(*this, TEXT("gap, current capture of A"), memory,
        ZoomHudAfterGap(ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true)), true, false);
    ZoomHudStep(*this, TEXT("next frame: picture"), memory, ZoomHudLive(ZoomHudA(), ZoomHudA(), true, true),
        false, true);

    // A draw-out interrupted by a gap: no picture on the gap frame nor after it
    ZoomHudStep(*this, TEXT("clear, draw-out"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, true);
    ZoomHudStep(*this, TEXT("gap during the draw-out"), memory, ZoomHudAfterGap(ZoomHudDrawOut(ZoomHudA(), true)),
        false, false);
    ZoomHudStep(*this, TEXT("draw-out after the gap"), memory, ZoomHudDrawOut(ZoomHudA(), true), false, false);

    // The gap forgot the live target: selecting A again replays
    ZoomHudStep(*this, TEXT("select A after the forgotten draw-out"), memory,
        ZoomHudLive(ZoomHudA(), ZoomHudA(), false, false), true, false);

    // A draw-out with nothing held, from a fresh memory, never draws
    FSOLZoomPanelMemory fresh;
    ZoomHudStep(*this, TEXT("fresh draw-out, nothing held"), fresh, ZoomHudDrawOut(unset, true), false, false);
    ZoomHudStep(*this, TEXT("fresh draw-out again"), fresh, ZoomHudDrawOut(unset, true), false, false);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// (Spec-first: written by a separate test author from the header contract and SDD 56 4.2 / D2 before the bodies
// existed, issue #56 part 56g review fixes) The backing under the picture: backdrop x (1 - picture opacity), inputs
// clamped to [0, 1], NaN reading 0; the result is always in [0, 1]
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomHudBackdropAlphaTest, "SOLTest.TargetZoomHud.BackdropAlpha",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSOLTargetZoomHudBackdropAlphaTest::RunTest(const FString& /*parameters*/)
{
    using SOLTargetZoom::PanelBackdropAlpha;
    const float nanValue = std::numeric_limits<float>::quiet_NaN();
    const struct { float Backdrop; float Picture; float Want; const TCHAR* Name; } cases[] = {
        { 0.6f, 0.0f, 0.6f, TEXT("no picture: the backdrop") },
        { 0.6f, 1.0f, 0.0f, TEXT("opaque picture: no backdrop") },
        { 0.6f, 0.25f, 0.45f, TEXT("quarter picture: three quarters of the backdrop") },
        { 2.0f, 0.0f, 1.0f, TEXT("backdrop 2 clamps to 1") },
        { 0.5f, 2.0f, 0.0f, TEXT("picture 2 clamps to 1") },
        { 0.5f, -1.0f, 0.5f, TEXT("picture -1 clamps to 0") },
        { -0.5f, 0.0f, 0.0f, TEXT("backdrop -0.5 clamps to 0") },
        { nanValue, 0.0f, 0.0f, TEXT("NaN backdrop reads 0") },
        { 0.5f, nanValue, 0.5f, TEXT("NaN picture reads 0") },
        { nanValue, nanValue, 0.0f, TEXT("both NaN: 0") },
    };
    for (const auto& item : cases)
    {
        TestEqual(item.Name, PanelBackdropAlpha(item.Backdrop, item.Picture), item.Want, ZOOM_HUD_ALPHA_TOL);
    }

    // Any input, infinities included: a finite result in [0, 1]
    const float infValue = std::numeric_limits<float>::infinity();
    const float inputs[] = { -infValue, -1.0f, 0.0f, 0.3f, 1.0f, 5.0f, infValue, nanValue };
    for (const float backdrop : inputs)
    {
        for (const float picture : inputs)
        {
            const float alpha = PanelBackdropAlpha(backdrop, picture);
            TestTrue(FString::Printf(TEXT("(%g, %g) in [0, 1]"), backdrop, picture),
                !FMath::IsNaN(alpha) && alpha >= 0.0f && alpha <= 1.0f);
        }
    }
    return true;
}

#endif
