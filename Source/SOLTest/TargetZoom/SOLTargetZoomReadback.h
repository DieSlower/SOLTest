/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

// Pure read-back metrics of the target zoom precision rig (SDD 56 4.4, part 56c; reused by the live jitter test of
// 56k): convex silhouettes of projected hull vertices, their exact centroid and row / column spans, a CPU coverage
// raster at the same sample centres as a supersampled capture, box downsampling, the intensity centroid of a coverage
// image and the mean 50 % edge crossings over a band of rows and columns. Panel px coordinates: x right, y down, the
// image spans [0, side], pixel i covers [i, i + 1) with its centre at i + 0.5. Double precision, no UObjects.

// The four mean edge crossings of a silhouette over a band of rows (left, right) and columns (top, bottom), panel px
struct FSOLZoomEdges
{
    bool bValid = false;
    double Left = 0.0;
    double Right = 0.0;
    double Top = 0.0;
    double Bottom = 0.0;
};

// The inclusive pixel bands the edge crossings are averaged over
struct FSOLZoomEdgeBands
{
    int32 RowFirst = 0;
    int32 RowLast = -1;
    int32 ColFirst = 0;
    int32 ColLast = -1;
};

namespace SOLTargetZoomReadback
{
    // The convex hull of 2D points, counter-clockwise in a y-up sense (monotone chain); fewer than 3 points = empty
    SOLTEST_API void ConvexHull(TArray<FVector2D>& points, TArray<FVector2D>& outHull);

    // The area centroid of a convex polygon; false when degenerate
    SOLTEST_API bool PolygonCentroid(TConstArrayView<FVector2D> hull, FVector2D& outCentroid, double& outArea);

    // The span [outMin, outMax] of a convex polygon on the horizontal line y (bRows) or the vertical line x; false if
    // the line misses it
    SOLTEST_API bool ConvexSpan(TConstArrayView<FVector2D> hull, double lineCoord, bool bRows, double& outMin,
        double& outMax);

    // The bands of rows and columns whose centres lie inside the middle half of a polygon's extent
    SOLTEST_API FSOLZoomEdgeBands MiddleBands(TConstArrayView<FVector2D> hull, int32 side);

    // Coverage of a convex polygon per pixel of a side x side image, sampled at the centres of a supersample x
    // supersample grid in each pixel (the capture's own sample positions); written to outCoverage (side x side)
    SOLTEST_API void RasterizeConvexCoverage(TConstArrayView<FVector2D> hull, int32 side, int32 supersample,
        TArray<float>& outCoverage);

    // Coverage of the union of projected triangles (indices into vertices) per pixel, sampled at the same supersample
    // centres as RasterizeConvexCoverage (a sample is covered once however many triangles hold it); sampleMask is
    // scratch of (side x supersample)^2 bytes
    SOLTEST_API void RasterizeTriangleCoverage(TConstArrayView<FVector2D> vertices, TConstArrayView<uint32> indices,
        int32 side, int32 supersample, TArray<uint8>& sampleMask, TArray<float>& outCoverage);

    // Box-averages a (side x supersample) square image down to side x side, dividing by the reference value
    SOLTEST_API void BoxDownsample(TConstArrayView<float> source, int32 side, int32 supersample, double reference,
        TArray<float>& outCoverage);

    // The coverage-weighted centroid of an image (pixel centres); false when it is empty
    SOLTEST_API bool CoverageCentroid(TConstArrayView<float> coverage, int32 side, FVector2D& outCentroid,
        double& outSum);

    // The mean 50 % crossings of a coverage image over the bands: per row the first rising crossing from the left and
    // the first from the right, per column from the top and from the bottom, linearly interpolated between pixel
    // centres; invalid when a band is empty or a line in it has no crossing
    SOLTEST_API FSOLZoomEdges MeanEdgeCrossings(TConstArrayView<float> coverage, int32 side,
        const FSOLZoomEdgeBands& bands);

    // The same means taken from a convex polygon's exact spans at the band's row and column centres
    SOLTEST_API FSOLZoomEdges ExactEdgeCrossings(TConstArrayView<FVector2D> hull, const FSOLZoomEdgeBands& bands);

    // The first 50 % crossing along a row from the left (bFromLeft) or the right, interpolated; false if none
    SOLTEST_API bool RowCrossing(TConstArrayView<float> coverage, int32 side, int32 row, bool bFromLeft,
        double& outX);

    // Bilinear sample of a coverage image at panel px (x, y), clamped at the borders (pixel centres at i + 0.5)
    SOLTEST_API double SampleBilinear(TConstArrayView<float> coverage, int32 side, double x, double y);
}
