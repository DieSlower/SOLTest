/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

// Shape kinds of the HUD shape renderer (SDD 21), packed into each vertex as kind x SOL::Hologram::HUD_SHAPE_KIND_STRIDE
// plus a size parameter
enum class ESOLHudShapeKind : uint8
{
    Line = 0,       // Capsule segment: half length, half width
    Arc = 1,        // Ring sector symmetric about local +Y: radius, half width, half aperture (pi = full ring)
    Panel = 2,      // Rounded box: half width, half height; a borderless fill fading in from its edge (#31)
    Ellipse = 3,    // Ellipse ring, axes along local X and Y: X radius, half width, Y / X radius ratio (SDD 21 C)
    DashedLine = 4, // Dashed capsule segment: half length, half width, dash period in px (SDD 21 C)
    RoundedPanel = 5, // Rounded rectangle fill with its own corner radius (61f): half width, half height; the corner
                      // rides in MaterialTexCoords.x; a 1 px edge, the Panel's scanlines and flicker
    RoundedOutline = 6, // One glow stroke along a rounded rectangle's border (61f look round 2): half width, half
                        // height; MaterialTexCoords = (corner, own glow scale or 0), the stroke's half width in alpha
                        // (HUD_ROUNDED_OUTLINE_WIDTH_STEPS_PER_PX); the Line kind's glow, no scanlines or flicker
};

/**
 * Pure math of the HUD shape renderer (SDD 21 phase A), the CPU mirror of M_SOLHudShape's Custom node
 * (Tools/UI/create_hud_shape_material.py): LT's glow profile, the per-kind signed pixel distances, the kind packing and
 * the row jitter. Distances are signed (negative inside the shape), in pixels, in the shape's local frame.
 */
namespace SOLHudShapeMath
{
    // LT glow of a pixel at distance d (pixels, clamped to >= 0) from a 1 px core:
    // CORE_WEIGHT exp(-CORE_FALLOFF max(0, d - 0.5)) + HALO_WEIGHT exp(-(HALO_SCALE d)^HALO_POWER)
    SOLTEST_API float GlowProfile(float distancePx);

    // HUD glow scale (SDD 37 sections 4.1, 4.2). g is in reference units: g = 1 is the issue #31 glow (the constants'
    // values), g = 0 no glow. A bad g is sanitized first by every function taking one (SanitizeGlowScale)

    // Returns a glow scale with NaN read as 1 and the value clamped to [0, HUD_GLOW_SCALE_MAX]
    SOLTEST_API float SanitizeGlowScale(float glowScale);

    // Returns the glow scale of a Settings HUD glow value: the value (NaN -> HUD_GLOW_DEFAULT, clamped to
    // [HUD_GLOW_MIN, HUD_GLOW_MAX], like the settings model) x HUD_GLOW_DEFAULT_LEVEL
    SOLTEST_API float HudGlowScale(float setting);

    // Returns the halo weight at a glow scale: HUD_GLOW_HALO_WEIGHT x g
    SOLTEST_API float GlowHaloWeight(float glowScale);

    // Returns the core weight at a glow scale: 1 - GlowHaloWeight(g), so the core pixel stays at 1
    SOLTEST_API float GlowCoreWeight(float glowScale);

    // Returns the core falloff at a glow scale: HUD_GLOW_CORE_FALLOFF / max(g, HUD_GLOW_CORE_FALLOFF /
    // HUD_GLOW_CORE_FALLOFF_MAX) (the core's skirt widens with g, capped at HUD_GLOW_CORE_FALLOFF_MAX at g = 0)
    SOLTEST_API float GlowCoreFalloff(float glowScale);

    // LT glow at a glow scale: GlowCoreWeight(g) exp(-GlowCoreFalloff(g) max(0, d - 0.5))
    // + GlowHaloWeight(g) exp(-(HALO_SCALE d)^HALO_POWER), d clamped to >= 0; GlowProfile(d, 1) == GlowProfile(d)
    SOLTEST_API float GlowProfile(float distancePx, float glowScale);

    // Returns the glow text's outline alpha at a glow scale: clamp(HUD_TEXT_GLOW_ALPHA x g, 0, 1) (0: no outline)
    SOLTEST_API float TextGlowAlpha(float glowScale);

    // Returns how far right of its position the glow text layer draws a line at a font scale, in canvas px: Slate moves
    // an outlined line's glyphs right by round(outline x font scale) (ElementBatcher, AddTextElement) while the
    // measured width (FSlateFontMeasure) holds no outline, so the drawn ink is that much wider on each side of the
    // measured width; 0 when the outline is not drawn (text glow off or outline alpha 0) or the scale is not finite > 0
    SOLTEST_API float TextOutlineShiftPx(float fontScale, bool bIsOutlineDrawn);

    // Signed distance to a capsule centred on the origin along local X (half length, half width)
    SOLTEST_API float LineDistancePx(const FVector2f& local, float halfLengthPx, float halfWidthPx);

    // Signed distance to an arc of a ring centred on the origin, symmetric about local +Y, spanning +-halfApertureRad
    // from +Y (pi = the full ring), with round caps
    SOLTEST_API float ArcDistancePx(const FVector2f& local, float radiusPx, float halfWidthPx, float halfApertureRad);

    // Signed distance to an ellipse ring centred on the origin (radii along local X and Y, half width), first-order
    // approximation |k0 (k0 - 1) / k1| - halfWidth with k0 = |p / r|, k1 = |p / r^2| (exact on the axes); at the centre
    // (k1 = 0) the unsigned distance is min(radiusX, radiusY); radii are clamped to >= 1e-3 px (no division by zero)
    SOLTEST_API float EllipseDistancePx(const FVector2f& local, float radiusXPx, float radiusYPx, float halfWidthPx);

    // Signed distance to a dashed segment along local X from -halfLength to +halfLength: dashes of length
    // HUD_DASH_FRACTION x period start at -halfLength every period (period clamped to >= 1), the last one clipped at
    // +halfLength; length(dx, y) - halfWidth with dx the distance along X to the nearest dash's span (0 within one)
    SOLTEST_API float DashedLineDistancePx(const FVector2f& local, float halfLengthPx, float halfWidthPx,
        float periodPx);

    // Signed distance to a rounded box centred on the origin (half size, corner radius)
    SOLTEST_API float PanelDistancePx(const FVector2f& local, const FVector2f& halfSizePx, float cornerRadiusPx);

    // Returns a rounded panel's corner radius as drawn: clamp(cornerPx, 0, max(min(half X, half Y), 0))
    SOLTEST_API float RoundedPanelCornerPx(const FVector2f& halfSizePx, float cornerPx);

    // Signed distance to a rounded panel (issue #61 part 61f): PanelDistancePx with the corner radius clamped by
    // RoundedPanelCornerPx (r = 0 a sharp rectangle, r = min(half) a stadium)
    SOLTEST_API float RoundedPanelDistancePx(const FVector2f& local, const FVector2f& halfSizePx, float cornerPx);

    // Unsigned distance to a rounded rectangle's border (61f look round 2, kind RoundedOutline):
    // |RoundedPanelDistancePx| with the same corner clamp; a stroke of half width w glows as GlowProfile(this - w, g),
    // the Line kind's law
    SOLTEST_API float RoundedOutlineDistancePx(const FVector2f& local, const FVector2f& halfSizePx, float cornerPx);

    // A rounded panel's fill at a signed distance and screen row: fill x clamp(0.5 - distancePx /
    // HUD_ROUNDED_PANEL_EDGE_PX, 0, 1) (full inside, linear over the 1 px edge centred on the outline, 0 outside) x
    // the Panel's scanline term (1 + HUD_PANEL_SCANLINE x max(strength, 0) x sin(pi screenY))
    SOLTEST_API float RoundedPanelFill(float distancePx, float fill, float screenY, float strength);

    // Packs a kind and a size parameter (0 <= param < HUD_SHAPE_KIND_STRIDE) into one float
    SOLTEST_API float EncodeKind(ESOLHudShapeKind kind, float param);

    // Unpacks EncodeKind's float into the kind and the size parameter
    SOLTEST_API void DecodeKind(float encoded, ESOLHudShapeKind& outKind, float& outParam);

    // Smooth 1D value noise in [0, 1]: hash of the integer lattice, smoothstep-interpolated
    SOLTEST_API float SmoothNoise(float x);

    // Row jitter as a fraction of the screen width for a screen row (y01 = row / height) at a time and strength:
    // HUD_JITTER_MAX_FRACTION x strength x exp(-HUD_JITTER_SHARPNESS n) x sign (n = SmoothNoise of the row);
    // 0 for strength <= 0
    SOLTEST_API float JitterOffsetFraction(float y01, float ageS, float strength);

    // Fade of a shape's glow across the quad padding: 1 - smoothstep(HUD_PAD_FADE_START x padPx, padPx, distancePx);
    // 1 when padPx <= 0
    SOLTEST_API float PadFade(float distancePx, float padPx);

    // A borderless panel's fill at a signed distance (negative inside) and screen row: 0 outside (distancePx >= 0),
    // else fill x SmoothStep(0, HUD_PANEL_FEATHER_PX, -distancePx) x (1 + HUD_PANEL_SCANLINE x max(strength, 0)
    // x sin(pi screenY)) (fades in from the edge, no outline; 1 px scanlines; SDD 21 Amendment 4)
    SOLTEST_API float PanelFill(float distancePx, float fill, float screenY, float strength);

    // One of `count` stacked rounded boxes that together draw a panel's soft dark backing (SDD 21 Amendment 4).
    // f = clamp(featherPx, 0, min(width, height) / 2); layer `index` is `rect` inset by f x index / count per side,
    // with corner radius clamp(max(cornerPx, 0) + f - inset, 0, min(its width, its height) / 2), and alpha
    // 1 - (1 - clamp(totalAlpha, 0, 1))^(1 / count), so all layers composited over each other reach totalAlpha where
    // they all overlap. False (outputs untouched) for an invalid rect, count <= 0 or index outside [0, count)
    SOLTEST_API bool BackingLayer(const FBox2f& rect, float cornerPx, float featherPx, float totalAlpha, int32 index,
        int32 count, FBox2f& outRect, float& outCornerPx, float& outAlpha);

    // Panel brightness factor of the flicker: 1 - HUD_PANEL_FLICKER x max(strength, 0)
    // x SmoothNoise(fmod(ageS, HUD_TIME_WRAP_S) x HUD_PANEL_FLICKER_RATE_HZ + HUD_PANEL_FLICKER_OFFSET)
    SOLTEST_API float PanelFlicker(float ageS, float strength);

    // LT tone curve: 1 - exp(-HUD_TONE_GAIN x max(c, 0)^HUD_TONE_POWER)
    SOLTEST_API float ToneCurve(float c);

    // LT blue grade: the quartic Bezier with control points 0, HUD_GRADE_BLUE_1, _2, _3, 1 at t (t clamped to [0, 1])
    SOLTEST_API float GradeBlue(float t);

    // The panel around a content rectangle grown by paddingPx on every side: its centre and half size; a zero centre
    // and half size for an invalid (bIsValid false) rectangle
    SOLTEST_API void PanelAroundRect(const FBox2f& content, float paddingPx, FVector2f& outCenter,
        FVector2f& outHalfSize);

    // The horizontal capsule filling a box (x, y, width, height) whose glow core reaches coreHalfPx past the capsule:
    // half width min(max(height/2 - coreHalfPx, coreHalfPx), width/2), so the capsule never extends past the box's
    // ends; its end centres and half width; false (outputs untouched) for a non-positive width or height
    SOLTEST_API bool BoxCapsule(float x, float y, float width, float height, float coreHalfPx, FVector2f& outStart,
        FVector2f& outEnd, float& outHalfWidth);
}

/**
 * The HUD glow scale one material or layer was last given (SDD 37 section 4.10: the hologram cursor and the Settings
 * glow sample): Update maps a Settings HUD glow value through SOLHudShapeMath::HudGlowScale and reports whether the
 * scale changed, so the owner pushes material parameters and text alphas only on a change. Plain data, no allocation.
 */
struct SOLTEST_API FSOLGlowScaleFeed
{
    // Maps the setting to its glow scale; true when it differs from the last one (always on the first call and after
    // Reset)
    bool Update(float hudGlowSetting);

    // Forgets the last scale, so the next Update reports a change
    void Reset() { mScale = -1.0f; }

    // Returns the last scale, or -1 before the first Update
    float GetScale() const { return mScale; }

    // Returns the glow text's outline alpha at the last scale (SOLHudShapeMath::TextGlowAlpha; HUD_TEXT_GLOW_ALPHA
    // before the first Update)
    float GetTextAlpha() const;

private:

    float mScale = -1.0f;
};
