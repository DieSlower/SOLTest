/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomReadback.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Tests for the target zoom precision rig's read-back metrics (SOLTargetZoomReadback, SDD 56 4.4, part 56c).
// Test-after: written after the code, from the metric definitions in the header. Panel px: x right, y down, pixel i
// covers [i, i + 1) with its centre at i + 0.5.

// Helpers here carry names unique across the test files so unity builds do not collide
namespace
{
    //////////////////////////////////////////////////////////////////////////
    // Checks both components of a 2D vector against expected values within a tolerance
    void TZRExpect2D(FAutomationTestBase& test, const TCHAR* label, const FVector2D& actual, const FVector2D& expected,
        double tolerance)
    {
        test.TestEqual(FString::Printf(TEXT("%s x"), label), actual.X, expected.X, tolerance);
        test.TestEqual(FString::Printf(TEXT("%s y"), label), actual.Y, expected.Y, tolerance);
    }

    //////////////////////////////////////////////////////////////////////////
    // A square of half size h turned by an angle about a centre, as four corners
    TArray<FVector2D> TZRTurnedSquare(const FVector2D& centre, double h, double angleRad)
    {
        TArray<FVector2D> corners;
        const double c = FMath::Cos(angleRad);
        const double s = FMath::Sin(angleRad);
        for (const FVector2D& p : { FVector2D(-h, -h), FVector2D(h, -h), FVector2D(h, h), FVector2D(-h, h) })
        {
            corners.Add(centre + FVector2D(c * p.X - s * p.Y, s * p.X + c * p.Y));
        }
        return corners;
    }

    //////////////////////////////////////////////////////////////////////////
    // Rasterizes a polygon's hull and returns its coverage centroid and mean edges over the polygon's middle bands
    void TZRMeasure(TArray<FVector2D> points, int32 side, int32 supersample, const FSOLZoomEdgeBands* fixedBands,
        FVector2D& outCentroid, FSOLZoomEdges& outEdges)
    {
        using namespace SOLTargetZoomReadback;
        TArray<FVector2D> hull;
        ConvexHull(points, hull);
        TArray<float> coverage;
        RasterizeConvexCoverage(hull, side, supersample, coverage);
        double sum = 0.0;
        CoverageCentroid(coverage, side, outCentroid, sum);
        outEdges = MeanEdgeCrossings(coverage, side, fixedBands != nullptr ? *fixedBands : MiddleBands(hull, side));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomReadbackHullTest, "SOLTest.TargetZoomReadback.HullCentroidSpan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// The convex hull drops interior points, the centroid and area of a triangle, row and column spans, middle bands
bool FSOLTargetZoomReadbackHullTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomReadback;
    TArray<FVector2D> points = { FVector2D(10, 20), FVector2D(50, 20), FVector2D(50, 60), FVector2D(10, 60),
        FVector2D(30, 40), FVector2D(20, 30), FVector2D(30, 20) };
    TArray<FVector2D> hull;
    ConvexHull(points, hull);
    TestEqual(TEXT("hull: four corners (interior and edge points dropped)"), hull.Num(), 4);

    FVector2D centroid;
    double area = 0.0;
    TestTrue(TEXT("rectangle centroid valid"), PolygonCentroid(hull, centroid, area));
    TZRExpect2D(*this, TEXT("rectangle centroid"), centroid, FVector2D(30.0, 40.0), 1.0e-12);
    TestEqual(TEXT("rectangle area"), area, 1600.0, 1.0e-9);
    const TArray<FVector2D> triangle = { FVector2D(0, 0), FVector2D(3, 0), FVector2D(0, 3) };
    TestTrue(TEXT("triangle centroid valid"), PolygonCentroid(triangle, centroid, area));
    TZRExpect2D(*this, TEXT("triangle centroid"), centroid, FVector2D(1.0, 1.0), 1.0e-12);
    TestEqual(TEXT("triangle area"), area, 4.5, 1.0e-12);
    TArray<FVector2D> two = { FVector2D(0, 0), FVector2D(1, 1) };
    ConvexHull(two, hull);
    TestEqual(TEXT("two points: no hull"), hull.Num(), 0);

    // Spans of the triangle: row y = 1 spans x 0..2, column x = 2 spans y 0..1, a missing line
    double lo = 0.0;
    double hi = 0.0;
    TestTrue(TEXT("row span"), ConvexSpan(triangle, 1.0, true, lo, hi));
    TestEqual(TEXT("row span min"), lo, 0.0, 1.0e-12);
    TestEqual(TEXT("row span max"), hi, 2.0, 1.0e-12);
    TestTrue(TEXT("column span"), ConvexSpan(triangle, 2.0, false, lo, hi));
    TestEqual(TEXT("column span min"), lo, 0.0, 1.0e-12);
    TestEqual(TEXT("column span max"), hi, 1.0, 1.0e-12);
    TestFalse(TEXT("row outside"), ConvexSpan(triangle, 4.0, true, lo, hi));

    // Middle bands of the rectangle 10..50 x 20..60: centres in [20, 40] and [30, 50]
    const TArray<FVector2D> rectangle = { FVector2D(10, 20), FVector2D(50, 20), FVector2D(50, 60), FVector2D(10, 60) };
    const FSOLZoomEdgeBands bands = MiddleBands(rectangle, 100);
    TestEqual(TEXT("bands: first row"), bands.RowFirst, 30);
    TestEqual(TEXT("bands: last row"), bands.RowLast, 49);
    TestEqual(TEXT("bands: first column"), bands.ColFirst, 20);
    TestEqual(TEXT("bands: last column"), bands.ColLast, 39);
    const FSOLZoomEdges exact = ExactEdgeCrossings(rectangle, bands);
    TestTrue(TEXT("exact edges valid"), exact.bValid);
    TestEqual(TEXT("exact left"), exact.Left, 10.0, 1.0e-12);
    TestEqual(TEXT("exact right"), exact.Right, 50.0, 1.0e-12);
    TestEqual(TEXT("exact top"), exact.Top, 20.0, 1.0e-12);
    TestEqual(TEXT("exact bottom"), exact.Bottom, 60.0, 1.0e-12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomReadbackRasterTest, "SOLTest.TargetZoomReadback.RasterDownsample",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// The CPU raster counts samples whose centres are inside, its sum is the sampled area; box downsampling; bilinear
bool FSOLTargetZoomReadbackRasterTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomReadback;

    // A rectangle 10.25..30.75 x 20.5..40.0 at 4 samples per px: 82 sample columns and 78 sample rows
    const TArray<FVector2D> rectangle = { FVector2D(10.25, 20.5), FVector2D(30.75, 20.5), FVector2D(30.75, 40.0),
        FVector2D(10.25, 40.0) };
    TArray<float> coverage;
    RasterizeConvexCoverage(rectangle, 64, 4, coverage);
    FVector2D centroid;
    double sum = 0.0;
    TestTrue(TEXT("raster centroid valid"), CoverageCentroid(coverage, 64, centroid, sum));
    TestEqual(TEXT("raster sum = sampled area"), sum, 20.5 * 19.5, 1.0e-3);
    TZRExpect2D(*this, TEXT("raster centroid near the true centre"), centroid, FVector2D(20.5, 30.25), 0.02);
    TestEqual(TEXT("pixel inside: full"), coverage[30 * 64 + 20], 1.0f, 1.0e-6f);
    TestEqual(TEXT("left edge pixel: 3 of 4 columns"), coverage[30 * 64 + 10], 0.75f, 1.0e-6f);
    TestEqual(TEXT("pixel outside: empty"), coverage[10 * 64 + 5], 0.0f, 1.0e-6f);

    // Box downsampling of a 4 x 4 image by 2, divided by the reference
    const TArray<float> source = { 1, 1, 0, 0,  1, 1, 0, 0,  2, 2, 2, 0,  2, 2, 0, 0 };
    TArray<float> small;
    BoxDownsample(source, 2, 2, 2.0, small);
    TestEqual(TEXT("downsample: four pixels"), small.Num(), 4);
    TestEqual(TEXT("downsample top left"), small[0], 0.5f, 1.0e-6f);
    TestEqual(TEXT("downsample top right"), small[1], 0.0f, 1.0e-6f);
    TestEqual(TEXT("downsample bottom left"), small[2], 1.0f, 1.0e-6f);
    TestEqual(TEXT("downsample bottom right"), small[3], 0.25f, 1.0e-6f);

    // Bilinear: halfway between the pixel centres, clamped outside
    const TArray<float> image = { 0, 1,  2, 3 };
    TestEqual(TEXT("bilinear centre"), SampleBilinear(image, 2, 1.0, 1.0), 1.5, 1.0e-12);
    TestEqual(TEXT("bilinear pixel centre"), SampleBilinear(image, 2, 1.5, 0.5), 1.0, 1.0e-12);
    TestEqual(TEXT("bilinear clamped"), SampleBilinear(image, 2, -5.0, 9.0), 2.0, 1.0e-12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomReadbackTrianglesTest, "SOLTest.TargetZoomReadback.TriangleRaster",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// The triangle raster: two triangles of a rectangle match the convex raster, an overlapping triangle counts once
bool FSOLTargetZoomReadbackTrianglesTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomReadback;
    const TArray<FVector2D> corners = { FVector2D(5.3, 7.1), FVector2D(40.7, 7.1), FVector2D(40.7, 30.9),
        FVector2D(5.3, 30.9), FVector2D(20.0, 15.0) };
    const TArray<uint32> twoTriangles = { 0, 1, 2, 0, 2, 3 };
    const TArray<uint32> withOverlap = { 0, 1, 2, 0, 2, 3, 0, 1, 4 };
    TArray<uint8> mask;
    TArray<float> triangles;
    TArray<float> overlap;
    TArray<float> convex;
    RasterizeTriangleCoverage(corners, twoTriangles, 48, 4, mask, triangles);
    RasterizeTriangleCoverage(corners, withOverlap, 48, 4, mask, overlap);
    RasterizeConvexCoverage(TArrayView<const FVector2D>(corners.GetData(), 4), 48, 4, convex);
    float worstSplit = 0.0f;
    float worstOverlap = 0.0f;
    for (int32 i = 0; i < convex.Num(); ++i)
    {
        worstSplit = FMath::Max(worstSplit, FMath::Abs(triangles[i] - convex[i]));
        worstOverlap = FMath::Max(worstOverlap, FMath::Abs(overlap[i] - convex[i]));
    }
    TestTrue(TEXT("two triangles of the rectangle match its convex raster"), worstSplit <= 1.0f / 16.0f + 1.0e-6f);
    TestTrue(TEXT("an overlapping triangle adds nothing"), worstOverlap <= 1.0f / 16.0f + 1.0e-6f);
    TestEqual(TEXT("an inside pixel is full once"), overlap[15 * 48 + 20], 1.0f, 1.0e-6f);
    FVector2D a;
    FVector2D b;
    double sumA = 0.0;
    double sumB = 0.0;
    CoverageCentroid(triangles, 48, a, sumA);
    CoverageCentroid(convex, 48, b, sumB);
    TestEqual(TEXT("same sampled area"), sumA, sumB, 0.2);
    TestEqual(TEXT("an out-of-range index is skipped"), [&]()
    {
        TArray<float> skipped;
        RasterizeTriangleCoverage(corners, TArray<uint32>({ 0, 1, 99 }), 48, 4, mask, skipped);
        double sum = 0.0;
        FVector2D c;
        CoverageCentroid(skipped, 48, c, sum);
        return sum;
    }(), 0.0, 1.0e-12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSOLTargetZoomReadbackEdgesTest, "SOLTest.TargetZoomReadback.EdgeCrossings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// Row crossings interpolate at 50 %, and the mean edges and the centroid of a turned square follow a 0.1 px shift
bool FSOLTargetZoomReadbackEdgesTest::RunTest(const FString& /*parameters*/)
{
    using namespace SOLTargetZoomReadback;
    const int32 side = 8;
    TArray<float> image;
    image.SetNumZeroed(side * side);
    const float row[] = { 0.0f, 0.0f, 0.25f, 0.75f, 1.0f, 1.0f, 0.5f, 0.0f };
    for (int32 i = 0; i < side; ++i)
    {
        image[3 * side + i] = row[i];
    }
    double x = 0.0;
    TestTrue(TEXT("crossing from the left"), RowCrossing(image, side, 3, true, x));
    TestEqual(TEXT("left crossing between 0.25 and 0.75"), x, 3.0, 1.0e-12);
    TestTrue(TEXT("crossing from the right"), RowCrossing(image, side, 3, false, x));
    TestEqual(TEXT("right crossing at the 0.5 pixel's centre"), x, 6.5, 1.0e-12);
    TestFalse(TEXT("empty row"), RowCrossing(image, side, 0, true, x));

    // A square of side 60 turned 10 degrees at 4 samples per px, then shifted 0.1 px right: same bands, the edges
    // and the centroid move by 0.1 px within the sampling noise
    const TArray<FVector2D> square = TZRTurnedSquare(FVector2D(60.0, 60.0), 30.0, FMath::DegreesToRadians(10.0));
    TArray<FVector2D> hull;
    TArray<FVector2D> copy = square;
    ConvexHull(copy, hull);
    const FSOLZoomEdgeBands bands = MiddleBands(hull, 120);
    FVector2D c0;
    FVector2D c1;
    FSOLZoomEdges e0;
    FSOLZoomEdges e1;
    TZRMeasure(square, 120, 4, &bands, c0, e0);
    TArray<FVector2D> shifted = square;
    for (FVector2D& p : shifted)
    {
        p.X += 0.1;
    }
    TZRMeasure(shifted, 120, 4, &bands, c1, e1);
    TestTrue(TEXT("edges valid"), e0.bValid && e1.bValid);
    TestEqual(TEXT("centroid follows the shift"), c1.X - c0.X, 0.1, 0.01);
    TestEqual(TEXT("centroid y unchanged"), c1.Y - c0.Y, 0.0, 0.01);
    TestEqual(TEXT("left edge follows the shift"), e1.Left - e0.Left, 0.1, 0.03);
    TestEqual(TEXT("right edge follows the shift"), e1.Right - e0.Right, 0.1, 0.03);
    TestEqual(TEXT("top edge unchanged"), e1.Top - e0.Top, 0.0, 0.03);

    // The measured edges sit within 0.15 px of the exact polygon's (the interpolation bias of box coverage)
    const FSOLZoomEdges exact = ExactEdgeCrossings(hull, bands);
    TestTrue(TEXT("measured left near exact"), FMath::Abs(e0.Left - exact.Left) < 0.15);
    TestTrue(TEXT("measured bottom near exact"), FMath::Abs(e0.Bottom - exact.Bottom) < 0.15);

    // A band row without a crossing invalidates the means
    TArray<float> coverage;
    RasterizeConvexCoverage(hull, 120, 4, coverage);
    FSOLZoomEdgeBands wide = bands;
    wide.RowFirst = 0;
    TestFalse(TEXT("a band row outside the silhouette is invalid"), MeanEdgeCrossings(coverage, 120, wide).bValid);
    TestTrue(TEXT("the middle bands are valid"), MeanEdgeCrossings(coverage, 120, bands).bValid);
    return true;
}

#endif
