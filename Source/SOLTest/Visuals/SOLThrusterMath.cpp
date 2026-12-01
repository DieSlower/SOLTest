/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Visuals/SOLThrusterMath.h"

#include "SOLConstants.h"
#include "Traffic/SOLLaneTrafficMath.h"

#include <algorithm>

namespace
{
    //////////////////////////////////////////////////////////////////////////
    // Returns true for a finite, positive length or radius
    bool PlumeIsPositive(const double value)
    {
        return FMath::IsFinite(value) && value > 0.0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether shown entry a ranks above entry b (px descending, then lower NpcIndex, then lower position)
    bool RibbonRanksAbove(TConstArrayView<FSOLRibbonShown> shown, const int32 a, const int32 b)
    {
        const FSOLRibbonShown& entryA = shown[a];
        const FSOLRibbonShown& entryB = shown[b];
        if (entryA.RibbonPx != entryB.RibbonPx)
        {
            return entryA.RibbonPx > entryB.RibbonPx;
        }
        if (entryA.NpcIndex != entryB.NpcIndex)
        {
            return entryA.NpcIndex < entryB.NpcIndex;
        }
        return a < b;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when every component of a double vector is finite
    bool PlumeIsFiniteD(const FVector3d& v)
    {
        return FMath::IsFinite(v.X) && FMath::IsFinite(v.Y) && FMath::IsFinite(v.Z);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns true when every component of a float vector is finite
    bool PlumeIsFiniteF(const FVector3f& v)
    {
        return FMath::IsFinite(v.X) && FMath::IsFinite(v.Y) && FMath::IsFinite(v.Z);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a value clamped to [0, 1], NaN as 0
    double PlumeUnit(const double value)
    {
        return FMath::IsNaN(value) ? 0.0 : FMath::Clamp(value, 0.0, 1.0);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the smoothstep 3u^2 - 2u^3 of u clamped to [0, 1] (the flame's taper and streak blend, R10-2, R10-3)
    double FlameSmoothstep(const double u)
    {
        const double clamped = FMath::Clamp(u, 0.0, 1.0);
        return clamped * clamped * (3.0 - 2.0 * clamped);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a QualityPreset clamped to the presets RIBBON_VANISH_PX_BY_QUALITY covers (Low .. Cinematic)
    int32 PlumeClampQuality(const int32 qualityPreset)
    {
        return FMath::Clamp(qualityPreset, 0,
            static_cast<int32>(UE_ARRAY_COUNT(SOL::Thruster::RIBBON_VANISH_PX_BY_QUALITY)) - 1);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a nozzle in the hull frame exhausting -X
    FSOLNozzle PlumeAftNozzle(const double xM, const double yM, const double zM, const double radiusM)
    {
        FSOLNozzle nozzle;
        nozzle.PositionM = FVector3f(static_cast<float>(xM), static_cast<float>(yM), static_cast<float>(zM));
        nozzle.ExhaustDir = FVector3f(-1.0f, 0.0f, 0.0f);
        nozzle.RadiusM = static_cast<float>(radiusM);
        return nozzle;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns an NPC hull's table: the placeholder length, one nozzle on the aft centre
    FSOLHullThrusters PlumeNpcHull()
    {
        FSOLHullThrusters hull;
        hull.HullLengthM = static_cast<float>(SOL::Thruster::NPC_HULL_LENGTH_M);
        hull.NozzleCount = 1;
        hull.Nozzles[0] = PlumeAftNozzle(SOL::Thruster::NPC_NOZZLE_X_M, 0.0, 0.0, SOL::Thruster::NPC_NOZZLE_RADIUS_M);
        return hull;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the player hull's table: two nozzles on the engine cylinders' aft faces, +Y first
    FSOLHullThrusters PlumePlayerHull()
    {
        FSOLHullThrusters hull;
        hull.HullLengthM = static_cast<float>(SOL::Thruster::PLAYER_HULL_LENGTH_M);
        hull.NozzleCount = 2;
        hull.Nozzles[0] = PlumeAftNozzle(SOL::Thruster::PLAYER_NOZZLE_X_M, SOL::Thruster::PLAYER_NOZZLE_Y_M,
            SOL::Thruster::PLAYER_NOZZLE_Z_M, SOL::Thruster::PLAYER_NOZZLE_RADIUS_M);
        hull.Nozzles[1] = PlumeAftNozzle(SOL::Thruster::PLAYER_NOZZLE_X_M, -SOL::Thruster::PLAYER_NOZZLE_Y_M,
            SOL::Thruster::PLAYER_NOZZLE_Z_M, SOL::Thruster::PLAYER_NOZZLE_RADIUS_M);
        return hull;
    }

    // The nozzle tables by ESOLHullKind, built once at load from SOL::Thruster
    const FSOLHullThrusters PLUME_HULL_TABLE[] = { PlumeNpcHull(), PlumeNpcHull(), PlumePlayerHull() };
}

//////////////////////////////////////////////////////////////////////////
// Adds one substep's thrust weighted by its duration; bad samples are skipped
void FSOLThrustMean::Add(const FVector3d& thrustLocalMps2, const double dtS)
{
    if (!PlumeIsPositive(dtS) || !PlumeIsFiniteD(thrustLocalMps2))
    {
        return;
    }
    mSumMps2S += thrustLocalMps2 * dtS;
    mSumS += dtS;
}

//////////////////////////////////////////////////////////////////////////
// Returns the time-weighted mean thrust in G (zero with no samples)
FVector3f FSOLThrustMean::MeanG() const
{
    if (!(mSumS > 0.0))
    {
        return FVector3f::ZeroVector;
    }
    return FVector3f(mSumMps2S / (mSumS * SOL::STANDARD_GRAVITY_MPS2));
}

//////////////////////////////////////////////////////////////////////////
// Clears the accumulated substeps
void FSOLThrustMean::Reset()
{
    mSumMps2S = FVector3d::ZeroVector;
    mSumS = 0.0;
}

//////////////////////////////////////////////////////////////////////////
// Empties the ring
void FSOLPlumeHistory::Reset()
{
    mNewest = 0;
    mCount = 0;
}

//////////////////////////////////////////////////////////////////////////
// Writes a finite pose into the next ring slot as the newest
bool FSOLPlumeHistory::Push(const FSOLPlumeSample& sample)
{
    if (!FMath::IsFinite(sample.EmitTimeS) || !PlumeIsFiniteF(sample.OffsetM) || !PlumeIsFiniteF(sample.ExhaustDir)
        || !FMath::IsFinite(sample.Brightness))
    {
        return false;
    }
    mNewest = mCount == 0 ? 0 : (mNewest + 1) % SOL::Thruster::FLAME_HISTORY_SAMPLES;
    mSamples[mNewest] = sample;
    mCount = FMath::Min(mCount + 1, SOL::Thruster::FLAME_HISTORY_SAMPLES);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Returns the number of samples held
int32 FSOLPlumeHistory::Num() const
{
    return mCount;
}

//////////////////////////////////////////////////////////////////////////
// Returns the sample i ranks from the newest, walking the ring backwards
const FSOLPlumeSample& FSOLPlumeHistory::ByAge(const int32 i) const
{
    check(i >= 0 && i < mCount);
    return mSamples[(mNewest - i + SOL::Thruster::FLAME_HISTORY_SAMPLES) % SOL::Thruster::FLAME_HISTORY_SAMPLES];
}

//////////////////////////////////////////////////////////////////////////
// Returns whether one push interval has passed since the newest pose (always when empty)
bool FSOLPlumeHistory::ShouldSample(const double nowS) const
{
    if (mCount == 0)
    {
        return true;
    }
    return nowS - mSamples[mNewest].EmitTimeS >= SOL::Thruster::FLAME_SAMPLE_INTERVAL_S;
}

//////////////////////////////////////////////////////////////////////////
// Returns the plume fraction x of a main-engine G
double SOLThruster::PlumeFraction(const double gMain)
{
    if (!FMath::IsFinite(gMain) || gMain < SOL::Thruster::PLUME_MIN_G)
    {
        return 0.0;
    }
    return FMath::Min(gMain / SOL::Thruster::G_REF, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the cone length from the hull length and the plume fraction
double SOLThruster::PlumeLengthM(const double hullLengthM, const double gMain)
{
    const double x = PlumeFraction(gMain);
    if (!PlumeIsPositive(hullLengthM) || x <= 0.0)
    {
        return 0.0;
    }
    return hullLengthM * FMath::Pow(x, SOL::Thruster::LENGTH_EXPONENT);
}

//////////////////////////////////////////////////////////////////////////
// Returns the plume brightness from the plume fraction
double SOLThruster::PlumeBrightness(const double gMain)
{
    const double x = PlumeFraction(gMain);
    return x > 0.0 ? FMath::Pow(x, SOL::Thruster::BRIGHTNESS_EXPONENT) : 0.0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the colour scalar: blue to BLUE_END, smoothstep to the yellow key, linear to red at G_REF
double SOLThruster::PlumeColourScalar(const double gMain, const bool bWarPower)
{
    if (bWarPower)
    {
        return 1.0;
    }
    if (FMath::IsNaN(gMain) || gMain <= SOL::Thruster::COLOUR_BLUE_END_G)
    {
        return 0.0;
    }
    if (gMain < SOL::Thruster::COLOUR_YELLOW_G)
    {
        const double t = (gMain - SOL::Thruster::COLOUR_BLUE_END_G)
            / (SOL::Thruster::COLOUR_YELLOW_G - SOL::Thruster::COLOUR_BLUE_END_G);
        return SOL::Thruster::COLOUR_YELLOW_C * t * t * (3.0 - 2.0 * t);
    }
    if (gMain < SOL::Thruster::G_REF)
    {
        return SOL::Thruster::COLOUR_YELLOW_C + (1.0 - SOL::Thruster::COLOUR_YELLOW_C)
            * (gMain - SOL::Thruster::COLOUR_YELLOW_G) / (SOL::Thruster::G_REF - SOL::Thruster::COLOUR_YELLOW_G);
    }
    return 1.0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the rim and core colours, linear between the two keys around c
FSOLPlumeColour SOLThruster::PlumeColour(const double c)
{
    const double clamped = PlumeUnit(c);
    FSOLPlumeColour colour;
    if (clamped <= SOL::Thruster::COLOUR_YELLOW_C)
    {
        const float t = static_cast<float>(clamped / SOL::Thruster::COLOUR_YELLOW_C);
        colour.Rim = FMath::Lerp(SOL::Thruster::RIM_BLUE, SOL::Thruster::RIM_YELLOW, t);
        colour.Core = FMath::Lerp(SOL::Thruster::CORE_BLUE, SOL::Thruster::CORE_YELLOW, t);
    }
    else
    {
        const float t = static_cast<float>((clamped - SOL::Thruster::COLOUR_YELLOW_C)
            / (1.0 - SOL::Thruster::COLOUR_YELLOW_C));
        colour.Rim = FMath::Lerp(SOL::Thruster::RIM_YELLOW, SOL::Thruster::RIM_RED, t);
        colour.Core = FMath::Lerp(SOL::Thruster::CORE_YELLOW, SOL::Thruster::CORE_RED, t);
    }
    return colour;
}

//////////////////////////////////////////////////////////////////////////
// Returns the shock-diamond spacing from the nozzle radius and brightness
double SOLThruster::ShockSpacingM(const double nozzleRadiusM, const double brightness)
{
    if (!PlumeIsPositive(nozzleRadiusM))
    {
        return 0.0;
    }
    return SOL::Thruster::SHOCK_SPACING_FACTOR * nozzleRadiusM
        * (1.0 + SOL::Thruster::SHOCK_BRIGHTNESS_GAIN * PlumeUnit(brightness));
}

//////////////////////////////////////////////////////////////////////////
// Writes the knots inside the shock zone, each weaker by SHOCK_DECAY, and returns how many were written
int32 SOLThruster::ShockKnots(const double plumeLengthM, const double nozzleRadiusM, const double brightness,
    TArrayView<FSOLShockKnot> out)
{
    const double spacingM = ShockSpacingM(nozzleRadiusM, brightness);
    if (!PlumeIsPositive(plumeLengthM) || !(spacingM > 0.0))
    {
        return 0;
    }
    const double zoneM = SOL::Thruster::SHOCK_ZONE * plumeLengthM;
    const int32 capacity = FMath::Min(out.Num(), SOL::Thruster::SHOCK_MAX_KNOTS);
    double strength = 1.0;
    int32 count = 0;

    // Knot k at k S while it lies in the zone and the output has room
    while (count < capacity)
    {
        const double positionM = static_cast<double>(count + 1) * spacingM;
        if (positionM > zoneM)
        {
            break;
        }
        out[count].PositionM = positionM;
        out[count].Strength = strength;
        strength *= SOL::Thruster::SHOCK_DECAY;
        ++count;
    }
    return count;
}

//////////////////////////////////////////////////////////////////////////
// Returns a lane ship's thrust in G projected on its hull basis (zero while it coasts or flips)
FVector3f SOLThruster::LaneThrustLocalG(const FSOLLaneThrustState& state, const FVector3d& hullForward,
    const FVector3d& hullTop)
{
    if (state.Thrust == ESOLLaneThrust::Coast || state.Thrust == ESOLLaneThrust::Flip
        || !FMath::IsFinite(state.AccelMps2) || !PlumeIsFiniteD(state.Direction) || !PlumeIsFiniteD(hullForward)
        || !PlumeIsFiniteD(hullTop))
    {
        return FVector3f::ZeroVector;
    }
    const FVector3d thrustG = state.Direction * (state.AccelMps2 / SOL::STANDARD_GRAVITY_MPS2);
    const FVector3d hullRight = FVector3d::CrossProduct(hullTop, hullForward);
    return FVector3f(static_cast<float>(FVector3d::DotProduct(thrustG, hullForward)),
        static_cast<float>(FVector3d::DotProduct(thrustG, hullRight)),
        static_cast<float>(FVector3d::DotProduct(thrustG, hullTop)));
}

//////////////////////////////////////////////////////////////////////////
// Returns a thrust acceleration in G on an orthonormalised hull basis (zero for a bad input or a degenerate basis)
FVector3f SOLThruster::HullThrustLocalG(const FVector3d& thrustMps2, const FVector3d& hullForward,
    const FVector3d& hullTop)
{
    if (!PlumeIsFiniteD(thrustMps2) || !PlumeIsFiniteD(hullForward) || !PlumeIsFiniteD(hullTop))
    {
        return FVector3f::ZeroVector;
    }

    // Orthonormal basis: the unit forward, the top's part orthogonal to it, right = top x forward
    const FVector3d forward = hullForward.GetSafeNormal();
    const FVector3d top = (hullTop - FVector3d::DotProduct(hullTop, forward) * forward).GetSafeNormal();
    if (forward.IsZero() || top.IsZero())
    {
        return FVector3f::ZeroVector;
    }
    const FVector3d right = FVector3d::CrossProduct(top, forward);
    const FVector3d thrustG = thrustMps2 / SOL::STANDARD_GRAVITY_MPS2;
    return FVector3f(static_cast<float>(FVector3d::DotProduct(thrustG, forward)),
        static_cast<float>(FVector3d::DotProduct(thrustG, right)),
        static_cast<float>(FVector3d::DotProduct(thrustG, top)));
}

//////////////////////////////////////////////////////////////////////////
// Returns a hull-drawn ship's plume floats at quality factor 1 (zero when off or when the glow is at or under its low
// pixel edge)
FSOLPlumeInstance SOLThruster::PlumeInstance(const double gMain, const bool bWarPower, const double hullLengthM,
    const double nozzleRadiusM, const double distanceM, const double focalRefPx)
{
    return PlumeInstance(gMain, bWarPower, hullLengthM, nozzleRadiusM, distanceM, focalRefPx, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the positive and negative parts of each hull axis; a non-finite component gives 0 on both of its axes
FSOLThrustAxes SOLThruster::ThrustAxes(const FVector3f& thrustLocalG)
{
    const float x = FMath::IsFinite(thrustLocalG.X) ? thrustLocalG.X : 0.0f;
    const float y = FMath::IsFinite(thrustLocalG.Y) ? thrustLocalG.Y : 0.0f;
    const float z = FMath::IsFinite(thrustLocalG.Z) ? thrustLocalG.Z : 0.0f;
    FSOLThrustAxes axes;
    axes.Main = FMath::Max(x, 0.0f);
    axes.Reverse = FMath::Max(-x, 0.0f);
    axes.Right = FMath::Max(y, 0.0f);
    axes.Left = FMath::Max(-y, 0.0f);
    axes.Up = FMath::Max(z, 0.0f);
    axes.Down = FMath::Max(-z, 0.0f);
    return axes;
}

//////////////////////////////////////////////////////////////////////////
// Returns the direction a burst's gas leaves the hull in
FVector3f SOLThruster::BurstExhaustDir(const ESOLBurst burst)
{
    switch (burst)
    {
    case ESOLBurst::Reverse:
        return FVector3f(1.0f, 0.0f, 0.0f);
    case ESOLBurst::Right:
        return FVector3f(0.0f, -1.0f, 0.0f);
    case ESOLBurst::Left:
        return FVector3f(0.0f, 1.0f, 0.0f);
    case ESOLBurst::Up:
        return FVector3f(0.0f, 0.0f, -1.0f);
    case ESOLBurst::Down:
        return FVector3f(0.0f, 0.0f, 1.0f);
    default:
        return FVector3f::ZeroVector;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns a burst's strength on the linear ramp from minG to refG
float SOLThruster::BurstStrength(const float componentG, const float minG, const float refG)
{
    if (FMath::IsNaN(componentG) || !FMath::IsFinite(minG) || !FMath::IsFinite(refG) || !(refG > minG))
    {
        return 0.0f;
    }
    return FMath::Clamp((componentG - minG) / (refG - minG), 0.0f, 1.0f);
}

//////////////////////////////////////////////////////////////////////////
// Returns a burst's length from the hull length and its strength
double SOLThruster::BurstLengthM(const double hullLengthM, const float strength)
{
    if (!PlumeIsPositive(hullLengthM))
    {
        return 0.0;
    }
    return hullLengthM / SOL::Thruster::BURST_LENGTH_HULL_DIVISOR * PlumeUnit(static_cast<double>(strength));
}

//////////////////////////////////////////////////////////////////////////
// Returns the 1080p-reference focal length of a horizontal fov at an aspect ratio
double SOLThruster::FocalRefPx(const double hFovDeg, const double aspect)
{
    if (!FMath::IsFinite(hFovDeg) || !(hFovDeg > 0.0) || !(hFovDeg < 180.0) || !PlumeIsPositive(aspect))
    {
        return 0.0;
    }
    return 0.5 * SOL::NPC_LANE_REFERENCE_HEIGHT_PX * aspect / FMath::Tan(FMath::DegreesToRadians(0.5 * hFovDeg));
}

//////////////////////////////////////////////////////////////////////////
// Returns f L / d (0 for a bad input)
double SOLThruster::PixelLength(const double lengthM, const double distanceM, const double focalRefPx)
{
    if (!PlumeIsPositive(lengthM) || !PlumeIsPositive(distanceM) || !PlumeIsPositive(focalRefPx))
    {
        return 0.0;
    }
    return focalRefPx * lengthM / distanceM;
}

//////////////////////////////////////////////////////////////////////////
// Returns the linear fade across the band, or a step at high for a degenerate band
double SOLThruster::LodAlpha(const double px, const double lowPx, const double highPx)
{
    if (FMath::IsNaN(px) || FMath::IsNaN(lowPx) || FMath::IsNaN(highPx))
    {
        return 0.0;
    }
    if (!(lowPx < highPx))
    {
        return px >= highPx ? 1.0 : 0.0;
    }
    return FMath::Clamp((px - lowPx) / (highPx - lowPx), 0.0, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the distance where a hull-length plume falls to lowPx
double SOLThruster::PlumeMaxDistanceM(const double hullLengthM, const double focalRefPx, const double lowPx)
{
    if (!PlumeIsPositive(hullLengthM) || !PlumeIsPositive(focalRefPx) || !PlumeIsPositive(lowPx))
    {
        return 0.0;
    }
    return focalRefPx * hullLengthM / lowPx;
}

//////////////////////////////////////////////////////////////////////////
// Returns the larger of the true size and the floor
double SOLThruster::GlowDrawnPx(const double truePx, const double floorPx)
{
    return truePx > floorPx ? truePx : floorPx;
}

//////////////////////////////////////////////////////////////////////////
// Returns the flame length FLAME_LENGTH_FACTOR x L_p (0 for a bad plume length)
double SOLThruster::FlameLengthM(const double plumeLengthM)
{
    return PlumeIsPositive(plumeLengthM) ? SOL::Thruster::FLAME_LENGTH_FACTOR * plumeLengthM : 0.0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the full width tapering by a smoothstep from 2 r_n at the nozzle to the tail width at L_p
double SOLThruster::FlameWidthM(const double arcM, const double plumeLengthM, const double nozzleRadiusM)
{
    if (FMath::IsNaN(arcM) || !PlumeIsPositive(plumeLengthM) || !PlumeIsPositive(nozzleRadiusM))
    {
        return 0.0;
    }
    const double taper = FlameSmoothstep(FMath::Max(arcM, 0.0) / plumeLengthM);
    return 2.0 * nozzleRadiusM * (1.0 - (1.0 - SOL::Thruster::FLAME_TAIL_WIDTH_RATIO) * taper);
}

//////////////////////////////////////////////////////////////////////////
// Returns the along-arc alpha 1 - s / L_f clamped to [0, 1]
double SOLThruster::FlameAlongAlpha(const double arcM, const double flameLengthM)
{
    if (FMath::IsNaN(arcM) || !PlumeIsPositive(flameLengthM))
    {
        return 0.0;
    }
    return FMath::Clamp(1.0 - arcM / flameLengthM, 0.0, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the steady-turn parcel model's lateral offset from the current nozzle axis
double SOLThruster::FlameTurnOffsetM(const double arcM, const double turnRateRadS, const double exhaustSpeedMps,
    const double nozzleOffsetM)
{
    if (!(arcM >= 0.0) || !FMath::IsFinite(arcM) || !PlumeIsPositive(exhaustSpeedMps) || !FMath::IsFinite(turnRateRadS)
        || !FMath::IsFinite(nozzleOffsetM))
    {
        return 0.0;
    }
    const double phi = turnRateRadS * arcM / exhaustSpeedMps;
    return (nozzleOffsetM + arcM) * FMath::Sin(phi) - nozzleOffsetM * phi * FMath::Cos(phi);
}

//////////////////////////////////////////////////////////////////////////
// Writes the gas-parcel spine: each point's pose interpolated between the bracketing poses of (head, history newest
// first), moved ballistically for its age
int32 SOLThruster::BuildFlamePoints(const FSOLPlumeHistory& history, const FSOLPlumeSample& head,
    const FVector3d& shipPositionNow, const double plumeLengthM, const double nozzleRadiusM,
    const double exhaustSpeedMps, const double fade, const FVector3d& anchorM, TArrayView<FSOLRibbonPoint> outPoints)
{
    const double flameLengthM = FlameLengthM(plumeLengthM);
    if (outPoints.Num() == 0 || !(flameLengthM > 0.0) || !PlumeIsPositive(exhaustSpeedMps))
    {
        return 0;
    }
    const int32 count = FMath::Min(static_cast<int32>(SOL::Thruster::FLAME_POINTS), outPoints.Num());
    const double fadeUnit = PlumeUnit(fade);
    const double nowS = head.EmitTimeS;
    const FVector3d shipRelM = shipPositionNow - anchorM;
    const int32 poseCount = 1 + history.Num();

    // The per-point profile depends on j only (s_j / L_f = j / 24, s_j / L_p = 3 j / 24): the along-arc alpha and the
    // taper's width over 2 r_n, tabled once (the CPU pool fill builds 25 points per flame per frame)
    struct FFlameProfileTable
    {
        double Along[SOL::Thruster::FLAME_POINTS];
        double Width[SOL::Thruster::FLAME_POINTS];
    };
    static const FFlameProfileTable profile = []
    {
        FFlameProfileTable table;
        for (int32 j = 0; j < SOL::Thruster::FLAME_POINTS; ++j)
        {
            const double u = static_cast<double>(j) / static_cast<double>(SOL::Thruster::FLAME_POINTS - 1);
            table.Along[j] = FMath::Clamp(1.0 - u, 0.0, 1.0);
            table.Width[j] = 1.0 - (1.0 - SOL::Thruster::FLAME_TAIL_WIDTH_RATIO)
                * FlameSmoothstep(SOL::Thruster::FLAME_LENGTH_FACTOR * u);
        }
        return table;
    }();
    const double widthScaleM = PlumeIsPositive(nozzleRadiusM) ? 2.0 * nozzleRadiusM : 0.0;
    const double arcStepM = flameLengthM / static_cast<double>(SOL::Thruster::FLAME_POINTS - 1);
    const double tauStepS = arcStepM / exhaustSpeedMps;

    // The sequence head, ByAge(0), ByAge(1), ... gathered once (the scan below reads each pose several times)
    FSOLPlumeSample poses[1 + SOL::Thruster::FLAME_HISTORY_SAMPLES];
    poses[0] = head;
    for (int32 i = 1; i < poseCount; ++i)
    {
        poses[i] = history.ByAge(i - 1);
    }

    // The current pair (newer B, older A), converted once per pair: positions, directions, brightness, 1 / span and
    // the nozzle's own velocity (the pair's finite difference)
    int32 pairNewer = INDEX_NONE;
    FVector3d offsetA = FVector3d::ZeroVector;
    FVector3d offsetB = FVector3d::ZeroVector;
    FVector3d dirA = FVector3d::ZeroVector;
    FVector3d dirB = FVector3d::ZeroVector;
    FVector3d pairVelocityMps = FVector3d::ZeroVector;
    double brightnessA = 0.0;
    double brightnessB = 0.0;
    double timeA = 0.0;
    double invSpan = 0.0;

    // The pairs are scanned forward once: the parcels' emission times fall with j and the poses' times do not rise
    int32 newer = 0;
    for (int32 j = 0; j < count; ++j)
    {
        const double tauS = static_cast<double>(j) * tauStepS;
        const double emitS = nowS - tauS;
        FVector3d offsetM(head.OffsetM);
        FVector3d exhaust(head.ExhaustDir);
        FVector3d velocityMps = FVector3d::ZeroVector;
        double brightness = static_cast<double>(head.Brightness);
        bool bEmitted = true;
        if (j > 0)
        {
            // The first consecutive pair (newer B, older A) with A.t <= t <= B.t and B.t > A.t
            while (newer + 1 < poseCount)
            {
                const FSOLPlumeSample& b = poses[newer];
                const FSOLPlumeSample& a = poses[newer + 1];
                if (a.EmitTimeS <= emitS && emitS <= b.EmitTimeS && b.EmitTimeS > a.EmitTimeS)
                {
                    break;
                }
                ++newer;
            }
            if (newer + 1 < poseCount)
            {
                // Interpolated pose within the pair
                if (newer != pairNewer)
                {
                    const FSOLPlumeSample& b = poses[newer];
                    const FSOLPlumeSample& a = poses[newer + 1];
                    pairNewer = newer;
                    offsetA = FVector3d(a.OffsetM);
                    offsetB = FVector3d(b.OffsetM);
                    dirA = FVector3d(a.ExhaustDir);
                    dirB = FVector3d(b.ExhaustDir);
                    brightnessA = static_cast<double>(a.Brightness);
                    brightnessB = static_cast<double>(b.Brightness);
                    timeA = a.EmitTimeS;
                    invSpan = 1.0 / (b.EmitTimeS - a.EmitTimeS);
                    pairVelocityMps = (offsetB - offsetA) * invSpan;
                }
                const double f = (emitS - timeA) * invSpan;
                offsetM = FMath::Lerp(offsetA, offsetB, f);
                const FVector3d lerped = FMath::Lerp(dirA, dirB, f);
                const double lerpedLengthSquared = lerped.SizeSquared();
                exhaust = lerpedLengthSquared >= 1.0e-12 ? lerped * (1.0 / FMath::Sqrt(lerpedLengthSquared)) : dirB;
                brightness = FMath::Lerp(brightnessA, brightnessB, f);
                velocityMps = pairVelocityMps;
            }
            else
            {
                // Older than every pose: not yet emitted, on the oldest pose's line at alpha 0
                const FSOLPlumeSample& oldest = poses[poseCount - 1];
                offsetM = FVector3d(oldest.OffsetM);
                exhaust = FVector3d(oldest.ExhaustDir);
                bEmitted = false;
            }
        }
        const FVector3d positionM = shipRelM + offsetM + (exhaust * exhaustSpeedMps + velocityMps) * tauS;
        FSOLRibbonPoint& point = outPoints[j];
        point.PositionM = FVector3f(positionM);
        point.Alpha = bEmitted ? static_cast<float>(PlumeUnit(brightness) * profile.Along[j] * fadeUnit) : 0.0f;
        point.WidthM = static_cast<float>(widthScaleM * profile.Width[j]);
    }
    return count;
}

//////////////////////////////////////////////////////////////////////////
// Returns the core weight (sqrt(1 - r^2))^PLUME_CORE_POWER
double SOLThruster::FlameCoreWeight(const double radialFraction)
{
    if (FMath::IsNaN(radialFraction))
    {
        return 0.0;
    }
    const double r = FMath::Clamp(radialFraction, 0.0, 1.0);
    return FMath::Pow(FMath::Sqrt(1.0 - r * r), SOL::Thruster::PLUME_CORE_POWER);
}

//////////////////////////////////////////////////////////////////////////
// Returns the nearest shock knot's rhombus brightness times its strength
double SOLThruster::FlameKnotIntensity(const double arcM, const double radialFraction, const double plumeLengthM,
    const double nozzleRadiusM, const double brightness)
{
    FSOLShockKnot knots[SOL::Thruster::SHOCK_MAX_KNOTS];
    const int32 count = ShockKnots(plumeLengthM, nozzleRadiusM, brightness, knots);
    const double spacingM = ShockSpacingM(nozzleRadiusM, brightness);
    if (count <= 0 || !(spacingM > 0.0) || FMath::IsNaN(arcM))
    {
        return 0.0;
    }
    const int32 k = static_cast<int32>(FMath::Clamp(FMath::FloorToDouble(arcM / spacingM + 0.5), 1.0,
        static_cast<double>(count)));
    const FSOLShockKnot& knot = knots[k - 1];
    const double rhombus = FMath::Abs(arcM - knot.PositionM) / (SOL::Thruster::SHOCK_KNOT_HALF_LENGTH * spacingM)
        + PlumeUnit(radialFraction) / SOL::Thruster::SHOCK_KNOT_HALF_WIDTH;
    return knot.Strength * FMath::Clamp(1.0 - rhombus, 0.0, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the streak depth blended by a smoothstep from the body (0.5 L_p) to the tail (1.5 L_p)
double SOLThruster::FlameStreakDepth(const double arcM, const double plumeLengthM, const double bodyDepth,
    const double tailDepth)
{
    if (FMath::IsNaN(arcM) || !PlumeIsPositive(plumeLengthM))
    {
        return bodyDepth;
    }
    return FMath::Lerp(bodyDepth, tailDepth, FlameSmoothstep((arcM - 0.5 * plumeLengthM) / plumeLengthM));
}

//////////////////////////////////////////////////////////////////////////
// Returns the spool-down brightness, falling linearly to 0 over FLAME_SHUTDOWN_S
double SOLThruster::FlameShutdownBrightness(const double lastBurningBrightness, const double secondsSinceCutoff)
{
    if (FMath::IsNaN(lastBurningBrightness) || FMath::IsNaN(secondsSinceCutoff))
    {
        return 0.0;
    }
    const double elapsedS = FMath::Max(secondsSinceCutoff, 0.0);
    return PlumeUnit(lastBurningBrightness)
        * FMath::Clamp(1.0 - elapsedS / SOL::Thruster::FLAME_SHUTDOWN_S, 0.0, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a burning or fading flame is at least V long on screen
bool SOLThruster::RibbonShown(const double ribbonPx, const double vanishPx, const bool bHasPlume,
    const bool bRibbonFading)
{
    if (FMath::IsNaN(ribbonPx) || FMath::IsNaN(vanishPx))
    {
        return false;
    }
    return (bHasPlume || bRibbonFading) && ribbonPx >= vanishPx;
}

//////////////////////////////////////////////////////////////////////////
// Returns V of the clamped preset
double SOLThruster::RibbonVanishPx(const int32 qualityPreset)
{
    return SOL::Thruster::RIBBON_VANISH_PX_BY_QUALITY[PlumeClampQuality(qualityPreset)];
}

//////////////////////////////////////////////////////////////////////////
// Returns the flame's length on screen
double SOLThruster::RibbonPixelLength(const double plumeLengthM, const double distanceM, const double focalRefPx)
{
    return PixelLength(SOL::Thruster::FLAME_LENGTH_FACTOR * plumeLengthM, distanceM, focalRefPx);
}

//////////////////////////////////////////////////////////////////////////
// Returns the linear fade from 0 at V to 1 at RIBBON_FADE_START_FACTOR x V
double SOLThruster::RibbonPixelFade(const double ribbonPx, const double vanishPx)
{
    if (FMath::IsNaN(ribbonPx) || !PlumeIsPositive(vanishPx))
    {
        return 0.0;
    }
    return LodAlpha(ribbonPx, vanishPx, SOL::Thruster::RIBBON_FADE_START_FACTOR * vanishPx);
}

//////////////////////////////////////////////////////////////////////////
// Returns the width with the pixel floor
double SOLThruster::RibbonDrawnWidthM(const double widthM, const double distanceM, const double focalPx,
    const double minPx)
{
    const double width = FMath::IsFinite(widthM) && widthM > 0.0 ? widthM : 0.0;
    const double floorM = PlumeIsPositive(distanceM) && PlumeIsPositive(focalPx) && PlumeIsPositive(minPx)
        ? minPx * distanceM / focalPx : 0.0;
    return width > floorM ? width : floorM;
}

//////////////////////////////////////////////////////////////////////////
// Returns the thin-flame shading weight: the true-width share times the ramp over the drawn pixel width
double SOLThruster::FlameSharpness(const double trueWidthM, const double drawnWidthM, const double distanceM,
    const double focalPx)
{
    if (!(drawnWidthM > 0.0) || !(distanceM > 0.0) || !(focalPx > 0.0))
    {
        return 1.0;
    }
    const double drawnPx = drawnWidthM * focalPx / distanceM;
    const double ramp = (drawnPx - SOL::Thruster::FLAME_SHARP_LOW_PX)
        / (SOL::Thruster::FLAME_SHARP_HIGH_PX - SOL::Thruster::FLAME_SHARP_LOW_PX);
    return FMath::Clamp(FMath::Max(trueWidthM, 0.0) / drawnWidthM, 0.0, 1.0) * FMath::Clamp(ramp, 0.0, 1.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the distance where the longest flame shrinks to V
double SOLThruster::RibbonReachM(const double hullLengthM, const double focalRefPx, const double vanishPx)
{
    if (!PlumeIsPositive(hullLengthM))
    {
        return 0.0;
    }
    return PlumeMaxDistanceM(SOL::Thruster::FLAME_LENGTH_FACTOR * hullLengthM, focalRefPx, vanishPx);
}

//////////////////////////////////////////////////////////////////////////
// Returns the Collect pass's NPC thrust gate: the glow's and a full gas burst's 0.5 px edges, widened to the flame
// reach while the flames are on
double SOLThruster::NpcThrustGateM(const double hullLengthM, const double nozzleRadiusM, const double focalRefPx,
    const bool bFlames, const double vanishPx)
{
    const double glowM = PlumeIsPositive(nozzleRadiusM) ? PlumeMaxDistanceM(
        SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII * nozzleRadiusM, focalRefPx, SOL::Thruster::GLOW_FADE_LOW_PX) : 0.0;
    const double burstM = PlumeMaxDistanceM(BurstLengthM(hullLengthM, 1.0f), focalRefPx,
        SOL::Thruster::CONE_FADE_LOW_PX);
    const double flameM = bFlames ? RibbonReachM(hullLengthM, focalRefPx, vanishPx) : 0.0;
    return FMath::Max3(glowM, burstM, flameM);
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a live NPC is strictly inside the thrust gate (its render tier plays no part)
bool SOLThruster::NpcHasFlameData(const double distanceSquaredM2, const double plumeGateM, const bool bAlive)
{
    return bAlive && plumeGateM > 0.0 && distanceSquaredM2 < FMath::Square(plumeGateM);
}

//////////////////////////////////////////////////////////////////////////
// Returns the Niagara threshold RIBBON_NIAGARA_PX_FACTOR x V of the clamped preset
double SOLThruster::RibbonNiagaraMinPx(const int32 qualityPreset)
{
    return SOL::Thruster::RIBBON_NIAGARA_PX_FACTOR * RibbonVanishPx(qualityPreset);
}

//////////////////////////////////////////////////////////////////////////
// Sends the top niagaraFreeTrails qualifiers (px >= min) to Niagara by px, every other entry to the pool in input order
void SOLThruster::SplitRibbonRenderers(TConstArrayView<FSOLRibbonShown> shown, const double niagaraMinPx,
    const int32 niagaraFreeTrails, TArray<int32>& outNiagaraNpcIndices, TArray<int32>& outPoolNpcIndices)
{
    outNiagaraNpcIndices.Reset();
    outPoolNpcIndices.Reset();
    const int32 capacity = niagaraFreeTrails > 0 ? niagaraFreeTrails : 0;
    const int32 count = shown.Num();

    // Insertion top-k: outNiagaraNpcIndices holds input positions, best first, until the final mapping
    if (capacity > 0)
    {
        for (int32 i = 0; i < count; ++i)
        {
            if (!(shown[i].RibbonPx >= niagaraMinPx))
            {
                continue;
            }
            int32 slot = outNiagaraNpcIndices.Num();
            if (slot == capacity)
            {
                if (!RibbonRanksAbove(shown, i, outNiagaraNpcIndices[slot - 1]))
                {
                    continue;
                }
                --slot;
            }
            else
            {
                outNiagaraNpcIndices.Add(i);
            }
            while (slot > 0 && RibbonRanksAbove(shown, i, outNiagaraNpcIndices[slot - 1]))
            {
                outNiagaraNpcIndices[slot] = outNiagaraNpcIndices[slot - 1];
                --slot;
            }
            outNiagaraNpcIndices[slot] = i;
        }
    }

    // One pass for the pool: non-qualifiers, and qualifiers ranking below the last kept one when Niagara is full
    const int32 kept = outNiagaraNpcIndices.Num();
    const int32 worst = kept == capacity && kept > 0 ? outNiagaraNpcIndices[kept - 1] : INDEX_NONE;
    outPoolNpcIndices.Reserve(count - kept);
    for (int32 i = 0; i < count; ++i)
    {
        const bool bQualifies = capacity > 0 && shown[i].RibbonPx >= niagaraMinPx;
        if (!bQualifies || (worst != INDEX_NONE && RibbonRanksAbove(shown, worst, i)))
        {
            outPoolNpcIndices.Add(shown[i].NpcIndex);
        }
    }

    // Map the kept input positions to NpcIndex
    for (int32& entry : outNiagaraNpcIndices)
    {
        entry = shown[entry].NpcIndex;
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns a flame end cap's depth max(CAP_DEPTH_NOZZLE_RADII r_n, CAP_MIN_DEPTH_M)
double SOLThruster::FlameCapDepthM(const double nozzleRadiusM)
{
    const double depthM = PlumeIsPositive(nozzleRadiusM)
        ? SOL::Thruster::FLAME_CAP_DEPTH_NOZZLE_RADII * nozzleRadiusM : 0.0;
    return FMath::Max(depthM, SOL::Thruster::FLAME_CAP_MIN_DEPTH_M);
}

//////////////////////////////////////////////////////////////////////////
// Writes the drawn flame: the nozzle cap, the spine, the tail cap (each cap out along its end segment, width 0)
int32 SOLThruster::AddFlameCaps(TConstArrayView<FSOLRibbonPoint> spine, const double nozzleRadiusM,
    TArrayView<FSOLRibbonPoint> outDrawn)
{
    const int32 count = FMath::Min(spine.Num(), static_cast<int32>(SOL::Thruster::FLAME_POINTS));
    if (count <= 0 || outDrawn.Num() < count + 2)
    {
        return 0;
    }
    const double depthM = FlameCapDepthM(nozzleRadiusM);

    // Returns the cap point beyond end, away from its neighbour (on end itself for a degenerate segment)
    const auto cap = [depthM](const FSOLRibbonPoint& end, const FSOLRibbonPoint* neighbour)
    {
        FSOLRibbonPoint point = end;
        point.WidthM = 0.0f;
        if (neighbour != nullptr)
        {
            const FVector3d segment = FVector3d(end.PositionM) - FVector3d(neighbour->PositionM);
            const double lengthM = segment.Size();
            if (lengthM >= 1.0e-6)
            {
                point.PositionM = FVector3f(FVector3d(end.PositionM) + segment * (depthM / lengthM));
            }
        }
        return point;
    };
    // The spine moves up one slot unless it was built in place there (the strip pool's fill)
    if (outDrawn.GetData() + 1 != spine.GetData())
    {
        for (int32 j = 0; j < count; ++j)
        {
            outDrawn[j + 1] = spine[j];
        }
    }
    outDrawn[0] = cap(spine[0], count > 1 ? &spine[1] : nullptr);
    outDrawn[count + 1] = cap(spine[count - 1], count > 1 ? &spine[count - 2] : nullptr);
    return count + 2;
}

//////////////////////////////////////////////////////////////////////////
// Packs one drawn flame's points, header and widths into RIBBON_TEXELS_PER_TRAIL texels (the strip pool texture row)
void SOLThruster::PackRibbonTexels(TConstArrayView<FSOLRibbonPoint> points, const float colourScalar,
    const float brightness, const float plumeLengthM, const float nozzleRadiusM, TArrayView<FVector4f> outTexels)
{
    constexpr int32 pointCapacity = SOL::Thruster::FLAME_DRAWN_POINTS;
    constexpr int32 firstPackedWidth = 2;
    if (outTexels.Num() != SOL::Thruster::RIBBON_TEXELS_PER_TRAIL)
    {
        return;
    }
    const int32 used = FMath::Min(points.Num(), pointCapacity);

    // Texels 0..26: (x, y, z, alpha), padded with the last position at alpha 0
    const FVector3f padPosition = used > 0 ? points[used - 1].PositionM : FVector3f::ZeroVector;
    for (int32 p = 0; p < pointCapacity; ++p)
    {
        if (p < used)
        {
            const FSOLRibbonPoint& point = points[p];
            outTexels[p] = FVector4f(point.PositionM.X, point.PositionM.Y, point.PositionM.Z, point.Alpha);
        }
        else
        {
            outTexels[p] = FVector4f(padPosition.X, padPosition.Y, padPosition.Z, 0.0f);
        }
    }

    // Texel 27: the header (c, b, L_p, r_n)
    outTexels[pointCapacity] = FVector4f(colourScalar, brightness, plumeLengthM, nozzleRadiusM);

    // Texels 28..33: the unfloored widths of drawn points 2..25, four per texel
    for (int32 texel = pointCapacity + 1; texel < SOL::Thruster::RIBBON_TEXELS_PER_TRAIL; ++texel)
    {
        float widths[4];
        for (int32 c = 0; c < 4; ++c)
        {
            const int32 p = firstPackedWidth + (texel - pointCapacity - 1) * 4 + c;
            widths[c] = p < used ? points[p].WidthM : 0.0f;
        }
        outTexels[texel] = FVector4f(widths[0], widths[1], widths[2], widths[3]);
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns a trail's first texel (column, row) in the strip pool texture
FIntPoint SOLThruster::RibbonTexelOrigin(const int32 trail)
{
    if (trail < 0)
    {
        return FIntPoint(-1, -1);
    }
    constexpr int32 perBlock = SOL::Thruster::RIBBON_TRAILS_PER_BLOCK;
    return FIntPoint((trail % perBlock) * SOL::Thruster::RIBBON_TEXELS_PER_TRAIL, trail / perBlock);
}

//////////////////////////////////////////////////////////////////////////
// Returns the strip blocks that hold a trail count
int32 SOLThruster::RibbonBlockCount(const int32 trails)
{
    return trails > 0 ? FMath::DivideAndRoundUp(trails, SOL::Thruster::RIBBON_TRAILS_PER_BLOCK) : 0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the camera position rounded to whole metres (render-space cm)
FVector3d SOLThruster::RibbonAnchorCm(const FVector3d& cameraRenderCm)
{
    if (!FMath::IsFinite(cameraRenderCm.X) || !FMath::IsFinite(cameraRenderCm.Y) || !FMath::IsFinite(cameraRenderCm.Z))
    {
        return FVector3d::ZeroVector;
    }
    return FVector3d(FMath::RoundToDouble(cameraRenderCm.X / 100.0), FMath::RoundToDouble(cameraRenderCm.Y / 100.0),
        FMath::RoundToDouble(cameraRenderCm.Z / 100.0)) * 100.0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the held anchor while the camera stays within RIBBON_ANCHOR_HOLD_M of it, else the camera rounded to metres
FVector3d SOLThruster::RibbonAnchorHoldCm(const FVector3d& heldAnchorCm, const bool bHasHeld,
    const FVector3d& cameraRenderCm)
{
    const double holdCm = SOL::Thruster::RIBBON_ANCHOR_HOLD_M * SOL::METERS_TO_CM;
    const bool bHeldFinite = FMath::IsFinite(heldAnchorCm.X) && FMath::IsFinite(heldAnchorCm.Y)
        && FMath::IsFinite(heldAnchorCm.Z);
    if (bHasHeld && bHeldFinite && FVector3d::DistSquared(cameraRenderCm, heldAnchorCm) <= holdCm * holdCm)
    {
        return heldAnchorCm;
    }
    return RibbonAnchorCm(cameraRenderCm);
}

//////////////////////////////////////////////////////////////////////////
// Returns the device focal length in device pixels
double SOLThruster::RibbonDeviceFocalPx(const double projectionScaleY, const double viewHeightPx)
{
    if (!FMath::IsFinite(projectionScaleY) || !FMath::IsFinite(viewHeightPx) || projectionScaleY <= 0.0
        || viewHeightPx <= 0.0)
    {
        return 0.0;
    }
    return projectionScaleY * viewHeightPx * 0.5;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a flame store slot may be released
bool SOLThruster::RibbonTrailReleasable(const bool bFedThisFrame, const int32 sampleCount,
    const double newestBurningAgeS, const double flameLifeS, const double pixelFade)
{
    if (sampleCount <= 0 || !(newestBurningAgeS < flameLifeS))
    {
        return true;
    }
    return !bFedThisFrame && !(pixelFade > 0.0);
}

//////////////////////////////////////////////////////////////////////////
// Returns the light intensity proportional to the clamped brightness
float SOLThruster::PlumeLightIntensity(const float brightness, const float maxIntensity)
{
    if (!FMath::IsFinite(maxIntensity) || maxIntensity < 0.0f)
    {
        return 0.0f;
    }
    return static_cast<float>(PlumeUnit(static_cast<double>(brightness))) * maxIntensity;
}

//////////////////////////////////////////////////////////////////////////
// Returns the ramp's rim colour at c
FLinearColor SOLThruster::PlumeLightColour(const double c)
{
    return PlumeColour(c).Rim;
}

//////////////////////////////////////////////////////////////////////////
// Returns the hull's row of the nozzle table
const FSOLHullThrusters& SOLThruster::HullThrusters(const ESOLHullKind kind)
{
    const int32 index = static_cast<int32>(kind);
    return PLUME_HULL_TABLE[index < static_cast<int32>(UE_ARRAY_COUNT(PLUME_HULL_TABLE)) ? index : 0];
}

//////////////////////////////////////////////////////////////////////////
// Returns true in VR, else above Low
bool SOLThruster::PlayerLightEnabled(const int32 qualityPreset, const bool bVR)
{
    return bVR || PlumeClampQuality(qualityPreset) > 0;
}

//////////////////////////////////////////////////////////////////////////
// Returns a world thrust in the ship frame of an attitude (zero for a non-finite input)
FVector3d SOLThruster::ShipThrustLocalMps2(const FQuat4d& orientation, const FVector3d& thrustWorldMps2)
{
    if (thrustWorldMps2.ContainsNaN() || !FMath::IsFinite(orientation.X) || !FMath::IsFinite(orientation.Y)
        || !FMath::IsFinite(orientation.Z) || !FMath::IsFinite(orientation.W))
    {
        return FVector3d::ZeroVector;
    }
    const FVector3d local = orientation.UnrotateVector(thrustWorldMps2);
    return local.ContainsNaN() ? FVector3d::ZeroVector : local;
}

//////////////////////////////////////////////////////////////////////////
// Returns the player's plume floats from the forward G on its hull (glow gate quality-scaled, Q6) and its hull light
// from the uncut brightness
FSOLPlayerPlume SOLThruster::PlayerPlume(const FVector3f& thrustLocalG, const bool bWarPower, const double distanceM,
    const double focalRefPx, const bool bLightEnabled, const double qualityScale)
{
    FSOLPlayerPlume result;
    const double gMain = static_cast<double>(thrustLocalG.X);
    result.Plume = PlumeInstance(gMain, bWarPower, SOL::Thruster::PLAYER_HULL_LENGTH_M,
        SOL::Thruster::PLAYER_NOZZLE_RADIUS_M, distanceM, focalRefPx, qualityScale);
    const float brightness = static_cast<float>(PlumeBrightness(gMain));
    result.bLightVisible = bLightEnabled && brightness > 0.0f;
    if (result.bLightVisible)
    {
        result.LightIntensityCd = PlumeLightIntensity(brightness,
            static_cast<float>(SOL::Thruster::PLAYER_LIGHT_MAX_INTENSITY_CD));
        result.LightColour = PlumeLightColour(PlumeColourScalar(gMain, bWarPower));
    }
    return result;
}

// Issue #55 gas bursts (SDD 55 sections 4.2-4.9, contract Docs/Plans/55-thruster-gas-bursts-contract.md): the burst
// sources' smoothing, the 14-jet table and its mixing, the ship-level pixel gate and the packed per-ship floats

namespace
{
    // One hull's jet stations in the hull frame, metres (SOL::Thruster, SDD 55 Q14)
    struct FBurstStations
    {
        double BowX;
        double BowY;
        double ForeX;
        double ForeY;
        double ForeZ;
        double AftX;
        double AftY;
        double AftZ;
        double RollX;
        double RollY;
        double RollZ;
    };

    // The stations by ESOLBurstHull (NpcCone, NpcBox, Player)
    constexpr FBurstStations BURST_STATIONS[] = {
        { SOL::Thruster::NPC_CONE_BOW_PORT_X_M, SOL::Thruster::NPC_CONE_BOW_PORT_Y_M,
            SOL::Thruster::NPC_CONE_FORE_PORT_X_M, SOL::Thruster::NPC_CONE_FORE_PORT_Y_M,
            SOL::Thruster::NPC_CONE_FORE_PORT_Z_M, SOL::Thruster::NPC_CONE_AFT_PORT_X_M,
            SOL::Thruster::NPC_CONE_AFT_PORT_Y_M, SOL::Thruster::NPC_CONE_AFT_PORT_Z_M,
            SOL::Thruster::NPC_CONE_ROLL_PORT_X_M, SOL::Thruster::NPC_CONE_ROLL_PORT_Y_M,
            SOL::Thruster::NPC_CONE_ROLL_PORT_Z_M },
        { SOL::Thruster::NPC_BOX_BOW_PORT_X_M, SOL::Thruster::NPC_BOX_BOW_PORT_Y_M,
            SOL::Thruster::NPC_BOX_FORE_PORT_X_M, SOL::Thruster::NPC_BOX_FORE_PORT_Y_M,
            SOL::Thruster::NPC_BOX_FORE_PORT_Z_M, SOL::Thruster::NPC_BOX_AFT_PORT_X_M,
            SOL::Thruster::NPC_BOX_AFT_PORT_Y_M, SOL::Thruster::NPC_BOX_AFT_PORT_Z_M,
            SOL::Thruster::NPC_BOX_ROLL_PORT_X_M, SOL::Thruster::NPC_BOX_ROLL_PORT_Y_M,
            SOL::Thruster::NPC_BOX_ROLL_PORT_Z_M },
        { SOL::Thruster::PLAYER_BOW_PORT_X_M, SOL::Thruster::PLAYER_BOW_PORT_Y_M,
            SOL::Thruster::PLAYER_FORE_PORT_X_M, SOL::Thruster::PLAYER_FORE_PORT_Y_M,
            SOL::Thruster::PLAYER_FORE_PORT_Z_M, SOL::Thruster::PLAYER_AFT_PORT_X_M,
            SOL::Thruster::PLAYER_AFT_PORT_Y_M, SOL::Thruster::PLAYER_AFT_PORT_Z_M,
            SOL::Thruster::PLAYER_ROLL_PORT_X_M, SOL::Thruster::PLAYER_ROLL_PORT_Y_M,
            SOL::Thruster::PLAYER_ROLL_PORT_Z_M }
    };
    static_assert(UE_ARRAY_COUNT(BURST_STATIONS) == static_cast<SIZE_T>(ESOLBurstHull::Player) + 1,
        "one station set per burst hull");

    // The hull-frame gas direction of each jet as signed axes, +X, +X, -Y, +Y, -Y, +Y, -Z, +Z, -Z, +Z, -Y, +Y, -Z, +Z
    constexpr int8 BURST_JET_GAS[][3] = {
        { 1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 },
        { 0, 0, -1 }, { 0, 0, 1 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }
    };
    static_assert(static_cast<int32>(UE_ARRAY_COUNT(BURST_JET_GAS)) == SOL::Thruster::BURST_JET_COUNT,
        "one gas direction per jet");

    //////////////////////////////////////////////////////////////////////////
    // Returns true for a jet index inside the jet table
    bool BurstJetInRange(const int32 jetIndex)
    {
        return jetIndex >= 0 && jetIndex < SOL::Thruster::BURST_JET_COUNT;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a burst command clamped to [lowest, 1], NaN as 0
    float BurstCommand(const float value, const float lowest)
    {
        return FMath::IsNaN(value) ? 0.0f : FMath::Clamp(value, lowest, 1.0f);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the commands with Reverse clamped to [0, 1] and the five signed fields to [-1, 1], NaN as 0
    FSOLBurstInstance BurstClampCommands(const FSOLBurstInstance& commands)
    {
        FSOLBurstInstance clamped;
        clamped.Reverse = BurstCommand(commands.Reverse, 0.0f);
        clamped.Lateral = BurstCommand(commands.Lateral, -1.0f);
        clamped.Vertical = BurstCommand(commands.Vertical, -1.0f);
        clamped.Roll = BurstCommand(commands.Roll, -1.0f);
        clamped.Pitch = BurstCommand(commands.Pitch, -1.0f);
        clamped.Yaw = BurstCommand(commands.Yaw, -1.0f);
        return clamped;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a quality factor, 1 for a zero, negative, NaN or infinite one
    double BurstQualityScale(const double qualityScale)
    {
        return FMath::IsFinite(qualityScale) && qualityScale > 0.0 ? qualityScale : 1.0;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns one in-range jet's intensity from clamped commands: the jet's translation and rotation demands (each
    // clipped at 0) summed and clipped at 1, then 0 under the minimum impulse (equal fires)
    float BurstJetIntensityClamped(const int32 jetIndex, const FSOLBurstInstance& commands, const float minImpulse)
    {
        float translation = 0.0f;
        switch (SOL::Thruster::BURST_JET_TRANSLATION[jetIndex])
        {
        case 1:
            translation = commands.Reverse;
            break;
        case 2:
            translation = commands.Lateral;
            break;
        case 3:
            translation = -commands.Lateral;
            break;
        case 4:
            translation = commands.Vertical;
            break;
        case 5:
            translation = -commands.Vertical;
            break;
        default:
            break;
        }
        float rotation = 0.0f;
        switch (SOL::Thruster::BURST_JET_ROTATION[jetIndex])
        {
        case 1:
            rotation = commands.Roll;
            break;
        case 2:
            rotation = -commands.Roll;
            break;
        case 3:
            rotation = commands.Pitch;
            break;
        case 4:
            rotation = -commands.Pitch;
            break;
        case 5:
            rotation = commands.Yaw;
            break;
        case 6:
            rotation = -commands.Yaw;
            break;
        default:
            break;
        }
        const float u = FMath::Min(FMath::Max(translation, 0.0f) + FMath::Max(rotation, 0.0f), 1.0f);
        return u < minImpulse ? 0.0f : u;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether every entry of a jet code table lies in 0..maxCode (the compile-time guard of the lookups below)
    constexpr bool BurstJetCodesInRange(const int32 (&codes)[SOL::Thruster::BURST_JET_COUNT], const int32 maxCode)
    {
        for (int32 jetIndex = 0; jetIndex < SOL::Thruster::BURST_JET_COUNT; ++jetIndex)
        {
            if (codes[jetIndex] < 0 || codes[jetIndex] > maxCode)
            {
                return false;
            }
        }
        return true;
    }
    // BurstMaxIntensityClamped indexes translations[6] and rotations[7] by these codes
    static_assert(BurstJetCodesInRange(SOL::Thruster::BURST_JET_TRANSLATION, 5), "translation jet codes are 0..5");
    static_assert(BurstJetCodesInRange(SOL::Thruster::BURST_JET_ROTATION, 6), "rotation jet codes are 0..6");

    //////////////////////////////////////////////////////////////////////////
    // Returns the largest jet intensity of clamped commands: the largest summed demand over the jets' code pairs (each
    // demand clipped at 0, looked up by code instead of switched per jet, the hot path of BurstFloats), then clipped at
    // 1 and 0 under the minimum impulse; equal to the largest BurstJetIntensityClamped, as both clips are monotonic
    float BurstMaxIntensityClamped(const FSOLBurstInstance& commands, const float minImpulse)
    {
        // Per code, the demand the per-jet switches pick (code 0 is no demand)
        const float translations[6] = { 0.0f, FMath::Max(commands.Reverse, 0.0f), FMath::Max(commands.Lateral, 0.0f),
            FMath::Max(-commands.Lateral, 0.0f), FMath::Max(commands.Vertical, 0.0f),
            FMath::Max(-commands.Vertical, 0.0f) };
        const float rotations[7] = { 0.0f, FMath::Max(commands.Roll, 0.0f), FMath::Max(-commands.Roll, 0.0f),
            FMath::Max(commands.Pitch, 0.0f), FMath::Max(-commands.Pitch, 0.0f), FMath::Max(commands.Yaw, 0.0f),
            FMath::Max(-commands.Yaw, 0.0f) };
        float largest = 0.0f;
        for (int32 jetIndex = 0; jetIndex < SOL::Thruster::BURST_JET_COUNT; ++jetIndex)
        {
            largest = FMath::Max(largest, translations[SOL::Thruster::BURST_JET_TRANSLATION[jetIndex]]
                + rotations[SOL::Thruster::BURST_JET_ROTATION[jetIndex]]);
        }
        const float u = FMath::Min(largest, 1.0f);
        return u < minImpulse ? 0.0f : u;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a translation axis's signed strength: + for positive thrust, - for negative, 0 for none
    float BurstSignedStrength(const float positiveG, const float negativeG, const float minG, const float refG)
    {
        if (positiveG > 0.0f)
        {
            return SOLThruster::BurstStrength(positiveG, minG, refG);
        }
        if (negativeG > 0.0f)
        {
            return -SOLThruster::BurstStrength(negativeG, minG, refG);
        }
        return 0.0f;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns one EMA step previous + (current - previous) x weight, in double on float state
    double BurstEmaStep(const float previous, const float current, const double weight)
    {
        const double previousD = static_cast<double>(previous);
        return previousD + (static_cast<double>(current) - previousD) * weight;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a value's 12-bit sign-magnitude field: m = round(min(|v|, 1) x LEVELS) (half up), plus the sign bit
    // (LEVELS + 1) when v < 0 and m > 0; NaN as 0
    int32 BurstPackField(const float value)
    {
        if (FMath::IsNaN(value))
        {
            return 0;
        }
        const double levels = static_cast<double>(SOL::Thruster::BURST_PACK_LEVELS);
        const int32 magnitude = static_cast<int32>(
            FMath::FloorToDouble(FMath::Min(FMath::Abs(static_cast<double>(value)), 1.0) * levels + 0.5));
        return value < 0.0f && magnitude > 0 ? magnitude + SOL::Thruster::BURST_PACK_LEVELS + 1 : magnitude;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns a 12-bit sign-magnitude field's value in [-1, 1], in the float operations of SOLThrusterMirror
    float BurstUnpackField(const float field)
    {
        const float signBit = static_cast<float>(SOL::Thruster::BURST_PACK_LEVELS + 1);
        const float negative = field >= signBit ? 1.0f : 0.0f;
        return (field - signBit * negative) * (1.0f - 2.0f * negative)
            / static_cast<float>(SOL::Thruster::BURST_PACK_LEVELS);
    }

    // The largest packed value, BASE^2 - 1 (2^24 - 1, exact in a float)
    constexpr int32 BURST_PACK_MAX = SOL::Thruster::BURST_PACK_BASE * SOL::Thruster::BURST_PACK_BASE - 1;
    static_assert(BURST_PACK_MAX <= (1 << 24) - 1, "a packed pair is an integer exact in a 32-bit float");
}

//////////////////////////////////////////////////////////////////////////
// Returns the EMA weight of one step, 1 - exp(-dt / tau): 0 for a dt of 0, negative or NaN (whatever tau) and for tau
// +inf, 1 for tau 0, negative or NaN and for dt +inf (contract 55 A1, ruling 5)
double SOLThruster::BurstSmoothingWeight(const double dtS, const double tauS)
{
    if (!(dtS > 0.0))
    {
        return 0.0;
    }
    if (tauS > 0.0 && !FMath::IsFinite(tauS))
    {
        return 0.0;
    }
    if (!(tauS > 0.0) || !FMath::IsFinite(dtS))
    {
        return 1.0;
    }
    return 1.0 - FMath::Exp(-dtS / tauS);
}

//////////////////////////////////////////////////////////////////////////
// Returns the EMA step of a vector (double maths on the float state); a non-finite current sample is ignored, a
// non-finite previous value is replaced by the sample, both non-finite give zero
FVector3f SOLThruster::SmoothBurstThrust(const FVector3f& previous, const FVector3f& current, const double dtS,
    const double tauS)
{
    return SmoothBurstThrustByWeight(previous, current, BurstSmoothingWeight(dtS, tauS));
}

//////////////////////////////////////////////////////////////////////////
// Returns the EMA step of a vector with a precomputed weight (the Collect pass's one weight per frame); the same rules
// as SmoothBurstThrust, a weight that is not positive (NaN included) keeps the previous value, one at or above 1 takes
// the sample
FVector3f SOLThruster::SmoothBurstThrustByWeight(const FVector3f& previous, const FVector3f& current,
    const double weight)
{
    const bool bPreviousFinite = PlumeIsFiniteF(previous);
    if (!PlumeIsFiniteF(current))
    {
        return bPreviousFinite ? previous : FVector3f::ZeroVector;
    }
    if (!bPreviousFinite)
    {
        return current;
    }
    if (!(weight > 0.0))
    {
        return previous;
    }
    if (weight >= 1.0)
    {
        return current;
    }
    return FVector3f(static_cast<float>(BurstEmaStep(previous.X, current.X, weight)),
        static_cast<float>(BurstEmaStep(previous.Y, current.Y, weight)),
        static_cast<float>(BurstEmaStep(previous.Z, current.Z, weight)));
}

//////////////////////////////////////////////////////////////////////////
// Returns the EMA of the angular rate and the mean slope of that EMA over the step (SDD 55 section 4.4), computed in
// double from the float state so a ramp converges to its exact slope; the NaN seed, a bad rate and degenerate time
// constants give no acceleration (contract 55 R1)
FSOLAngularAccelStep SOLThruster::SmoothAngularAccel(const FVector3f& previousRateEma, const FVector3f& rateRadPerS,
    const double dtS, const double tauS)
{
    return SmoothAngularAccelByWeight(previousRateEma, rateRadPerS, dtS, tauS, BurstSmoothingWeight(dtS, tauS));
}

//////////////////////////////////////////////////////////////////////////
// Returns SmoothAngularAccel's step with a precomputed BurstSmoothingWeight(dtS, tauS) (the Collect pass's one weight
// per frame); dtS and tauS still pick the seed, pause and degenerate branches, the weight is used only for the EMA step
FSOLAngularAccelStep SOLThruster::SmoothAngularAccelByWeight(const FVector3f& previousRateEma,
    const FVector3f& rateRadPerS, const double dtS, const double tauS, const double weight)
{
    FSOLAngularAccelStep step;
    if (!PlumeIsFiniteF(rateRadPerS))
    {
        step.RateEmaRadPerS = previousRateEma;
        return step;
    }
    if (!PlumeIsFiniteF(previousRateEma))
    {
        step.RateEmaRadPerS = rateRadPerS;
        return step;
    }
    const bool bStepRuns = dtS > 0.0;
    if (!(tauS > 0.0))
    {
        // No smoothing: the rate is taken as it is, or held when the step is degenerate too (ruling 5)
        step.RateEmaRadPerS = bStepRuns ? rateRadPerS : previousRateEma;
        return step;
    }
    if (!FMath::IsFinite(tauS))
    {
        step.RateEmaRadPerS = previousRateEma;
        return step;
    }
    if (!bStepRuns)
    {
        // The pause: the EMA held, the filter's instantaneous slope (rate - previous) / tau
        step.RateEmaRadPerS = previousRateEma;
        const FVector3d slope = (FVector3d(rateRadPerS) - FVector3d(previousRateEma)) / tauS;
        step.AccelRadPerS2 = FVector3f(slope);
        return step;
    }
    if (!FMath::IsFinite(dtS))
    {
        step.RateEmaRadPerS = rateRadPerS;
        return step;
    }

    // The EMA step and its mean slope, both from the unrounded double EMA
    const FVector3d previousD(previousRateEma);
    const FVector3d emaD(BurstEmaStep(previousRateEma.X, rateRadPerS.X, weight),
        BurstEmaStep(previousRateEma.Y, rateRadPerS.Y, weight), BurstEmaStep(previousRateEma.Z, rateRadPerS.Z, weight));
    step.RateEmaRadPerS = FVector3f(emaD);
    step.AccelRadPerS2 = FVector3f((emaD - previousD) / dtS);
    return step;
}

//////////////////////////////////////////////////////////////////////////
// Returns the translation strengths of a hull-frame thrust: Reverse from -X, Lateral and Vertical signed from Y and Z,
// each on the minG-refG ramp; a non-finite component zeroes only its own axis; rotation fields 0
FSOLBurstInstance SOLThruster::TranslationBursts(const FVector3f& burstLocalG, const float minG, const float refG)
{
    const FSOLThrustAxes axes = ThrustAxes(burstLocalG);
    FSOLBurstInstance bursts;
    bursts.Reverse = axes.Reverse > 0.0f ? BurstStrength(axes.Reverse, minG, refG) : 0.0f;
    bursts.Lateral = BurstSignedStrength(axes.Right, axes.Left, minG, refG);
    bursts.Vertical = BurstSignedStrength(axes.Up, axes.Down, minG, refG);
    return bursts;
}

//////////////////////////////////////////////////////////////////////////
// Returns the rotation strengths per axis, sign(a) x clamp((|a| / ref - minF) / (refF - minF), 0, 1); a non-finite
// axis or a reference axis 0, negative or NaN gives 0 on that axis
FVector3f SOLThruster::RotationBursts(const FVector3f& angularAccelRadPerS2, const FVector3f& refRadPerS2,
    const float minFraction, const float refFraction)
{
    FVector3f strengths = FVector3f::ZeroVector;
    if (!FMath::IsFinite(minFraction) || !FMath::IsFinite(refFraction) || !(refFraction > minFraction))
    {
        return strengths;
    }
    for (int32 axis = 0; axis < 3; ++axis)
    {
        const float accel = angularAccelRadPerS2[axis];
        const float reference = refRadPerS2[axis];
        if (!FMath::IsFinite(accel) || !(reference > 0.0f) || accel == 0.0f)
        {
            continue;
        }
        const float strength = FMath::Clamp((FMath::Abs(accel) / reference - minFraction) / (refFraction - minFraction),
            0.0f, 1.0f);
        strengths[axis] = accel > 0.0f ? strength : -strength;
    }
    return strengths;
}

//////////////////////////////////////////////////////////////////////////
// Returns a jet's translation code; -1 for an index out of range
int32 SOLThruster::BurstJetTranslation(const int32 jetIndex)
{
    return BurstJetInRange(jetIndex) ? SOL::Thruster::BURST_JET_TRANSLATION[jetIndex] : INDEX_NONE;
}

//////////////////////////////////////////////////////////////////////////
// Returns a jet's rotation code; -1 for an index out of range
int32 SOLThruster::BurstJetRotation(const int32 jetIndex)
{
    return BurstJetInRange(jetIndex) ? SOL::Thruster::BURST_JET_ROTATION[jetIndex] : INDEX_NONE;
}

//////////////////////////////////////////////////////////////////////////
// Returns a jet's UV5.y jet code, jetIndex x 64 + rotation x 8 + translation; -1 for an index out of range
int32 SOLThruster::JetCode(const int32 jetIndex)
{
    if (!BurstJetInRange(jetIndex))
    {
        return INDEX_NONE;
    }
    return jetIndex * 64 + SOL::Thruster::BURST_JET_ROTATION[jetIndex] * 8
        + SOL::Thruster::BURST_JET_TRANSLATION[jetIndex];
}

//////////////////////////////////////////////////////////////////////////
// Returns a jet's unit hull-frame gas direction; zero out of range
FVector3f SOLThruster::BurstJetGasDir(const int32 jetIndex)
{
    if (!BurstJetInRange(jetIndex))
    {
        return FVector3f::ZeroVector;
    }
    const int8* gas = BURST_JET_GAS[jetIndex];
    return FVector3f(static_cast<float>(gas[0]), static_cast<float>(gas[1]), static_cast<float>(gas[2]));
}

//////////////////////////////////////////////////////////////////////////
// Returns a jet's port in the hull frame, metres, from the station constants (SDD 55 section 4.2 table); zero for an
// index or hull out of range
FVector3d SOLThruster::BurstJetPortM(const ESOLBurstHull hull, const int32 jetIndex)
{
    const int32 hullIndex = static_cast<int32>(hull);
    if (!BurstJetInRange(jetIndex) || hullIndex < 0 || hullIndex >= static_cast<int32>(UE_ARRAY_COUNT(BURST_STATIONS)))
    {
        return FVector3d::ZeroVector;
    }
    const FBurstStations& s = BURST_STATIONS[hullIndex];
    switch (jetIndex)
    {
    case 0:
        return FVector3d(s.BowX, s.BowY, 0.0);      // Bow right
    case 1:
        return FVector3d(s.BowX, -s.BowY, 0.0);     // Bow left
    case 2:
        return FVector3d(s.ForeX, -s.ForeY, 0.0);   // Fore left
    case 3:
        return FVector3d(s.ForeX, s.ForeY, 0.0);    // Fore right
    case 4:
        return FVector3d(s.AftX, -s.AftY, 0.0);     // Aft left
    case 5:
        return FVector3d(s.AftX, s.AftY, 0.0);      // Aft right
    case 6:
        return FVector3d(s.ForeX, 0.0, -s.ForeZ);   // Fore bottom
    case 7:
        return FVector3d(s.ForeX, 0.0, s.ForeZ);    // Fore top
    case 8:
        return FVector3d(s.AftX, 0.0, -s.AftZ);     // Aft bottom
    case 9:
        return FVector3d(s.AftX, 0.0, s.AftZ);      // Aft top
    case 10:
        return FVector3d(s.RollX, 0.0, s.RollZ);    // Roll top
    case 11:
        return FVector3d(s.RollX, 0.0, -s.RollZ);   // Roll bottom
    case 12:
        return FVector3d(s.RollX, s.RollY, 0.0);    // Roll right
    default:
        return FVector3d(s.RollX, -s.RollY, 0.0);   // Roll left (13)
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns one jet's intensity clamp(max(0, T . f_i) + max(0, W . r_i), 0, 1) of the clamped commands; 0 under
// minImpulse (equal fires) and out of range
float SOLThruster::JetIntensity(const int32 jetIndex, const FSOLBurstInstance& commands, const float minImpulse)
{
    return BurstJetInRange(jetIndex) ? BurstJetIntensityClamped(jetIndex, BurstClampCommands(commands), minImpulse)
        : 0.0f;
}

//////////////////////////////////////////////////////////////////////////
// Writes all jets' intensities into out, at most out.Num() of them
void SOLThruster::MixJets(const FSOLBurstInstance& commands, const float minImpulse, TArrayView<float> out)
{
    const FSOLBurstInstance clamped = BurstClampCommands(commands);
    const int32 count = FMath::Min(out.Num(), SOL::Thruster::BURST_JET_COUNT);
    for (int32 jetIndex = 0; jetIndex < count; ++jetIndex)
    {
        out[jetIndex] = BurstJetIntensityClamped(jetIndex, clamped, minImpulse);
    }
}

//////////////////////////////////////////////////////////////////////////
// Returns the largest jet intensity of the commands
float SOLThruster::MaxJetIntensity(const FSOLBurstInstance& commands, const float minImpulse)
{
    return BurstMaxIntensityClamped(BurstClampCommands(commands), minImpulse);
}

//////////////////////////////////////////////////////////////////////////
// Returns a puff's life from its intensity, lerp(minS, maxS, saturate(u)), NaN as 0
float SOLThruster::PuffLifetimeS(const float strength, const float minS, const float maxS)
{
    const float u = strength >= 0.0f ? FMath::Min(strength, 1.0f) : 0.0f;
    return minS + (maxS - minS) * u;
}

//////////////////////////////////////////////////////////////////////////
// Returns the clamped commands, or all zero when the largest jet puff is at or under the quality-scaled low pixel edge
// (alpha 0 there, as the shader) or a length, distance or focal length is bad
FSOLBurstInstance SOLThruster::BurstFloats(const FSOLBurstInstance& commands, const double hullLengthM,
    const double distanceM, const double focalRefPx, const double qualityScale, const float minImpulse)
{
    // A full-intensity puff at or under the edge means every puff is (the length and pixel size only grow with the
    // intensity), so the commands are not looked at: the same result, cheaper for the far hulls
    const double lowPx = SOL::Thruster::CONE_FADE_LOW_PX * BurstQualityScale(qualityScale);
    if (!(PixelLength(BurstLengthM(hullLengthM, 1.0f), distanceM, focalRefPx) > lowPx))
    {
        return FSOLBurstInstance();
    }
    const FSOLBurstInstance clamped = BurstClampCommands(commands);
    const double puffPx = PixelLength(BurstLengthM(hullLengthM, BurstMaxIntensityClamped(clamped, minImpulse)),
        distanceM, focalRefPx);
    if (!(puffPx > lowPx))
    {
        return FSOLBurstInstance();
    }
    return clamped;
}

//////////////////////////////////////////////////////////////////////////
// Returns the distance at which a full-strength NPC puff is the quality-scaled CPU gate's length (0 for bad inputs)
double SOLThruster::NpcBurstGateM(const double hullLengthM, const double focalRefPx, const double qualityScale)
{
    return PlumeMaxDistanceM(BurstLengthM(hullLengthM, 1.0f), focalRefPx,
        SOL::Thruster::BURST_CPU_GATE_PX * BurstQualityScale(qualityScale));
}

//////////////////////////////////////////////////////////////////////////
// Returns whether gas bursts are shown at a time-warp factor: the space dust's rule, at most
// SOL::SpaceDust::MAX_TIME_WARP (1x) and finite (M5)
bool SOLThruster::BurstsShownAtWarp(const double warpFactor)
{
    return FMath::IsFinite(warpFactor) && warpFactor <= SOL::SpaceDust::MAX_TIME_WARP;
}

//////////////////////////////////////////////////////////////////////////
// Returns a Full NPC's AI rate in the drawn hull frame: the drawn hull mirrors the AI's ecliptic frame through
// EclipticToUnreal (local Y left becomes right), which flips the sense of roll and yaw and keeps pitch's (H1)
FVector3f SOLThruster::NpcDrawnHullRate(const FVector3d& aiRateRadPerS)
{
    return FVector3f(static_cast<float>(-aiRateRadPerS.X), static_cast<float>(aiRateRadPerS.Y),
        static_cast<float>(-aiRateRadPerS.Z));
}

//////////////////////////////////////////////////////////////////////////
// Writes the rotation strengths of an angular acceleration on the shared references (Q16: roll 4, pitch and yaw 3
// rad/s^2, 5 % to full) into a burst command's Roll, Pitch and Yaw; its translation fields are kept
void SOLThruster::SetShipRotationBursts(FSOLBurstInstance& commands, const FVector3f& angularAccelRadPerS2)
{
    namespace T = SOL::Thruster;
    const FVector3f rotation = RotationBursts(angularAccelRadPerS2,
        FVector3f(static_cast<float>(T::BURST_ROT_REF_ROLL_RADPS2), static_cast<float>(T::BURST_ROT_REF_PITCH_RADPS2),
            static_cast<float>(T::BURST_ROT_REF_YAW_RADPS2)),
        static_cast<float>(T::BURST_ROT_MIN_FRACTION), static_cast<float>(T::BURST_ROT_REF_FRACTION));
    commands.Roll = rotation.X;
    commands.Pitch = rotation.Y;
    commands.Yaw = rotation.Z;
}

//////////////////////////////////////////////////////////////////////////
// Returns the player's burst values: the translation and rotation strengths on the player constants, gated on the
// player hull (both inputs arrive smoothed: the pawn steps its thrust and angular-rate smoothers, SDD 55 section 4.5)
FSOLBurstInstance SOLThruster::PlayerBursts(const FVector3f& thrustLocalG, const FVector3f& angularAccelRadPerS2,
    const double distanceM, const double focalRefPx, const double qualityScale)
{
    namespace T = SOL::Thruster;
    FSOLBurstInstance commands = TranslationBursts(thrustLocalG, static_cast<float>(T::BURST_MIN_G),
        static_cast<float>(T::BURST_REF_G));
    SetShipRotationBursts(commands, angularAccelRadPerS2);
    return BurstFloats(commands, T::PLAYER_HULL_LENGTH_M, distanceM, focalRefPx, qualityScale,
        static_cast<float>(T::BURST_MIN_IMPULSE));
}

//////////////////////////////////////////////////////////////////////////
// Returns a ship's flicker phase frac(index x BURST_PHASE_STEP) in [0, 1) (in double, returned as float); 0 for a
// negative index
float SOLThruster::BurstPhase(const int32 npcIndex)
{
    if (npcIndex < 0)
    {
        return 0.0f;
    }
    const double turns = static_cast<double>(npcIndex) * SOL::Thruster::BURST_PHASE_STEP;
    const float phase = static_cast<float>(turns - FMath::FloorToDouble(turns));
    return phase < 1.0f ? phase : 0.0f;
}

//////////////////////////////////////////////////////////////////////////
// Returns the burst material's ThrusterBurstShape, (base radius, tail radius, low px x k, high px x k)
FVector4f SOLThruster::BurstShapeVector(const double qualityScale)
{
    const double scale = BurstQualityScale(qualityScale);
    return FVector4f(static_cast<float>(SOL::Thruster::BURST_BASE_RADIUS_LENGTHS),
        static_cast<float>(SOL::Thruster::BURST_TAIL_RADIUS_LENGTHS),
        static_cast<float>(SOL::Thruster::CONE_FADE_LOW_PX * scale),
        static_cast<float>(SOL::Thruster::CONE_FADE_HIGH_PX * scale));
}

//////////////////////////////////////////////////////////////////////////
// Returns the glow material's ThrusterGlowFade, (low px x k, high px x k, 0, 0)
FVector4f SOLThruster::GlowFadeVector(const double qualityScale)
{
    const double scale = BurstQualityScale(qualityScale);
    return FVector4f(static_cast<float>(SOL::Thruster::GLOW_FADE_LOW_PX * scale),
        static_cast<float>(SOL::Thruster::GLOW_FADE_HIGH_PX * scale), 0.0f, 0.0f);
}

//////////////////////////////////////////////////////////////////////////
// Returns a hull-drawn ship's plume floats, zero when off or when the glow is at or under its quality-scaled low pixel
// edge (alpha 0 there, as the shader; Q6)
FSOLPlumeInstance SOLThruster::PlumeInstance(const double gMain, const bool bWarPower, const double hullLengthM,
    const double nozzleRadiusM, const double distanceM, const double focalRefPx, const double qualityScale)
{
    const double lengthM = PlumeLengthM(hullLengthM, gMain);
    const double glowPx = PixelLength(SOL::Thruster::GLOW_DIAMETER_NOZZLE_RADII * nozzleRadiusM, distanceM, focalRefPx);
    if (!(lengthM > 0.0) || !(glowPx > SOL::Thruster::GLOW_FADE_LOW_PX * BurstQualityScale(qualityScale)))
    {
        return FSOLPlumeInstance();
    }
    FSOLPlumeInstance plume;
    plume.Colour = static_cast<float>(PlumeColourScalar(gMain, bWarPower));
    plume.Brightness = static_cast<float>(PlumeBrightness(gMain));
    plume.LengthM = static_cast<float>(lengthM);
    return plume;
}

//////////////////////////////////////////////////////////////////////////
// Returns the packed per-axis pair: the translation field x BURST_PACK_BASE + the rotation field, an integer exact in
// a float
float SOLThruster::PackJetPair(const float translation, const float rotation)
{
    return static_cast<float>(BurstPackField(translation) * SOL::Thruster::BURST_PACK_BASE + BurstPackField(rotation));
}

//////////////////////////////////////////////////////////////////////////
// Returns the (translation, rotation) pair of a packed float, rounded to the nearest integer first; zero for a
// negative, NaN or infinite value or one above BASE^2 - 1
FVector2f SOLThruster::UnpackJetPair(const float packed)
{
    if (!(packed >= 0.0f) || !(packed <= static_cast<float>(BURST_PACK_MAX)))
    {
        return FVector2f::ZeroVector;
    }
    const int32 whole = static_cast<int32>(FMath::FloorToDouble(static_cast<double>(packed) + 0.5));
    const int32 translationField = whole / SOL::Thruster::BURST_PACK_BASE;
    const int32 rotationField = whole - translationField * SOL::Thruster::BURST_PACK_BASE;
    return FVector2f(BurstUnpackField(static_cast<float>(translationField)),
        BurstUnpackField(static_cast<float>(rotationField)));
}

//////////////////////////////////////////////////////////////////////////
// Returns whether a ship's per-ship floats are not all idle: a lit plume (b) or any non-zero burst value
bool SOLThruster::HasThrusterFloats(const FSOLPlumeInstance& plume, const FSOLBurstInstance& bursts)
{
    return plume.Brightness != 0.0f || bursts.Reverse != 0.0f || bursts.Lateral != 0.0f || bursts.Vertical != 0.0f
        || bursts.Roll != 0.0f || bursts.Pitch != 0.0f || bursts.Yaw != 0.0f;
}

//////////////////////////////////////////////////////////////////////////
// Writes the per-ship floats in the SOL::ThrusterMaterialParams layout (c, b, phase, the three packed pairs), at most
// out.Num() of them; the plume length is not sent
void SOLThruster::ThrusterCustomData(const FSOLPlumeInstance& plume, const FSOLBurstInstance& bursts,
    const float burstPhase, TArrayView<float> out)
{
    namespace P = SOL::ThrusterMaterialParams;
    float values[P::CUSTOM_DATA_FLOATS] = {};
    values[P::CUSTOM_COLOUR] = plume.Colour;
    values[P::CUSTOM_BRIGHTNESS] = plume.Brightness;
    values[P::CUSTOM_BURST_PHASE] = burstPhase;
    values[P::CUSTOM_JETS_X] = PackJetPair(bursts.Reverse, bursts.Roll);
    values[P::CUSTOM_JETS_Y] = PackJetPair(bursts.Lateral, bursts.Pitch);
    values[P::CUSTOM_JETS_Z] = PackJetPair(bursts.Vertical, bursts.Yaw);
    const int32 count = FMath::Min(out.Num(), static_cast<int32>(P::CUSTOM_DATA_FLOATS));
    for (int32 index = 0; index < count; ++index)
    {
        out[index] = values[index];
    }
}
