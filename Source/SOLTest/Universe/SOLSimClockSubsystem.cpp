/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "Universe/SOLSimClockSubsystem.h"

#include "Game/SOLGameMode.h"
#include "SOLConstants.h"
#include "SOLTest.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if !UE_BUILD_SHIPPING
namespace
{
    // sol.SimDate <date>: sets the sim clock to a UTC date (a time jump, warp back to 1x); developer verification only
    FAutoConsoleCommandWithWorldAndArgs GSimDateCommand(TEXT("sol.SimDate"),
        TEXT("sol.SimDate <date>: jump the sim clock to a UTC date (2032-06-01, 2032-06-01T12:00:00Z)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world)
        {
            USOLSimClockSubsystem* clock = world != nullptr ? world->GetSubsystem<USOLSimClockSubsystem>() : nullptr;
            double julianDate = 0.0;
            if (clock != nullptr && args.Num() > 0 && FSOLSimClock::TryParseUtcJulianDate(args[0], julianDate))
            {
                clock->SetJulianDate(julianDate);
                UE_LOG(LogSOL, Log, TEXT("SimClock: sol.SimDate %s, set to JD %.5f"), *args[0], julianDate);
                return;
            }
            UE_LOG(LogSOL, Warning, TEXT("SimClock: sol.SimDate needs a UTC date (2032-06-01)"));
        }));
}
#endif

//////////////////////////////////////////////////////////////////////////
// Starts the clock at the current real UTC date and time (or the -SOLSimDate= override) with warp 1x
void USOLSimClockSubsystem::Initialize(FSubsystemCollectionBase& collection)
{
    Super::Initialize(collection);

#if !UE_BUILD_SHIPPING
    // Developer verification override: start at a fixed date (SDD 16 section 7, question 1); not in Shipping builds.
    // The glossary crop run (SDD 33 section 9) always starts at its pinned date; the lane tunnel smoke (SDD 49) and the
    // lane merge smoke (SDD 50 V6) at their own unless -SOLSimDate= names another; so does the NPC pixel smoke (SDD 54
    // 9.6: its 0.8 px shot's window must hold no background star)
    FString simDate;
    const bool bCropRun = FParse::Param(FCommandLine::Get(), SOL::CommandLine::WRITE_GLOSSARY_CROPS);
    const bool bTunnelSmoke = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_NPC_TUNNEL);
    const bool bMergeSmoke = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_LANE_MERGE);
    const bool bAutoLanesSmoke = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_AUTO_LANES);
    const bool bLaneRouteSmoke = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_LANE_ROUTE);
    const bool bPixelSmoke = FParse::Param(FCommandLine::Get(), SOL::CommandLine::SMOKE_NPC_PIXEL);
    const bool bHasSimDate = FParse::Value(FCommandLine::Get(), SOL::CommandLine::SIM_DATE, simDate);
    if (bCropRun)
    {
        simDate = SOL::Help::GLOSSARY_CROP_SIM_DATE;
    }
    else if (bTunnelSmoke && !bHasSimDate)
    {
        simDate = SOL::CommandLine::SMOKE_NPC_TUNNEL_SIM_DATE;
    }
    else if (bMergeSmoke && !bHasSimDate)
    {
        simDate = SOL::CommandLine::SMOKE_LANE_MERGE_SIM_DATE;
    }
    else if (bAutoLanesSmoke && !bHasSimDate)
    {
        simDate = SOL::CommandLine::SMOKE_AUTO_LANES_SIM_DATE;
    }
    else if (bLaneRouteSmoke && !bHasSimDate)
    {
        simDate = SOL::CommandLine::SMOKE_LANE_ROUTE_SIM_DATE;
    }
    else if (bPixelSmoke && !bHasSimDate)
    {
        simDate = SOL::CommandLine::SMOKE_NPC_PIXEL_SIM_DATE;
    }
    if (bCropRun || bTunnelSmoke || bMergeSmoke || bAutoLanesSmoke || bLaneRouteSmoke || bPixelSmoke || bHasSimDate)
    {
        double julianDate = 0.0;
        if (FSOLSimClock::TryParseUtcJulianDate(simDate, julianDate))
        {
            mClock.Init(julianDate);
            UE_LOG(LogSOL, Log, TEXT("SimClock %s: -SOLSimDate=%s, started at JD %.5f"), *GetName(), *simDate,
                mClock.GetJulianDate());
            return;
        }
        UE_LOG(LogSOL, Warning, TEXT("SimClock %s: -SOLSimDate=%s does not parse, using the real date"), *GetName(),
            *simDate);
    }
#endif

    const FDateTime now = FDateTime::UtcNow();
    const double seconds = static_cast<double>(now.GetSecond()) + static_cast<double>(now.GetMillisecond())
        / SOL::MILLISECONDS_PER_SECOND;
    mClock.Init(FSOLSimClock::JulianDateFromUtc(now.GetYear(), now.GetMonth(), now.GetDay(), now.GetHour(),
        now.GetMinute(), seconds));
    UE_LOG(LogSOL, Log, TEXT("SimClock %s: started at %s UTC (JD %.5f)"), *GetName(), *now.ToString(),
        mClock.GetJulianDate());
}

//////////////////////////////////////////////////////////////////////////
// Advances sim time by one frame's real delta times the warp factor
void USOLSimClockSubsystem::AdvanceFrame(const double realDeltaSeconds)
{
    mClock.Advance(realDeltaSeconds);
}

//////////////////////////////////////////////////////////////////////////
// Sets the sim time to a Julian date with warp 1x (tests pin a date with it); counts a time jump only for a date
// other than the last one set, so a writer that holds its pinned date every frame counts once
void USOLSimClockSubsystem::SetJulianDate(const double julianDate)
{
    mClock.Init(julianDate);
    if (!mHasSetJulianDate || julianDate != mLastSetJulianDate)
    {
        ++mTimeSetCount;
    }
    mHasSetJulianDate = true;
    mLastSetJulianDate = julianDate;
}

//////////////////////////////////////////////////////////////////////////
// Returns the current sim time as a UTC date and time
FDateTime USOLSimClockSubsystem::GetUtcDateTime() const
{
    return FDateTime::FromJulianDay(mClock.GetJulianDate());
}

//////////////////////////////////////////////////////////////////////////
// Steps the time-warp up one step
void USOLSimClockSubsystem::StepWarpUp()
{
    mClock.StepWarpUp();
}

//////////////////////////////////////////////////////////////////////////
// Steps the time-warp down one step
void USOLSimClockSubsystem::StepWarpDown()
{
    mClock.StepWarpDown();
}

//////////////////////////////////////////////////////////////////////////
// Resets the time-warp to 1x
void USOLSimClockSubsystem::ResetWarp()
{
    mClock.ResetWarp();
}

//////////////////////////////////////////////////////////////////////////
// Creates the subsystem only in game and PIE worlds that run ASOLGameMode
bool USOLSimClockSubsystem::ShouldCreateSubsystem(UObject* outer) const
{
    return Super::ShouldCreateSubsystem(outer) && ASOLGameMode::IsSOLGameWorld(Cast<UWorld>(outer));
}

//////////////////////////////////////////////////////////////////////////
// Limits the subsystem to game and PIE worlds so editor and automation worlds are unaffected
bool USOLSimClockSubsystem::DoesSupportWorldType(const EWorldType::Type worldType) const
{
    return worldType == EWorldType::Game || worldType == EWorldType::PIE;
}
