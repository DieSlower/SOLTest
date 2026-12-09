/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "UI/SOLHudShapeBatch.h"
#include "UI/SOLHudShapeMath.h"
#include "SOLConstants.h"

#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
    // Tolerances
    constexpr float HUDSHAPES_TOLERANCE = 1.0e-5f;          // Pure math values
    constexpr float HUDSHAPES_POS_TOLERANCE = 1.0e-3f;      // Pixel positions and local coordinates
    constexpr float HUDSHAPES_KIND_TOLERANCE = 1.0e-3f;     // Decoded size parameters

    // Shape geometry used by the distance tests
    constexpr float HUDSHAPES_LINE_HALF_LENGTH = 10.0f;
    constexpr float HUDSHAPES_LINE_HALF_WIDTH = 1.5f;
    constexpr float HUDSHAPES_ARC_RADIUS = 10.0f;
    constexpr float HUDSHAPES_ARC_HALF_WIDTH = 1.0f;
    constexpr float HUDSHAPES_PANEL_CORNER = 4.0f;

    // Jitter sweep: screen rows and ages
    constexpr int32 HUDSHAPES_JITTER_ROWS = 720;
    constexpr int32 HUDSHAPES_JITTER_AGES = 200;
    constexpr float HUDSHAPES_JITTER_MAX_AGE_S = 100.0f;
    constexpr double HUDSHAPES_JITTER_SMALL_SHARE = 0.1;    // "Visible" jitter: above this fraction of the max
    constexpr double HUDSHAPES_JITTER_MAX_SHARE = 0.2;      // At most this share of samples is visible
    constexpr double HUDSHAPES_JITTER_TEAR_SHARE = 0.25;    // At least one tear reaches this fraction of the max

    // Quad layout: 4 vertices and 6 indices per shape
    constexpr int32 HUDSHAPES_VERTS_PER_SHAPE = 4;
    constexpr int32 HUDSHAPES_INDICES_PER_SHAPE = 6;

    //////////////////////////////////////////////////////////////////////////
    // Returns the glow profile computed straight from the SOL::Hologram constants (the reference formula)
    float HudShapesReferenceGlow(const float distancePx)
    {
        using namespace SOL::Hologram;
        const double d = FMath::Max(0.0, static_cast<double>(distancePx));
        const double core = HUD_GLOW_CORE_WEIGHT * FMath::Exp(-HUD_GLOW_CORE_FALLOFF * FMath::Max(0.0, d - 0.5));
        const double halo = HUD_GLOW_HALO_WEIGHT * FMath::Exp(-FMath::Pow(HUD_GLOW_HALO_SCALE * d, HUD_GLOW_HALO_POWER));
        return static_cast<float>(core + halo);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a vertex's local-frame position (TexCoords[0..1])
    FVector2f HudShapesLocal(const FSlateVertex& vertex)
    {
        return FVector2f(vertex.TexCoords[0], vertex.TexCoords[1]);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a vertex's canvas-space position
    FVector2f HudShapesPos(const FSlateVertex& vertex)
    {
        return FVector2f(vertex.Position.X, vertex.Position.Y);
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that shape k's six indices are 4k + {0, 1, 2, 0, 2, 3}
    void HudShapesCheckIndices(FAutomationTestBase& test, const FSOLHudShapeBatch& batch, const int32 shapeIndex)
    {
        static constexpr int32 PATTERN[HUDSHAPES_INDICES_PER_SHAPE] = { 0, 1, 2, 0, 2, 3 };
        const TArray<SlateIndex>& indices = batch.GetIndices();
        const int32 first = shapeIndex * HUDSHAPES_INDICES_PER_SHAPE;
        if (!test.TestTrue(TEXT("index buffer holds the shape"), indices.Num() >= first + HUDSHAPES_INDICES_PER_SHAPE))
        {
            return;
        }
        for (int32 i = 0; i < HUDSHAPES_INDICES_PER_SHAPE; ++i)
        {
            test.TestEqual(FString::Printf(TEXT("shape %d index %d"), shapeIndex, i),
                static_cast<int32>(indices[first + i]), shapeIndex * HUDSHAPES_VERTS_PER_SHAPE + PATTERN[i]);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that every vertex of a shape carries the same size parameter, kind and size2, and the same colour
    void HudShapesCheckParams(FAutomationTestBase& test, const FSOLHudShapeBatch& batch, const int32 shapeIndex,
        const float expectedSize1, const ESOLHudShapeKind expectedKind, const float expectedSize2, const FColor& expectedRgb,
        const int32 expectedAlpha, const int32 alphaTolerance)
    {
        const TArray<FSlateVertex>& vertices = batch.GetVertices();
        const int32 first = shapeIndex * HUDSHAPES_VERTS_PER_SHAPE;
        if (!test.TestTrue(TEXT("vertex buffer holds the shape"), vertices.Num() >= first + HUDSHAPES_VERTS_PER_SHAPE))
        {
            return;
        }
        for (int32 v = 0; v < HUDSHAPES_VERTS_PER_SHAPE; ++v)
        {
            const FSlateVertex& vertex = vertices[first + v];
            const FString label = FString::Printf(TEXT("shape %d vertex %d"), shapeIndex, v);
            test.TestEqual(label + TEXT(": size1"), vertex.TexCoords[2], expectedSize1, HUDSHAPES_KIND_TOLERANCE);
            ESOLHudShapeKind kind = ESOLHudShapeKind::Line;
            float size2 = -1.0f;
            SOLHudShapeMath::DecodeKind(vertex.TexCoords[3], kind, size2);
            test.TestTrue(label + TEXT(": kind"), kind == expectedKind);
            test.TestEqual(label + TEXT(": size2"), size2, expectedSize2, HUDSHAPES_KIND_TOLERANCE);
            test.TestEqual(label + TEXT(": R"), static_cast<int32>(vertex.Color.R), static_cast<int32>(expectedRgb.R));
            test.TestEqual(label + TEXT(": G"), static_cast<int32>(vertex.Color.G), static_cast<int32>(expectedRgb.G));
            test.TestEqual(label + TEXT(": B"), static_cast<int32>(vertex.Color.B), static_cast<int32>(expectedRgb.B));
            test.TestTrue(label + TEXT(": alpha"), FMath::Abs(static_cast<int32>(vertex.Color.A) - expectedAlpha)
                <= alphaTolerance);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that a shape's four local positions are the four corners (+-extent.x, +-extent.y), one each
    void HudShapesCheckCorners(FAutomationTestBase& test, const FSOLHudShapeBatch& batch, const int32 shapeIndex,
        const FVector2f& extent)
    {
        const TArray<FSlateVertex>& vertices = batch.GetVertices();
        const int32 first = shapeIndex * HUDSHAPES_VERTS_PER_SHAPE;
        if (vertices.Num() < first + HUDSHAPES_VERTS_PER_SHAPE)
        {
            test.AddError(TEXT("vertex buffer does not hold the shape"));
            return;
        }
        bool bSeen[2][2] = { { false, false }, { false, false } };
        for (int32 v = 0; v < HUDSHAPES_VERTS_PER_SHAPE; ++v)
        {
            const FVector2f local = HudShapesLocal(vertices[first + v]);
            const FString label = FString::Printf(TEXT("shape %d vertex %d"), shapeIndex, v);
            test.TestEqual(label + TEXT(": |local.x| = extent.x"), FMath::Abs(local.X), extent.X,
                HUDSHAPES_POS_TOLERANCE);
            test.TestEqual(label + TEXT(": |local.y| = extent.y"), FMath::Abs(local.Y), extent.Y,
                HUDSHAPES_POS_TOLERANCE);
            bSeen[local.X > 0.0f ? 1 : 0][local.Y > 0.0f ? 1 : 0] = true;
        }
        test.TestTrue(FString::Printf(TEXT("shape %d covers all four corners"), shapeIndex),
            bSeen[0][0] && bSeen[0][1] && bSeen[1][0] && bSeen[1][1]);
    }
}

// --- SOLHudShapeMath ---

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesGlowProfileTest, "SOLTest.HudShapes.GlowProfile",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The glow is 1 at the core, clamps negative distances, matches LT's formula, never rises and fades out by the pad
bool FSOLHudShapesGlowProfileTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::GlowProfile;
    TestEqual(TEXT("core is 1"), GlowProfile(0.0f), 1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("negative clamps to the core"), GlowProfile(-5.0f), GlowProfile(0.0f), HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("inside the half-pixel core the core term is flat"), GlowProfile(0.5f), HudShapesReferenceGlow(0.5f),
        HUDSHAPES_TOLERANCE);

    // Exact values from the formula
    const float samples[] = { 0.25f, 1.0f, 3.0f, 10.0f, 20.0f };
    for (const float d : samples)
    {
        TestEqual(FString::Printf(TEXT("formula at %.2f px"), d), GlowProfile(d), HudShapesReferenceGlow(d),
            HUDSHAPES_TOLERANCE);
    }

    // Non-increasing outward, and nearly gone at the quad padding
    float previous = GlowProfile(0.0f);
    bool bNonIncreasing = true;
    for (float d = 0.05f; d <= SOL::Hologram::HUD_GLOW_PAD_PX; d += 0.05f)
    {
        const float value = GlowProfile(d);
        bNonIncreasing &= value <= previous + HUDSHAPES_TOLERANCE;
        previous = value;
    }
    TestTrue(TEXT("non-increasing in distance"), bNonIncreasing);
    TestTrue(TEXT("below 1% at the pad"), GlowProfile(SOL::Hologram::HUD_GLOW_PAD_PX) < 0.01f);
    TestTrue(TEXT("positive at the pad"), GlowProfile(SOL::Hologram::HUD_GLOW_PAD_PX) > 0.0f);
    return true;
}

// Issue #37 HUD glow scale (SDD 37 sections 4.1, 4.2), written against the SDD 37 section 5 contract (cases 9-12)
// before the production code. g is in reference units: g = 1 is the post-#31 glow, g = 0 no glow

namespace
{
    constexpr float HUDSHAPES_NAN = std::numeric_limits<float>::quiet_NaN();
    constexpr float HUDSHAPES_INF = std::numeric_limits<float>::infinity();

    // The sanitizer bound and the default level as floats (whatever their declared type)
    constexpr float HUDSHAPES_SCALE_MAX = static_cast<float>(SOL::Hologram::HUD_GLOW_SCALE_MAX);
    constexpr float HUDSHAPES_LEVEL = static_cast<float>(SOL::Hologram::HUD_GLOW_DEFAULT_LEVEL);

    // Glow scales sampled by the profile tests (the clamp bound included)
    constexpr float HUDSHAPES_GLOW_SCALES[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, HUDSHAPES_SCALE_MAX };

    //////////////////////////////////////////////////////////////////////////
    // Returns a glow scale sanitized per the contract (NaN -> 1, clamp to [0, HUD_GLOW_SCALE_MAX]), computed in the
    // test
    double HudShapesReferenceSanitize(const float glowScale)
    {
        if (FMath::IsNaN(glowScale))
        {
            return 1.0;
        }
        return FMath::Clamp(static_cast<double>(glowScale), 0.0, static_cast<double>(HUDSHAPES_SCALE_MAX));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the scaled glow profile computed straight from the SOL::Hologram constants (SDD 37 section 4.2)
    float HudShapesReferenceGlowAt(const float distancePx, const float glowScale)
    {
        using namespace SOL::Hologram;
        const double g = HudShapesReferenceSanitize(glowScale);
        const double d = FMath::Max(0.0, static_cast<double>(distancePx));
        const double haloWeight = HUD_GLOW_HALO_WEIGHT * g;
        const double coreWeight = 1.0 - haloWeight;
        const double coreFalloff = HUD_GLOW_CORE_FALLOFF / FMath::Max(g, HUD_GLOW_CORE_FALLOFF
            / static_cast<double>(HUD_GLOW_CORE_FALLOFF_MAX));
        const double core = coreWeight * FMath::Exp(-coreFalloff * FMath::Max(0.0, d - 0.5));
        const double halo = haloWeight * FMath::Exp(-FMath::Pow(HUD_GLOW_HALO_SCALE * d, HUD_GLOW_HALO_POWER));
        return static_cast<float>(core + halo);
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesGlowConstantsTest, "SOLTest.HudShapes.GlowScaleConstants",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The default level is below today's glow (D4), the reference core and halo weights sum to 1, the 0% falloff is
// sharper than the reference one, and the sanitizer bound is 2 in reference units
bool FSOLHudShapesGlowConstantsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOL::Hologram;
    TestTrue(TEXT("default level above 0"), HUDSHAPES_LEVEL > 0.0f);
    TestTrue(TEXT("default level below today's glow (D4)"), HUDSHAPES_LEVEL < 1.0f);
    TestEqual(TEXT("core weight + halo weight = 1"), static_cast<float>(HUD_GLOW_CORE_WEIGHT + HUD_GLOW_HALO_WEIGHT),
        1.0f, HUDSHAPES_TOLERANCE);
    TestTrue(TEXT("0% falloff sharper than the reference"),
        static_cast<double>(HUD_GLOW_CORE_FALLOFF_MAX) > static_cast<double>(HUD_GLOW_CORE_FALLOFF));
    TestEqual(TEXT("scale bound is 2"), HUDSHAPES_SCALE_MAX, 2.0f, HUDSHAPES_TOLERANCE);
    TestTrue(TEXT("every reachable scale (2 x level) is below the bound"),
        2.0f * HUDSHAPES_LEVEL < HUDSHAPES_SCALE_MAX);
    TestEqual(TEXT("material parameter name"), FString(SOL::HudShapeMaterialParams::GLOW_SCALE),
        FString(TEXT("GlowScale")));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesHudGlowScaleTest, "SOLTest.HudShapes.HudGlowScale",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// HudGlowScale maps the Settings value (sanitized like the model: NaN -> 1, clamp [0, 2]) to reference units,
// setting x HUD_GLOW_DEFAULT_LEVEL; SanitizeGlowScale maps NaN to 1 and clamps to [0, HUD_GLOW_SCALE_MAX]
bool FSOLHudShapesHudGlowScaleTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLHudShapeMath;
    const float level = HUDSHAPES_LEVEL;

    // The settings mapping
    TestEqual(TEXT("100% is the default level"), HudGlowScale(1.0f), level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("0% is no glow"), HudGlowScale(0.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("200% is twice the level"), HudGlowScale(2.0f), 2.0f * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("60% is 0.6 x the level"), HudGlowScale(0.6f), 0.6f * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("140% is 1.4 x the level"), HudGlowScale(1.4f), 1.4f * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("one step is 0.05 x the level"), HudGlowScale(SOL::Settings::HUD_GLOW_STEP),
        SOL::Settings::HUD_GLOW_STEP * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("below the range clamps to 0"), HudGlowScale(-1.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("above the range clamps to 200%"), HudGlowScale(5.0f), 2.0f * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("NaN reads as 100%"), HudGlowScale(HUDSHAPES_NAN), level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("+inf reads as 200%"), HudGlowScale(HUDSHAPES_INF), 2.0f * level, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("-inf reads as 0%"), HudGlowScale(-HUDSHAPES_INF), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the settings default maps to the level"), HudGlowScale(SOL::Settings::HUD_GLOW_DEFAULT), level,
        HUDSHAPES_TOLERANCE);

    // Non-decreasing across the slider's positions
    float previous = HudGlowScale(SOL::Settings::HUD_GLOW_MIN);
    bool bNonDecreasing = true;
    for (int32 position = 1; position <= 40; ++position)
    {
        const float value = HudGlowScale(SOL::Settings::HUD_GLOW_MIN + position * SOL::Settings::HUD_GLOW_STEP);
        bNonDecreasing &= value >= previous - HUDSHAPES_TOLERANCE;
        previous = value;
    }
    TestTrue(TEXT("non-decreasing across the slider"), bNonDecreasing);

    // The sanitizer, in reference units
    TestEqual(TEXT("sanitize 1"), SanitizeGlowScale(1.0f), 1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize 0"), SanitizeGlowScale(0.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize 0.3"), SanitizeGlowScale(0.3f), 0.3f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize NaN -> 1"), SanitizeGlowScale(HUDSHAPES_NAN), 1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize -2 -> 0"), SanitizeGlowScale(-2.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize 9 -> the bound"), SanitizeGlowScale(9.0f), HUDSHAPES_SCALE_MAX, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize +inf -> the bound"), SanitizeGlowScale(HUDSHAPES_INF), HUDSHAPES_SCALE_MAX,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("sanitize -inf -> 0"), SanitizeGlowScale(-HUDSHAPES_INF), 0.0f, HUDSHAPES_TOLERANCE);

    // Every reachable HudGlowScale value passes the sanitizer unchanged
    const float settings[] = { 0.0f, 0.05f, 0.6f, 1.0f, 1.4f, 2.0f };
    for (const float setting : settings)
    {
        const float scale = HudGlowScale(setting);
        TestEqual(FString::Printf(TEXT("setting %.2f passes the sanitizer"), setting), SanitizeGlowScale(scale), scale,
            HUDSHAPES_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesGlowKnobsTest, "SOLTest.HudShapes.GlowKnobs",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The halo weight scales with g, the core weight keeps the core peak at 1, the core falloff widens the skirt with g
// (capped at HUD_GLOW_CORE_FALLOFF_MAX at 0), g = 1 is the reference, and a bad g is sanitized first
bool FSOLHudShapesGlowKnobsTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLHudShapeMath;
    using namespace SOL::Hologram;
    const float haloRef = static_cast<float>(HUD_GLOW_HALO_WEIGHT);
    const float falloffRef = static_cast<float>(HUD_GLOW_CORE_FALLOFF);
    const float falloffMax = static_cast<float>(HUD_GLOW_CORE_FALLOFF_MAX);

    // The reference at g = 1 and the crisp core at g = 0
    TestEqual(TEXT("halo weight at 1 is the reference"), GlowHaloWeight(1.0f), haloRef, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("core weight at 1 is the reference"), GlowCoreWeight(1.0f),
        static_cast<float>(HUD_GLOW_CORE_WEIGHT), HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("falloff at 1 is the reference"), GlowCoreFalloff(1.0f), falloffRef, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("halo weight at 0 is 0"), GlowHaloWeight(0.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("core weight at 0 is 1"), GlowCoreWeight(0.0f), 1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("falloff at 0 is the cap"), GlowCoreFalloff(0.0f), falloffMax, HUDSHAPES_TOLERANCE);

    // The formulas at every sampled scale, and the falloff never rises with g
    float previousFalloff = GlowCoreFalloff(0.0f);
    for (const float g : HUDSHAPES_GLOW_SCALES)
    {
        const FString label = FString::Printf(TEXT("g %.2f"), g);
        const float expectedFalloff = static_cast<float>(HUD_GLOW_CORE_FALLOFF / FMath::Max(static_cast<double>(g),
            HUD_GLOW_CORE_FALLOFF / static_cast<double>(HUD_GLOW_CORE_FALLOFF_MAX)));
        TestEqual(label + TEXT(": halo weight"), GlowHaloWeight(g), haloRef * g, HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": core weight"), GlowCoreWeight(g), 1.0f - GlowHaloWeight(g), HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": falloff"), GlowCoreFalloff(g), expectedFalloff, HUDSHAPES_TOLERANCE);
        TestTrue(label + TEXT(": falloff non-increasing in g"), GlowCoreFalloff(g) <= previousFalloff
            + HUDSHAPES_TOLERANCE);
        TestTrue(label + TEXT(": falloff within [reference / bound, cap]"), GlowCoreFalloff(g) <= falloffMax
            + HUDSHAPES_TOLERANCE && GlowCoreFalloff(g) > 0.0f);
        previousFalloff = GlowCoreFalloff(g);
    }

    // A fine sweep: the falloff is non-increasing over the whole range
    bool bNonIncreasing = true;
    previousFalloff = GlowCoreFalloff(0.0f);
    for (float g = 0.01f; g <= HUDSHAPES_SCALE_MAX; g += 0.01f)
    {
        const float value = GlowCoreFalloff(g);
        bNonIncreasing &= value <= previousFalloff + HUDSHAPES_TOLERANCE;
        previousFalloff = value;
    }
    TestTrue(TEXT("falloff non-increasing over [0, bound]"), bNonIncreasing);

    // A bad g behaves as its sanitized value: negative as 0, NaN as 1, past the bound as the bound
    TestEqual(TEXT("negative halo weight as 0"), GlowHaloWeight(-1.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("negative core weight as 0"), GlowCoreWeight(-1.0f), 1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("negative falloff as 0"), GlowCoreFalloff(-1.0f), falloffMax, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("NaN halo weight as 1"), GlowHaloWeight(HUDSHAPES_NAN), haloRef, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("NaN core weight as 1"), GlowCoreWeight(HUDSHAPES_NAN), static_cast<float>(HUD_GLOW_CORE_WEIGHT),
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("NaN falloff as 1"), GlowCoreFalloff(HUDSHAPES_NAN), falloffRef, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("9 halo weight as the bound"), GlowHaloWeight(9.0f), haloRef * HUDSHAPES_SCALE_MAX,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("9 falloff as the bound"), GlowCoreFalloff(9.0f), GlowCoreFalloff(HUDSHAPES_SCALE_MAX),
        HUDSHAPES_TOLERANCE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesScaledGlowProfileTest, "SOLTest.HudShapes.ScaledGlowProfile",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// GlowProfile(d, g) is the reference profile at g = 1, peaks at 1 for every g, is a crisp core at g = 0, grows with g
// outside the core, falls with d to below 1% at the pad, and matches the closed form of SDD 37 section 4.2
bool FSOLHudShapesScaledGlowProfileTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::GlowProfile;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;

    // g = 1 is today's profile, bit for bit within the tolerance
    const float referenceSamples[] = { 0.0f, 0.25f, 0.5f, 1.0f, 3.0f, 10.0f, 20.0f, 32.0f };
    for (const float d : referenceSamples)
    {
        TestEqual(FString::Printf(TEXT("g 1 is the reference at %.2f px"), d), GlowProfile(d, 1.0f), GlowProfile(d),
            HUDSHAPES_TOLERANCE);
    }

    // The core pixel is 1 at every scale, and a negative distance clamps to it
    const float peakScales[] = { 0.0f, 0.25f, 0.5f, 1.0f, HUDSHAPES_SCALE_MAX };
    for (const float g : peakScales)
    {
        const FString label = FString::Printf(TEXT("g %.2f"), g);
        TestEqual(label + TEXT(": core is 1"), GlowProfile(0.0f, g), 1.0f, HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": negative clamps to the core"), GlowProfile(-5.0f, g), GlowProfile(0.0f, g),
            HUDSHAPES_TOLERANCE);
    }

    // 0% leaves a crisp core with no glow (D4)
    TestEqual(TEXT("g 0: flat inside the half-pixel core"), GlowProfile(0.5f, 0.0f), 1.0f, HUDSHAPES_TOLERANCE);
    TestTrue(TEXT("g 0: below 1% at 1.5 px"), GlowProfile(1.5f, 0.0f) < 0.01f);

    // Outside the core the glow never drops as g grows
    const float outsideSamples[] = { 1.0f, 3.0f, 10.0f };
    for (const float d : outsideSamples)
    {
        float previous = GlowProfile(d, HUDSHAPES_GLOW_SCALES[0]);
        bool bNonDecreasing = true;
        for (const float g : HUDSHAPES_GLOW_SCALES)
        {
            const float value = GlowProfile(d, g);
            bNonDecreasing &= value >= previous - HUDSHAPES_TOLERANCE;
            previous = value;
        }
        TestTrue(FString::Printf(TEXT("non-decreasing in g at %.0f px"), d), bNonDecreasing);
    }

    // For every sampled scale: the closed form, non-increasing outward, nearly gone at the pad
    for (const float g : HUDSHAPES_GLOW_SCALES)
    {
        const FString label = FString::Printf(TEXT("g %.2f"), g);
        const float formulaSamples[] = { 0.0f, 0.25f, 0.5f, 1.0f, 1.5f, 3.0f, 10.0f, 20.0f, pad };
        for (const float d : formulaSamples)
        {
            TestEqual(label + FString::Printf(TEXT(": formula at %.2f px"), d), GlowProfile(d, g),
                HudShapesReferenceGlowAt(d, g), HUDSHAPES_TOLERANCE);
        }
        float previous = GlowProfile(0.0f, g);
        bool bNonIncreasing = true;
        for (float d = 0.05f; d <= pad; d += 0.05f)
        {
            const float value = GlowProfile(d, g);
            bNonIncreasing &= value <= previous + HUDSHAPES_TOLERANCE;
            previous = value;
        }
        TestTrue(label + TEXT(": non-increasing in distance"), bNonIncreasing);
        TestTrue(label + TEXT(": below 1% at the pad"), GlowProfile(pad, g) < 0.01f);
        TestTrue(label + TEXT(": never negative at the pad"), GlowProfile(pad, g) >= 0.0f);
    }

    // A bad g behaves as its sanitized value
    const float badSamples[] = { 0.0f, 1.0f, 3.0f, 10.0f };
    for (const float d : badSamples)
    {
        TestEqual(FString::Printf(TEXT("NaN as 1 at %.0f px"), d), GlowProfile(d, HUDSHAPES_NAN), GlowProfile(d, 1.0f),
            HUDSHAPES_TOLERANCE);
        TestEqual(FString::Printf(TEXT("negative as 0 at %.0f px"), d), GlowProfile(d, -2.0f), GlowProfile(d, 0.0f),
            HUDSHAPES_TOLERANCE);
        TestEqual(FString::Printf(TEXT("9 as the bound at %.0f px"), d), GlowProfile(d, 9.0f),
            GlowProfile(d, HUDSHAPES_SCALE_MAX), HUDSHAPES_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesTextGlowAlphaTest, "SOLTest.HudShapes.TextGlowAlpha",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The glow text's outline alpha is HUD_TEXT_GLOW_ALPHA x the sanitized g, clamped to [0, 1]: the reference at 1, none
// at 0 (the outline is dropped), NaN as 1, and never decreasing in g
bool FSOLHudShapesTextGlowAlphaTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::TextGlowAlpha;
    using SOL::Hologram::HUD_TEXT_GLOW_ALPHA;
    TestEqual(TEXT("1 is the reference"), TextGlowAlpha(1.0f), HUD_TEXT_GLOW_ALPHA, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("1 is 0.18"), TextGlowAlpha(1.0f), 0.18f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("0 is none"), TextGlowAlpha(0.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("NaN as 1"), TextGlowAlpha(HUDSHAPES_NAN), TextGlowAlpha(1.0f), HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("negative as 0"), TextGlowAlpha(-1.0f), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the default level"), TextGlowAlpha(HUDSHAPES_LEVEL), HUD_TEXT_GLOW_ALPHA * HUDSHAPES_LEVEL,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("past the bound as the bound"), TextGlowAlpha(9.0f),
        FMath::Clamp(HUD_TEXT_GLOW_ALPHA * HUDSHAPES_SCALE_MAX, 0.0f, 1.0f), HUDSHAPES_TOLERANCE);

    // The formula at every sampled scale, inside [0, 1] and non-decreasing
    float previous = TextGlowAlpha(0.0f);
    for (const float g : HUDSHAPES_GLOW_SCALES)
    {
        const FString label = FString::Printf(TEXT("g %.2f"), g);
        const float value = TextGlowAlpha(g);
        TestEqual(label + TEXT(": formula"), value, FMath::Clamp(HUD_TEXT_GLOW_ALPHA * g, 0.0f, 1.0f),
            HUDSHAPES_TOLERANCE);
        TestTrue(label + TEXT(": in [0, 1]"), value >= 0.0f && value <= 1.0f);
        TestTrue(label + TEXT(": non-decreasing"), value >= previous - HUDSHAPES_TOLERANCE);
        previous = value;
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesLineDistanceTest, "SOLTest.HudShapes.LineDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The capsule distance is negative inside, measured from the segment beside it and from the end point past its end
bool FSOLHudShapesLineDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::LineDistancePx;
    constexpr float L = HUDSHAPES_LINE_HALF_LENGTH;
    constexpr float w = HUDSHAPES_LINE_HALF_WIDTH;
    TestEqual(TEXT("centre is -w"), LineDistancePx(FVector2f(0.0f, 0.0f), L, w), -w, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("beside the middle"), LineDistancePx(FVector2f(0.0f, 5.0f), L, w), 5.0f - w, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("below the middle"), LineDistancePx(FVector2f(0.0f, -5.0f), L, w), 5.0f - w, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("beside, along the segment"), LineDistancePx(FVector2f(L - 1.0f, 5.0f), L, w), 5.0f - w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("past the +X end (3-4-5)"), LineDistancePx(FVector2f(L + 3.0f, 4.0f), L, w), 5.0f - w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("past the -X end (3-4-5)"), LineDistancePx(FVector2f(-L - 3.0f, -4.0f), L, w), 5.0f - w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("on the end point"), LineDistancePx(FVector2f(L, 0.0f), L, w), -w, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("zero length is a disc"), LineDistancePx(FVector2f(3.0f, 4.0f), 0.0f, w), 5.0f - w,
        HUDSHAPES_TOLERANCE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesArcDistanceTest, "SOLTest.HudShapes.ArcDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The arc is centred on +Y, symmetric in X, measured from its end caps outside its aperture; pi is the full ring
bool FSOLHudShapesArcDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::ArcDistancePx;
    constexpr float R = HUDSHAPES_ARC_RADIUS;
    constexpr float w = HUDSHAPES_ARC_HALF_WIDTH;
    const float halfPi = UE_PI * 0.5f;

    // Half aperture pi/2: the upper half ring, its caps at (+-R, 0)
    TestEqual(TEXT("top of the arc"), ArcDistancePx(FVector2f(0.0f, R), R, w, halfPi), -w, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("bottom is measured from the cap"), ArcDistancePx(FVector2f(0.0f, -R), R, w, halfPi),
        R * UE_SQRT_2 - w, HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("outside the top"), ArcDistancePx(FVector2f(0.0f, R + 4.0f), R, w, halfPi), 4.0f - w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("inside the ring at the top"), ArcDistancePx(FVector2f(0.0f, R - 3.0f), R, w, halfPi), 3.0f - w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("below the +X cap"), ArcDistancePx(FVector2f(R, -5.0f), R, w, halfPi), 5.0f - w,
        HUDSHAPES_POS_TOLERANCE);

    // Symmetric in X
    const FVector2f probes[] = { FVector2f(3.0f, 7.0f), FVector2f(8.0f, -2.0f), FVector2f(12.0f, 1.0f),
        FVector2f(4.0f, -11.0f) };
    for (const FVector2f& p : probes)
    {
        TestEqual(FString::Printf(TEXT("symmetric at (%.0f, %.0f)"), p.X, p.Y), ArcDistancePx(p, R, w, halfPi),
            ArcDistancePx(FVector2f(-p.X, p.Y), R, w, halfPi), HUDSHAPES_TOLERANCE);
    }

    // Half aperture pi: the full ring, |length(p) - R| - w everywhere (including the bottom and the X = 0 column)
    const FVector2f ringProbes[] = { FVector2f(0.0f, R), FVector2f(0.0f, -R), FVector2f(0.0f, -R - 4.0f),
        FVector2f(0.0f, 2.0f), FVector2f(6.0f, -8.0f), FVector2f(-6.0f, -8.0f), FVector2f(15.0f, 0.0f),
        FVector2f(-1.0f, -3.0f), FVector2f(0.0f, 0.0f) };
    for (const FVector2f& p : ringProbes)
    {
        const float expected = FMath::Abs(p.Size() - R) - w;
        TestEqual(FString::Printf(TEXT("full ring at (%.0f, %.0f)"), p.X, p.Y), ArcDistancePx(p, R, w, UE_PI),
            expected, HUDSHAPES_POS_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesPanelDistanceTest, "SOLTest.HudShapes.PanelDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The rounded box is -min(half) at its centre, 0 on its edge midpoints, positive outside and rounded at the corners
bool FSOLHudShapesPanelDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::PanelDistancePx;
    const FVector2f half(20.0f, 10.0f);
    constexpr float r = HUDSHAPES_PANEL_CORNER;
    TestEqual(TEXT("centre is -min(half)"), PanelDistancePx(FVector2f::ZeroVector, half, r), -10.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("right edge midpoint"), PanelDistancePx(FVector2f(half.X, 0.0f), half, r), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("top edge midpoint"), PanelDistancePx(FVector2f(0.0f, -half.Y), half, r), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("3 px outside along X"), PanelDistancePx(FVector2f(half.X + 3.0f, 0.0f), half, r), 3.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("3 px outside along -X"), PanelDistancePx(FVector2f(-half.X - 3.0f, 0.0f), half, r), 3.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("2 px inside along Y"), PanelDistancePx(FVector2f(0.0f, half.Y - 2.0f), half, r), -2.0f,
        HUDSHAPES_TOLERANCE);

    // The sharp corner lies outside the rounded one: sqrt(2) r - r
    TestEqual(TEXT("sharp corner is outside"), PanelDistancePx(half, half, r), r * UE_SQRT_2 - r,
        HUDSHAPES_POS_TOLERANCE);
    TestTrue(TEXT("square box (r = 0) corner is on the edge"), FMath::Abs(PanelDistancePx(half, half, 0.0f))
        < HUDSHAPES_POS_TOLERANCE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesKindPackingTest, "SOLTest.HudShapes.KindPacking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// EncodeKind is kind x stride + param, and DecodeKind gives back the kind and the param for every kind
bool FSOLHudShapesKindPackingTest::RunTest(const FString& /*parameters*/)
{
    const ESOLHudShapeKind kinds[] = { ESOLHudShapeKind::Line, ESOLHudShapeKind::Arc, ESOLHudShapeKind::Panel };
    const float params[] = { 0.0f, 0.5f, 1.25f, 400.0f, 2000.0f };
    for (const ESOLHudShapeKind kind : kinds)
    {
        for (const float param : params)
        {
            const FString label = FString::Printf(TEXT("kind %d param %.2f"), static_cast<int32>(kind), param);
            const float encoded = SOLHudShapeMath::EncodeKind(kind, param);
            TestEqual(label + TEXT(": encoded"), encoded,
                static_cast<float>(kind) * SOL::Hologram::HUD_SHAPE_KIND_STRIDE + param, HUDSHAPES_KIND_TOLERANCE);
            ESOLHudShapeKind decodedKind = ESOLHudShapeKind::Line;
            float decodedParam = -1.0f;
            SOLHudShapeMath::DecodeKind(encoded, decodedKind, decodedParam);
            TestTrue(label + TEXT(": kind round-trips"), decodedKind == kind);
            TestEqual(label + TEXT(": param round-trips"), decodedParam, param, HUDSHAPES_KIND_TOLERANCE);
        }
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesSmoothNoiseTest, "SOLTest.HudShapes.SmoothNoise",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The noise stays in [0, 1], is continuous and deterministic, and actually varies
bool FSOLHudShapesSmoothNoiseTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::SmoothNoise;
    constexpr float sweepMin = -100.0f;
    constexpr float sweepStep = 0.01f;
    constexpr int32 sweepCount = 20000;     // -100 .. 100
    constexpr float continuityStep = 1.0e-3f;
    constexpr float continuityMax = 0.01f;

    bool bInRange = true;
    bool bContinuous = true;
    bool bDeterministic = true;
    float minValue = 1.0f;
    float maxValue = 0.0f;
    for (int32 i = 0; i <= sweepCount; ++i)
    {
        const float x = sweepMin + sweepStep * static_cast<float>(i);
        const float n = SmoothNoise(x);
        bInRange &= n >= 0.0f && n <= 1.0f;
        bContinuous &= FMath::Abs(SmoothNoise(x + continuityStep) - n) < continuityMax;
        bDeterministic &= SmoothNoise(x) == n;
        minValue = FMath::Min(minValue, n);
        maxValue = FMath::Max(maxValue, n);
    }
    TestTrue(TEXT("in [0, 1]"), bInRange);
    TestTrue(TEXT("continuous"), bContinuous);
    TestTrue(TEXT("deterministic"), bDeterministic);
    TestTrue(TEXT("not constant (spans more than half the range)"), maxValue - minValue > 0.5f);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesJitterTest, "SOLTest.HudShapes.Jitter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Row jitter is off at zero strength, bounded, deterministic, linear in strength, and sparse with rare tears both ways
bool FSOLHudShapesJitterTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::JitterOffsetFraction;
    const float maxFraction = static_cast<float>(SOL::Hologram::HUD_JITTER_MAX_FRACTION);
    constexpr float boundEps = 1.0e-7f;

    // Off at zero or negative strength
    TestEqual(TEXT("strength 0"), JitterOffsetFraction(0.3f, 2.0f, 0.0f), 0.0f);
    TestEqual(TEXT("negative strength"), JitterOffsetFraction(0.3f, 2.0f, -1.0f), 0.0f);

    int32 visibleCount = 0;
    int32 total = 0;
    bool bBounded = true;
    bool bBoundedAtTwo = true;
    bool bDeterministic = true;
    bool bLinear = true;
    bool bAnyTear = false;
    bool bPositive = false;
    bool bNegative = false;
    bool bOffAtZero = true;
    for (int32 ageIndex = 0; ageIndex < HUDSHAPES_JITTER_AGES; ++ageIndex)
    {
        const float age = HUDSHAPES_JITTER_MAX_AGE_S * static_cast<float>(ageIndex)
            / static_cast<float>(HUDSHAPES_JITTER_AGES);
        for (int32 row = 0; row < HUDSHAPES_JITTER_ROWS; ++row)
        {
            const float y01 = static_cast<float>(row) / static_cast<float>(HUDSHAPES_JITTER_ROWS);
            const float value = JitterOffsetFraction(y01, age, 1.0f);
            const float doubled = JitterOffsetFraction(y01, age, 2.0f);
            bBounded &= FMath::Abs(value) <= maxFraction + boundEps;
            bBoundedAtTwo &= FMath::Abs(doubled) <= 2.0f * maxFraction + boundEps;
            bDeterministic &= JitterOffsetFraction(y01, age, 1.0f) == value;
            bLinear &= FMath::Abs(doubled - 2.0f * value) <= 1.0e-4f * maxFraction;
            bOffAtZero &= JitterOffsetFraction(y01, age, 0.0f) == 0.0f;
            visibleCount += FMath::Abs(value) > HUDSHAPES_JITTER_SMALL_SHARE * maxFraction ? 1 : 0;
            bAnyTear |= FMath::Abs(value) > HUDSHAPES_JITTER_TEAR_SHARE * maxFraction;
            bPositive |= value > 0.0f;
            bNegative |= value < 0.0f;
            ++total;
        }
    }
    TestTrue(TEXT("bounded by max fraction x strength"), bBounded);
    TestTrue(TEXT("bounded at strength 2"), bBoundedAtTwo);
    TestTrue(TEXT("deterministic"), bDeterministic);
    TestTrue(TEXT("linear in strength"), bLinear);
    TestTrue(TEXT("zero strength is off everywhere"), bOffAtZero);
    const double visibleShare = static_cast<double>(visibleCount) / static_cast<double>(total);
    TestTrue(FString::Printf(TEXT("sparse: visible share %.3f below the limit"), visibleShare),
        visibleShare < HUDSHAPES_JITTER_MAX_SHARE);
    TestTrue(TEXT("rare tears happen"), bAnyTear);
    TestTrue(TEXT("tears go right"), bPositive);
    TestTrue(TEXT("tears go left"), bNegative);
    return true;
}

// --- FSOLHudShapeBatch ---

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchLineTest, "SOLTest.HudShapes.BatchLine",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A line is one quad around its midpoint, its local X along a -> b, padded by width and pad, with its parameters
bool FSOLHudShapesBatchLineTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = 1.0f;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f a(100.0f, 50.0f);
    const FVector2f b(160.0f, 130.0f);          // 60-80-100 triangle: length 100
    const FVector2f mid = (a + b) * 0.5f;
    const FVector2f dir(0.6f, 0.8f);
    const FVector2f perp(-dir.Y, dir.X);
    constexpr float halfLength = 50.0f;
    const FLinearColor color(0.2f, 0.6f, 1.0f, 1.0f);
    constexpr float intensity = 0.75f;

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestEqual(TEXT("capacity"), batch.GetMaxShapes(), SOL::Hologram::HUD_MAX_SHAPES);
    TestEqual(TEXT("empty after Initialize"), batch.GetShapeCount(), 0);
    TestTrue(TEXT("line added"), batch.AddLine(a, b, halfWidth, color, intensity, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("four vertices"), batch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE);
    TestEqual(TEXT("six indices"), batch.GetIndices().Num(), HUDSHAPES_INDICES_PER_SHAPE);
    HudShapesCheckIndices(*this, batch, 0);

    const FColor rgb = (color * intensity).ToFColorSRGB();
    HudShapesCheckParams(*this, batch, 0, halfLength, ESOLHudShapeKind::Line, halfWidth, rgb, 255, 0);
    HudShapesCheckCorners(*this, batch, 0, FVector2f(halfLength + halfWidth + pad, halfWidth + pad));

    // Canvas position = mid + dir local.x + perp local.y
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f local = HudShapesLocal(vertex);
        const FVector2f offset = HudShapesPos(vertex) - mid;
        TestEqual(TEXT("along the line = local.x"), FVector2f::DotProduct(offset, dir), local.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("across the line = local.y"), FVector2f::DotProduct(offset, perp), local.Y,
            HUDSHAPES_POS_TOLERANCE);
    }

    // A second shape's indices continue from its own four vertices
    TestTrue(TEXT("second line added"), batch.AddLine(b, a, halfWidth, color, intensity, pad));
    HudShapesCheckIndices(*this, batch, 1);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchDegenerateLineTest, "SOLTest.HudShapes.BatchDegenerateLine",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A zero-length line is still added, as a dot: local X is screen +X and the half length is 0
bool FSOLHudShapesBatchDegenerateLineTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = 2.0f;
    constexpr float pad = 3.0f;
    const FVector2f point(10.0f, 10.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(1);
    TestTrue(TEXT("degenerate line added"), batch.AddLine(point, point, halfWidth, FLinearColor::White, 1.0f, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    HudShapesCheckParams(*this, batch, 0, 0.0f, ESOLHudShapeKind::Line, halfWidth,
        FLinearColor::White.ToFColorSRGB(), 255, 0);
    HudShapesCheckCorners(*this, batch, 0, FVector2f(halfWidth + pad, halfWidth + pad));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f offset = HudShapesPos(vertex) - point;
        const FVector2f local = HudShapesLocal(vertex);
        TestFalse(TEXT("finite position"), offset.ContainsNaN());
        TestEqual(TEXT("local X is screen X"), offset.X, local.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("local Y is screen Y"), offset.Y, local.Y, HUDSHAPES_POS_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchArcTest, "SOLTest.HudShapes.BatchArc",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// An arc's quad is centred on the ring, its local +Y points at the arc's middle, and alpha carries the half aperture
bool FSOLHudShapesBatchArcTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(300.0f, 200.0f);
    constexpr float radius = 40.0f;
    constexpr float halfWidth = 1.0f;
    constexpr float midAngle = 0.7f;
    constexpr float halfAperture = 1.0f;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FLinearColor color(1.0f, 0.5f, 0.25f, 1.0f);
    constexpr float intensity = 1.0f;
    const FVector2f up(FMath::Cos(midAngle), FMath::Sin(midAngle));

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("arc added"), batch.AddArc(center, radius, halfWidth, midAngle, halfAperture, color, intensity, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    HudShapesCheckIndices(*this, batch, 0);
    const int32 alpha = FMath::RoundToInt(255.0f * halfAperture / UE_PI);
    HudShapesCheckParams(*this, batch, 0, radius, ESOLHudShapeKind::Arc, halfWidth, (color * intensity).ToFColorSRGB(),
        alpha, 1);
    const float extent = radius + halfWidth + pad;
    HudShapesCheckCorners(*this, batch, 0, FVector2f(extent, extent));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f local = HudShapesLocal(vertex);
        const FVector2f offset = HudShapesPos(vertex) - center;
        TestEqual(TEXT("toward the arc's middle = local.y"), FVector2f::DotProduct(offset, up), local.Y,
            HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("same distance from the centre"), offset.Size(), local.Size(), HUDSHAPES_POS_TOLERANCE);
    }

    // The half aperture clamps to [0, pi]
    TestTrue(TEXT("wide arc added"), batch.AddArc(center, radius, halfWidth, midAngle, 5.0f, color, intensity, pad));
    HudShapesCheckParams(*this, batch, 1, radius, ESOLHudShapeKind::Arc, halfWidth, (color * intensity).ToFColorSRGB(),
        255, 1);
    TestTrue(TEXT("negative arc added"), batch.AddArc(center, radius, halfWidth, midAngle, -1.0f, color, intensity,
        pad));
    HudShapesCheckParams(*this, batch, 2, radius, ESOLHudShapeKind::Arc, halfWidth, (color * intensity).ToFColorSRGB(),
        0, 1);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchRingTest, "SOLTest.HudShapes.BatchRing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A ring is an arc with a half aperture of pi (alpha 255) around its centre
bool FSOLHudShapesBatchRingTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(64.0f, 48.0f);
    constexpr float radius = 12.0f;
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FLinearColor color(0.1f, 0.9f, 0.3f, 1.0f);
    constexpr float intensity = 0.5f;

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("ring added"), batch.AddRing(center, radius, halfWidth, color, intensity, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    HudShapesCheckIndices(*this, batch, 0);
    HudShapesCheckParams(*this, batch, 0, radius, ESOLHudShapeKind::Arc, halfWidth, (color * intensity).ToFColorSRGB(),
        255, 1);
    const float extent = radius + halfWidth + pad;
    HudShapesCheckCorners(*this, batch, 0, FVector2f(extent, extent));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        TestEqual(TEXT("same distance from the centre"), (HudShapesPos(vertex) - center).Size(),
            HudShapesLocal(vertex).Size(), HUDSHAPES_POS_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchPanelTest, "SOLTest.HudShapes.BatchPanel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A panel is an axis-aligned quad around its centre, its half size in the size params and its fill in alpha
bool FSOLHudShapesBatchPanelTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(500.0f, 400.0f);
    const FVector2f half(60.0f, 30.0f);
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FLinearColor color(0.3f, 0.7f, 1.0f, 1.0f);
    constexpr float edgeIntensity = 0.8f;
    constexpr float fill = 0.25f;

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("panel added"), batch.AddPanel(center, half, color, edgeIntensity, fill, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    HudShapesCheckIndices(*this, batch, 0);
    const FColor rgb = (color * edgeIntensity).ToFColorSRGB();
    HudShapesCheckParams(*this, batch, 0, half.X, ESOLHudShapeKind::Panel, half.Y, rgb,
        FMath::RoundToInt(255.0f * fill), 1);
    HudShapesCheckCorners(*this, batch, 0, half + FVector2f(pad, pad));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f offset = HudShapesPos(vertex) - center;
        const FVector2f local = HudShapesLocal(vertex);
        TestEqual(TEXT("local.x = pos.x - centre.x"), local.X, offset.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("local.y = pos.y - centre.y"), local.Y, offset.Y, HUDSHAPES_POS_TOLERANCE);
    }

    // The fill clamps to [0, 1]
    TestTrue(TEXT("over-full panel added"), batch.AddPanel(center, half, color, edgeIntensity, 1.7f, pad));
    HudShapesCheckParams(*this, batch, 1, half.X, ESOLHudShapeKind::Panel, half.Y, rgb, 255, 1);
    TestTrue(TEXT("negative-fill panel added"), batch.AddPanel(center, half, color, edgeIntensity, -0.2f, pad));
    HudShapesCheckParams(*this, batch, 2, half.X, ESOLHudShapeKind::Panel, half.Y, rgb, 0, 1);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchCapacityTest, "SOLTest.HudShapes.BatchCapacity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A full batch drops (and counts) further shapes without growing its buffers; Reset empties it and keeps the capacity
bool FSOLHudShapesBatchCapacityTest::RunTest(const FString& /*parameters*/)
{
    constexpr int32 capacity = 3;
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f a(0.0f, 0.0f);
    const FVector2f b(10.0f, 0.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(capacity);
    const int32 vertexMax = batch.GetVertices().Max();
    const int32 indexMax = batch.GetIndices().Max();
    TestTrue(TEXT("vertices reserved"), vertexMax >= capacity * HUDSHAPES_VERTS_PER_SHAPE);
    TestTrue(TEXT("indices reserved"), indexMax >= capacity * HUDSHAPES_INDICES_PER_SHAPE);
    TestEqual(TEXT("nothing dropped yet"), batch.GetDroppedCount(), 0);

    // One of each kind fills the batch
    TestTrue(TEXT("line fits"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    TestTrue(TEXT("ring fits"), batch.AddRing(a, 5.0f, halfWidth, FLinearColor::White, 1.0f, pad));
    TestTrue(TEXT("panel fits"), batch.AddPanel(a, FVector2f(4.0f, 3.0f), FLinearColor::White, 1.0f, 0.5f, pad));
    TestEqual(TEXT("full"), batch.GetShapeCount(), capacity);
    TestEqual(TEXT("nothing dropped while filling"), batch.GetDroppedCount(), 0);

    // Past capacity: dropped, counted, nothing added, no reallocation
    TestFalse(TEXT("extra line dropped"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    TestEqual(TEXT("one dropped"), batch.GetDroppedCount(), 1);
    TestEqual(TEXT("count unchanged"), batch.GetShapeCount(), capacity);
    TestEqual(TEXT("vertex count unchanged"), batch.GetVertices().Num(), capacity * HUDSHAPES_VERTS_PER_SHAPE);
    TestEqual(TEXT("index count unchanged"), batch.GetIndices().Num(), capacity * HUDSHAPES_INDICES_PER_SHAPE);
    TestFalse(TEXT("extra arc dropped"), batch.AddArc(a, 5.0f, halfWidth, 0.0f, 1.0f, FLinearColor::White, 1.0f, pad));
    TestFalse(TEXT("extra panel dropped"), batch.AddPanel(a, FVector2f(4.0f, 3.0f), FLinearColor::White, 1.0f, 0.5f,
        pad));
    TestEqual(TEXT("three dropped"), batch.GetDroppedCount(), 3);
    TestEqual(TEXT("vertex capacity did not grow"), batch.GetVertices().Max(), vertexMax);
    TestEqual(TEXT("index capacity did not grow"), batch.GetIndices().Max(), indexMax);

    // Reset empties and keeps the capacity; the next shape starts again at vertex 0
    batch.Reset();
    TestEqual(TEXT("reset: empty"), batch.GetShapeCount(), 0);
    TestEqual(TEXT("reset: dropped cleared"), batch.GetDroppedCount(), 0);
    TestEqual(TEXT("reset: no vertices"), batch.GetVertices().Num(), 0);
    TestEqual(TEXT("reset: no indices"), batch.GetIndices().Num(), 0);
    TestEqual(TEXT("reset: vertex capacity kept"), batch.GetVertices().Max(), vertexMax);
    TestEqual(TEXT("reset: index capacity kept"), batch.GetIndices().Max(), indexMax);
    TestEqual(TEXT("reset: max shapes kept"), batch.GetMaxShapes(), capacity);
    TestTrue(TEXT("after reset a line fits"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    HudShapesCheckIndices(*this, batch, 0);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchColorTest, "SOLTest.HudShapes.BatchColor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The vertex colour is sRGB(colour x intensity)
bool FSOLHudShapesBatchColorTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f a(0.0f, 0.0f);
    const FVector2f b(20.0f, 0.0f);
    const FLinearColor red(1.0f, 0.0f, 0.0f, 1.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("full red added"), batch.AddLine(a, b, halfWidth, red, 1.0f, pad));
    TestTrue(TEXT("half red added"), batch.AddLine(a, b, halfWidth, red, 0.5f, pad));
    const TArray<FSlateVertex>& vertices = batch.GetVertices();
    if (!TestEqual(TEXT("two quads"), vertices.Num(), 2 * HUDSHAPES_VERTS_PER_SHAPE))
    {
        return false;
    }
    const FColor full = vertices[0].Color;
    TestEqual(TEXT("full red: R"), static_cast<int32>(full.R), 255);
    TestEqual(TEXT("full red: G"), static_cast<int32>(full.G), 0);
    TestEqual(TEXT("full red: B"), static_cast<int32>(full.B), 0);
    const FColor half = vertices[HUDSHAPES_VERTS_PER_SHAPE].Color;
    TestEqual(TEXT("half red: sRGB R"), static_cast<int32>(half.R),
        static_cast<int32>(FLinearColor(0.5f, 0.0f, 0.0f, 1.0f).ToFColorSRGB().R));
    TestEqual(TEXT("half red: G"), static_cast<int32>(half.G), 0);
    TestEqual(TEXT("half red: B"), static_cast<int32>(half.B), 0);
    return true;
}

// --- Ellipse (SDD 21 phase C) ---

namespace
{
    // Ellipse geometry used by the ellipse tests
    constexpr float HUDSHAPES_ELLIPSE_RX = 40.0f;
    constexpr float HUDSHAPES_ELLIPSE_RY = 20.0f;
    constexpr float HUDSHAPES_ELLIPSE_HALF_WIDTH = 1.0f;
    constexpr int32 HUDSHAPES_ELLIPSE_SAMPLES = 72;            // Points sampled around the ellipse
    constexpr float HUDSHAPES_ELLIPSE_ON_TOLERANCE = 1.0e-3f * HUDSHAPES_ELLIPSE_RX;    // On-curve distance error

    //////////////////////////////////////////////////////////////////////////
    // Returns the expected 8-bit alpha of an ellipse with the given radii (the Y / X ratio, clamped, 1 for rx <= 0)
    int32 HudShapesEllipseAlpha(const float radiusX, const float radiusY)
    {
        if (radiusX <= 0.0f)
        {
            return 255;
        }
        return FMath::RoundToInt(255.0f * FMath::Clamp(radiusY / radiusX, 0.0f, 1.0f));
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesEllipseDistanceTest, "SOLTest.HudShapes.EllipseDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The ellipse distance is -w on the curve, exact on the axes, symmetric, a circle's ring distance when rx == ry, and
// min(rx, ry) - w at the centre
bool FSOLHudShapesEllipseDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::EllipseDistancePx;
    constexpr float rx = HUDSHAPES_ELLIPSE_RX;
    constexpr float ry = HUDSHAPES_ELLIPSE_RY;
    constexpr float w = HUDSHAPES_ELLIPSE_HALF_WIDTH;

    // On the curve: -w all the way round
    bool bOnCurve = true;
    float worstError = 0.0f;
    for (int32 i = 0; i < HUDSHAPES_ELLIPSE_SAMPLES; ++i)
    {
        const float t = 2.0f * UE_PI * static_cast<float>(i) / static_cast<float>(HUDSHAPES_ELLIPSE_SAMPLES);
        const float d = EllipseDistancePx(FVector2f(rx * FMath::Cos(t), ry * FMath::Sin(t)), rx, ry, w);
        const float error = FMath::Abs(d + w);
        bOnCurve &= error <= HUDSHAPES_ELLIPSE_ON_TOLERANCE;
        worstError = FMath::Max(worstError, error);
    }
    TestTrue(FString::Printf(TEXT("on the curve: -w (worst error %.5f px)"), worstError), bOnCurve);

    // Exact on the axes, outside and inside (unsigned distance minus w)
    TestEqual(TEXT("5 px outside on +X"), EllipseDistancePx(FVector2f(rx + 5.0f, 0.0f), rx, ry, w), 5.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("5 px outside on -X"), EllipseDistancePx(FVector2f(-rx - 5.0f, 0.0f), rx, ry, w), 5.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("3 px outside on +Y"), EllipseDistancePx(FVector2f(0.0f, ry + 3.0f), rx, ry, w), 3.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("3 px outside on -Y"), EllipseDistancePx(FVector2f(0.0f, -ry - 3.0f), rx, ry, w), 3.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("2 px inside on +Y"), EllipseDistancePx(FVector2f(0.0f, ry - 2.0f), rx, ry, w), 2.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("4 px inside on -X"), EllipseDistancePx(FVector2f(-rx + 4.0f, 0.0f), rx, ry, w), 4.0f - w,
        HUDSHAPES_POS_TOLERANCE);

    // Symmetric in the sign of x and y
    const FVector2f probes[] = { FVector2f(10.0f, 5.0f), FVector2f(30.0f, 18.0f), FVector2f(45.0f, 2.0f),
        FVector2f(3.0f, 25.0f), FVector2f(20.0f, 30.0f) };
    for (const FVector2f& p : probes)
    {
        const float reference = EllipseDistancePx(p, rx, ry, w);
        const FString label = FString::Printf(TEXT("symmetric at (%.0f, %.0f)"), p.X, p.Y);
        TestEqual(label + TEXT(": -x"), EllipseDistancePx(FVector2f(-p.X, p.Y), rx, ry, w), reference,
            HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": -y"), EllipseDistancePx(FVector2f(p.X, -p.Y), rx, ry, w), reference,
            HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": -x -y"), EllipseDistancePx(FVector2f(-p.X, -p.Y), rx, ry, w), reference,
            HUDSHAPES_TOLERANCE);
    }

    // A circle (rx == ry) is the full ring's distance
    constexpr float R = HUDSHAPES_ARC_RADIUS;
    const FVector2f ringProbes[] = { FVector2f(0.0f, R), FVector2f(R, 0.0f), FVector2f(6.0f, -8.0f),
        FVector2f(-3.0f, 2.0f), FVector2f(15.0f, 4.0f), FVector2f(-1.0f, -0.5f), FVector2f(0.0f, 0.0f) };
    for (const FVector2f& p : ringProbes)
    {
        TestEqual(FString::Printf(TEXT("circle matches the full ring at (%.1f, %.1f)"), p.X, p.Y),
            EllipseDistancePx(p, R, R, w), SOLHudShapeMath::ArcDistancePx(p, R, w, UE_PI), HUDSHAPES_POS_TOLERANCE);
    }

    // The centre: min(rx, ry) - w, finite, whichever axis is the shorter
    const float centre = EllipseDistancePx(FVector2f::ZeroVector, rx, ry, w);
    TestFalse(TEXT("centre: not NaN"), FMath::IsNaN(centre));
    TestEqual(TEXT("centre: min(rx, ry) - w"), centre, FMath::Min(rx, ry) - w, HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("centre, tall ellipse: min(rx, ry) - w"), EllipseDistancePx(FVector2f::ZeroVector, ry, rx, w),
        FMath::Min(rx, ry) - w, HUDSHAPES_POS_TOLERANCE);

    // No NaN or infinity near the centre either
    const FVector2f nearCentre[] = { FVector2f(1.0e-6f, 0.0f), FVector2f(0.0f, -1.0e-6f), FVector2f(1.0e-3f, 1.0e-3f) };
    for (const FVector2f& p : nearCentre)
    {
        const float d = EllipseDistancePx(p, rx, ry, w);
        TestTrue(FString::Printf(TEXT("finite near the centre at (%g, %g)"), p.X, p.Y), FMath::IsFinite(d));
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchEllipseTest, "SOLTest.HudShapes.BatchEllipse",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// An ellipse is one axis-aligned quad around its centre: X radius in size 1, half width in the kind param, the Y / X
// ratio in alpha (clamped, 1 for a non-positive X radius), its colour as a line's; a full batch drops it
bool FSOLHudShapesBatchEllipseTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(320.0f, 240.0f);
    constexpr float rx = 50.0f;
    constexpr float ry = 20.0f;
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FLinearColor color(0.2f, 0.8f, 0.5f, 1.0f);
    constexpr float intensity = 0.6f;

    // The colour a line with the same colour and intensity gets
    FSOLHudShapeBatch lineBatch;
    lineBatch.Initialize(1);
    lineBatch.AddLine(FVector2f(0.0f, 0.0f), FVector2f(10.0f, 0.0f), halfWidth, color, intensity, pad);
    if (!TestEqual(TEXT("reference line added"), lineBatch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE))
    {
        return false;
    }
    const FColor lineRgb = lineBatch.GetVertices()[0].Color;

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("ellipse added"), batch.AddEllipse(center, rx, ry, halfWidth, color, intensity, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("four vertices"), batch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE);
    TestEqual(TEXT("six indices"), batch.GetIndices().Num(), HUDSHAPES_INDICES_PER_SHAPE);
    HudShapesCheckIndices(*this, batch, 0);
    HudShapesCheckParams(*this, batch, 0, rx, ESOLHudShapeKind::Ellipse, halfWidth, lineRgb,
        HudShapesEllipseAlpha(rx, ry), 1);
    HudShapesCheckCorners(*this, batch, 0, FVector2f(rx + halfWidth + pad, ry + halfWidth + pad));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f offset = HudShapesPos(vertex) - center;
        const FVector2f local = HudShapesLocal(vertex);
        TestEqual(TEXT("local.x = pos.x - centre.x"), local.X, offset.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("local.y = pos.y - centre.y"), local.Y, offset.Y, HUDSHAPES_POS_TOLERANCE);
    }

    // A second ellipse's indices continue from its own four vertices
    TestTrue(TEXT("second ellipse added"), batch.AddEllipse(center, rx, ry, halfWidth, color, intensity, pad));
    HudShapesCheckIndices(*this, batch, 1);

    // radiusY > radiusX clamps to radiusX: alpha 255, a square quad of the X radius
    TestTrue(TEXT("tall ellipse added"), batch.AddEllipse(center, rx, 80.0f, halfWidth, color, intensity, pad));
    HudShapesCheckParams(*this, batch, 2, rx, ESOLHudShapeKind::Ellipse, halfWidth, lineRgb, 255, 0);
    HudShapesCheckCorners(*this, batch, 2, FVector2f(rx + halfWidth + pad, rx + halfWidth + pad));

    // radiusY < 0 clamps to 0: alpha 0, a quad only as tall as the half width and the pad
    TestTrue(TEXT("negative-Y ellipse added"), batch.AddEllipse(center, rx, -5.0f, halfWidth, color, intensity, pad));
    HudShapesCheckParams(*this, batch, 3, rx, ESOLHudShapeKind::Ellipse, halfWidth, lineRgb, 0, 0);
    HudShapesCheckCorners(*this, batch, 3, FVector2f(rx + halfWidth + pad, halfWidth + pad));

    // radiusX <= 0: ratio 1 (alpha 255), finite vertices
    TestTrue(TEXT("zero-X ellipse added"), batch.AddEllipse(center, 0.0f, 10.0f, halfWidth, color, intensity, pad));
    TestEqual(TEXT("zero-X ellipse: shape count"), batch.GetShapeCount(), 5);
    if (batch.GetVertices().Num() >= 5 * HUDSHAPES_VERTS_PER_SHAPE)
    {
        for (int32 v = 4 * HUDSHAPES_VERTS_PER_SHAPE; v < 5 * HUDSHAPES_VERTS_PER_SHAPE; ++v)
        {
            const FSlateVertex& vertex = batch.GetVertices()[v];
            TestEqual(FString::Printf(TEXT("zero-X ellipse vertex %d: alpha 255"), v), static_cast<int32>(vertex.Color.A),
                255);
            TestFalse(FString::Printf(TEXT("zero-X ellipse vertex %d: finite position"), v),
                HudShapesPos(vertex).ContainsNaN());
            TestFalse(FString::Printf(TEXT("zero-X ellipse vertex %d: finite local"), v),
                HudShapesLocal(vertex).ContainsNaN());
        }
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchEllipseCapacityTest, "SOLTest.HudShapes.BatchEllipseCapacity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// An ellipse added to a full batch is dropped and counted, without growing the buffers
bool FSOLHudShapesBatchEllipseCapacityTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f center(0.0f, 0.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(1);
    const int32 vertexMax = batch.GetVertices().Max();
    const int32 indexMax = batch.GetIndices().Max();
    TestTrue(TEXT("first ellipse fits"), batch.AddEllipse(center, 10.0f, 5.0f, halfWidth, FLinearColor::White, 1.0f,
        pad));
    TestEqual(TEXT("full"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("nothing dropped while filling"), batch.GetDroppedCount(), 0);

    TestFalse(TEXT("extra ellipse dropped"), batch.AddEllipse(center, 10.0f, 5.0f, halfWidth, FLinearColor::White, 1.0f,
        pad));
    TestEqual(TEXT("one dropped"), batch.GetDroppedCount(), 1);
    TestEqual(TEXT("count unchanged"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("vertex count unchanged"), batch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE);
    TestEqual(TEXT("index count unchanged"), batch.GetIndices().Num(), HUDSHAPES_INDICES_PER_SHAPE);
    TestEqual(TEXT("vertex capacity did not grow"), batch.GetVertices().Max(), vertexMax);
    TestEqual(TEXT("index capacity did not grow"), batch.GetIndices().Max(), indexMax);
    return true;
}

// --- Dashed line (SDD 21 phase C) ---

namespace
{
    // Dashed line geometry used by the dashed line tests
    constexpr float HUDSHAPES_DASH_HALF_LENGTH = 10.0f;
    constexpr float HUDSHAPES_DASH_PERIOD = 5.0f;
    constexpr float HUDSHAPES_DASH_CLIP_HALF_LENGTH = 8.0f;     // With period 5: dashes start at -8, -3, 2, 7
    constexpr float HUDSHAPES_DASH_HALF_WIDTH = 1.0f;

    //////////////////////////////////////////////////////////////////////////
    // Returns the dash length for a period straight from the spec (HUD_DASH_FRACTION x max(period, 1))
    float HudShapesDashLength(const float periodPx)
    {
        return SOL::Hologram::HUD_DASH_FRACTION * FMath::Max(periodPx, 1.0f);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the spec's dashed-line distance by walking every dash span (the reference formula)
    float HudShapesReferenceDashed(const FVector2f& local, const float halfLength, const float halfWidth,
        const float periodPx)
    {
        const float period = FMath::Max(periodPx, 1.0f);
        const float dash = HudShapesDashLength(period);
        float bestDx = TNumericLimits<float>::Max();
        // Each dash i starts at -L + i P while that start is below +L, and ends at min(start + D, +L)
        for (int32 i = 0; ; ++i)
        {
            const float start = -halfLength + static_cast<float>(i) * period;
            if (i > 0 && start >= halfLength)
            {
                break;
            }
            const float end = FMath::Min(start + dash, halfLength);
            const float dx = local.X < start ? start - local.X : (local.X > end ? local.X - end : 0.0f);
            bestDx = FMath::Min(bestDx, dx);
        }
        return FMath::Sqrt(bestDx * bestDx + local.Y * local.Y) - halfWidth;
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesDashedLineDistanceTest, "SOLTest.HudShapes.DashedLineDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The dashed distance is -w inside a dash, measured to the nearest existing dash in gaps and past the ends, clips the
// last dash at +L, clamps the period to 1, is a solid capsule when shorter than one dash and is symmetric in y
bool FSOLHudShapesDashedLineDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::DashedLineDistancePx;
    constexpr float L = HUDSHAPES_DASH_HALF_LENGTH;
    constexpr float P = HUDSHAPES_DASH_PERIOD;
    constexpr float w = HUDSHAPES_DASH_HALF_WIDTH;
    const float D = HudShapesDashLength(P);

    // The spec examples below assume a dash shorter than the period and long enough to hold their probes
    if (!TestTrue(TEXT("dash fraction leaves a gap and a dash of at least 2 px at period 5"), D >= 2.0f && D < P - 0.2f))
    {
        return false;
    }

    // Inside the first dash [-L, -L + D]
    TestEqual(TEXT("inside the first dash"), DashedLineDistancePx(FVector2f(-L + 0.5f * D, 0.0f), L, w, P), -w,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("inside the third dash"), DashedLineDistancePx(FVector2f(0.5f * D, 0.0f), L, w, P), -w,
        HUDSHAPES_TOLERANCE);

    // In the first gap (between -L + D and -L + P): the nearer of the two dash ends
    const float gapX = -L + 0.5f * (D + P);
    const float gapDx = 0.5f * (P - D);
    TestEqual(TEXT("middle of the first gap"), DashedLineDistancePx(FVector2f(gapX, 0.0f), L, w, P), gapDx - w,
        HUDSHAPES_POS_TOLERANCE);
    const float gapX2 = -6.0f;     // Between the first dash's end (-L + D) and the second dash's start (-5)
    const float gapDx2 = FMath::Max(0.0f, FMath::Min(gapX2 - (-L + D), (-L + P) - gapX2));
    TestEqual(TEXT("gap at x = -6"), DashedLineDistancePx(FVector2f(gapX2, 0.0f), L, w, P), gapDx2 - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("gap at x = -6, 3 px off the axis"), DashedLineDistancePx(FVector2f(gapX2, 3.0f), L, w, P),
        FMath::Sqrt(gapDx2 * gapDx2 + 9.0f) - w, HUDSHAPES_POS_TOLERANCE);

    // Before the start: measured from -L
    TestEqual(TEXT("3 px before the start"), DashedLineDistancePx(FVector2f(-L - 3.0f, 0.0f), L, w, P), 3.0f - w,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("before the start (3-4-5)"), DashedLineDistancePx(FVector2f(-L - 3.0f, 4.0f), L, w, P), 5.0f - w,
        HUDSHAPES_POS_TOLERANCE);

    // Past the end: the last dash starts at L - P (= 5) and ends at min(L - P + D, L), before +L here
    const float lastEnd = FMath::Min(L - P + D, L);
    TestEqual(TEXT("past the last dash at x = 9.5"), DashedLineDistancePx(FVector2f(9.5f, 0.0f), L, w, P),
        FMath::Max(0.0f, 9.5f - lastEnd) - w, HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("past the end at x = 12"), DashedLineDistancePx(FVector2f(12.0f, 0.0f), L, w, P), 12.0f - lastEnd - w,
        HUDSHAPES_POS_TOLERANCE);

    // No phantom dash starting at +L: x = 9.9 is measured from the last real dash, not from +L
    const float nearEnd = DashedLineDistancePx(FVector2f(9.9f, 0.0f), L, w, P);
    TestEqual(TEXT("near the end: measured from the last dash"), nearEnd, 9.9f - lastEnd - w, HUDSHAPES_POS_TOLERANCE);
    TestTrue(TEXT("near the end: not attracted to a dash beyond +L"),
        FMath::Abs(nearEnd - (0.1f - w)) > HUDSHAPES_POS_TOLERANCE);

    // Last dash clipped at +L: with L = 8 and P = 5 the dashes start at -8, -3, 2, 7, the last one ending at min(7 + D, 8)
    {
        constexpr float Lc = HUDSHAPES_DASH_CLIP_HALF_LENGTH;
        const float clippedEnd = FMath::Min(7.0f + D, Lc);
        TestTrue(TEXT("clip case: the last dash really is clipped"), 7.0f + D >= Lc);
        TestEqual(TEXT("clip case: inside the clipped dash"), DashedLineDistancePx(FVector2f(Lc - 0.5f, 0.0f), Lc, w, P),
            -w, HUDSHAPES_TOLERANCE);
        TestEqual(TEXT("clip case: on +L"), DashedLineDistancePx(FVector2f(Lc, 0.0f), Lc, w, P), -w,
            HUDSHAPES_TOLERANCE);
        TestEqual(TEXT("clip case: 1 px past +L"), DashedLineDistancePx(FVector2f(Lc + 1.0f, 0.0f), Lc, w, P),
            (Lc + 1.0f) - clippedEnd - w, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("clip case: 3 px past +L"), DashedLineDistancePx(FVector2f(Lc + 3.0f, 0.0f), Lc, w, P),
            (Lc + 3.0f) - clippedEnd - w, HUDSHAPES_POS_TOLERANCE);
    }

    // A sweep against the reference walk over every dash, for both test lengths and a few periods
    {
        const float lengths[] = { L, HUDSHAPES_DASH_CLIP_HALF_LENGTH, 37.5f };
        const float periods[] = { P, 3.0f, 8.0f, 13.0f };
        bool bMatches = true;
        float worst = 0.0f;
        for (const float length : lengths)
        {
            for (const float period : periods)
            {
                for (float x = -length - 6.0f; x <= length + 6.0f; x += 0.37f)
                {
                    for (const float y : { 0.0f, 0.8f, 2.5f })
                    {
                        const FVector2f p(x, y);
                        const float error = FMath::Abs(DashedLineDistancePx(p, length, w, period)
                            - HudShapesReferenceDashed(p, length, w, period));
                        bMatches &= error <= HUDSHAPES_POS_TOLERANCE;
                        worst = FMath::Max(worst, error);
                    }
                }
            }
        }
        TestTrue(FString::Printf(TEXT("matches the reference walk (worst error %.5f px)"), worst), bMatches);
    }

    // A period below 1 behaves as a period of 1
    const FVector2f periodProbes[] = { FVector2f(-9.8f, 0.0f), FVector2f(-9.3f, 0.2f), FVector2f(0.1f, 0.0f),
        FVector2f(0.75f, 0.5f), FVector2f(9.95f, 0.0f), FVector2f(11.0f, 1.0f) };
    for (const FVector2f& p : periodProbes)
    {
        const FString label = FString::Printf(TEXT("period 0.2 = period 1 at (%.2f, %.2f)"), p.X, p.Y);
        TestEqual(label, DashedLineDistancePx(p, L, w, 0.2f), DashedLineDistancePx(p, L, w, 1.0f), HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(" (period 0)"), DashedLineDistancePx(p, L, w, 0.0f), DashedLineDistancePx(p, L, w, 1.0f),
            HUDSHAPES_TOLERANCE);
    }

    // Shorter than one dash: a solid capsule
    {
        constexpr float shortHalf = 1.0f;
        constexpr float longPeriod = 20.0f;
        TestTrue(TEXT("short case: the segment is shorter than one dash"),
            2.0f * shortHalf <= HudShapesDashLength(longPeriod));
        const FVector2f capsuleProbes[] = { FVector2f(0.0f, 0.0f), FVector2f(0.9f, 0.0f), FVector2f(-0.9f, 0.3f),
            FVector2f(1.0f, 0.0f), FVector2f(3.0f, 4.0f), FVector2f(-4.0f, -3.0f), FVector2f(0.5f, 2.0f) };
        for (const FVector2f& p : capsuleProbes)
        {
            TestEqual(FString::Printf(TEXT("short segment is a capsule at (%.1f, %.1f)"), p.X, p.Y),
                DashedLineDistancePx(p, shortHalf, w, longPeriod), SOLHudShapeMath::LineDistancePx(p, shortHalf, w),
                HUDSHAPES_POS_TOLERANCE);
        }
    }

    // Symmetric in the sign of y
    const FVector2f symProbes[] = { FVector2f(-8.5f, 1.5f), FVector2f(-6.0f, 3.0f), FVector2f(9.9f, 0.7f),
        FVector2f(-13.0f, 2.0f), FVector2f(4.0f, 5.0f) };
    for (const FVector2f& p : symProbes)
    {
        TestEqual(FString::Printf(TEXT("symmetric in y at (%.1f, %.1f)"), p.X, p.Y), DashedLineDistancePx(p, L, w, P),
            DashedLineDistancePx(FVector2f(p.X, -p.Y), L, w, P), HUDSHAPES_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchDashedLineTest, "SOLTest.HudShapes.BatchDashedLine",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A dashed line is AddLine's quad with the DashedLine kind and the rounded, clamped period in alpha; local X runs from
// a toward b; a full batch drops it
bool FSOLHudShapesBatchDashedLineTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = 1.0f;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f a(100.0f, 50.0f);
    const FVector2f b(160.0f, 130.0f);          // 60-80-100 triangle: length 100
    const FLinearColor color(0.2f, 0.6f, 1.0f, 1.0f);
    constexpr float intensity = 0.75f;

    // The reference: AddLine with the same endpoints, width, colour and pad
    FSOLHudShapeBatch lineBatch;
    lineBatch.Initialize(1);
    lineBatch.AddLine(a, b, halfWidth, color, intensity, pad);
    if (!TestEqual(TEXT("reference line added"), lineBatch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE))
    {
        return false;
    }
    const TArray<FSlateVertex>& lineVertices = lineBatch.GetVertices();

    // Periods and their expected alpha bytes: round(clamp(period, 1, HUD_DASH_MAX_PERIOD_PX))
    const float periods[] = { 5.0f, 7.6f, 0.2f, 400.0f };
    const int32 expectedAlphas[] = { 5, 8, 1, 255 };
    constexpr int32 periodCount = UE_ARRAY_COUNT(periods);

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    for (int32 s = 0; s < periodCount; ++s)
    {
        const float period = periods[s];
        const FString label = FString::Printf(TEXT("period %.1f"), period);
        TestTrue(label + TEXT(": added"), batch.AddDashedLine(a, b, halfWidth, period, color, intensity, pad));
        TestEqual(label + TEXT(": shape count"), batch.GetShapeCount(), s + 1);
        TestEqual(label + TEXT(": vertex count"), batch.GetVertices().Num(), (s + 1) * HUDSHAPES_VERTS_PER_SHAPE);
        TestEqual(label + TEXT(": index count"), batch.GetIndices().Num(), (s + 1) * HUDSHAPES_INDICES_PER_SHAPE);
        HudShapesCheckIndices(*this, batch, s);

        const int32 alpha = FMath::RoundToInt(FMath::Clamp(period, 1.0f, SOL::Hologram::HUD_DASH_MAX_PERIOD_PX));
        TestEqual(label + TEXT(": expected alpha from the spec"), alpha, expectedAlphas[s]);
        HudShapesCheckParams(*this, batch, s, lineVertices[0].TexCoords[2], ESOLHudShapeKind::DashedLine, halfWidth,
            lineVertices[0].Color, alpha, 0);

        if (batch.GetVertices().Num() < (s + 1) * HUDSHAPES_VERTS_PER_SHAPE)
        {
            continue;
        }

        // Same quad as AddLine: positions and TexCoords[0..2]
        int32 nearestToA = INDEX_NONE;
        float nearestDistance = TNumericLimits<float>::Max();
        for (int32 v = 0; v < HUDSHAPES_VERTS_PER_SHAPE; ++v)
        {
            const FSlateVertex& vertex = batch.GetVertices()[s * HUDSHAPES_VERTS_PER_SHAPE + v];
            const FSlateVertex& reference = lineVertices[v];
            const FString vLabel = FString::Printf(TEXT("%s vertex %d"), *label, v);
            TestEqual(vLabel + TEXT(": position X"), vertex.Position.X, reference.Position.X, HUDSHAPES_POS_TOLERANCE);
            TestEqual(vLabel + TEXT(": position Y"), vertex.Position.Y, reference.Position.Y, HUDSHAPES_POS_TOLERANCE);
            for (int32 t = 0; t < 3; ++t)
            {
                TestEqual(FString::Printf(TEXT("%s: TexCoords[%d]"), *vLabel, t), vertex.TexCoords[t],
                    reference.TexCoords[t], HUDSHAPES_POS_TOLERANCE);
            }
            TestEqual(vLabel + TEXT(": R as the line's"), static_cast<int32>(vertex.Color.R),
                static_cast<int32>(reference.Color.R));
            TestEqual(vLabel + TEXT(": G as the line's"), static_cast<int32>(vertex.Color.G),
                static_cast<int32>(reference.Color.G));
            TestEqual(vLabel + TEXT(": B as the line's"), static_cast<int32>(vertex.Color.B),
                static_cast<int32>(reference.Color.B));
            const float distanceToA = FVector2f::Distance(HudShapesPos(vertex), a);
            if (distanceToA < nearestDistance)
            {
                nearestDistance = distanceToA;
                nearestToA = v;
            }
        }

        // Local X runs from a toward b: the vertex nearest a has negative local X
        if (nearestToA != INDEX_NONE)
        {
            TestTrue(label + TEXT(": vertex nearest a has negative local X"),
                HudShapesLocal(batch.GetVertices()[s * HUDSHAPES_VERTS_PER_SHAPE + nearestToA]).X < 0.0f);
        }
    }

    // A full batch drops it, counted, without growing the buffers
    FSOLHudShapeBatch fullBatch;
    fullBatch.Initialize(1);
    const int32 vertexMax = fullBatch.GetVertices().Max();
    const int32 indexMax = fullBatch.GetIndices().Max();
    TestTrue(TEXT("first dashed line fits"), fullBatch.AddDashedLine(a, b, halfWidth, 5.0f, color, intensity, pad));
    TestEqual(TEXT("nothing dropped while filling"), fullBatch.GetDroppedCount(), 0);
    TestFalse(TEXT("extra dashed line dropped"), fullBatch.AddDashedLine(a, b, halfWidth, 5.0f, color, intensity, pad));
    TestEqual(TEXT("one dropped"), fullBatch.GetDroppedCount(), 1);
    TestEqual(TEXT("count unchanged"), fullBatch.GetShapeCount(), 1);
    TestEqual(TEXT("vertex count unchanged"), fullBatch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE);
    TestEqual(TEXT("index count unchanged"), fullBatch.GetIndices().Num(), HUDSHAPES_INDICES_PER_SHAPE);
    TestEqual(TEXT("vertex capacity did not grow"), fullBatch.GetVertices().Max(), vertexMax);
    TestEqual(TEXT("index capacity did not grow"), fullBatch.GetIndices().Max(), indexMax);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesGlowScaleFeedTest, "SOLTest.HudShapes.GlowScaleFeed",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (Issue #37 SDD case 18, D16 / D17, written before the feed) The feed maps a HUD glow setting through HudGlowScale and
// reports a change only when the scale differs from the last one: always on the first update and after Reset, never
// for a repeat or for two settings that clamp to the same scale; NaN reads as the default setting
bool FSOLHudShapesGlowScaleFeedTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLHudShapeMath;
    FSOLGlowScaleFeed feed;
    TestEqual(TEXT("new: no scale yet"), feed.GetScale(), -1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("new: the default text alpha"), feed.GetTextAlpha(), SOL::Hologram::HUD_TEXT_GLOW_ALPHA,
        HUDSHAPES_TOLERANCE);

    // The first update always reports a change
    TestTrue(TEXT("first update: changed"), feed.Update(1.0f));
    TestEqual(TEXT("100%: HudGlowScale(1)"), feed.GetScale(), HudGlowScale(1.0f), HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("100%: its text alpha"), feed.GetTextAlpha(), TextGlowAlpha(HudGlowScale(1.0f)),
        HUDSHAPES_TOLERANCE);
    TestFalse(TEXT("the same setting: no change"), feed.Update(1.0f));

    // 0%: no glow, no outline
    TestTrue(TEXT("0%: changed"), feed.Update(0.0f));
    TestEqual(TEXT("0%: scale 0"), feed.GetScale(), 0.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("0%: alpha 0"), feed.GetTextAlpha(), 0.0f, HUDSHAPES_TOLERANCE);
    TestFalse(TEXT("0% again: no change"), feed.Update(0.0f));

    // 200%, then a setting past the end that clamps to the same scale
    TestTrue(TEXT("200%: changed"), feed.Update(2.0f));
    TestEqual(TEXT("200%: HudGlowScale(2)"), feed.GetScale(), HudGlowScale(2.0f), HUDSHAPES_TOLERANCE);
    TestFalse(TEXT("500% clamps to the same scale: no change"), feed.Update(5.0f));
    TestEqual(TEXT("500%: still HudGlowScale(2)"), feed.GetScale(), HudGlowScale(2.0f), HUDSHAPES_TOLERANCE);

    // NaN reads as the default setting
    TestTrue(TEXT("NaN after 200%: changed"), feed.Update(HUDSHAPES_NAN));
    TestEqual(TEXT("NaN: HudGlowScale(1)"), feed.GetScale(), HudGlowScale(1.0f), HUDSHAPES_TOLERANCE);
    TestFalse(TEXT("100% after NaN: no change"), feed.Update(1.0f));

    // Reset forgets the last scale, so the next update pushes again even for the same value
    feed.Reset();
    TestEqual(TEXT("reset: no scale"), feed.GetScale(), -1.0f, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("reset: the default text alpha"), feed.GetTextAlpha(), SOL::Hologram::HUD_TEXT_GLOW_ALPHA,
        HUDSHAPES_TOLERANCE);
    TestTrue(TEXT("after reset: the same value changes"), feed.Update(1.0f));
    TestEqual(TEXT("after reset: HudGlowScale(1)"), feed.GetScale(), HudGlowScale(1.0f), HUDSHAPES_TOLERANCE);
    return true;
}

// --- Per-shape glow override (issue #37 part 37b) ---

// Issue #37 card readouts (SDD 37 section 4.6, D10), written against the SDD 37 section 5 contract (case 13) before the
// production code: a shape's own glow factor rides in FSlateVertex::MaterialTexCoords as (g, 1); (0, 0) means "use the
// material's GlowScale"

namespace
{
    // The shapes HudShapesAddEveryKind adds, in the order added
    constexpr int32 HUDSHAPES_EVERY_KIND_COUNT = 6;
    const TCHAR* const HUDSHAPES_EVERY_KIND_NAMES[HUDSHAPES_EVERY_KIND_COUNT] = { TEXT("line"), TEXT("ring"),
        TEXT("arc"), TEXT("ellipse"), TEXT("dashed line"), TEXT("panel") };

    // A glow factor inside the sanitizer's range, used as the override (not the default level, so a replaced
    // override is told apart from the replacing one)
    constexpr float HUDSHAPES_OVERRIDE_SCALE = 0.45f;

    // The vertex value of a shape with no override (use the material's GlowScale)
    const FVector2f HUDSHAPES_NO_OVERRIDE(0.0f, 0.0f);

    //////////////////////////////////////////////////////////////////////////
    // Adds one line, ring, arc, ellipse, dashed line and panel, in that order; returns how many were added
    int32 HudShapesAddEveryKind(FSOLHudShapeBatch& batch)
    {
        using namespace SOL::Hologram;
        constexpr float halfWidth = HUD_LINE_HALF_WIDTH_PX;
        constexpr float pad = HUD_GLOW_PAD_PX;
        constexpr float intensity = 0.8f;
        const FLinearColor color(0.2f, 0.6f, 1.0f, 1.0f);
        const FVector2f a(40.0f, 30.0f);
        const FVector2f b(120.0f, 90.0f);
        int32 added = 0;
        added += batch.AddLine(a, b, halfWidth, color, intensity, pad) ? 1 : 0;
        added += batch.AddRing(a, 12.0f, halfWidth, color, intensity, pad) ? 1 : 0;
        added += batch.AddArc(b, 20.0f, halfWidth, 0.7f, 1.0f, color, intensity, pad) ? 1 : 0;
        added += batch.AddEllipse(a, 40.0f, 20.0f, halfWidth, color, intensity, pad) ? 1 : 0;
        added += batch.AddDashedLine(a, b, halfWidth, 6.0f, color, intensity, pad) ? 1 : 0;
        added += batch.AddPanel(b, FVector2f(30.0f, 15.0f), color, intensity, 0.25f, pad) ? 1 : 0;
        return added;
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks that all four vertices of one shape carry MaterialTexCoords == expected
    void HudShapesCheckGlowOverride(FAutomationTestBase& test, const FSOLHudShapeBatch& batch, const int32 shapeIndex,
        const FVector2f& expected, const FString& label)
    {
        const TArray<FSlateVertex>& vertices = batch.GetVertices();
        const int32 first = shapeIndex * HUDSHAPES_VERTS_PER_SHAPE;
        if (!test.TestTrue(label + TEXT(": vertex buffer holds the shape"),
            vertices.Num() >= first + HUDSHAPES_VERTS_PER_SHAPE))
        {
            return;
        }
        for (int32 v = 0; v < HUDSHAPES_VERTS_PER_SHAPE; ++v)
        {
            const FVector2f actual = vertices[first + v].MaterialTexCoords;
            const FString where = FString::Printf(TEXT("%s: vertex %d"), *label, v);
            test.TestEqual(where + TEXT(": glow factor (x)"), actual.X, expected.X, HUDSHAPES_TOLERANCE);
            test.TestEqual(where + TEXT(": override flag (y)"), actual.Y, expected.Y, HUDSHAPES_TOLERANCE);
        }
    }

    //////////////////////////////////////////////////////////////////////////
    // Checks the six shapes HudShapesAddEveryKind added from firstShape on all carry MaterialTexCoords == expected
    void HudShapesCheckEveryKindOverride(FAutomationTestBase& test, const FSOLHudShapeBatch& batch,
        const int32 firstShape, const FVector2f& expected, const FString& label)
    {
        for (int32 k = 0; k < HUDSHAPES_EVERY_KIND_COUNT; ++k)
        {
            HudShapesCheckGlowOverride(test, batch, firstShape + k, expected,
                FString::Printf(TEXT("%s: %s"), *label, HUDSHAPES_EVERY_KIND_NAMES[k]));
        }
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchGlowOverrideTest, "SOLTest.HudShapes.BatchGlowOverride",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (Issue #37 SDD case 13, D10, written before the override) Every kind of shape carries (0, 0) in MaterialTexCoords
// unless an override is set, then (sanitized g, 1) until ClearGlowOverride or Reset; shapes keep the value they were
// added with
bool FSOLHudShapesBatchGlowOverrideTest::RunTest(const FString& /*parameters*/)
{
    constexpr int32 count = HUDSHAPES_EVERY_KIND_COUNT;
    const FVector2f overridden(HUDSHAPES_OVERRIDE_SCALE, 1.0f);
    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);

    // A fresh batch: every kind uses the material's GlowScale
    TestEqual(TEXT("fresh: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, 0, HUDSHAPES_NO_OVERRIDE, TEXT("fresh"));

    // With an override set, the next shapes carry (g, 1); the shapes added before keep (0, 0)
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestEqual(TEXT("override: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, count, overridden, TEXT("override"));
    HudShapesCheckEveryKindOverride(*this, batch, 0, HUDSHAPES_NO_OVERRIDE, TEXT("added before the override"));

    // Cleared: (0, 0) again, and the overridden shapes keep theirs
    batch.ClearGlowOverride();
    TestEqual(TEXT("cleared: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, 2 * count, HUDSHAPES_NO_OVERRIDE, TEXT("cleared"));
    HudShapesCheckEveryKindOverride(*this, batch, count, overridden, TEXT("overridden, after the clear"));

    // An override of 0 (no glow) is flagged, so it is not the "use the material's" default
    batch.SetGlowOverride(0.0f);
    TestEqual(TEXT("override 0: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, 3 * count, FVector2f(0.0f, 1.0f), TEXT("override 0"));

    // Sanitized like SanitizeGlowScale: NaN reads 1, below 0 reads 0, past the bound reads the bound
    const struct { float In; FVector2f Want; const TCHAR* Name; } cases[] = {
        { HUDSHAPES_NAN, FVector2f(1.0f, 1.0f), TEXT("override NaN reads 1") },
        { -2.0f, FVector2f(0.0f, 1.0f), TEXT("override -2 reads 0") },
        { 9.0f, FVector2f(HUDSHAPES_SCALE_MAX, 1.0f), TEXT("override 9 reads the bound") },
        { HUDSHAPES_SCALE_MAX, FVector2f(HUDSHAPES_SCALE_MAX, 1.0f), TEXT("override at the bound kept") },
        { HUDSHAPES_LEVEL, FVector2f(HUDSHAPES_LEVEL, 1.0f), TEXT("override at the default level kept") },
    };
    int32 next = 4 * count;
    for (const auto& item : cases)
    {
        batch.SetGlowOverride(item.In);
        TestEqual(FString(item.Name) + TEXT(": every kind added"), HudShapesAddEveryKind(batch), count);
        HudShapesCheckEveryKindOverride(*this, batch, next, item.Want, item.Name);
        next += count;
    }

    // A second SetGlowOverride replaces the first (two different values, so the check is not tautological)
    static_assert(HUDSHAPES_OVERRIDE_SCALE != static_cast<float>(SOL::Hologram::HUD_GLOW_DEFAULT_LEVEL),
        "the replaced and replacing overrides must differ");
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    batch.SetGlowOverride(HUDSHAPES_LEVEL);
    TestEqual(TEXT("replaced: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, next, FVector2f(HUDSHAPES_LEVEL, 1.0f), TEXT("replaced"));

    // Reset clears an override left set: the next frame's shapes use the material's GlowScale
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    batch.Reset();
    TestEqual(TEXT("after reset: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, 0, HUDSHAPES_NO_OVERRIDE, TEXT("after reset"));

    // Clearing with no override set is harmless
    batch.ClearGlowOverride();
    TestEqual(TEXT("clear twice: every kind added"), HudShapesAddEveryKind(batch), count);
    HudShapesCheckEveryKindOverride(*this, batch, count, HUDSHAPES_NO_OVERRIDE, TEXT("clear with none set"));
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchGlowOverrideVertexTest, "SOLTest.HudShapes.BatchGlowOverrideVertex",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (Issue #37 SDD case 13) The override changes only MaterialTexCoords: the same shapes added with and without one have
// identical positions, local frames, size and kind packing, colours, pixel sizes and indices
bool FSOLHudShapesBatchGlowOverrideVertexTest::RunTest(const FString& /*parameters*/)
{
    FSOLHudShapeBatch plain;
    plain.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    FSOLHudShapeBatch overridden;
    overridden.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    overridden.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestEqual(TEXT("plain: every kind added"), HudShapesAddEveryKind(plain), HUDSHAPES_EVERY_KIND_COUNT);
    TestEqual(TEXT("overridden: every kind added"), HudShapesAddEveryKind(overridden), HUDSHAPES_EVERY_KIND_COUNT);
    TestEqual(TEXT("same shape count"), overridden.GetShapeCount(), plain.GetShapeCount());

    const TArray<FSlateVertex>& a = plain.GetVertices();
    const TArray<FSlateVertex>& b = overridden.GetVertices();
    if (!TestEqual(TEXT("same vertex count"), b.Num(), a.Num()))
    {
        return false;
    }
    for (int32 i = 0; i < a.Num(); ++i)
    {
        const FString label = FString::Printf(TEXT("%s vertex %d"),
            HUDSHAPES_EVERY_KIND_NAMES[i / HUDSHAPES_VERTS_PER_SHAPE], i % HUDSHAPES_VERTS_PER_SHAPE);
        TestTrue(label + TEXT(": position"), a[i].Position == b[i].Position);
        for (int32 t = 0; t < 4; ++t)
        {
            TestEqual(FString::Printf(TEXT("%s: TexCoords[%d]"), *label, t), b[i].TexCoords[t], a[i].TexCoords[t]);
        }
        TestTrue(label + TEXT(": colour"), a[i].Color == b[i].Color);
        TestTrue(label + TEXT(": secondary colour"), a[i].SecondaryColor == b[i].SecondaryColor);
        TestTrue(label + TEXT(": pixel size"), a[i].PixelSize[0] == b[i].PixelSize[0]
            && a[i].PixelSize[1] == b[i].PixelSize[1]);
        TestTrue(label + TEXT(": the override is the only difference"),
            b[i].MaterialTexCoords == FVector2f(HUDSHAPES_OVERRIDE_SCALE, 1.0f));
    }

    const TArray<SlateIndex>& ia = plain.GetIndices();
    const TArray<SlateIndex>& ib = overridden.GetIndices();
    if (TestEqual(TEXT("same index count"), ib.Num(), ia.Num()))
    {
        bool bSame = true;
        for (int32 i = 0; i < ia.Num(); ++i)
        {
            bSame &= ia[i] == ib[i];
        }
        TestTrue(TEXT("same indices"), bSame);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchGlowOverrideCapacityTest,
    "SOLTest.HudShapes.BatchGlowOverrideCapacity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (Issue #37 SDD case 13) An override set on a full batch still drops and counts shapes, without growing the buffers,
// and a shape that fits after a Reset carries no override
bool FSOLHudShapesBatchGlowOverrideCapacityTest::RunTest(const FString& /*parameters*/)
{
    constexpr float halfWidth = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FVector2f a(0.0f, 0.0f);
    const FVector2f b(10.0f, 0.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(1);
    const int32 vertexMax = batch.GetVertices().Max();
    const int32 indexMax = batch.GetIndices().Max();
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestTrue(TEXT("first line fits"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    TestFalse(TEXT("second line dropped"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    TestEqual(TEXT("one dropped"), batch.GetDroppedCount(), 1);
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("vertex capacity did not grow"), batch.GetVertices().Max(), vertexMax);
    TestEqual(TEXT("index capacity did not grow"), batch.GetIndices().Max(), indexMax);
    HudShapesCheckGlowOverride(*this, batch, 0, FVector2f(HUDSHAPES_OVERRIDE_SCALE, 1.0f), TEXT("the kept line"));

    batch.Reset();
    TestTrue(TEXT("after reset a line fits"), batch.AddLine(a, b, halfWidth, FLinearColor::White, 1.0f, pad));
    HudShapesCheckGlowOverride(*this, batch, 0, HUDSHAPES_NO_OVERRIDE, TEXT("after reset"));
    TestEqual(TEXT("reset: vertex capacity kept"), batch.GetVertices().Max(), vertexMax);
    return true;
}

// --- Rounded panel (issue #61 part 61f): a rounded rectangle with its own corner radius and a 1 px edge ---

// Written against the 61f contract before the production code: kind RoundedPanel (5) is a rounded rectangle (half size
// hx, hy; corner radius r clamped to [0, min(hx, hy)]; r = 0 a sharp rectangle) filled fully inside, over a 1 px
// (HUD_ROUNDED_PANEL_EDGE_PX) linear edge centred on its outline and not at all outside, with the Panel's scanlines and
// flicker. Size 1 = hx, the kind's size parameter = hy (as a Panel), the corner radius rides exactly in
// MaterialTexCoords.x with y = 0 (the size slot cannot hold hy and r to 0.01 px both), alpha = the fill

namespace
{
    constexpr float HUDSHAPES_ROUNDED_TOLERANCE = 0.01f;    // Decoded sizes and the carried corner radius (px)
    constexpr float HUDSHAPES_ROUNDED_CORNER = 4.0f;        // The keyboard icon's corner at UI scale 1

    //////////////////////////////////////////////////////////////////////////
    // Returns the point at `fraction` x r from the top-right corner arc's centre along the outward 45 degree diagonal
    FVector2f HudShapesCornerDiagonal(const FVector2f& half, const float cornerPx, const float fraction)
    {
        const FVector2f arcCenter(half.X - cornerPx, half.Y - cornerPx);
        return arcCenter + FVector2f(UE_INV_SQRT_2, UE_INV_SQRT_2) * (fraction * cornerPx);
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedPanelKindIdTest, "SOLTest.HudShapes.RoundedPanelKindId",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The material branches on the kind ids: the existing kinds keep theirs, the rounded panel is the next one, 5, and the
// rounded outline (61f look round 2) the one after it, 6
bool FSOLHudShapesRoundedPanelKindIdTest::RunTest(const FString& /*parameters*/)
{
    TestEqual(TEXT("Line"), static_cast<int32>(ESOLHudShapeKind::Line), 0);
    TestEqual(TEXT("Arc"), static_cast<int32>(ESOLHudShapeKind::Arc), 1);
    TestEqual(TEXT("Panel"), static_cast<int32>(ESOLHudShapeKind::Panel), 2);
    TestEqual(TEXT("Ellipse"), static_cast<int32>(ESOLHudShapeKind::Ellipse), 3);
    TestEqual(TEXT("DashedLine"), static_cast<int32>(ESOLHudShapeKind::DashedLine), 4);
    TestEqual(TEXT("RoundedPanel"), static_cast<int32>(ESOLHudShapeKind::RoundedPanel), 5);
    TestEqual(TEXT("RoundedOutline"), static_cast<int32>(ESOLHudShapeKind::RoundedOutline), 6);
    TestEqual(TEXT("1 px edge"), static_cast<float>(SOL::Hologram::HUD_ROUNDED_PANEL_EDGE_PX), 1.0f);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedPanelDistanceTest, "SOLTest.HudShapes.RoundedPanelDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The rounded rectangle's signed distance: -min(half) at the centre, 0 on the edge midpoints, rounded by the given
// corner (clamped to [0, min(half)]); r = 0 is a sharp rectangle; the same as the Panel's box at an in-range corner
bool FSOLHudShapesRoundedPanelDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::RoundedPanelDistancePx;
    const FVector2f half(12.0f, 9.0f);
    constexpr float r = HUDSHAPES_ROUNDED_CORNER;
    TestEqual(TEXT("centre is -min(half)"), RoundedPanelDistancePx(FVector2f::ZeroVector, half, r), -9.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("right edge midpoint"), RoundedPanelDistancePx(FVector2f(half.X, 0.0f), half, r), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("bottom edge midpoint"), RoundedPanelDistancePx(FVector2f(0.0f, half.Y), half, r), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("2 px outside along -X"), RoundedPanelDistancePx(FVector2f(-half.X - 2.0f, 0.0f), half, r), 2.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("3 px inside along -Y"), RoundedPanelDistancePx(FVector2f(0.0f, -half.Y + 3.0f), half, r), -3.0f,
        HUDSHAPES_TOLERANCE);

    // On the corner arc the distance is the distance from the arc's centre minus r, in all four quadrants
    for (const FVector2f sign : { FVector2f(1.0f, 1.0f), FVector2f(-1.0f, 1.0f), FVector2f(1.0f, -1.0f),
        FVector2f(-1.0f, -1.0f) })
    {
        const FVector2f inside = HudShapesCornerDiagonal(half, r, 0.8f) * sign;
        const FVector2f outside = HudShapesCornerDiagonal(half, r, 1.2f) * sign;
        TestEqual(FString::Printf(TEXT("0.8 r on the diagonal (%+.0f, %+.0f)"), sign.X, sign.Y),
            RoundedPanelDistancePx(inside, half, r), -0.2f * r, HUDSHAPES_POS_TOLERANCE);
        TestEqual(FString::Printf(TEXT("1.2 r on the diagonal (%+.0f, %+.0f)"), sign.X, sign.Y),
            RoundedPanelDistancePx(outside, half, r), 0.2f * r, HUDSHAPES_POS_TOLERANCE);
    }
    TestEqual(TEXT("the sharp corner is outside by sqrt(2) r - r"), RoundedPanelDistancePx(half, half, r),
        r * UE_SQRT_2 - r, HUDSHAPES_POS_TOLERANCE);

    // A sharp rectangle (r = 0, or a negative r read as 0): the corner point lies on the outline
    TestEqual(TEXT("r = 0: the corner is on the edge"), RoundedPanelDistancePx(half, half, 0.0f), 0.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("r < 0 reads as 0"), RoundedPanelDistancePx(half, half, -3.0f), 0.0f, HUDSHAPES_POS_TOLERANCE);

    // r clamps to min(half): a huge corner draws the stadium of r = min(half)
    const FVector2f probe(half.X - 1.0f, half.Y - 1.0f);
    TestEqual(TEXT("r clamps to min(half)"), RoundedPanelDistancePx(probe, half, 100.0f),
        RoundedPanelDistancePx(probe, half, half.Y), HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the clamp helper"), SOLHudShapeMath::RoundedPanelCornerPx(half, 100.0f), half.Y,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the clamp helper: in range"), SOLHudShapeMath::RoundedPanelCornerPx(half, r), r,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the clamp helper: negative"), SOLHudShapeMath::RoundedPanelCornerPx(half, -2.0f), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("the clamp helper: a negative half size"),
        SOLHudShapeMath::RoundedPanelCornerPx(FVector2f(-1.0f, 5.0f), 3.0f), 0.0f, HUDSHAPES_TOLERANCE);

    // At an in-range corner it is the same box as the Panel's (the existing mirror is unchanged)
    for (const FVector2f p : { FVector2f(3.0f, -2.0f), FVector2f(11.5f, 8.5f), FVector2f(-14.0f, 10.0f) })
    {
        TestEqual(TEXT("same box as PanelDistancePx"), RoundedPanelDistancePx(p, half, r),
            SOLHudShapeMath::PanelDistancePx(p, half, r), HUDSHAPES_TOLERANCE);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedPanelFillTest, "SOLTest.HudShapes.RoundedPanelFill",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The fill is full inside, falls linearly to 0 over a 1 px edge centred on the outline (half at d = 0), 0 outside,
// and carries the Panel's scanlines; the corner arc at 0.8 r is filled and at 1.2 r empty
bool FSOLHudShapesRoundedPanelFillTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::RoundedPanelFill;
    constexpr float fill = 0.25f;
    constexpr float row = 0.0f;         // sin(pi x 0) = 0: no scanline term
    constexpr float noStrength = 0.0f;
    TestEqual(TEXT("deep inside: full"), RoundedPanelFill(-20.0f, fill, row, noStrength), fill, HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("half a pixel inside: full"), RoundedPanelFill(-0.5f, fill, row, noStrength), fill,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("a quarter pixel inside: 3/4"), RoundedPanelFill(-0.25f, fill, row, noStrength), 0.75f * fill,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("on the outline: half"), RoundedPanelFill(0.0f, fill, row, noStrength), 0.5f * fill,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("a quarter pixel outside: 1/4"), RoundedPanelFill(0.25f, fill, row, noStrength), 0.25f * fill,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("half a pixel outside: empty"), RoundedPanelFill(0.5f, fill, row, noStrength), 0.0f,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("far outside: empty"), RoundedPanelFill(30.0f, fill, row, noStrength), 0.0f, HUDSHAPES_TOLERANCE);

    // No 8 px feather: 1 px inside is already the full fill, where a Panel is still fading in
    TestEqual(TEXT("no feather"), RoundedPanelFill(-1.0f, fill, row, noStrength), fill, HUDSHAPES_TOLERANCE);
    TestTrue(TEXT("a Panel still feathers there"), SOLHudShapeMath::PanelFill(-1.0f, fill, row, noStrength) < fill);

    // The same scanline modulation as the Panel (deep inside both are fill x the scanline term)
    for (const float strength : { 0.0f, 0.5f, 1.0f })
    {
        for (const float screenY : { 0.5f, 101.5f, 7.25f })
        {
            TestEqual(FString::Printf(TEXT("scanlines as the Panel's (strength %.1f, row %.2f)"), strength, screenY),
                RoundedPanelFill(-50.0f, fill, screenY, strength),
                SOLHudShapeMath::PanelFill(-50.0f, fill, screenY, strength), HUDSHAPES_TOLERANCE);
        }
    }
    TestEqual(TEXT("scanlines scale the edge too"), RoundedPanelFill(0.0f, fill, 0.5f, 1.0f),
        0.5f * fill * (1.0f + static_cast<float>(SOL::Hologram::HUD_PANEL_SCANLINE)), HUDSHAPES_TOLERANCE);

    // The icon's corner (r = 4 px): filled at 0.8 r on the diagonal, empty at 1.2 r
    const FVector2f half(12.0f, 9.0f);
    constexpr float r = HUDSHAPES_ROUNDED_CORNER;
    const float dIn = SOLHudShapeMath::RoundedPanelDistancePx(HudShapesCornerDiagonal(half, r, 0.8f), half, r);
    const float dOut = SOLHudShapeMath::RoundedPanelDistancePx(HudShapesCornerDiagonal(half, r, 1.2f), half, r);
    TestEqual(TEXT("corner: 0.8 r is filled"), RoundedPanelFill(dIn, fill, row, noStrength), fill,
        HUDSHAPES_TOLERANCE);
    TestEqual(TEXT("corner: 1.2 r is empty"), RoundedPanelFill(dOut, fill, row, noStrength), 0.0f,
        HUDSHAPES_TOLERANCE);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedPanelPackingTest, "SOLTest.HudShapes.RoundedPanelPacking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The rounded panel's half height packs into the kind slot as a Panel's does and round-trips to 0.01 px up to 512 px;
// the older kinds still decode as themselves, and a value past the last kind decodes as the last (the rounded outline
// since 61f look round 2)
bool FSOLHudShapesRoundedPanelPackingTest::RunTest(const FString& /*parameters*/)
{
    const float halfYs[] = { 0.0f, 0.5f, 6.75f, 9.0f, 123.456f, 400.0f, 511.99f, 512.0f };
    for (const float halfY : halfYs)
    {
        const FString label = FString::Printf(TEXT("half Y %.3f"), halfY);
        const float encoded = SOLHudShapeMath::EncodeKind(ESOLHudShapeKind::RoundedPanel, halfY);
        TestEqual(label + TEXT(": encoded"), encoded,
            5.0f * SOL::Hologram::HUD_SHAPE_KIND_STRIDE + halfY, HUDSHAPES_ROUNDED_TOLERANCE);
        ESOLHudShapeKind kind = ESOLHudShapeKind::Line;
        float decoded = -1.0f;
        SOLHudShapeMath::DecodeKind(encoded, kind, decoded);
        TestTrue(label + TEXT(": kind round-trips"), kind == ESOLHudShapeKind::RoundedPanel);
        TestEqual(label + TEXT(": half Y round-trips"), decoded, halfY, HUDSHAPES_ROUNDED_TOLERANCE);
    }

    // The older kinds are unchanged by the new one
    const ESOLHudShapeKind older[] = { ESOLHudShapeKind::Line, ESOLHudShapeKind::Arc, ESOLHudShapeKind::Panel,
        ESOLHudShapeKind::Ellipse, ESOLHudShapeKind::DashedLine };
    for (const ESOLHudShapeKind expected : older)
    {
        ESOLHudShapeKind kind = ESOLHudShapeKind::Line;
        float decoded = -1.0f;
        SOLHudShapeMath::DecodeKind(SOLHudShapeMath::EncodeKind(expected, 7.5f), kind, decoded);
        TestTrue(FString::Printf(TEXT("kind %d decodes as itself"), static_cast<int32>(expected)), kind == expected);
        TestEqual(FString::Printf(TEXT("kind %d param"), static_cast<int32>(expected)), decoded, 7.5f,
            HUDSHAPES_KIND_TOLERANCE);
    }
    ESOLHudShapeKind past = ESOLHudShapeKind::Line;
    float pastParam = 0.0f;
    SOLHudShapeMath::DecodeKind(9.0f * SOL::Hologram::HUD_SHAPE_KIND_STRIDE, past, pastParam);
    TestTrue(TEXT("past the last kind: the last kind (RoundedOutline)"), past == ESOLHudShapeKind::RoundedOutline);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchRoundedPanelTest, "SOLTest.HudShapes.BatchRoundedPanel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A rounded panel is an axis-aligned quad around its centre grown by the pad (at least half the 1 px edge), with its
// half size in the size params, its fill in alpha and its clamped corner radius exactly in MaterialTexCoords (r, 0),
// a glow override or not (the fill kinds have no glow); it fails and counts a drop when the batch is full
bool FSOLHudShapesBatchRoundedPanelTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(31.5f, 120.25f);
    const FVector2f half(12.0f, 9.0f);
    constexpr float pad = SOL::Hologram::HUD_PANEL_QUAD_PAD_PX;
    const FLinearColor color(0.3f, 0.7f, 1.0f, 1.0f);
    constexpr float intensity = 0.9f;
    constexpr float fill = 0.15f;
    constexpr float corner = HUDSHAPES_ROUNDED_CORNER;
    const FColor rgb = (color * intensity).ToFColorSRGB();

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("rounded panel added"), batch.AddRoundedPanel(center, half, corner, color, intensity, fill, pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    HudShapesCheckIndices(*this, batch, 0);
    HudShapesCheckParams(*this, batch, 0, half.X, ESOLHudShapeKind::RoundedPanel, half.Y, rgb,
        FMath::RoundToInt(255.0f * fill), 1);
    HudShapesCheckCorners(*this, batch, 0, half + FVector2f(pad, pad));
    HudShapesCheckGlowOverride(*this, batch, 0, FVector2f(corner, 0.0f), TEXT("corner carried"));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f offset = HudShapesPos(vertex) - center;
        const FVector2f local = HudShapesLocal(vertex);
        TestEqual(TEXT("local.x = pos.x - centre.x"), local.X, offset.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("local.y = pos.y - centre.y"), local.Y, offset.Y, HUDSHAPES_POS_TOLERANCE);
    }

    // Exact corner carriage across the range, clamped to [0, min(half)]
    const FVector2f big(300.0f, 64.0f);
    TestTrue(TEXT("fractional corner"), batch.AddRoundedPanel(center, big, 2.6875f, color, intensity, fill, pad));
    HudShapesCheckGlowOverride(*this, batch, 1, FVector2f(2.6875f, 0.0f), TEXT("fractional corner"));
    TestTrue(TEXT("64 px corner"), batch.AddRoundedPanel(center, big, 64.0f, color, intensity, fill, pad));
    HudShapesCheckGlowOverride(*this, batch, 2, FVector2f(64.0f, 0.0f), TEXT("64 px corner"));
    TestTrue(TEXT("too-large corner"), batch.AddRoundedPanel(center, half, 50.0f, color, intensity, fill, pad));
    HudShapesCheckGlowOverride(*this, batch, 3, FVector2f(half.Y, 0.0f), TEXT("clamped to min(half)"));
    TestTrue(TEXT("negative corner"), batch.AddRoundedPanel(center, half, -1.0f, color, intensity, fill, pad));
    HudShapesCheckGlowOverride(*this, batch, 4, FVector2f(0.0f, 0.0f), TEXT("negative reads as 0"));

    // The fill clamps to [0, 1]
    TestTrue(TEXT("over-full"), batch.AddRoundedPanel(center, half, corner, color, intensity, 1.7f, pad));
    HudShapesCheckParams(*this, batch, 5, half.X, ESOLHudShapeKind::RoundedPanel, half.Y, rgb, 255, 1);
    TestTrue(TEXT("negative fill"), batch.AddRoundedPanel(center, half, corner, color, intensity, -0.2f, pad));
    HudShapesCheckParams(*this, batch, 6, half.X, ESOLHudShapeKind::RoundedPanel, half.Y, rgb, 0, 1);

    // A pad below half the edge still covers the edge's outer half pixel
    TestTrue(TEXT("no pad"), batch.AddRoundedPanel(center, half, corner, color, intensity, fill, 0.0f));
    HudShapesCheckCorners(*this, batch, 7,
        half + FVector2f(0.5f, 0.5f) * static_cast<float>(SOL::Hologram::HUD_ROUNDED_PANEL_EDGE_PX));

    // A glow override does not reach the rounded panel (it carries its corner), nor does it leak into later shapes
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestTrue(TEXT("under an override"), batch.AddRoundedPanel(center, half, corner, color, intensity, fill, pad));
    HudShapesCheckGlowOverride(*this, batch, 8, FVector2f(corner, 0.0f), TEXT("under an override"));
    TestTrue(TEXT("a line after it"), batch.AddLine(center, center + FVector2f(10.0f, 0.0f),
        SOL::Hologram::HUD_LINE_HALF_WIDTH_PX, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 9, FVector2f(HUDSHAPES_OVERRIDE_SCALE, 1.0f), TEXT("the line keeps it"));

    // Capacity: a full batch drops and counts it, no growth
    FSOLHudShapeBatch small;
    small.Initialize(1);
    const int32 vertexMax = small.GetVertices().Max();
    TestTrue(TEXT("first fits"), small.AddRoundedPanel(center, half, corner, color, intensity, fill, pad));
    TestFalse(TEXT("second dropped"), small.AddRoundedPanel(center, half, corner, color, intensity, fill, pad));
    TestEqual(TEXT("one dropped"), small.GetDroppedCount(), 1);
    TestEqual(TEXT("one shape"), small.GetShapeCount(), 1);
    TestEqual(TEXT("no growth"), small.GetVertices().Max(), vertexMax);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchRoundedPanelNeighboursTest,
    "SOLTest.HudShapes.BatchRoundedPanelNeighbours",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Adding a rounded panel leaves every other kind's vertices bit-identical: the six older kinds added before and after
// one match the same six added alone
bool FSOLHudShapesBatchRoundedPanelNeighboursTest::RunTest(const FString& /*parameters*/)
{
    FSOLHudShapeBatch alone;
    alone.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    HudShapesAddEveryKind(alone);
    FSOLHudShapeBatch mixed;
    mixed.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("rounded panel first"), mixed.AddRoundedPanel(FVector2f(5.0f, 6.0f), FVector2f(12.0f, 9.0f),
        HUDSHAPES_ROUNDED_CORNER, FLinearColor::White, 1.0f, 0.1f, 2.0f));
    HudShapesAddEveryKind(mixed);
    const TArray<FSlateVertex>& a = alone.GetVertices();
    const TArray<FSlateVertex>& b = mixed.GetVertices();
    if (!TestEqual(TEXT("one more quad"), b.Num(), a.Num() + HUDSHAPES_VERTS_PER_SHAPE))
    {
        return true;
    }
    for (int32 i = 0; i < a.Num(); ++i)
    {
        const FSlateVertex& x = a[i];
        const FSlateVertex& y = b[i + HUDSHAPES_VERTS_PER_SHAPE];
        const bool bSame = x.Position == y.Position && x.TexCoords[0] == y.TexCoords[0]
            && x.TexCoords[1] == y.TexCoords[1] && x.TexCoords[2] == y.TexCoords[2]
            && x.TexCoords[3] == y.TexCoords[3] && x.MaterialTexCoords == y.MaterialTexCoords && x.Color == y.Color;
        TestTrue(FString::Printf(TEXT("vertex %d unchanged"), i), bSame);
    }
    return true;
}

// --- Rounded outline (issue #61 part 61f, look round 2): one glow-lit stroke along a rounded rectangle ---

// Written against the 61f look round 2 contract before the production code (user answer 2026-12-09: the key menu
// icon's 4 lines + 4 arcs showed a 1 px side step, a halo seam and join hot pixels; draw the outline as ONE stroke).
// Kind RoundedOutline (6) draws the Line / Ring kinds' glow law (core + halo, SOLHudShapeMath::GlowProfile at the glow
// scale g) at the UNSIGNED distance from the BORDER of a rounded rectangle (half size hx, hy; corner radius r clamped
// as RoundedPanelCornerPx: [0, min(hx, hy)], r = 0 a sharp rectangle) minus the stroke's half width. Vertex carriage:
// size 1 = hx, the kind's size parameter = hy (as a RoundedPanel), colour = sRGB(colour x intensity),
// MaterialTexCoords = (clamped r, g) where g is the batch's current glow override (0 = none: the material's
// GlowScale). Where the stroke's half width rides is not part of the contract, so the alpha channel is not pinned. The
// material side (M_SOLHudShape's kind 6 branch) is not unit-testable here; these tests pin the CPU mirror and the
// vertex carriage

namespace
{
    // A 1 px stroke and the key menu icon's body at UI scale 1 (24 x 18 UI px)
    constexpr float HUDSHAPES_OUTLINE_HALF_WIDTH = SOL::Hologram::HUD_LINE_HALF_WIDTH_PX;
    const FVector2f HUDSHAPES_OUTLINE_HALF(12.0f, 9.0f);

    // The reference sweep: a grid over the body and 4 px around it, in quarter pixels
    constexpr float HUDSHAPES_OUTLINE_GRID_STEP = 0.25f;
    constexpr float HUDSHAPES_OUTLINE_GRID_MARGIN = 4.0f;

    // Signs of the four quadrants (corners): (+, +), (-, +), (+, -), (-, -)
    const FVector2f HUDSHAPES_QUADRANTS[] = { FVector2f(1.0f, 1.0f), FVector2f(-1.0f, 1.0f), FVector2f(1.0f, -1.0f),
        FVector2f(-1.0f, -1.0f) };

    //////////////////////////////////////////////////////////////////////////
    // Returns the distance from a point to the segment a-b
    float HudShapesSegmentDistance(const FVector2f& p, const FVector2f& a, const FVector2f& b)
    {
        const FVector2f ab = b - a;
        const float lengthSq = ab.SizeSquared();
        const float t = lengthSq > 0.0f ? FMath::Clamp(FVector2f::DotProduct(p - a, ab) / lengthSq, 0.0f, 1.0f) : 0.0f;
        return (p - (a + ab * t)).Size();
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the unsigned distance from a point to a rounded rectangle's border by brute force (the test's
    // reference): the nearest of its four straight edges and four quarter arcs, the corner clamped to [0, min(half)]
    float HudShapesReferenceOutline(const FVector2f& p, const FVector2f& half, const float cornerPx)
    {
        const float r = FMath::Clamp(cornerPx, 0.0f, FMath::Max(FMath::Min(half.X, half.Y), 0.0f));
        const float ix = half.X - r;    // The straight edges' half lengths
        const float iy = half.Y - r;
        float best = TNumericLimits<float>::Max();
        best = FMath::Min(best, HudShapesSegmentDistance(p, FVector2f(-ix, -half.Y), FVector2f(ix, -half.Y)));
        best = FMath::Min(best, HudShapesSegmentDistance(p, FVector2f(-ix, half.Y), FVector2f(ix, half.Y)));
        best = FMath::Min(best, HudShapesSegmentDistance(p, FVector2f(-half.X, -iy), FVector2f(-half.X, iy)));
        best = FMath::Min(best, HudShapesSegmentDistance(p, FVector2f(half.X, -iy), FVector2f(half.X, iy)));

        // Each quarter arc: inside its quadrant the distance to its circle, outside it to the arc's nearer end
        for (const FVector2f& sign : HUDSHAPES_QUADRANTS)
        {
            const FVector2f centre(ix * sign.X, iy * sign.Y);
            const FVector2f d = p - centre;
            if (d.X * sign.X >= 0.0f && d.Y * sign.Y >= 0.0f)
            {
                best = FMath::Min(best, FMath::Abs(d.Size() - r));
            }
            else
            {
                best = FMath::Min(best, (p - (centre + FVector2f(r * sign.X, 0.0f))).Size());
                best = FMath::Min(best, (p - (centre + FVector2f(0.0f, r * sign.Y))).Size());
            }
        }
        return best;
    }

    //////////////////////////////////////////////////////////////////////////
    // Adds one rounded outline of the icon body's size at a point with the default stroke and pad; true if added
    bool HudShapesAddIconOutline(FSOLHudShapeBatch& batch, const FVector2f& center)
    {
        return batch.AddRoundedOutline(center, HUDSHAPES_OUTLINE_HALF, HUDSHAPES_ROUNDED_CORNER,
            HUDSHAPES_OUTLINE_HALF_WIDTH, FLinearColor(0.2f, 0.6f, 1.0f, 1.0f), 0.7f, SOL::Hologram::HUD_GLOW_PAD_PX);
    }
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedOutlineDistanceTest, "SOLTest.HudShapes.RoundedOutlineDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The outline's distance is the unsigned distance to the rounded rectangle's border: 0 on it, the same 3 px inside and
// outside an edge, min(half) at the centre, r at a corner arc's centre, 0 on the arcs and correct along their diagonal
// in all four quadrants, symmetric; r = 0 is a sharp rectangle's outline, r clamps to [0, min(half)]; it equals
// |RoundedPanelDistancePx| and a brute-force reference over a grid, and is never negative
bool FSOLHudShapesRoundedOutlineDistanceTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::RoundedOutlineDistancePx;
    const FVector2f half = HUDSHAPES_OUTLINE_HALF;
    constexpr float r = HUDSHAPES_ROUNDED_CORNER;

    // On the border: the four edge midpoints
    for (const FVector2f p : { FVector2f(half.X, 0.0f), FVector2f(-half.X, 0.0f), FVector2f(0.0f, half.Y),
        FVector2f(0.0f, -half.Y) })
    {
        TestEqual(FString::Printf(TEXT("edge midpoint (%.0f, %.0f) is on the border"), p.X, p.Y),
            RoundedOutlineDistancePx(p, half, r), 0.0f, HUDSHAPES_POS_TOLERANCE);
    }

    // Unsigned: 3 px outside and 3 px inside an edge both read 3
    TestEqual(TEXT("3 px outside along +X"), RoundedOutlineDistancePx(FVector2f(half.X + 3.0f, 0.0f), half, r), 3.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("3 px inside along +X"), RoundedOutlineDistancePx(FVector2f(half.X - 3.0f, 0.0f), half, r), 3.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("3 px outside along -Y"), RoundedOutlineDistancePx(FVector2f(0.0f, -half.Y - 3.0f), half, r), 3.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("3 px inside along -Y"), RoundedOutlineDistancePx(FVector2f(0.0f, -half.Y + 3.0f), half, r), 3.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("the centre is min(half) from the border"), RoundedOutlineDistancePx(FVector2f::ZeroVector, half, r),
        FMath::Min(half.X, half.Y), HUDSHAPES_POS_TOLERANCE);

    // The corner arcs, in all four quadrants: the arc's centre is r from the border, a point on the arc (on the
    // diagonal and off it) is on the border, 0.8 r and 1.2 r on the diagonal are 0.2 r from it
    const float offAngle = FMath::DegreesToRadians(20.0f);
    for (const FVector2f& sign : HUDSHAPES_QUADRANTS)
    {
        const FString quadrant = FString::Printf(TEXT("(%+.0f, %+.0f)"), sign.X, sign.Y);
        const FVector2f arcCentre = (half - FVector2f(r, r)) * sign;
        TestEqual(TEXT("arc centre is r from the border ") + quadrant, RoundedOutlineDistancePx(arcCentre, half, r), r,
            HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("on the arc, on the diagonal ") + quadrant,
            RoundedOutlineDistancePx(HudShapesCornerDiagonal(half, r, 1.0f) * sign, half, r), 0.0f,
            HUDSHAPES_POS_TOLERANCE);
        const FVector2f offDiagonal = arcCentre + FVector2f(FMath::Cos(offAngle), FMath::Sin(offAngle)) * r * sign;
        TestEqual(TEXT("on the arc, 20 degrees off the edge ") + quadrant,
            RoundedOutlineDistancePx(offDiagonal, half, r), 0.0f, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("0.8 r on the diagonal ") + quadrant,
            RoundedOutlineDistancePx(HudShapesCornerDiagonal(half, r, 0.8f) * sign, half, r), 0.2f * r,
            HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("1.2 r on the diagonal ") + quadrant,
            RoundedOutlineDistancePx(HudShapesCornerDiagonal(half, r, 1.2f) * sign, half, r), 0.2f * r,
            HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("the sharp corner is sqrt(2) r - r outside ") + quadrant,
            RoundedOutlineDistancePx(half * sign, half, r), r * UE_SQRT_2 - r, HUDSHAPES_POS_TOLERANCE);
    }

    // Symmetric in X and Y
    for (const FVector2f p : { FVector2f(3.0f, 7.0f), FVector2f(10.5f, 6.25f), FVector2f(14.0f, 2.0f),
        FVector2f(1.0f, 11.5f), FVector2f(9.0f, 8.0f) })
    {
        const float value = RoundedOutlineDistancePx(p, half, r);
        const FString label = FString::Printf(TEXT("symmetric at (%.2f, %.2f)"), p.X, p.Y);
        TestEqual(label + TEXT(": -x"), RoundedOutlineDistancePx(FVector2f(-p.X, p.Y), half, r), value,
            HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": -y"), RoundedOutlineDistancePx(FVector2f(p.X, -p.Y), half, r), value,
            HUDSHAPES_TOLERANCE);
        TestEqual(label + TEXT(": -x -y"), RoundedOutlineDistancePx(FVector2f(-p.X, -p.Y), half, r), value,
            HUDSHAPES_TOLERANCE);
    }

    // r = 0 (or a negative r, read as 0): a sharp rectangle's outline
    TestEqual(TEXT("r = 0: the corner is on the border"), RoundedOutlineDistancePx(half, half, 0.0f), 0.0f,
        HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("r = 0: 3-4-5 past the corner"), RoundedOutlineDistancePx(half + FVector2f(3.0f, 4.0f), half, 0.0f),
        5.0f, HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("r = 0: just inside the corner, nearest edge 1 px"),
        RoundedOutlineDistancePx(half - FVector2f(1.0f, 2.0f), half, 0.0f), 1.0f, HUDSHAPES_POS_TOLERANCE);
    TestEqual(TEXT("r < 0 reads as 0"), RoundedOutlineDistancePx(half, half, -3.0f), 0.0f, HUDSHAPES_POS_TOLERANCE);

    // r clamps to min(half): a huge corner draws the stadium of r = min(half)
    const FVector2f probe(half.X - 1.0f, half.Y - 1.0f);
    TestEqual(TEXT("r clamps to min(half)"), RoundedOutlineDistancePx(probe, half, 100.0f),
        RoundedOutlineDistancePx(probe, half, FMath::Min(half.X, half.Y)), HUDSHAPES_TOLERANCE);

    // Over a grid around the body at several corners (in range, fractional, a stadium, clamped, sharp): never
    // negative, |RoundedPanelDistancePx| and the brute-force reference
    for (const float corner : { 0.0f, 2.6875f, r, 9.0f, 100.0f })
    {
        int32 samples = 0;
        int32 negatives = 0;
        int32 panelMismatches = 0;
        int32 referenceMismatches = 0;
        FVector2f firstMismatch = FVector2f::ZeroVector;
        const int32 stepsX = FMath::RoundToInt(2.0f * (half.X + HUDSHAPES_OUTLINE_GRID_MARGIN)
            / HUDSHAPES_OUTLINE_GRID_STEP);
        const int32 stepsY = FMath::RoundToInt(2.0f * (half.Y + HUDSHAPES_OUTLINE_GRID_MARGIN)
            / HUDSHAPES_OUTLINE_GRID_STEP);
        for (int32 column = 0; column <= stepsX; ++column)
        {
            for (int32 row = 0; row <= stepsY; ++row)
            {
                const FVector2f p(-half.X - HUDSHAPES_OUTLINE_GRID_MARGIN + column * HUDSHAPES_OUTLINE_GRID_STEP,
                    -half.Y - HUDSHAPES_OUTLINE_GRID_MARGIN + row * HUDSHAPES_OUTLINE_GRID_STEP);
                const float value = RoundedOutlineDistancePx(p, half, corner);
                ++samples;
                negatives += value < 0.0f ? 1 : 0;
                const bool bPanel = FMath::Abs(value
                    - FMath::Abs(SOLHudShapeMath::RoundedPanelDistancePx(p, half, corner))) <= HUDSHAPES_POS_TOLERANCE;
                const bool bReference = FMath::Abs(value - HudShapesReferenceOutline(p, half, corner))
                    <= HUDSHAPES_POS_TOLERANCE;
                firstMismatch = (!bPanel || !bReference) && panelMismatches + referenceMismatches == 0 ? p
                    : firstMismatch;
                panelMismatches += bPanel ? 0 : 1;
                referenceMismatches += bReference ? 0 : 1;
            }
        }
        const FString label = FString::Printf(TEXT("corner %.4f over %d samples"), corner, samples);
        TestEqual(label + TEXT(": never negative"), negatives, 0);
        TestEqual(FString::Printf(TEXT("%s: equals |RoundedPanelDistancePx| (first miss at (%.2f, %.2f))"), *label,
            firstMismatch.X, firstMismatch.Y), panelMismatches, 0);
        TestEqual(FString::Printf(TEXT("%s: equals the brute-force border distance (first miss at (%.2f, %.2f))"),
            *label, firstMismatch.X, firstMismatch.Y), referenceMismatches, 0);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedOutlineGlowTest, "SOLTest.HudShapes.RoundedOutlineGlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The outline's stroke is the Line kind's: along each straight edge RoundedOutlineDistancePx - w is the Line kind's
// capsule distance (LineDistancePx) to that edge, round each corner the full ring's (ArcDistancePx, half aperture pi)
// about the arc's centre; so its glow at a point, GlowProfile(RoundedOutlineDistancePx - w, g) (no new glow function),
// is the Line kind's GlowProfile(LineDistancePx, g) at that distance for every glow scale: 1 (the core) on the border,
// below 1% one glow pad outside the stroke
bool FSOLHudShapesRoundedOutlineGlowTest::RunTest(const FString& /*parameters*/)
{
    using SOLHudShapeMath::RoundedOutlineDistancePx;
    using SOLHudShapeMath::GlowProfile;
    const FVector2f half = HUDSHAPES_OUTLINE_HALF;
    constexpr float r = HUDSHAPES_ROUNDED_CORNER;
    constexpr float w = HUDSHAPES_OUTLINE_HALF_WIDTH;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;

    // The four straight edges as Line kinds: midpoint, direction along the edge, the outward normal, half length
    struct FHudShapesEdge
    {
        FVector2f Mid;
        FVector2f Along;
        FVector2f Out;
        float HalfLength;
        const TCHAR* Name;
    };
    const FHudShapesEdge edges[] = {
        { FVector2f(0.0f, -half.Y), FVector2f(1.0f, 0.0f), FVector2f(0.0f, -1.0f), half.X - r, TEXT("top") },
        { FVector2f(0.0f, half.Y), FVector2f(1.0f, 0.0f), FVector2f(0.0f, 1.0f), half.X - r, TEXT("bottom") },
        { FVector2f(-half.X, 0.0f), FVector2f(0.0f, 1.0f), FVector2f(-1.0f, 0.0f), half.Y - r, TEXT("left") },
        { FVector2f(half.X, 0.0f), FVector2f(0.0f, 1.0f), FVector2f(1.0f, 0.0f), half.Y - r, TEXT("right") } };
    const float alongFractions[] = { -1.0f, -0.5f, 0.0f, 0.3f, 1.0f };
    const float outOffsets[] = { -2.5f, -1.0f, -0.25f, 0.0f, 0.4f, 1.5f, 2.5f, 6.0f };   // Negative: inside
    for (const FHudShapesEdge& edge : edges)
    {
        for (const float fraction : alongFractions)
        {
            for (const float out : outOffsets)
            {
                const float along = fraction * edge.HalfLength;
                const FVector2f p = edge.Mid + edge.Along * along + edge.Out * out;
                TestEqual(FString::Printf(TEXT("%s edge: along %.2f out %.2f is the Line kind's distance"), edge.Name,
                    along, out), RoundedOutlineDistancePx(p, half, r) - w,
                    SOLHudShapeMath::LineDistancePx(FVector2f(along, out), edge.HalfLength, w),
                    HUDSHAPES_POS_TOLERANCE);
            }
        }
    }

    // The four corners as full rings about the arc centres, for points in the corner's quadrant (inside and outside)
    const float cornerOffsets[] = { 0.0f, 0.5f, 1.5f, 3.0f, 4.0f, 5.5f, 7.0f };
    for (const FVector2f& sign : HUDSHAPES_QUADRANTS)
    {
        const FVector2f arcCentre = (half - FVector2f(r, r)) * sign;
        for (const float a : cornerOffsets)
        {
            for (const float b : cornerOffsets)
            {
                const FVector2f local = FVector2f(a, b) * sign;
                TestEqual(FString::Printf(TEXT("corner (%+.0f, %+.0f) offset (%.1f, %.1f) is the ring's distance"),
                    sign.X, sign.Y, a, b), RoundedOutlineDistancePx(arcCentre + local, half, r) - w,
                    SOLHudShapeMath::ArcDistancePx(local, r, w, UE_PI), HUDSHAPES_POS_TOLERANCE);
            }
        }
    }

    // The glow: the Line kind's law at the outline's distance, for every sampled glow scale
    const FVector2f probes[] = { FVector2f(half.X, 0.0f), FVector2f(0.0f, -half.Y + 2.0f), FVector2f(0.0f, 0.0f),
        HudShapesCornerDiagonal(half, r, 1.0f), HudShapesCornerDiagonal(half, r, 0.5f),
        HudShapesCornerDiagonal(half, r, 1.6f) * FVector2f(-1.0f, 1.0f), FVector2f(half.X + 5.0f, -3.0f),
        FVector2f(-half.X - 20.0f, half.Y + 10.0f), FVector2f(half.X + pad + w, 0.0f) };
    for (const float g : HUDSHAPES_GLOW_SCALES)
    {
        for (const FVector2f& p : probes)
        {
            const float u = RoundedOutlineDistancePx(p, half, r);
            TestEqual(FString::Printf(TEXT("g %.2f at (%.2f, %.2f): the Line kind's glow at the outline distance"), g,
                p.X, p.Y), GlowProfile(u - w, g),
                GlowProfile(SOLHudShapeMath::LineDistancePx(FVector2f(0.0f, u), HUDSHAPES_LINE_HALF_LENGTH, w), g),
                HUDSHAPES_TOLERANCE);
        }
        TestEqual(FString::Printf(TEXT("g %.2f: the core (1) on the border"), g),
            GlowProfile(RoundedOutlineDistancePx(FVector2f(0.0f, half.Y), half, r) - w, g), 1.0f, HUDSHAPES_TOLERANCE);
        TestTrue(FString::Printf(TEXT("g %.2f: below 1%% one glow pad outside the stroke"), g),
            GlowProfile(RoundedOutlineDistancePx(FVector2f(half.X + pad + w, 0.0f), half, r) - w, g) < 0.01f);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesRoundedOutlinePackingTest, "SOLTest.HudShapes.RoundedOutlinePacking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// The rounded outline's half height packs into the kind slot (kind 6) as a rounded panel's does and round-trips to
// 0.01 px up to 512 px; every older kind still decodes as itself, and a value past the last kind decodes as the outline
bool FSOLHudShapesRoundedOutlinePackingTest::RunTest(const FString& /*parameters*/)
{
    const float halfYs[] = { 0.0f, 0.5f, 6.75f, 9.0f, 27.0f, 123.456f, 400.0f, 511.99f, 512.0f };
    for (const float halfY : halfYs)
    {
        const FString label = FString::Printf(TEXT("half Y %.3f"), halfY);
        const float encoded = SOLHudShapeMath::EncodeKind(ESOLHudShapeKind::RoundedOutline, halfY);
        TestEqual(label + TEXT(": encoded"), encoded, 6.0f * SOL::Hologram::HUD_SHAPE_KIND_STRIDE + halfY,
            HUDSHAPES_ROUNDED_TOLERANCE);
        ESOLHudShapeKind kind = ESOLHudShapeKind::Line;
        float decoded = -1.0f;
        SOLHudShapeMath::DecodeKind(encoded, kind, decoded);
        TestTrue(label + TEXT(": kind round-trips"), kind == ESOLHudShapeKind::RoundedOutline);
        TestEqual(label + TEXT(": half Y round-trips"), decoded, halfY, HUDSHAPES_ROUNDED_TOLERANCE);
    }

    // The older kinds are unchanged by the new one
    const ESOLHudShapeKind older[] = { ESOLHudShapeKind::Line, ESOLHudShapeKind::Arc, ESOLHudShapeKind::Panel,
        ESOLHudShapeKind::Ellipse, ESOLHudShapeKind::DashedLine, ESOLHudShapeKind::RoundedPanel };
    for (const ESOLHudShapeKind expected : older)
    {
        ESOLHudShapeKind kind = ESOLHudShapeKind::Line;
        float decoded = -1.0f;
        SOLHudShapeMath::DecodeKind(SOLHudShapeMath::EncodeKind(expected, 7.5f), kind, decoded);
        TestTrue(FString::Printf(TEXT("kind %d decodes as itself"), static_cast<int32>(expected)), kind == expected);
        TestEqual(FString::Printf(TEXT("kind %d param"), static_cast<int32>(expected)), decoded, 7.5f,
            HUDSHAPES_KIND_TOLERANCE);
    }

    // Past the last kind (and far past it) decodes as the last, the outline
    for (const float pastKind : { 7.0f, 9.0f })
    {
        ESOLHudShapeKind past = ESOLHudShapeKind::Line;
        float pastParam = 0.0f;
        SOLHudShapeMath::DecodeKind(pastKind * SOL::Hologram::HUD_SHAPE_KIND_STRIDE, past, pastParam);
        TestTrue(FString::Printf(TEXT("kind value %.0f clamps to the outline"), pastKind),
            past == ESOLHudShapeKind::RoundedOutline);
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchRoundedOutlineTest, "SOLTest.HudShapes.BatchRoundedOutline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// A rounded outline is one axis-aligned quad around its centre reaching half size + half width + pad (the stroke and
// its halo), its half size in the size params (kind 6), its colour a line's (sRGB(colour x intensity)), and its
// MaterialTexCoords (clamped corner, g): g the batch's glow override while one is set (sanitized; an override of 0
// as HUD_ROUNDED_OUTLINE_MIN_GLOW, since 0 means none), 0 with none or after ClearGlowOverride / Reset; adding it does
// not consume the override, which only changes MaterialTexCoords.y; its alpha is the stroke's half width as
// round(half width x HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX) whole steps, clamped to [0, 255] (at most 255 / 16 =
// 15.94 px); it fails and counts a drop when the batch is full
bool FSOLHudShapesBatchRoundedOutlineTest::RunTest(const FString& /*parameters*/)
{
    const FVector2f center(31.5f, 120.25f);
    const FVector2f half = HUDSHAPES_OUTLINE_HALF;
    constexpr float corner = HUDSHAPES_ROUNDED_CORNER;
    constexpr float halfWidth = HUDSHAPES_OUTLINE_HALF_WIDTH;
    constexpr float pad = SOL::Hologram::HUD_GLOW_PAD_PX;
    const FLinearColor color(0.3f, 0.7f, 1.0f, 1.0f);
    constexpr float intensity = 0.7f;
    const FColor rgb = (color * intensity).ToFColorSRGB();
    constexpr int32 exactAlpha = 0;     // Alpha tolerance: the half width travels exactly in whole 1/16 px steps
    TestEqual(TEXT("HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX (1/16 px steps)"),
        SOL::Hologram::HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX, 16.0f);

    FSOLHudShapeBatch batch;
    batch.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
    TestTrue(TEXT("rounded outline added"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    TestEqual(TEXT("one shape"), batch.GetShapeCount(), 1);
    TestEqual(TEXT("four vertices"), batch.GetVertices().Num(), HUDSHAPES_VERTS_PER_SHAPE);
    HudShapesCheckIndices(*this, batch, 0);
    HudShapesCheckParams(*this, batch, 0, half.X, ESOLHudShapeKind::RoundedOutline, half.Y, rgb,
        FMath::RoundToInt(halfWidth * 16.0f), exactAlpha);
    HudShapesCheckCorners(*this, batch, 0, half + FVector2f(halfWidth + pad, halfWidth + pad));
    HudShapesCheckGlowOverride(*this, batch, 0, FVector2f(corner, 0.0f), TEXT("no override: (corner, 0)"));
    for (const FSlateVertex& vertex : batch.GetVertices())
    {
        const FVector2f offset = HudShapesPos(vertex) - center;
        const FVector2f local = HudShapesLocal(vertex);
        TestEqual(TEXT("local.x = pos.x - centre.x"), local.X, offset.X, HUDSHAPES_POS_TOLERANCE);
        TestEqual(TEXT("local.y = pos.y - centre.y"), local.Y, offset.Y, HUDSHAPES_POS_TOLERANCE);
    }

    // A wider stroke and another pad: the quad follows both
    TestTrue(TEXT("wide stroke, pad 3"), batch.AddRoundedOutline(center, half, corner, 2.0f, color, intensity, 3.0f));
    HudShapesCheckParams(*this, batch, 1, half.X, ESOLHudShapeKind::RoundedOutline, half.Y, rgb, 32, exactAlpha);
    HudShapesCheckCorners(*this, batch, 1, half + FVector2f(2.0f + 3.0f, 2.0f + 3.0f));

    // No pad: the quad still holds the whole stroke
    TestTrue(TEXT("no pad"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, 0.0f));
    for (int32 v = 2 * HUDSHAPES_VERTS_PER_SHAPE; v < 3 * HUDSHAPES_VERTS_PER_SHAPE
        && v < batch.GetVertices().Num(); ++v)
    {
        const FVector2f local = HudShapesLocal(batch.GetVertices()[v]);
        TestTrue(FString::Printf(TEXT("no pad: vertex %d holds the stroke"), v),
            FMath::Abs(local.X) >= half.X + halfWidth - HUDSHAPES_POS_TOLERANCE
            && FMath::Abs(local.Y) >= half.Y + halfWidth - HUDSHAPES_POS_TOLERANCE);
    }

    // Exact corner carriage across the range, clamped to [0, min(half)] (shapes 3 to 6)
    const FVector2f big(300.0f, 64.0f);
    TestTrue(TEXT("fractional corner"), batch.AddRoundedOutline(center, big, 2.6875f, halfWidth, color, intensity,
        pad));
    HudShapesCheckGlowOverride(*this, batch, 3, FVector2f(2.6875f, 0.0f), TEXT("fractional corner"));
    TestTrue(TEXT("64 px corner"), batch.AddRoundedOutline(center, big, 64.0f, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 4, FVector2f(64.0f, 0.0f), TEXT("64 px corner"));
    TestTrue(TEXT("too-large corner"), batch.AddRoundedOutline(center, half, 50.0f, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 5, FVector2f(half.Y, 0.0f), TEXT("clamped to min(half)"));
    TestTrue(TEXT("negative corner"), batch.AddRoundedOutline(center, half, -1.0f, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 6, FVector2f(0.0f, 0.0f), TEXT("negative reads as 0"));

    // Under an override the outline carries (corner, g), and the override stays set for the shapes after it
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestTrue(TEXT("under an override"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    HudShapesCheckGlowOverride(*this, batch, 7, FVector2f(corner, HUDSHAPES_OVERRIDE_SCALE),
        TEXT("override: (corner, g)"));
    TestTrue(TEXT("a line after it"), batch.AddLine(center, center + FVector2f(10.0f, 0.0f), halfWidth, color,
        intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 8, FVector2f(HUDSHAPES_OVERRIDE_SCALE, 1.0f),
        TEXT("the line after it keeps (g, 1)"));
    TestTrue(TEXT("a second outline"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    HudShapesCheckGlowOverride(*this, batch, 9, FVector2f(corner, HUDSHAPES_OVERRIDE_SCALE),
        TEXT("the second outline keeps (corner, g)"));

    // The override is sanitized as SetGlowOverride does: past the bound reads the bound, NaN reads 1
    batch.SetGlowOverride(9.0f);
    TestTrue(TEXT("override 9"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 10, FVector2f(corner, HUDSHAPES_SCALE_MAX), TEXT("override 9: the bound"));
    batch.SetGlowOverride(HUDSHAPES_NAN);
    TestTrue(TEXT("override NaN"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 11, FVector2f(corner, 1.0f), TEXT("override NaN: 1"));
    batch.SetGlowOverride(HUDSHAPES_LEVEL);
    TestTrue(TEXT("override at the level"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    HudShapesCheckGlowOverride(*this, batch, 12, FVector2f(corner, HUDSHAPES_LEVEL), TEXT("override at the level"));

    // An override of 0 (no halo) cannot ride as 0 (that means none): the outline carries HUD_ROUNDED_OUTLINE_MIN_GLOW,
    // a line after it the plain (0, 1)
    batch.SetGlowOverride(0.0f);
    TestTrue(TEXT("override 0"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 13, FVector2f(corner, SOL::Hologram::HUD_ROUNDED_OUTLINE_MIN_GLOW),
        TEXT("override 0: (corner, MIN_GLOW)"));
    TestTrue(TEXT("override 0: carried g above 0"), batch.GetVertices().Num() > 13 * HUDSHAPES_VERTS_PER_SHAPE
        && batch.GetVertices()[13 * HUDSHAPES_VERTS_PER_SHAPE].MaterialTexCoords.Y > 0.0f);
    TestTrue(TEXT("override 0: a line after it"), batch.AddLine(center, center + FVector2f(10.0f, 0.0f), halfWidth,
        color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 14, FVector2f(0.0f, 1.0f), TEXT("override 0: the line keeps (0, 1)"));

    // Cleared: (corner, 0) again for the outline and (0, 0) for a line
    batch.ClearGlowOverride();
    TestTrue(TEXT("after the clear"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    HudShapesCheckGlowOverride(*this, batch, 15, FVector2f(corner, 0.0f), TEXT("cleared: (corner, 0)"));
    TestTrue(TEXT("a line after the clear"), batch.AddLine(center, center + FVector2f(10.0f, 0.0f), halfWidth, color,
        intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 16, HUDSHAPES_NO_OVERRIDE, TEXT("cleared: the line uses the material's"));

    // The half width's alpha across the range (no .5 ties): whole 1/16 px steps, 0 at 0, and clamped at 255 from the
    // largest representable half width 255 / 16 = 15.9375 px up
    struct FWidthAlpha
    {
        float HalfWidthPx;
        int32 Alpha;
    };
    constexpr FWidthAlpha widthAlphas[] = { { 0.0f, 0 }, { 0.02f, 0 }, { 0.1f, 2 }, { 1.3f, 21 }, { 2.0f, 32 },
        { 15.9f, 254 }, { 15.94f, 255 }, { 16.0f, 255 }, { 40.0f, 255 } };
    for (const FWidthAlpha& entry : widthAlphas)
    {
        FSOLHudShapeBatch one;
        one.Initialize(1);
        TestTrue(FString::Printf(TEXT("half width %.2f added"), entry.HalfWidthPx), one.AddRoundedOutline(center,
            half, corner, entry.HalfWidthPx, color, intensity, pad));
        HudShapesCheckParams(*this, one, 0, half.X, ESOLHudShapeKind::RoundedOutline, half.Y, rgb, entry.Alpha,
            exactAlpha);
    }

    // Reset clears an override left set
    batch.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    batch.Reset();
    TestTrue(TEXT("after reset"), batch.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    HudShapesCheckGlowOverride(*this, batch, 0, FVector2f(corner, 0.0f), TEXT("after reset: (corner, 0)"));

    // The override changes only MaterialTexCoords.y: the same outline with and without one has the same positions,
    // TexCoords, colour and MaterialTexCoords.x
    FSOLHudShapeBatch plain;
    plain.Initialize(1);
    FSOLHudShapeBatch overridden;
    overridden.Initialize(1);
    overridden.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
    TestTrue(TEXT("plain outline"), plain.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    TestTrue(TEXT("overridden outline"), overridden.AddRoundedOutline(center, half, corner, halfWidth, color,
        intensity, pad));
    if (TestEqual(TEXT("same vertex count"), overridden.GetVertices().Num(), plain.GetVertices().Num()))
    {
        for (int32 i = 0; i < plain.GetVertices().Num(); ++i)
        {
            const FSlateVertex& a = plain.GetVertices()[i];
            const FSlateVertex& b = overridden.GetVertices()[i];
            const bool bSame = a.Position == b.Position && a.TexCoords[0] == b.TexCoords[0]
                && a.TexCoords[1] == b.TexCoords[1] && a.TexCoords[2] == b.TexCoords[2]
                && a.TexCoords[3] == b.TexCoords[3] && a.Color == b.Color
                && a.MaterialTexCoords.X == b.MaterialTexCoords.X;
            TestTrue(FString::Printf(TEXT("vertex %d: only MaterialTexCoords.y differs"), i), bSame);
        }
    }

    // Capacity: a full batch drops and counts it, no growth
    FSOLHudShapeBatch small;
    small.Initialize(1);
    const int32 vertexMax = small.GetVertices().Max();
    TestTrue(TEXT("first fits"), small.AddRoundedOutline(center, half, corner, halfWidth, color, intensity, pad));
    TestFalse(TEXT("second dropped"), small.AddRoundedOutline(center, half, corner, halfWidth, color, intensity,
        pad));
    TestEqual(TEXT("one dropped"), small.GetDroppedCount(), 1);
    TestEqual(TEXT("one shape"), small.GetShapeCount(), 1);
    TestEqual(TEXT("no growth"), small.GetVertices().Max(), vertexMax);
    return true;
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesBatchRoundedOutlineNeighboursTest,
    "SOLTest.HudShapes.BatchRoundedOutlineNeighbours",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// Adding rounded outlines leaves every other kind's vertices bit-identical, with and without a glow override: the six
// older kinds added between two outlines match the same six added alone
bool FSOLHudShapesBatchRoundedOutlineNeighboursTest::RunTest(const FString& /*parameters*/)
{
    for (const bool bOverride : { false, true })
    {
        const FString what = bOverride ? TEXT("with an override") : TEXT("without an override");
        FSOLHudShapeBatch alone;
        alone.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
        FSOLHudShapeBatch mixed;
        mixed.Initialize(SOL::Hologram::HUD_MAX_SHAPES);
        if (bOverride)
        {
            alone.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
            mixed.SetGlowOverride(HUDSHAPES_OVERRIDE_SCALE);
        }
        HudShapesAddEveryKind(alone);
        TestTrue(what + TEXT(": outline first"), HudShapesAddIconOutline(mixed, FVector2f(5.0f, 6.0f)));
        HudShapesAddEveryKind(mixed);
        TestTrue(what + TEXT(": outline last"), HudShapesAddIconOutline(mixed, FVector2f(50.0f, 60.0f)));
        const TArray<FSlateVertex>& a = alone.GetVertices();
        const TArray<FSlateVertex>& b = mixed.GetVertices();
        if (!TestEqual(what + TEXT(": two more quads"), b.Num(), a.Num() + 2 * HUDSHAPES_VERTS_PER_SHAPE))
        {
            continue;
        }
        for (int32 i = 0; i < a.Num(); ++i)
        {
            const FSlateVertex& x = a[i];
            const FSlateVertex& y = b[i + HUDSHAPES_VERTS_PER_SHAPE];
            const bool bSame = x.Position == y.Position && x.TexCoords[0] == y.TexCoords[0]
                && x.TexCoords[1] == y.TexCoords[1] && x.TexCoords[2] == y.TexCoords[2]
                && x.TexCoords[3] == y.TexCoords[3] && x.MaterialTexCoords == y.MaterialTexCoords
                && x.Color == y.Color;
            TestTrue(FString::Printf(TEXT("%s: vertex %d unchanged"), *what, i), bSame);
        }
    }
    return true;
}

namespace
{
    // The material asset (Tools/UI/create_hud_shape_material.py): the Custom node's description, its variable pins
    // (the script's variable_pins) and constant pins (its CONSTANT_PINS, each fed by a Constant node holding the
    // SOLConstants.h value), and two code lines of the kind 5 and kind 6 branches it emits
    const TCHAR* const HUDSHAPES_MATERIAL_NODE = TEXT("SOLHudShape");
    const TCHAR* const HUDSHAPES_MATERIAL_VARIABLE_PINS[] = { TEXT("Local"), TEXT("Params"), TEXT("VColor"),
        TEXT("VAlpha"), TEXT("Time"), TEXT("Strength"), TEXT("Composite"), TEXT("ViewW"), TEXT("ViewH"),
        TEXT("GlowScale"), TEXT("GlowOverride") };
    const TCHAR* const HUDSHAPES_MATERIAL_CONSTANT_PINS[] = { TEXT("KindStride"), TEXT("RowCells"), TEXT("Scroll"),
        TEXT("SignSpeed"), TEXT("SignOffset"), TEXT("JitterMax"), TEXT("Sharp"), TEXT("Corner"), TEXT("CoreFMax"),
        TEXT("CoreF"), TEXT("HaloW"), TEXT("HaloS"), TEXT("HaloP"), TEXT("Feather"), TEXT("PanelScan"),
        TEXT("ColorGain"), TEXT("Grain"), TEXT("Scan"), TEXT("B1"), TEXT("B2"), TEXT("B3"), TEXT("Pad"),
        TEXT("DisplayGamma"), TEXT("TimeWrap"), TEXT("Lattice"), TEXT("HashF"), TEXT("HashS"), TEXT("CoreHalf"),
        TEXT("PadFade"), TEXT("ToneGain"), TEXT("TonePower"), TEXT("Flicker"), TEXT("FlickerRate"),
        TEXT("FlickerOffset"), TEXT("DashFraction"), TEXT("RoundedEdge"), TEXT("OutlineSteps") };
    const TCHAR* const HUDSHAPES_MATERIAL_KIND5_LINE = TEXT("const bool isRoundedPanel = kind >= 4.5 && kind < 5.5;");
    const TCHAR* const HUDSHAPES_MATERIAL_KIND6_LINE = TEXT("d = abs(d) - VAlpha * 255.0 / OutlineSteps;");

#if WITH_EDITORONLY_DATA
    //////////////////////////////////////////////////////////////////////////
    // Returns the Custom node's input of a name, or nullptr
    const FCustomInput* HudShapesMaterialInput(const UMaterialExpressionCustom& custom, const TCHAR* name)
    {
        return custom.Inputs.FindByPredicate([name](const FCustomInput& input)
        {
            return input.InputName == FName(name);
        });
    }

    //////////////////////////////////////////////////////////////////////////
    // Asserts a constant pin is fed by a Constant node holding the C++ value (as the script writes it, a float)
    void HudShapesCheckMaterialConstant(FAutomationTestBase& test, const UMaterialExpressionCustom& custom,
        const TCHAR* pin, const double expected, const TCHAR* constantName)
    {
        const FCustomInput* input = HudShapesMaterialInput(custom, pin);
        const UMaterialExpressionConstant* constant = input != nullptr
            ? Cast<UMaterialExpressionConstant>(input->Input.Expression) : nullptr;
        if (test.TestNotNull(FString::Printf(TEXT("%s pin fed by a Constant node"), pin), constant))
        {
            test.TestEqual(FString::Printf(TEXT("%s = %s"), pin, constantName), constant->R,
                static_cast<float>(expected));
        }
    }
#endif
}

//////////////////////////////////////////////////////////////////////////
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLHudShapesMaterialAssetTest, "SOLTest.HudShapes.MaterialAsset",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

//////////////////////////////////////////////////////////////////////////
// (61f review, test-after) The asset at SOL::Paths::HUD_SHAPE_MATERIAL matches its generator script and the C++
// encoding, so a stale asset (the script or SOLConstants.h changed, the material not rebuilt) fails here: its
// SOLHudShape Custom node has exactly the script's pins, KindStride / OutlineSteps / RoundedEdge are fed by Constant
// nodes holding HUD_SHAPE_KIND_STRIDE / HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX / HUD_ROUNDED_PANEL_EDGE_PX, and its
// code holds the rounded panel (kind 5) and rounded outline (kind 6) branches. Reads editor-only material data (no
// RHI needed)
bool FSOLHudShapesMaterialAssetTest::RunTest(const FString& /*parameters*/)
{
    const UMaterial* material = LoadObject<UMaterial>(nullptr, SOL::Paths::HUD_SHAPE_MATERIAL);
    if (!TestNotNull(TEXT("M_SOLHudShape loads as a UMaterial"), material))
    {
        return false;
    }
#if WITH_EDITORONLY_DATA
    // The one SOLHudShape Custom node
    const UMaterialExpressionCustom* custom = nullptr;
    int32 customCount = 0;
    for (const TObjectPtr<UMaterialExpression>& expression : material->GetExpressions())
    {
        const UMaterialExpressionCustom* candidate = Cast<UMaterialExpressionCustom>(expression.Get());
        if (candidate != nullptr && candidate->Description == HUDSHAPES_MATERIAL_NODE)
        {
            custom = candidate;
            ++customCount;
        }
    }
    TestEqual(TEXT("one SOLHudShape Custom node"), customCount, 1);
    if (custom == nullptr)
    {
        AddError(TEXT("the SOLHudShape Custom node is missing (rebuild the material with the script)"));
        return false;
    }

    // Exactly the script's pins, each present
    TestEqual(TEXT("pin count = variable + constant pins"), custom->Inputs.Num(),
        static_cast<int32>(UE_ARRAY_COUNT(HUDSHAPES_MATERIAL_VARIABLE_PINS) + UE_ARRAY_COUNT(
        HUDSHAPES_MATERIAL_CONSTANT_PINS)));
    for (const TCHAR* pin : HUDSHAPES_MATERIAL_VARIABLE_PINS)
    {
        TestNotNull(FString::Printf(TEXT("variable pin %s"), pin), HudShapesMaterialInput(*custom, pin));
    }
    for (const TCHAR* pin : HUDSHAPES_MATERIAL_CONSTANT_PINS)
    {
        TestNotNull(FString::Printf(TEXT("constant pin %s"), pin), HudShapesMaterialInput(*custom, pin));
    }

    // The encoding constants the C++ packs with
    HudShapesCheckMaterialConstant(*this, *custom, TEXT("KindStride"), SOL::Hologram::HUD_SHAPE_KIND_STRIDE,
        TEXT("HUD_SHAPE_KIND_STRIDE"));
    HudShapesCheckMaterialConstant(*this, *custom, TEXT("OutlineSteps"),
        SOL::Hologram::HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX, TEXT("HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX"));
    HudShapesCheckMaterialConstant(*this, *custom, TEXT("RoundedEdge"), SOL::Hologram::HUD_ROUNDED_PANEL_EDGE_PX,
        TEXT("HUD_ROUNDED_PANEL_EDGE_PX"));

    // The kind 5 and kind 6 branches of the shader code
    TestTrue(TEXT("code: the rounded panel (kind 5) branch"), custom->Code.Contains(HUDSHAPES_MATERIAL_KIND5_LINE));
    TestTrue(TEXT("code: the rounded outline (kind 6) branch"), custom->Code.Contains(HUDSHAPES_MATERIAL_KIND6_LINE));
#else
    AddError(TEXT("needs the editor-only material graph (WITH_EDITORONLY_DATA)"));
#endif
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
