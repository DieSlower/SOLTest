/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomReadback.h"

namespace
{
    // Coverage at which a line crosses the silhouette edge
    constexpr double EDGE_LEVEL = 0.5;

    //////////////////////////////////////////////////////////////////////////
    // The z of the cross product (b - a) x (c - a): positive for a counter-clockwise turn in a y-up sense
    double Cross(const FVector2D& a, const FVector2D& b, const FVector2D& c)
    {
        return (b.X - a.X) * (c.Y - a.Y) - (b.Y - a.Y) * (c.X - a.X);
    }

    //////////////////////////////////////////////////////////////////////////
    // The first 50 % crossing along a line of count values starting at first with the given stride, from its start
    // (bForward) or its end; the position is in px along the line, false when it starts inside or never crosses
    bool LineCrossing(TConstArrayView<float> values, int32 first, int32 stride, int32 count, bool bForward,
        double& outPos)
    {
        if (bForward)
        {
            for (int32 i = 0; i < count; ++i)
            {
                const double c = values[first + i * stride];
                if (c >= EDGE_LEVEL)
                {
                    if (i == 0)
                    {
                        return false;
                    }
                    const double prev = values[first + (i - 1) * stride];
                    outPos = (static_cast<double>(i) - 0.5) + (EDGE_LEVEL - prev) / (c - prev);
                    return true;
                }
            }
            return false;
        }
        for (int32 i = count - 1; i >= 0; --i)
        {
            const double c = values[first + i * stride];
            if (c >= EDGE_LEVEL)
            {
                if (i == count - 1)
                {
                    return false;
                }
                const double next = values[first + (i + 1) * stride];
                outPos = (static_cast<double>(i) + 0.5) + (c - EDGE_LEVEL) / (c - next);
                return true;
            }
        }
        return false;
    }
}

//////////////////////////////////////////////////////////////////////////
// The convex hull of 2D points, counter-clockwise in a y-up sense (monotone chain); fewer than 3 points = empty
void SOLTargetZoomReadback::ConvexHull(TArray<FVector2D>& points, TArray<FVector2D>& outHull)
{
    outHull.Reset();
    if (points.Num() < 3)
    {
        return;
    }
    points.Sort([](const FVector2D& a, const FVector2D& b) { return a.X < b.X || (a.X == b.X && a.Y < b.Y); });

    // Lower chain left to right, then the upper chain right to left, popping clockwise turns
    outHull.SetNumUninitialized(2 * points.Num());
    int32 count = 0;
    for (int32 i = 0; i < points.Num(); ++i)
    {
        while (count >= 2 && Cross(outHull[count - 2], outHull[count - 1], points[i]) <= 0.0)
        {
            --count;
        }
        outHull[count++] = points[i];
    }
    const int32 lowerCount = count + 1;
    for (int32 i = points.Num() - 2; i >= 0; --i)
    {
        while (count >= lowerCount && Cross(outHull[count - 2], outHull[count - 1], points[i]) <= 0.0)
        {
            --count;
        }
        outHull[count++] = points[i];
    }
    outHull.SetNum(count > 1 ? count - 1 : 0);
    if (outHull.Num() < 3)
    {
        outHull.Reset();
    }
}

//////////////////////////////////////////////////////////////////////////
// The area centroid of a convex polygon; false when degenerate
bool SOLTargetZoomReadback::PolygonCentroid(TConstArrayView<FVector2D> hull, FVector2D& outCentroid, double& outArea)
{
    outCentroid = FVector2D::ZeroVector;
    outArea = 0.0;
    if (hull.Num() < 3)
    {
        return false;
    }

    // Shoelace about the first vertex (keeps the terms small)
    const FVector2D origin = hull[0];
    double twiceArea = 0.0;
    FVector2D weighted = FVector2D::ZeroVector;
    for (int32 i = 1; i + 1 < hull.Num(); ++i)
    {
        const FVector2D a = hull[i] - origin;
        const FVector2D b = hull[i + 1] - origin;
        const double cross = a.X * b.Y - a.Y * b.X;
        twiceArea += cross;
        weighted += (a + b) * cross;
    }
    if (FMath::Abs(twiceArea) <= UE_DOUBLE_SMALL_NUMBER)
    {
        return false;
    }
    outCentroid = origin + weighted / (3.0 * twiceArea);
    outArea = 0.5 * FMath::Abs(twiceArea);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// The span of a convex polygon on the horizontal line y (bRows) or the vertical line x; false if the line misses it
bool SOLTargetZoomReadback::ConvexSpan(TConstArrayView<FVector2D> hull, double lineCoord, bool bRows,
    double& outMin, double& outMax)
{
    bool bFound = false;
    outMin = TNumericLimits<double>::Max();
    outMax = TNumericLimits<double>::Lowest();
    for (int32 i = 0; i < hull.Num(); ++i)
    {
        const FVector2D& p = hull[i];
        const FVector2D& q = hull[(i + 1) % hull.Num()];
        const double pa = bRows ? p.Y : p.X;
        const double qa = bRows ? q.Y : q.X;
        const double pb = bRows ? p.X : p.Y;
        const double qb = bRows ? q.X : q.Y;
        if ((pa - lineCoord) * (qa - lineCoord) > 0.0)
        {
            continue;
        }

        // An edge lying on the line contributes both ends, any other edge its crossing
        if (pa == qa)
        {
            outMin = FMath::Min(outMin, FMath::Min(pb, qb));
            outMax = FMath::Max(outMax, FMath::Max(pb, qb));
        }
        else
        {
            const double b = pb + (lineCoord - pa) * (qb - pb) / (qa - pa);
            outMin = FMath::Min(outMin, b);
            outMax = FMath::Max(outMax, b);
        }
        bFound = true;
    }
    return bFound;
}

//////////////////////////////////////////////////////////////////////////
// The bands of rows and columns whose centres lie inside the middle half of a polygon's extent
FSOLZoomEdgeBands SOLTargetZoomReadback::MiddleBands(TConstArrayView<FVector2D> hull, int32 side)
{
    FSOLZoomEdgeBands bands;
    if (hull.Num() < 3 || side <= 0)
    {
        return bands;
    }
    FVector2D lo(TNumericLimits<double>::Max());
    FVector2D hi(TNumericLimits<double>::Lowest());
    for (const FVector2D& p : hull)
    {
        lo = FVector2D(FMath::Min(lo.X, p.X), FMath::Min(lo.Y, p.Y));
        hi = FVector2D(FMath::Max(hi.X, p.X), FMath::Max(hi.Y, p.Y));
    }
    const FVector2D quarter = (hi - lo) * 0.25;
    bands.RowFirst = FMath::Max(0, FMath::CeilToInt32(lo.Y + quarter.Y - 0.5));
    bands.RowLast = FMath::Min(side - 1, FMath::FloorToInt32(hi.Y - quarter.Y - 0.5));
    bands.ColFirst = FMath::Max(0, FMath::CeilToInt32(lo.X + quarter.X - 0.5));
    bands.ColLast = FMath::Min(side - 1, FMath::FloorToInt32(hi.X - quarter.X - 0.5));
    return bands;
}

//////////////////////////////////////////////////////////////////////////
// Coverage of a convex polygon per pixel, sampled at the centres of a supersample x supersample grid in each pixel
void SOLTargetZoomReadback::RasterizeConvexCoverage(TConstArrayView<FVector2D> hull, int32 side, int32 supersample,
    TArray<float>& outCoverage)
{
    outCoverage.Reset();
    outCoverage.SetNumZeroed(side * side);
    if (hull.Num() < 3 || side <= 0 || supersample <= 0)
    {
        return;
    }
    const int32 samples = side * supersample;
    const double k = static_cast<double>(supersample);
    const float weight = 1.0f / static_cast<float>(supersample * supersample);

    // Per sample row: the polygon's span, and the sample columns whose centres fall in [min, max)
    for (int32 sy = 0; sy < samples; ++sy)
    {
        double xMin = 0.0;
        double xMax = 0.0;
        if (!ConvexSpan(hull, (static_cast<double>(sy) + 0.5) / k, true, xMin, xMax))
        {
            continue;
        }
        const int32 first = FMath::Max(0, FMath::CeilToInt32(xMin * k - 0.5));
        const int32 last = FMath::Min(samples, FMath::CeilToInt32(xMax * k - 0.5));
        float* row = outCoverage.GetData() + (sy / supersample) * side;
        for (int32 sx = first; sx < last; ++sx)
        {
            row[sx / supersample] += weight;
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Coverage of the union of projected triangles per pixel, at the same supersample centres
void SOLTargetZoomReadback::RasterizeTriangleCoverage(TConstArrayView<FVector2D> vertices,
    TConstArrayView<uint32> indices, int32 side, int32 supersample, TArray<uint8>& sampleMask,
    TArray<float>& outCoverage)
{
    outCoverage.Reset();
    outCoverage.SetNumZeroed(side * side);
    if (side <= 0 || supersample <= 0)
    {
        return;
    }
    const int32 samples = side * supersample;
    const double k = static_cast<double>(supersample);
    sampleMask.Reset();
    sampleMask.SetNumZeroed(samples * samples);
    for (int32 t = 0; t + 2 < indices.Num(); t += 3)
    {
        if (!vertices.IsValidIndex(indices[t]) || !vertices.IsValidIndex(indices[t + 1])
            || !vertices.IsValidIndex(indices[t + 2]))
        {
            continue;
        }
        const FVector2D triangle[3] = { vertices[indices[t]], vertices[indices[t + 1]], vertices[indices[t + 2]] };
        const double yMin = FMath::Min3(triangle[0].Y, triangle[1].Y, triangle[2].Y);
        const double yMax = FMath::Max3(triangle[0].Y, triangle[1].Y, triangle[2].Y);

        // Sample rows whose centres lie in the triangle's y range, each filled over its span
        const int32 rowFirst = FMath::Max(0, FMath::CeilToInt32(yMin * k - 0.5));
        const int32 rowLast = FMath::Min(samples - 1, FMath::FloorToInt32(yMax * k - 0.5));
        for (int32 sy = rowFirst; sy <= rowLast; ++sy)
        {
            double xMin = 0.0;
            double xMax = 0.0;
            if (!ConvexSpan(triangle, (static_cast<double>(sy) + 0.5) / k, true, xMin, xMax))
            {
                continue;
            }
            const int32 first = FMath::Max(0, FMath::CeilToInt32(xMin * k - 0.5));
            const int32 last = FMath::Min(samples, FMath::CeilToInt32(xMax * k - 0.5));
            uint8* row = sampleMask.GetData() + sy * samples;
            for (int32 sx = first; sx < last; ++sx)
            {
                row[sx] = 1;
            }
        }
    }

    // Count the covered samples per pixel
    const float weight = 1.0f / static_cast<float>(supersample * supersample);
    for (int32 sy = 0; sy < samples; ++sy)
    {
        const uint8* row = sampleMask.GetData() + sy * samples;
        float* pixels = outCoverage.GetData() + (sy / supersample) * side;
        for (int32 sx = 0; sx < samples; ++sx)
        {
            if (row[sx] != 0)
            {
                pixels[sx / supersample] += weight;
            }
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// Box-averages a (side x supersample) square image down to side x side, dividing by the reference value
void SOLTargetZoomReadback::BoxDownsample(TConstArrayView<float> source, int32 side, int32 supersample,
    double reference, TArray<float>& outCoverage)
{
    outCoverage.Reset();
    outCoverage.SetNumZeroed(side * side);
    const int32 samples = side * supersample;
    if (side <= 0 || supersample <= 0 || source.Num() < samples * samples || reference <= 0.0)
    {
        return;
    }
    const double scale = 1.0 / (reference * supersample * supersample);
    for (int32 y = 0; y < side; ++y)
    {
        for (int32 x = 0; x < side; ++x)
        {
            double sum = 0.0;
            for (int32 sy = 0; sy < supersample; ++sy)
            {
                const float* row = source.GetData() + (y * supersample + sy) * samples + x * supersample;
                for (int32 sx = 0; sx < supersample; ++sx)
                {
                    sum += row[sx];
                }
            }
            outCoverage[y * side + x] = static_cast<float>(sum * scale);
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// The coverage-weighted centroid of an image (pixel centres); false when it is empty
bool SOLTargetZoomReadback::CoverageCentroid(TConstArrayView<float> coverage, int32 side, FVector2D& outCentroid,
    double& outSum)
{
    double sum = 0.0;
    double sumX = 0.0;
    double sumY = 0.0;
    for (int32 y = 0; y < side; ++y)
    {
        for (int32 x = 0; x < side; ++x)
        {
            const double c = coverage[y * side + x];
            sum += c;
            sumX += c * (static_cast<double>(x) + 0.5);
            sumY += c * (static_cast<double>(y) + 0.5);
        }
    }
    outSum = sum;
    if (sum <= UE_DOUBLE_SMALL_NUMBER)
    {
        outCentroid = FVector2D::ZeroVector;
        return false;
    }
    outCentroid = FVector2D(sumX / sum, sumY / sum);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// The mean 50 % crossings of a coverage image over the bands
FSOLZoomEdges SOLTargetZoomReadback::MeanEdgeCrossings(TConstArrayView<float> coverage, int32 side,
    const FSOLZoomEdgeBands& bands)
{
    FSOLZoomEdges edges;
    if (bands.RowLast < bands.RowFirst || bands.ColLast < bands.ColFirst || coverage.Num() < side * side)
    {
        return edges;
    }

    // Rows: left and right crossings
    for (int32 row = bands.RowFirst; row <= bands.RowLast; ++row)
    {
        double left = 0.0;
        double right = 0.0;
        if (!LineCrossing(coverage, row * side, 1, side, true, left)
            || !LineCrossing(coverage, row * side, 1, side, false, right))
        {
            return edges;
        }
        edges.Left += left;
        edges.Right += right;
    }

    // Columns: top and bottom crossings
    for (int32 col = bands.ColFirst; col <= bands.ColLast; ++col)
    {
        double top = 0.0;
        double bottom = 0.0;
        if (!LineCrossing(coverage, col, side, side, true, top)
            || !LineCrossing(coverage, col, side, side, false, bottom))
        {
            return edges;
        }
        edges.Top += top;
        edges.Bottom += bottom;
    }
    const double rows = static_cast<double>(bands.RowLast - bands.RowFirst + 1);
    const double cols = static_cast<double>(bands.ColLast - bands.ColFirst + 1);
    edges.Left /= rows;
    edges.Right /= rows;
    edges.Top /= cols;
    edges.Bottom /= cols;
    edges.bValid = true;
    return edges;
}

//////////////////////////////////////////////////////////////////////////
// The same means taken from a convex polygon's exact spans at the band's row and column centres
FSOLZoomEdges SOLTargetZoomReadback::ExactEdgeCrossings(TConstArrayView<FVector2D> hull,
    const FSOLZoomEdgeBands& bands)
{
    FSOLZoomEdges edges;
    if (bands.RowLast < bands.RowFirst || bands.ColLast < bands.ColFirst)
    {
        return edges;
    }
    for (int32 row = bands.RowFirst; row <= bands.RowLast; ++row)
    {
        double lo = 0.0;
        double hi = 0.0;
        if (!ConvexSpan(hull, static_cast<double>(row) + 0.5, true, lo, hi))
        {
            return edges;
        }
        edges.Left += lo;
        edges.Right += hi;
    }
    for (int32 col = bands.ColFirst; col <= bands.ColLast; ++col)
    {
        double lo = 0.0;
        double hi = 0.0;
        if (!ConvexSpan(hull, static_cast<double>(col) + 0.5, false, lo, hi))
        {
            return edges;
        }
        edges.Top += lo;
        edges.Bottom += hi;
    }
    const double rows = static_cast<double>(bands.RowLast - bands.RowFirst + 1);
    const double cols = static_cast<double>(bands.ColLast - bands.ColFirst + 1);
    edges.Left /= rows;
    edges.Right /= rows;
    edges.Top /= cols;
    edges.Bottom /= cols;
    edges.bValid = true;
    return edges;
}

//////////////////////////////////////////////////////////////////////////
// The first 50 % crossing along a row from the left or the right, interpolated; false if none
bool SOLTargetZoomReadback::RowCrossing(TConstArrayView<float> coverage, int32 side, int32 row, bool bFromLeft,
    double& outX)
{
    if (row < 0 || row >= side || coverage.Num() < side * side)
    {
        return false;
    }
    return LineCrossing(coverage, row * side, 1, side, bFromLeft, outX);
}

//////////////////////////////////////////////////////////////////////////
// Bilinear sample of a coverage image at panel px (x, y), clamped at the borders (pixel centres at i + 0.5)
double SOLTargetZoomReadback::SampleBilinear(TConstArrayView<float> coverage, int32 side, double x, double y)
{
    if (side <= 0 || coverage.Num() < side * side)
    {
        return 0.0;
    }
    const double fx = FMath::Clamp(x - 0.5, 0.0, static_cast<double>(side - 1));
    const double fy = FMath::Clamp(y - 0.5, 0.0, static_cast<double>(side - 1));
    const int32 x0 = FMath::Min(FMath::FloorToInt32(fx), side - 1);
    const int32 y0 = FMath::Min(FMath::FloorToInt32(fy), side - 1);
    const int32 x1 = FMath::Min(x0 + 1, side - 1);
    const int32 y1 = FMath::Min(y0 + 1, side - 1);
    const double tx = fx - x0;
    const double ty = fy - y0;
    const double top = coverage[y0 * side + x0] * (1.0 - tx) + coverage[y0 * side + x1] * tx;
    const double bottom = coverage[y1 * side + x0] * (1.0 - tx) + coverage[y1 * side + x1] * tx;
    return top * (1.0 - ty) + bottom * ty;
}
