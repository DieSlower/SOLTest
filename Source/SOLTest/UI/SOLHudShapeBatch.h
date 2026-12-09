/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "SOLConstants.h"
#include "UI/SOLHudShapeMath.h"

#include "CoreMinimal.h"
#include "Rendering/RenderingCommon.h"

/**
 * One frame's HUD shapes as Slate custom vertices (SDD 21 phase A): every shape is one quad (4 vertices, 6 indices,
 * triangles 0-1-2 and 0-2-3 of the quad) in canvas pixel space, drawn by SSOLHudShapeLayer with M_SOLHudShape. Per
 * vertex: TexCoords[0..1] = the pixel position in the shape's local frame, TexCoords[2] = the first size parameter,
 * TexCoords[3] = SOLHudShapeMath::EncodeKind(kind, second size parameter), Color = sRGB(colour x intensity) with alpha
 * = the shape's extra parameter (line: 255, arc: half aperture / pi, panel: fill; 8 bits, so an arc's ends sit within
 * pi / 510 rad of the asked aperture, about 3 px at a 500 px radius), MaterialTexCoords = the shape's own glow scale
 * (g, 1) while a glow override is set, else (0, 0) = the material's GlowScale (SDD 37 section 4.6, read through
 * Customized UV 2); a RoundedPanel carries (corner radius, 0) there instead (issue #61 part 61f) and a RoundedOutline
 * (corner radius, its own glow scale or 0), its stroke half width in the alpha (61f look round 2). Buffers are
 * reserved once by Initialize; a shape that would exceed the capacity is dropped (counted), never reallocated.
 */
struct SOLTEST_API FSOLHudShapeBatch
{
    // Reserves room for maxShapes quads (the only allocation) and empties the batch
    void Initialize(int32 maxShapes);

    // Empties the batch and clears the glow override, keeping its capacity
    void Reset();

    // Gives the shapes added from now on their own glow scale (SOLHudShapeMath::SanitizeGlowScale of glowScale)
    // instead of the material's GlowScale, until ClearGlowOverride or Reset (SDD 37 section 4.6)
    void SetGlowOverride(float glowScale);

    // Lets the shapes added from now on use the material's GlowScale again
    void ClearGlowOverride() { mGlowOverride = FVector2f::ZeroVector; }

    // Returns the glow override new shapes get: (g, 1) while one is set, (0, 0) with none (verification)
    FVector2f GetGlowOverride() const { return mGlowOverride; }

    // Adds a glow line from a to b (local X along a -> b, origin at the midpoint); false if dropped
    bool AddLine(const FVector2f& a, const FVector2f& b, float halfWidthPx, const FLinearColor& color, float intensity,
        float padPx);

    // Adds an arc around a centre whose middle points at midAngleRad (screen angle, +X toward +Y = down) and spans
    // +-halfApertureRad (clamped to [0, pi]); false if dropped
    bool AddArc(const FVector2f& center, float radiusPx, float halfWidthPx, float midAngleRad, float halfApertureRad,
        const FLinearColor& color, float intensity, float padPx);

    // Adds a full ring (an arc with a half aperture of pi); false if dropped
    bool AddRing(const FVector2f& center, float radiusPx, float halfWidthPx, const FLinearColor& color, float intensity,
        float padPx);

    // Adds a dashed glow line from a to b (local X along a -> b, origin at the midpoint, dashes starting at a):
    // size 1 = half length, kind param = halfWidthPx, alpha = round(periodPx clamped to [1, HUD_DASH_MAX_PERIOD_PX])
    // / 255 (the period travels as whole pixels), quad as AddLine's; false if dropped
    bool AddDashedLine(const FVector2f& a, const FVector2f& b, float halfWidthPx, float periodPx,
        const FLinearColor& color, float intensity, float padPx);

    // Adds an axis-aligned ellipse ring (radiusYPx clamped to [0, radiusXPx]): local X and Y along screen X and Y,
    // size 1 = radiusXPx, kind param = halfWidthPx, alpha = radiusYPx / radiusXPx (8 bits, so the GPU's ratio is within
    // 1/510 of it, e.g. 0.5 draws as 128/255; 1 for radiusXPx <= 0), quad
    // half extents (radiusX + halfWidth + pad, radiusY + halfWidth + pad); false if dropped
    bool AddEllipse(const FVector2f& center, float radiusXPx, float radiusYPx, float halfWidthPx,
        const FLinearColor& color, float intensity, float padPx);

    // Adds an axis-aligned borderless hologram panel: a fill (0..1) in the colour x intensity that fades in over
    // HUD_PANEL_FEATHER_PX from its edge (issue #31); false if dropped
    bool AddPanel(const FVector2f& center, const FVector2f& halfSizePx, const FLinearColor& color, float intensity,
        float fill, float padPx);

    // Adds an axis-aligned rounded panel (issue #61 part 61f): a fill (0..1) in the colour x intensity with its own
    // corner radius (SOLHudShapeMath::RoundedPanelCornerPx of cornerPx) and a HUD_ROUNDED_PANEL_EDGE_PX linear edge,
    // the Panel's scanlines and flicker. Size 1 = half X, kind param = half Y (as AddPanel), MaterialTexCoords =
    // (corner, 0): the corner rides there exactly because the size slot cannot also hold it (a fill kind has no glow,
    // so the glow override does not apply to it). Quad half extents half size + max(padPx, edge / 2); false if dropped
    bool AddRoundedPanel(const FVector2f& center, const FVector2f& halfSizePx, float cornerPx,
        const FLinearColor& color, float intensity, float fill, float padPx);

    // Adds an axis-aligned rounded outline (61f look round 2): ONE glow stroke of halfWidthPx along the border of a
    // rounded rectangle (corner SOLHudShapeMath::RoundedPanelCornerPx of cornerPx), the Line kind's core and halo, in
    // sRGB(colour x intensity). Size 1 = half X, kind param = half Y (as AddRoundedPanel), alpha = round(halfWidthPx x
    // HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX) / 255 (clamped to [0, 255]: the size slots hold the half size),
    // MaterialTexCoords = (corner, g) with g the glow override's scale (an override of 0 as
    // HUD_ROUNDED_OUTLINE_MIN_GLOW), 0 with none (the material's GlowScale). Quad half extents half size + halfWidthPx
    // + padPx; false if dropped
    bool AddRoundedOutline(const FVector2f& center, const FVector2f& halfSizePx, float cornerPx, float halfWidthPx,
        const FLinearColor& color, float intensity, float padPx);

    // Returns the vertices in canvas pixel space
    const TArray<FSlateVertex>& GetVertices() const { return mVertices; }

    // Returns the triangle indices
    const TArray<SlateIndex>& GetIndices() const { return mIndices; }

    // Returns the number of shapes added since the last Reset
    int32 GetShapeCount() const { return mVertices.Num() / SOL::Hologram::HUD_VERTICES_PER_SHAPE; }

    // Returns the capacity set by Initialize
    int32 GetMaxShapes() const { return mMaxShapes; }

    // Returns the number of shapes dropped since the last Reset because the batch was full
    int32 GetDroppedCount() const { return mDroppedCount; }

private:

    // Appends one quad given its local-frame half extents, frame axes and the vertex parameters (MaterialTexCoords =
    // the glow override); false if full
    bool AddQuad(const FVector2f& origin, const FVector2f& axisX, const FVector2f& axisY, const FVector2f& halfExtent,
        float size1, float encodedKind, const FColor& color);

    // Appends one quad as AddQuad does, with the given MaterialTexCoords instead of the glow override; false if full
    bool AddQuadWithMaterialTexCoords(const FVector2f& origin, const FVector2f& axisX, const FVector2f& axisY,
        const FVector2f& halfExtent, float size1, float encodedKind, const FColor& color,
        const FVector2f& materialTexCoords);

    TArray<FSlateVertex> mVertices;     // 4 per shape, canvas pixels
    TArray<SlateIndex> mIndices;        // 6 per shape
    int32 mMaxShapes = 0;               // Capacity reserved by Initialize
    int32 mDroppedCount = 0;            // Shapes dropped this frame (batch full)
    FVector2f mGlowOverride = FVector2f::ZeroVector;   // MaterialTexCoords of new shapes: (g, 1), or (0, 0) for none
};
