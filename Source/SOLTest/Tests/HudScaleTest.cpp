/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "UI/SOLHoloMenuMath.h"
#include "SOLConstants.h"

#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
    // The supported and stress viewport heights (device px) and their exact scales (SDD 8 Amendment 4)
    struct FHudScaleTestRow
    {
        float HeightPx;
        float Scale;
    };
    constexpr FHudScaleTestRow HUDSCALE_ROWS[] = {
        { 540.0f, 0.75f },
        { 720.0f, 1.0f },
        { 1080.0f, 1.5f },
        { 1440.0f, 2.0f },
        { 2160.0f, 3.0f },
        { 4320.0f, 6.0f },
    };

    // Sweep of whole-pixel heights checked against the plain division
    constexpr int32 HUDSCALE_SWEEP_MIN_PX = 1;
    constexpr int32 HUDSCALE_SWEEP_MAX_PX = 8640;

    // Heights past any old cap or floor (the old rule clamped to [1, 2])
    constexpr float HUDSCALE_TINY_PX = 1.0f;
    constexpr float HUDSCALE_HALF_PX = 360.0f;
    constexpr float HUDSCALE_HUGE_PX = 8640.0f;
    constexpr float HUDSCALE_HUGE_SCALE = 12.0f;
    constexpr float HUDSCALE_NEGATIVE_PX = -720.0f;

    // Every expected scale here is exact in float (a power-of-two multiple or the same division), so no tolerance
    constexpr float HUDSCALE_EXACT = 0.0f;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudScaleForHeightTest, "SOLTest.HudScale.ForHeight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The scale is exactly the height over 720 px: the supported heights, 540 px and 4320 px, and a whole-pixel sweep
bool FSOLHudScaleForHeightTest::RunTest(const FString& /*parameters*/)
{
    for (const FHudScaleTestRow& row : HUDSCALE_ROWS)
    {
        TestEqual(FString::Printf(TEXT("%.0f px reads %.2f"), row.HeightPx, row.Scale),
            SOLHoloMenu::UiScaleForHeight(row.HeightPx), row.Scale, HUDSCALE_EXACT);
    }

    // Every whole-pixel height gives the plain float division, bit for bit (no clamp, no rounding step)
    int32 mismatches = 0;
    int32 firstMismatchPx = INDEX_NONE;
    for (int32 heightPx = HUDSCALE_SWEEP_MIN_PX; heightPx <= HUDSCALE_SWEEP_MAX_PX; ++heightPx)
    {
        const float height = static_cast<float>(heightPx);
        if (SOLHoloMenu::UiScaleForHeight(height) != height / SOL::Hologram::HUD_REFERENCE_HEIGHT_PX)
        {
            firstMismatchPx = mismatches == 0 ? heightPx : firstMismatchPx;
            ++mismatches;
        }
    }
    TestEqual(FString::Printf(TEXT("whole-pixel sweep %d..%d px equals height / 720 (first mismatch %d)"),
        HUDSCALE_SWEEP_MIN_PX, HUDSCALE_SWEEP_MAX_PX, firstMismatchPx), mismatches, 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudScaleNoCapNoFloorTest, "SOLTest.HudScale.NoCapNoFloor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Strictly proportional: below 720 px the scale drops under 1, above 1440 px it passes 2, and doubling the height
// doubles the scale
bool FSOLHudScaleNoCapNoFloorTest::RunTest(const FString& /*parameters*/)
{
    TestEqual(TEXT("360 px reads 0.5 (no floor at 1)"), SOLHoloMenu::UiScaleForHeight(HUDSCALE_HALF_PX), 0.5f,
        HUDSCALE_EXACT);
    TestEqual(TEXT("1 px reads 1/720 (no floor at all)"), SOLHoloMenu::UiScaleForHeight(HUDSCALE_TINY_PX),
        HUDSCALE_TINY_PX / SOL::Hologram::HUD_REFERENCE_HEIGHT_PX, HUDSCALE_EXACT);
    TestTrue(TEXT("1 px stays positive"), SOLHoloMenu::UiScaleForHeight(HUDSCALE_TINY_PX) > 0.0f);
    TestEqual(TEXT("8640 px reads 12 (no cap at 2)"), SOLHoloMenu::UiScaleForHeight(HUDSCALE_HUGE_PX),
        HUDSCALE_HUGE_SCALE, HUDSCALE_EXACT);
    for (const FHudScaleTestRow& row : HUDSCALE_ROWS)
    {
        TestEqual(FString::Printf(TEXT("twice %.0f px reads twice its scale"), row.HeightPx),
            SOLHoloMenu::UiScaleForHeight(2.0f * row.HeightPx), 2.0f * SOLHoloMenu::UiScaleForHeight(row.HeightPx),
            HUDSCALE_EXACT);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudScaleInvalidTest, "SOLTest.HudScale.InvalidHeight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A height that is NaN, infinite, zero or negative (no viewport yet, a minimised window) reads the reference scale 1
bool FSOLHudScaleInvalidTest::RunTest(const FString& /*parameters*/)
{
    TestEqual(TEXT("NaN reads 1"), SOLHoloMenu::UiScaleForHeight(std::numeric_limits<float>::quiet_NaN()), 1.0f,
        HUDSCALE_EXACT);
    TestEqual(TEXT("+inf reads 1"), SOLHoloMenu::UiScaleForHeight(std::numeric_limits<float>::infinity()), 1.0f,
        HUDSCALE_EXACT);
    TestEqual(TEXT("-inf reads 1"), SOLHoloMenu::UiScaleForHeight(-std::numeric_limits<float>::infinity()), 1.0f,
        HUDSCALE_EXACT);
    TestEqual(TEXT("0 px reads 1"), SOLHoloMenu::UiScaleForHeight(0.0f), 1.0f, HUDSCALE_EXACT);
    TestEqual(TEXT("-0 px reads 1"), SOLHoloMenu::UiScaleForHeight(-0.0f), 1.0f, HUDSCALE_EXACT);
    TestEqual(TEXT("-720 px reads 1"), SOLHoloMenu::UiScaleForHeight(HUDSCALE_NEGATIVE_PX), 1.0f, HUDSCALE_EXACT);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
