/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "TargetZoom/SOLTargetZoomHudSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Combat/SOLCombatSubsystem.h"
#include "Game/SOLGameMode.h"
#include "Interaction/SOLInteractionSubsystem.h"
#include "Map/SOLJumpSubsystem.h"
#include "Menu/SOLMenuSubsystem.h"
#include "Menu/SOLSettingsSubsystem.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "TargetZoom/SOLTargetZoomCapture.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "UI/SOLFlightHud.h"
#include "UI/SOLHoloMenuMath.h"
#include "UI/SOLRadarLayout.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace
{
    constexpr int32 ZOOMHUD_SETTLE_FRAMES = 60;            // Frames before the first step (world and visuals settle)
    constexpr float ZOOMHUD_MAX_WINDOW_PX = 16384.0f;      // The lifted window size limit of a -ResX / -ResY view
    constexpr int32 ZOOMHUD_GATE_FRAMES = 12;              // Frames of the no-target step
    constexpr int32 ZOOMHUD_STATE_FRAMES = 30;             // Frames in a hidden state before judging it
    constexpr int32 ZOOMHUD_BACK_FRAMES = 60;              // Frames after a hidden state before judging the return
    constexpr double ZOOMHUD_STATE_S = 0.5;                // ... and at least this long (the 0.2 s anims at any rate)
    constexpr double ZOOMHUD_BACK_S = 0.8;
    constexpr int32 ZOOMHUD_COST_FRAMES = 60;              // Open frames the DrawTargetZoom time is averaged over
    constexpr int32 ZOOMHUD_PICTURE_MAX_FRAMES = 4;        // Live frames until the first picture (request, capture)
    constexpr int32 ZOOMHUD_STEP_MAX_FRAMES = 600;         // A step that never finishes fails after this
    constexpr int32 ZOOMHUD_COMPARE_SETTLE_FRAMES = 12;    // Frames after the strength change before the screenshot
    constexpr int32 ZOOMHUD_WARP_FRAMES = 15;              // Warping frames before judging the warp
    constexpr int32 ZOOMHUD_QUALITY_HIGH = 2;              // QualityPreset High: capture scale 1, 30 Hz
    constexpr double ZOOMHUD_TIMEOUT_S = 600.0;
    constexpr double ZOOMHUD_EARTH_STANDOFF_M = 4.0e7;     // Sunward of Earth: unsplit, the day side (as the 56e smoke)
    constexpr double ZOOMHUD_RECT_TOL_PX = 0.01;
    constexpr double ZOOMHUD_ANIM_MIN_S = 0.15;            // Draw-in / draw-out time window: OPEN_S 0.2 s, measured
    constexpr double ZOOMHUD_ANIM_SLACK_S = 0.1;           // at frame granularity (plus three frame times)
    constexpr double ZOOMHUD_INSET_REF_PX = 12.0;          // Comparison inset from the panel edge (x UI scale): clear
                                                           // of the corner ticks, their glow and the edge darkening
                                                           // band
    constexpr double ZOOMHUD_MEAN_TOL = 0.004;             // On screen vs read-back, display units (seen: mean
    constexpr double ZOOMHUD_P99_TOL = 0.03;               // 0.0010-0.0016, p99 0.0039-0.0196 over the three sizes)
    constexpr int32 ZOOMHUD_COMPARE_TRIES = 4;             // Screenshots tried until none has a capture in between
    constexpr int32 ZOOMHUD_REDRAW_FRAMES = 3;             // Draw-out frames before the re-select
    constexpr float ZOOMHUD_REPLAY_MAX_PROGRESS = 0.5f;    // The switch frame's progress at most (a replayed draw-in)
    constexpr float ZOOMHUD_REVERSE_SLACK = 0.05f;         // A reversed draw-out keeps its progress, less one more
                                                           // frame of closing and this
    constexpr double ZOOMHUD_MIN_CONTRAST = 0.01;          // The read-back is a picture, not a flat field (std dev)
    constexpr int32 ZOOMHUD_HISTOGRAM_BINS = 256;
    constexpr int32 ZOOMHUD_INFO_LINES = 5;                // Layout: the tallest info card (a dropped target's)
    constexpr int32 ZOOMHUD_SHOT_WAIT_FRAMES = 30;         // Layout: frames for the screenshot to be written

    // The SDD 56 4.2 table at the automatic UI scale (height / 720): canvas, panel min and side (device px); 1600x900
    // has the half-pixel side 262.5 drawn as 263
    struct FZoomHudTableRow
    {
        int32 WidthPx;
        int32 HeightPx;
        double MinX;
        double MinY;
        double SidePx;
    };
    const FZoomHudTableRow ZOOMHUD_TABLE[] = { { 1280, 720, 1054.0, 228.0, 210.0 },
        { 1920, 1080, 1581.0, 342.0, 315.0 }, { 2560, 1440, 2108.0, 455.0, 420.0 },
        { 3840, 2160, 3162.0, 683.0, 630.0 }, { 1600, 900, 1317.0, 285.0, 263.0 } };
    constexpr double ZOOMHUD_MIN_INFO_CLEARANCE_UI_PX = 2.0;   // Layout: the info card's floor (part 56g-2b; at 75
                                                               // since #61, D8, with gap 16, D9, it clears by 46+ s)
    constexpr double ZOOMHUD_INFO_UNDER_TARGET_UI_PX = 8.0;    // Layout: info rect top under the TARGET rect (SDD 61
                                                               // D8)
    constexpr double ZOOMHUD_INFO_UNDER_TARGET_TOL_PX = 1.0;   // ... within this many device px

    //////////////////////////////////////////////////////////////////////////
    // Returns the game viewport's size in pixels (the HUD canvas), zero without one
    FIntPoint ZoomHudViewportSize()
    {
        return GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr
            ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    }

    //////////////////////////////////////////////////////////////////////////
    // Sets the -ResX / -ResY view past the desktop size with r.SetRes (the window size limit lifted, as the profile
    // smokes do); true once done, when not asked for or already at that size, false while the window does not exist
    bool ZoomHudApplyCommandLineView(UWorld* world)
    {
        int32 width = 0;
        int32 height = 0;
        if (!FParse::Value(FCommandLine::Get(), TEXT("ResX="), width) || !FParse::Value(FCommandLine::Get(),
            TEXT("ResY="), height) || width <= 0 || height <= 0)
        {
            return true;
        }
        const TSharedPtr<SWindow> window = GEngine != nullptr && GEngine->GameViewport != nullptr
            ? GEngine->GameViewport->GetWindow() : nullptr;
        if (!window.IsValid())
        {
            return false;
        }
        if (ZoomHudViewportSize() == FIntPoint(width, height))
        {
            return true;
        }
        window->SetSizeLimits(FWindowSizeLimits().SetMaxWidth(ZOOMHUD_MAX_WINDOW_PX)
            .SetMaxHeight(ZOOMHUD_MAX_WINDOW_PX));
        GEngine->Exec(world, *FString::Printf(TEXT("r.SetRes %dx%dw"), width, height));
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud: view set to %dx%d (window size limit lifted)"), width, height);
        return true;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether two rects match within the tolerance
    bool ZoomHudRectEquals(const FBox2D& a, const FBox2D& b)
    {
        return a.bIsValid && b.bIsValid && FVector2D::Distance(a.Min, b.Min) <= ZOOMHUD_RECT_TOL_PX
            && FVector2D::Distance(a.Max, b.Max) <= ZOOMHUD_RECT_TOL_PX;
    }

    //////////////////////////////////////////////////////////////////////////
    // Converts a card stats rect to a canvas box (invalid stays invalid)
    FBox2D ZoomHudToBox(const FBox2f& rect)
    {
        return rect.bIsValid ? FBox2D(FVector2D(rect.Min), FVector2D(rect.Max)) : FBox2D(ForceInit);
    }

    //////////////////////////////////////////////////////////////////////////
    // Formats a rect for a CHECK line
    FString ZoomHudRectText(const FBox2D& box)
    {
        return box.bIsValid ? FString::Printf(TEXT("(%.2f, %.2f)-(%.2f, %.2f)"), box.Min.X, box.Min.Y, box.Max.X,
            box.Max.Y) : FString(TEXT("invalid"));
    }
}

//////////////////////////////////////////////////////////////////////////
// Out of line, like the destructor
FSOLTargetZoomHudSmoke::FSOLTargetZoomHudSmoke() = default;

//////////////////////////////////////////////////////////////////////////
// Unbinds the screenshot delegate and restores the overrides if the script is torn down before it finished
FSOLTargetZoomHudSmoke::~FSOLTargetZoomHudSmoke()
{
    if (mShotHandle.IsValid())
    {
        UGameViewportClient::OnScreenshotCaptured().Remove(mShotHandle);
    }
    if (!mIsFinished && mHasPendingSettings && mSettings.IsValid())
    {
        mSettings->RevertPending();
    }
    if (!mIsFinished && mCapture.IsValid())
    {
        mCapture->SetQualityPresetOverride(INDEX_NONE);
    }
}

//////////////////////////////////////////////////////////////////////////
// Remembers the world
void FSOLTargetZoomHudSmoke::Start(ASOLShipPawn& pawn)
{
    mWorld = pawn.GetWorld();
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud: started"));
}

//////////////////////////////////////////////////////////////////////////
// Caches the HUD, the capture actor and the subsystems, teleports sunward of Earth and pins the capture preset
void FSOLTargetZoomHudSmoke::SetUp(ASOLShipPawn& pawn)
{
    mIsSetUp = true;
    UWorld* world = mWorld.Get();
    const ASOLGameMode* gameMode = world != nullptr ? world->GetAuthGameMode<ASOLGameMode>() : nullptr;
    const APlayerController* controller = world != nullptr ? world->GetFirstPlayerController() : nullptr;
    mHud = controller != nullptr ? Cast<ASOLFlightHud>(controller->GetHUD()) : nullptr;
    mCapture = gameMode != nullptr ? gameMode->GetTargetZoomCapture() : nullptr;
    if (world != nullptr)
    {
        mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
        mTargeting = world->GetSubsystem<USOLTargetingSubsystem>();
        mShips = world->GetSubsystem<USOLShipSubsystem>();
        mMenu = world->GetSubsystem<USOLMenuSubsystem>();
        mInteraction = world->GetSubsystem<USOLInteractionSubsystem>();
        mJump = world->GetSubsystem<USOLJumpSubsystem>();
        mCombat = world->GetSubsystem<USOLCombatSubsystem>();
    }
    mSettings = USOLSettingsSubsystem::Get(&pawn);
    if (!mHud.IsValid() || !mCapture.IsValid() || !mRegistry.IsValid() || !mTargeting.IsValid() || !mShips.IsValid()
        || !mSettings.IsValid() || !mMenu.IsValid() || !mInteraction.IsValid() || !mJump.IsValid()
        || !mCombat.IsValid() || mCapture->GetPanelMaterial() == nullptr)
    {
        Check(false, TEXT("set-up"), TEXT("HUD, capture actor, panel material or a subsystem missing"));
        mIsDone = true;
        return;
    }
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    mEarth = registry.FindByName(FName(SOL::BodyNames::EARTH));
    mMoon = registry.FindByName(FName(SOL::BodyNames::MOON));
    const int32 sun = registry.FindByName(FName(SOL::BodyNames::SUN));
    if (mEarth == INDEX_NONE || mMoon == INDEX_NONE || sun == INDEX_NONE)
    {
        Check(false, TEXT("set-up"), TEXT("Earth, Moon or Sun missing"));
        mIsDone = true;
        return;
    }

    // Capture size = panel side (High: scale 1), so the picture maps 1:1 onto the panel's pixels
    mCapture->SetQualityPresetOverride(ZOOMHUD_QUALITY_HIGH);
    mTargeting->ClearTarget();

    // Sunward of Earth with its velocity (zero relative motion), facing it (Unreal-handed ship state)
    const TConstArrayView<FVector3d> positions = registry.GetPositionsM();
    const FVector3d positionM = positions[mEarth]
        + (positions[sun] - positions[mEarth]).GetSafeNormal() * ZOOMHUD_EARTH_STANDOFF_M;
    FSOLShipState state = mShips->GetState();
    state.PositionM = SOLRender::EclipticToUnreal(positionM);
    state.VelocityMps = SOLRender::EclipticToUnreal(registry.GetVelocityMps(mEarth));
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    state.Orientation = FRotationMatrix::MakeFromX(SOLRender::EclipticToUnreal(positions[mEarth] - positionM)
        .GetSafeNormal()).ToQuat();
    mShips->SetState(state);

    // The read-back of the composite (FP16, clamped), resized to the capture side when used
    UTextureRenderTarget2D* target = UKismetRenderingLibrary::CreateRenderTarget2D(world, 64, 64,
        ETextureRenderTargetFormat::RTF_RGBA16f, FLinearColor::Black, false);
    target->AddressX = TA_Clamp;
    target->AddressY = TA_Clamp;
    target->UpdateResourceImmediate(true);
    mReadTarget.Reset(target);
    mReadMaterial.Reset(UMaterialInstanceDynamic::Create(mCapture->GetPanelMaterial()->Parent, nullptr));
    const FIntPoint size = ZoomHudViewportSize();
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud: viewport %dx%d, UI scale %.3f"), size.X, size.Y,
        SOLHoloMenu::UiScaleForHeight(static_cast<float>(size.Y)));
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script; returns true once the SUMMARY is logged
bool FSOLTargetZoomHudSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    if (mIsFinished)
    {
        return true;
    }
    mTotalTimeS += realDeltaSeconds;
    if (!mIsViewApplied)
    {
        // Retried each frame until the window exists; the settle frames before the set-up cover the resize
        mIsViewApplied = ZoomHudApplyCommandLineView(pawn.GetWorld());
    }
    if (!mIsSetUp && mStepFrame >= ZOOMHUD_SETTLE_FRAMES / 2)
    {
        SetUp(pawn);
    }
    if (mIsDone || mTotalTimeS > ZOOMHUD_TIMEOUT_S || (mIsSetUp && (!mHud.IsValid() || !mCapture.IsValid())))
    {
        if (!mIsDone)
        {
            Check(false, TEXT("finished in time"), FString::Printf(TEXT("step %d after %.1f s"),
                static_cast<int32>(mStep), mTotalTimeS));
        }
        Finish(pawn);
        return true;
    }
    ++mStepFrame;
    if (mStepFrame > ZOOMHUD_STEP_MAX_FRAMES)
    {
        Check(false, TEXT("step finished"), FString::Printf(TEXT("step %d ran %d frames"), static_cast<int32>(mStep),
            mStepFrame));
        mIsDone = true;
        return false;
    }
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud.IsValid() ? mHud->GetLastZoomPanel()
        : ASOLFlightHud::FSOLZoomPanelStats();
    switch (mStep)
    {
    case EStep::Settle:
        if (mIsSetUp && mStepFrame >= ZOOMHUD_SETTLE_FRAMES)
        {
            EnterStep(EStep::NoTarget, pawn);
        }
        break;

    case EStep::NoTarget:
        if (mStepFrame >= ZOOMHUD_GATE_FRAMES)
        {
            Check(stats.bCalled && !stats.bLive && !stats.bRequested && !stats.Look.bVisible && !stats.bPictureDrawn
                && !stats.bFrameDrawn && !mHud->WasPicturePainted() && !mCapture->GetState().bShown,
                TEXT("no target: no panel"), FString::Printf(TEXT("called %d live %d requested %d visible %d picture %d"
                " frame %d painted %d capture shown %d"), stats.bCalled, stats.bLive, stats.bRequested,
                stats.Look.bVisible, stats.bPictureDrawn, stats.bFrameDrawn, mHud->WasPicturePainted(),
                mCapture->GetState().bShown));
            EnterStep(EStep::Select, pawn);
        }
        break;

    case EStep::Select:
        if (RunSelect())
        {
            EnterStep(EStep::Compare, pawn);
        }
        break;

    case EStep::Compare:
        if (RunCompare())
        {
            EnterStep(EStep::Switch, pawn);
        }
        break;

    case EStep::Switch:
        if (RunSwitch())
        {
            EnterStep(EStep::Clear, pawn);
        }
        break;

    case EStep::Clear:
        if (RunClear())
        {
            EnterStep(EStep::Reselect, pawn);
        }
        break;

    case EStep::Reselect:
        if (RunReselect())
        {
            EnterStep(EStep::RedrawIn, pawn);
        }
        break;

    case EStep::RedrawIn:
        if (RunRedrawIn())
        {
            EnterStep(EStep::MapOpen, pawn);
        }
        break;

    case EStep::MapOpen:
        if (IsStepLongEnough(ZOOMHUD_STATE_FRAMES, ZOOMHUD_STATE_S))
        {
            CheckAbsent(TEXT("map open"));
            EnterStep(EStep::MapClosed, pawn);
        }
        break;

    case EStep::MapClosed:
        if (IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
        {
            CheckBack(TEXT("map closed"));
            EnterStep(EStep::MenuOpen, pawn);
        }
        break;

    case EStep::MenuOpen:
        if (IsStepLongEnough(ZOOMHUD_STATE_FRAMES, ZOOMHUD_STATE_S))
        {
            CheckAbsent(TEXT("pause menu"));
            EnterStep(EStep::MenuClosed, pawn);
        }
        break;

    case EStep::MenuClosed:
        if (IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
        {
            CheckBack(TEXT("pause menu closed"));
            EnterStep(EStep::HudHidden, pawn);
        }
        break;

    case EStep::HudHidden:
        if (IsStepLongEnough(ZOOMHUD_STATE_FRAMES, ZOOMHUD_STATE_S))
        {
            CheckAbsent(TEXT("HUD hidden"));
            EnterStep(EStep::HudShown, pawn);
        }
        break;

    case EStep::HudShown:
        if (IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
        {
            CheckBack(TEXT("HUD shown"));
            EnterStep(EStep::Warp, pawn);
        }
        break;

    case EStep::Warp:
        // Judged a few frames into the warp (the jump's warp sequence hides the flight HUD)
        if (mJump->IsWarping())
        {
            if (++mShotTries >= ZOOMHUD_WARP_FRAMES)
            {
                CheckAbsent(TEXT("jump warp"));
                EnterStep(EStep::WarpEnd, pawn);
            }
        }
        else if (mStepFrame >= ZOOMHUD_BACK_FRAMES * 3)
        {
            Check(false, TEXT("jump warp: absent"), TEXT("the jump to the Moon never started warping"));
            EnterStep(EStep::Done, pawn);
        }
        break;

    case EStep::WarpEnd:
        // After the warp the jump has cleared the target (by design): no panel, nothing stale; then reselect
        if (mJump->IsWarping())
        {
            mStepFrame = 0;
            mStepStartS = FPlatformTime::Seconds();
        }
        else if (IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
        {
            Check(stats.bCalled && !stats.bLive && !stats.Look.bVisible && !stats.bPictureDrawn
                && !mHud->WasPicturePainted() && mTargeting->GetSelectedTarget() == nullptr,
                TEXT("after the warp: the flight HUD is back, the jump cleared the target, no panel"), FString::Printf(
                TEXT("drawn %d live %d visible %d picture %d painted %d selected %d"), stats.bCalled, stats.bLive,
                stats.Look.bVisible, stats.bPictureDrawn, mHud->WasPicturePainted(), mTargeting->GetSelectedIndex()));
            EnterStep(EStep::WarpReselect, pawn);
        }
        break;

    case EStep::WarpReselect:
        if (IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
        {
            CheckBack(TEXT("after the warp, reselected"));
            EnterStep(EStep::Layout, pawn);
        }
        break;

    case EStep::Layout:
        if (RunLayout())
        {
            EnterStep(EStep::Done, pawn);
        }
        break;

    case EStep::Done:
        mIsDone = true;
        break;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the current step ran at least a number of frames and of real seconds
bool FSOLTargetZoomHudSmoke::IsStepLongEnough(const int32 frames, const double seconds) const
{
    return mStepFrame >= frames && FPlatformTime::Seconds() - mStepStartS >= seconds;
}

//////////////////////////////////////////////////////////////////////////
// Starts a step: the step's action and its counters
void FSOLTargetZoomHudSmoke::EnterStep(const EStep step, ASOLShipPawn& pawn)
{
    mStep = step;
    mStepFrame = 0;
    mStepStartS = FPlatformTime::Seconds();
    mShotTries = 0;
    mWasWrongPicture = false;
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud: step %d"), static_cast<int32>(step));
    switch (step)
    {
    case EStep::NoTarget:
        mTargeting->ClearTarget();
        break;
    case EStep::Select:
    case EStep::Reselect:
    case EStep::WarpReselect:
        mTargeting->SelectCandidate(mEarth);
        break;
    case EStep::Switch:
        mTargeting->SelectCandidate(mMoon);
        mSwitchS = FPlatformTime::Seconds();
        mOpenS = -1.0;
        break;
    case EStep::RedrawIn:
        mTargeting->ClearTarget();
        mProgressBefore = -1.0f;
        mIsRedrawSelected = false;
        mOpenS = -1.0;
        break;
    case EStep::Clear:
        mTargeting->ClearTarget();
        mCloseS = -1.0;
        break;
    case EStep::MapOpen:
        pawn.HandleOpenMap(false);
        break;
    case EStep::MapClosed:
        pawn.HandleCloseMap();
        break;
    case EStep::MenuOpen:
        mMenu->RequestEscape();
        break;
    case EStep::MenuClosed:
        mMenu->RequestResume();
        break;
    case EStep::HudHidden:
    {
        SOLSettingsModel::FSettingsValues values = mSettings->GetLiveValues();
        values.bHudVisible = false;
        mSettings->SetPendingValues(values);
        mHasPendingSettings = true;
        break;
    }
    case EStep::HudShown:
        mSettings->RevertPending();
        mHasPendingSettings = false;
        break;
    case EStep::Warp:
    {
        FSOLObjectRef moon;
        moon.Kind = ESOLObjectKind::Body;
        moon.Index = mMoon;
        Check(mInteraction->Execute(moon, ESOLAction::JumpTo), TEXT("jump to the Moon started"),
            TEXT("Execute JumpTo"));
        break;
    }
    case EStep::Layout:
    {
        // A target dropped away from Earth (never in the panel's picture) and its info card opened: five lines (name,
        // type, distance, radius, shield and hull), the tallest the card gets
        const FVector3d shipM = mShips->GetUniversePositionM();
        const FVector3d away = (shipM - mRegistry->GetRegistry().GetPositionsM()[mEarth]).GetSafeNormal();
        FSOLObjectRef dropped;
        dropped.Kind = ESOLObjectKind::DroppedTarget;
        dropped.Index = mCombat->DropTarget(shipM, away);
        const bool bInfo = dropped.Index != INDEX_NONE && mInteraction->Execute(dropped, ESOLAction::Info);
        Check(bInfo, TEXT("layout: a target dropped, its info card opened"), FString::Printf(TEXT("slot %d"),
            dropped.Index));
        mIsLayoutJudged = false;
        break;
    }
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// One frame of the select step: the first live frame, the picture's arrival, the draw-in, the layout checks
bool FSOLTargetZoomHudSmoke::RunSelect()
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();   // Last frame's draw
    const double nowS = FPlatformTime::Seconds();
    if (stats.bLive && mFirstLiveFrame == INDEX_NONE)
    {
        mFirstLiveFrame = mStepFrame;
        mFirstLiveS = nowS;
        mWasFirstFrameAlone = !stats.bPictureDrawn && stats.Look.Progress < 1.0f;
    }
    if (stats.bPictureDrawn && mFirstPictureFrame == INDEX_NONE)
    {
        mFirstPictureFrame = mStepFrame;
    }
    else if (mFirstPictureFrame != INDEX_NONE && mHud->WasPicturePainted())
    {
        mWasPaintedAfterPicture = true;
    }
    if (mOpenS < 0.0 && stats.bLive && stats.Look.Progress >= 1.0f)
    {
        mOpenS = nowS;
    }
    if (mOpenS >= 0.0 && mFirstPictureFrame != INDEX_NONE)
    {
        mCostSumMs += stats.CostMs;
        mCostMaxMs = FMath::Max(mCostMaxMs, stats.CostMs);
        ++mCostFrames;
    }
    if (mCostFrames < ZOOMHUD_COST_FRAMES)
    {
        return false;
    }

    // The draw-in and the picture's arrival
    const double frameS = FMath::Max(FApp::GetDeltaTime(), 1.0e-3);   // Last frame's real time
    const double drawInS = mOpenS - mFirstLiveS;
    Check(mWasFirstFrameAlone, TEXT("select: the first live frame has no picture yet (no capture of the target), "
        "opening"),
        FString::Printf(TEXT("first live step frame %d, alone %d"), mFirstLiveFrame, mWasFirstFrameAlone));
    Check(mFirstPictureFrame != INDEX_NONE && mFirstPictureFrame - mFirstLiveFrame <= ZOOMHUD_PICTURE_MAX_FRAMES,
        TEXT("select: the picture arrives once a capture of the target exists"), FString::Printf(TEXT("first picture "
        "%d frames after the first live frame (at most %d)"), mFirstPictureFrame - mFirstLiveFrame,
        ZOOMHUD_PICTURE_MAX_FRAMES));
    Check(mWasPaintedAfterPicture, TEXT("select: the shape layer paints the picture"), FString::Printf(
        TEXT("painted %d"), mWasPaintedAfterPicture));
    Check(drawInS >= ZOOMHUD_ANIM_MIN_S - frameS && drawInS <= SOL::HoloMenu::OPEN_S + ZOOMHUD_ANIM_SLACK_S
        + 3.0 * frameS, TEXT("select: 0.2 s draw-in"), FString::Printf(TEXT("open after %.3f s (frame %.1f ms)"),
        drawInS, frameS * 1000.0));

    // The layout: PanelRect at this canvas and UI scale, the SDD table, the card rect, the frame, the avoid box
    const FIntPoint size = ZoomHudViewportSize();
    const double uiScale = SOLHoloMenu::UiScaleForHeight(static_cast<float>(size.Y));
    const FBox2D expected = SOLTargetZoom::PanelRect(size.X, size.Y, uiScale);
    Check(ZoomHudRectEquals(stats.PanelRect, expected), FString::Printf(TEXT("panel rect at %dx%d equals PanelRect"),
        size.X, size.Y), FString::Printf(TEXT("drawn %s, PanelRect %s (UI scale %.3f)"),
        *ZoomHudRectText(stats.PanelRect), *ZoomHudRectText(expected), uiScale));
    for (const FZoomHudTableRow& row : ZOOMHUD_TABLE)
    {
        if (row.WidthPx == size.X && row.HeightPx == size.Y)
        {
            const FBox2D table(FVector2D(row.MinX, row.MinY), FVector2D(row.MinX + row.SidePx, row.MinY + row.SidePx));
            Check(ZoomHudRectEquals(stats.PanelRect, table), FString::Printf(TEXT("panel rect at %dx%d matches the "
                "SDD 56 4.2 table"), size.X, size.Y), FString::Printf(TEXT("drawn %s, table %s"),
                *ZoomHudRectText(stats.PanelRect), *ZoomHudRectText(table)));
        }
    }
    const FBox2D cardRect(FVector2D(stats.CardRect.Min), FVector2D(stats.CardRect.Max));
    Check(stats.bFrameDrawn && ZoomHudRectEquals(cardRect, stats.PanelRect) && stats.FrameShapes == 8,
        TEXT("frame: the card rect is the panel, corner ticks only (no fill, no sweep line)"), FString::Printf(
        TEXT("card %s, %d shapes"), *ZoomHudRectText(cardRect), stats.FrameShapes));
    Check(stats.bPictureDrawn && stats.PictureOpacity == stats.Look.FillAlpha && stats.PictureOpacity == 1.0f,
        TEXT("open: picture at the frame's fill fade (1)"), FString::Printf(TEXT("opacity %.3f, fill %.3f"),
        stats.PictureOpacity, stats.Look.FillAlpha));
    const FBox2f panelInside(FVector2f(stats.PanelRect.Min) + FVector2f(1.0f, 1.0f),
        FVector2f(stats.PanelRect.Max) - FVector2f(1.0f, 1.0f));
    const int32 backings = mHud->CountHudBackingsOverlapping(panelInside);
    Check(stats.BackdropAlpha == 0.0f && backings == 0, TEXT("open: no backing behind the opaque picture"),
        FString::Printf(TEXT("frame backdrop %.3f (look %.3f), HUD backings over the panel %d"), stats.BackdropAlpha,
        stats.Look.BackdropAlpha, backings));
    Check(stats.bAvoidBoxAdded, TEXT("the panel is a lane-label avoid box"), FString::Printf(TEXT("added %d"),
        stats.bAvoidBoxAdded));
    const FSOLZoomCaptureState& state = mCapture->GetState();
    const FVector2D panelSize = stats.PanelRect.GetSize();
    const bool bWholeEdges = stats.PanelRect.Min == FVector2D(FMath::RoundToDouble(stats.PanelRect.Min.X),
        FMath::RoundToDouble(stats.PanelRect.Min.Y)) && stats.PanelRect.Max == FVector2D(FMath::RoundToDouble(
        stats.PanelRect.Max.X), FMath::RoundToDouble(stats.PanelRect.Max.Y));
    Check(state.bHasTarget && state.bCaptureCurrent && bWholeEdges && panelSize.X == panelSize.Y
        && static_cast<double>(state.CaptureSidePx) == panelSize.X, TEXT("capture: the target resolved, a current "
        "capture exactly the panel's on-screen side (High), the panel's edges on whole pixels"), FString::Printf(
        TEXT("target %d current %d capture side %d, panel %s"), state.bHasTarget, state.bCaptureCurrent,
        state.CaptureSidePx, *ZoomHudRectText(stats.PanelRect)));

    // Directly above the radar: the radar's avoid box as drawn is the shared layout's (the radar did not move; this
    // compares the same function on the same inputs, so it only catches a canvas / viewport mismatch), the panel one
    // gap above it (less up to 1.5 px or plus up to 0.5 px: the top's snap and the side's rounding) with the same right
    // edge less under a pixel (the other cards are judged in the layout step)
    const FBox2D& radar = mHud->GetLastRadarAvoidBox();
    const FBox2D radarLayout = SOLRadar::ScreenLayout(static_cast<float>(size.X), static_cast<float>(size.Y),
        static_cast<float>(uiScale)).AvoidBox;
    Check(ZoomHudRectEquals(radar, radarLayout), TEXT("the radar's avoid box as drawn is SOLRadar::ScreenLayout's"),
        FString::Printf(TEXT("drawn %s, layout %s"), *ZoomHudRectText(radar), *ZoomHudRectText(radarLayout)));
    const double gapPx = radar.Min.Y - stats.PanelRect.Max.Y;
    const double rightPx = radar.Max.X - stats.PanelRect.Max.X;
    Check(radar.bIsValid && gapPx < SOL::TargetZoom::PANEL_GAP_PX * uiScale + 0.5
        && gapPx > SOL::TargetZoom::PANEL_GAP_PX * uiScale - 1.5 && rightPx >= -ZOOMHUD_RECT_TOL_PX && rightPx < 1.0,
        TEXT("the panel is one gap above the radar's avoid box, right edges aligned (within the snap)"),
        FString::Printf(TEXT("panel %s, radar box %s, gap %.2f px (%.3f UI px), right edge %.2f px in"),
        *ZoomHudRectText(stats.PanelRect), *ZoomHudRectText(radar), gapPx, gapPx / uiScale, rightPx));
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud COST DrawTargetZoom mean %.4f ms, max %.4f ms over %d open frames"),
        mCostSumMs / mCostFrames, mCostMaxMs, mCostFrames);
    return true;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the on-screen comparison: a UI screenshot against the read-back of a copy of the panel MID
bool FSOLTargetZoomHudSmoke::RunCompare()
{
    if (mStepFrame == 1)
    {
        // The effects off for the comparison (screen-fixed scanlines and the timed sweep differ between the two draws)
        SOLSettingsModel::FSettingsValues values = mSettings->GetLiveValues();
        values.HudEffectsStrength = 0.0f;
        mSettings->SetPendingValues(values);
        mHasPendingSettings = true;
        return false;
    }
    if (mStepFrame < ZOOMHUD_COMPARE_SETTLE_FRAMES)
    {
        return false;
    }
    if (!mIsShotRequested)
    {
        mHasShot = false;
        mShotHandle = UGameViewportClient::OnScreenshotCaptured().AddRaw(this, &FSOLTargetZoomHudSmoke::OnScreenshot);
        FScreenshotRequest::RequestScreenshot(FString(), true, false);
        mIsShotRequested = true;
        return false;
    }
    if (!mHasShot)
    {
        return mStepFrame > ZOOMHUD_STEP_MAX_FRAMES / 2 ? (Check(false, TEXT("on screen: screenshot"),
            TEXT("never arrived")), true) : false;
    }

    // The screenshot came with the last frame's draw: read the composite back now, before this frame renders
    UGameViewportClient::OnScreenshotCaptured().Remove(mShotHandle);
    mShotHandle.Reset();
    mIsShotRequested = false;
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    const FSOLZoomCaptureState& state = mCapture->GetState();

    // The read-back must see the render targets the shot saw: no capture since the shot's frame, else shoot again
    if (state.CaptureCount != mShotCaptureCount)
    {
        if (++mCompareTries < ZOOMHUD_COMPARE_TRIES)
        {
            mShot.Empty();
            return false;
        }
        Check(false, TEXT("on screen: no capture between the screenshot and the read-back"), FString::Printf(
            TEXT("%d tries, captures at the shot %lld, now %lld"), mCompareTries, mShotCaptureCount,
            state.CaptureCount));
        mSettings->RevertPending();
        mHasPendingSettings = false;
        return true;
    }
    const FIntPoint size = ZoomHudViewportSize();
    const int32 side = state.CaptureSidePx;
    const FBox2D& panel = stats.PanelRect;
    const bool bShape = mShotWidth == size.X && mShotHeight == size.Y && mShot.Num() == size.X * size.Y
        && side == FMath::RoundToInt(panel.GetSize().X) && stats.bPictureDrawn && stats.PictureOpacity == 1.0f;
    UMaterialInstanceDynamic* panelMaterial = mCapture->GetPanelMaterial();
    mReadMaterial->CopyParameterOverrides(panelMaterial);
    mReadMaterial->SetScalarParameterValue(SOL::TargetZoomPanelParams::OUTPUT_LINEAR, 0.0f);
    UTextureRenderTarget2D* target = mReadTarget.Get();
    if (target->SizeX != side && side > 0)
    {
        target->ResizeTarget(side, side);
    }
    UKismetRenderingLibrary::ClearRenderTarget2D(mWorld.Get(), target, FLinearColor::Black);
    UKismetRenderingLibrary::DrawMaterialToRenderTarget(mWorld.Get(), target, mReadMaterial.Get());
    FTextureRenderTargetResource* resource = target->GameThread_GetRenderTargetResource();
    const bool bRead = side > 0 && resource != nullptr && resource->ReadFloat16Pixels(mReadPixels)
        && mReadPixels.Num() == side * side;
    if (!bShape || !bRead)
    {
        Check(false, TEXT("on screen: comparable"), FString::Printf(TEXT("shot %dx%d (%d px), viewport %dx%d, side %d, "
            "panel %s, picture %d opacity %.2f, read %d"), mShotWidth, mShotHeight, mShot.Num(), size.X, size.Y, side,
            *ZoomHudRectText(panel), stats.bPictureDrawn, stats.PictureOpacity, bRead));
        return true;
    }

    // Interior pixels only (clear of the corner ticks and their glow): error per channel in display units, by tone band
    const int32 insetPx = FMath::CeilToInt(ZOOMHUD_INSET_REF_PX * panel.GetSize().X
        / (2.0 * SOL::HudGeometry::RADAR_RADIUS_PX));
    const int32 x0 = FMath::RoundToInt(panel.Min.X);
    const int32 y0 = FMath::RoundToInt(panel.Min.Y);
    int32 histogram[ZOOMHUD_HISTOGRAM_BINS] = {};
    double bandSum[3] = {};
    int32 bandCount[3] = {};
    double errorSum = 0.0;
    double lumaSum = 0.0;
    double lumaSqSum = 0.0;
    int32 samples = 0;
    for (int32 y = insetPx; y < side - insetPx; ++y)
    {
        for (int32 x = insetPx; x < side - insetPx; ++x)
        {
            const FFloat16Color& read = mReadPixels[y * side + x];
            const FColor& screen = mShot[(y0 + y) * size.X + (x0 + x)];
            const float readRgb[3] = { FMath::Clamp(read.R.GetFloat(), 0.0f, 1.0f),
                FMath::Clamp(read.G.GetFloat(), 0.0f, 1.0f), FMath::Clamp(read.B.GetFloat(), 0.0f, 1.0f) };
            const float screenRgb[3] = { screen.R / 255.0f, screen.G / 255.0f, screen.B / 255.0f };
            const double luma = (readRgb[0] + readRgb[1] + readRgb[2]) / 3.0;
            const int32 band = luma < 0.1 ? 0 : (luma < 0.6 ? 1 : 2);
            for (int32 c = 0; c < 3; ++c)
            {
                const double error = FMath::Abs(static_cast<double>(screenRgb[c]) - readRgb[c]);
                errorSum += error;
                bandSum[band] += error;
                ++bandCount[band];
                ++histogram[FMath::Clamp(FMath::FloorToInt(error * (ZOOMHUD_HISTOGRAM_BINS - 1)), 0,
                    ZOOMHUD_HISTOGRAM_BINS - 1)];
            }
            lumaSum += luma;
            lumaSqSum += luma * luma;
            ++samples;
        }
    }
    const int32 channelSamples = 3 * FMath::Max(samples, 1);
    int32 cumulative = 0;
    int32 p99Bin = ZOOMHUD_HISTOGRAM_BINS - 1;
    for (int32 bin = 0; bin < ZOOMHUD_HISTOGRAM_BINS; ++bin)
    {
        cumulative += histogram[bin];
        if (cumulative >= 0.99 * channelSamples)
        {
            p99Bin = bin;
            break;
        }
    }
    const double meanError = errorSum / channelSamples;
    const double p99Error = (p99Bin + 1.0) / (ZOOMHUD_HISTOGRAM_BINS - 1);
    const double lumaMean = lumaSum / FMath::Max(samples, 1);
    const double lumaStd = FMath::Sqrt(FMath::Max(lumaSqSum / FMath::Max(samples, 1) - lumaMean * lumaMean, 0.0));
    // Returns a tone band's mean error, 0 for an empty band
    const auto bandMean = [&bandSum, &bandCount](const int32 band)
    {
        return bandCount[band] > 0 ? bandSum[band] / bandCount[band] : 0.0;
    };
    Check(lumaStd >= ZOOMHUD_MIN_CONTRAST, TEXT("on screen: the read-back is a picture (Earth), not a flat field"),
        FString::Printf(TEXT("mean %.4f, std dev %.4f over %d px"), lumaMean, lumaStd, samples));
    Check(meanError <= ZOOMHUD_MEAN_TOL && p99Error <= ZOOMHUD_P99_TOL, FString::Printf(TEXT("on screen at %dx%d: the "
        "picture matches the display read-back"), size.X, size.Y), FString::Printf(TEXT("mean %.4f (tol %.3f), p99 "
        "%.4f (tol %.3f); by band dark %.4f (%d) mid %.4f (%d) bright %.4f (%d); inset %d px; screenshot "
        "tries %d"), meanError, ZOOMHUD_MEAN_TOL, p99Error, ZOOMHUD_P99_TOL, bandMean(0), bandCount[0] / 3,
        bandMean(1), bandCount[1] / 3, bandMean(2), bandCount[2] / 3, insetPx, mCompareTries + 1));
    mShot.Empty();
    mReadPixels.Empty();
    mSettings->RevertPending();
    mHasPendingSettings = false;
    return true;
}

//////////////////////////////////////////////////////////////////////////
// Whether the capture's render targets hold a body's capture
bool FSOLTargetZoomHudSmoke::IsHeldBody(const int32 bodyIndex) const
{
    const FSOLZoomPanelTargetId& held = mCapture->GetState().Held;
    return held.Object.Kind == ESOLObjectKind::Body && held.Object.Index == bodyIndex
        && held.CandidateIndex == bodyIndex;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the switch step: the draw-in replays, the Moon's picture on the switch frame, never the Earth's
bool FSOLTargetZoomHudSmoke::RunSwitch()
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();   // Last frame's draw
    const double nowS = FPlatformTime::Seconds();
    if (stats.bPictureDrawn && !IsHeldBody(mMoon))
    {
        mWasWrongPicture = true;
    }
    if (!mWasSwitchChecked)
    {
        // Step frame 1 reads the draw of the frame the Moon was selected in
        mWasSwitchChecked = true;
        Check(stats.bLive && stats.Look.bVisible && stats.Look.Progress <= ZOOMHUD_REPLAY_MAX_PROGRESS,
            TEXT("switch: another target replays the 0.2 s draw-in"), FString::Printf(TEXT("live %d progress %.3f on "
            "the switch frame"), stats.bLive, stats.Look.Progress));
        Check(stats.bPictureDrawn && IsHeldBody(mMoon) && mCapture->GetState().bCaptureCurrent
            && stats.PictureOpacity == stats.Look.FillAlpha, TEXT("switch: the new target's picture on the switch "
            "frame, at the fill fade"), FString::Printf(TEXT("picture %d held %d/%d (Moon %d) current %d opacity %.3f "
            "fill %.3f"), stats.bPictureDrawn, mCapture->GetState().Held.Object.Index,
            mCapture->GetState().Held.CandidateIndex, mMoon, mCapture->GetState().bCaptureCurrent,
            stats.PictureOpacity, stats.Look.FillAlpha));
    }
    if (mOpenS < 0.0 && stats.bLive && stats.Look.Progress >= 1.0f)
    {
        mOpenS = nowS;
    }
    if (mOpenS < 0.0 || !IsStepLongEnough(ZOOMHUD_STATE_FRAMES, ZOOMHUD_STATE_S))
    {
        return false;
    }
    const double frameS = FMath::Max(FApp::GetDeltaTime(), 1.0e-3);   // Last frame's real time
    const double drawInS = mOpenS - mSwitchS;
    Check(drawInS >= ZOOMHUD_ANIM_MIN_S - frameS && drawInS <= SOL::HoloMenu::OPEN_S + ZOOMHUD_ANIM_SLACK_S
        + 3.0 * frameS, TEXT("switch: the replayed draw-in takes 0.2 s"), FString::Printf(TEXT("open after %.3f s "
        "(frame %.1f ms)"), drawInS, frameS * 1000.0));
    Check(!mWasWrongPicture, TEXT("switch: never the old target's picture after the switch"), FString::Printf(
        TEXT("wrong picture %d"), mWasWrongPicture));
    CheckBack(TEXT("switched to the Moon"));
    return true;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the clear step: the picture fades out with the frame over 0.2 s, nothing stale after, released
bool FSOLTargetZoomHudSmoke::RunClear()
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    const double nowS = FPlatformTime::Seconds();
    if (stats.Look.bVisible)
    {
        // Each draw-out frame: the picture (of the target that was shown) at the frame's fill fade
        mWasClearFadeWrong |= !stats.bPictureDrawn || stats.PictureOpacity != stats.Look.FillAlpha;
        mWasWrongPicture |= stats.bPictureDrawn && !IsHeldBody(mMoon);
        mClearFadeFrames += stats.bPictureDrawn && stats.PictureOpacity < 1.0f ? 1 : 0;
    }
    else
    {
        mWasPictureAfterClear |= stats.bPictureDrawn || mHud->WasPicturePainted();
        if (mCloseS < 0.0)
        {
            mCloseS = nowS;
        }
    }
    if (!IsStepLongEnough(ZOOMHUD_STATE_FRAMES, ZOOMHUD_STATE_S))
    {
        return false;
    }
    const double frameS = FMath::Max(FApp::GetDeltaTime(), 1.0e-3);   // Last frame's real time
    const double drawOutS = mCloseS - mStepStartS;
    Check(!mWasClearFadeWrong && mClearFadeFrames > 0 && !mWasWrongPicture, TEXT("clear: the picture fades out with "
        "the frame (opacity = the fill fade every draw-out frame)"), FString::Printf(TEXT("off-fade or missing %d, "
        "fading frames %d, wrong target %d"), mWasClearFadeWrong, mClearFadeFrames, mWasWrongPicture));
    Check(mCloseS >= 0.0 && drawOutS >= ZOOMHUD_ANIM_MIN_S - frameS && drawOutS <= SOL::HoloMenu::OPEN_S
        + ZOOMHUD_ANIM_SLACK_S + 3.0 * frameS, TEXT("clear: 0.2 s draw-out"), FString::Printf(TEXT("gone after %.3f s "
        "(frame %.1f ms)"), drawOutS, frameS * 1000.0));
    Check(!mWasPictureAfterClear, TEXT("clear: no picture once the frame has closed"), FString::Printf(
        TEXT("picture after the close %d"), mWasPictureAfterClear));
    Check(!stats.bLive && !stats.bRequested && !mCapture->GetState().bShown && !mHud->WasPicturePainted(),
        TEXT("clear: no request, the capture released, nothing painted"), FString::Printf(TEXT("live %d requested %d "
        "capture shown %d painted %d"), stats.bLive, stats.bRequested, mCapture->GetState().bShown,
        mHud->WasPicturePainted()));
    return true;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the reselect step (from closed): no stale picture on the first live frame, then back
bool FSOLTargetZoomHudSmoke::RunReselect()
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    if (mStepFrame == 1)
    {
        // The render targets still hold the Moon: the first live frame on Earth draws the frame alone
        Check(stats.bLive && !stats.bPictureDrawn, TEXT("reselect from closed: the first live frame has no picture "
            "(nothing stale)"), FString::Printf(TEXT("live %d picture %d, held Moon %d"), stats.bLive,
            stats.bPictureDrawn, IsHeldBody(mMoon)));
    }
    if (!IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
    {
        return false;
    }
    CheckBack(TEXT("reselected"));
    return true;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the re-select during the draw-out: the draw-out reverses and the picture never drops out
bool FSOLTargetZoomHudSmoke::RunRedrawIn()
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    const double nowS = FPlatformTime::Seconds();
    if (!mIsRedrawSelected)
    {
        if (mStepFrame < ZOOMHUD_REDRAW_FRAMES)
        {
            return false;
        }
        // A few frames into the draw-out: drawing out with the picture; re-select the same target (Earth)
        Check(!stats.bLive && stats.Look.bVisible && stats.Look.Progress < 1.0f && stats.bPictureDrawn
            && IsHeldBody(mEarth), TEXT("re-select: drawing out with the picture before the re-select"),
            FString::Printf(TEXT("live %d visible %d progress %.3f picture %d held Earth %d"), stats.bLive,
            stats.Look.bVisible, stats.Look.Progress, stats.bPictureDrawn, IsHeldBody(mEarth)));
        mProgressBefore = stats.Look.Progress;
        mTargeting->SelectCandidate(mEarth);
        mIsRedrawSelected = true;
        mSwitchS = nowS;
        mStepFrame = 0;
        mStepStartS = nowS;
        return false;
    }
    if (mStepFrame == 1)
    {
        // The draw of the re-select frame: the capture has not answered yet, the held picture of the same target shows;
        // the progress continues from the draw-out (one more frame of closing at most), a restart would read about 0
        const double frameS = FMath::Max(FApp::GetDeltaTime(), 1.0e-3);   // Last frame's real time
        const float slack = static_cast<float>(frameS / SOL::HoloMenu::OPEN_S) + ZOOMHUD_REVERSE_SLACK;
        Check(stats.bLive && stats.bPictureDrawn && stats.Look.Progress >= mProgressBefore - slack,
            TEXT("re-select during the draw-out: the draw-out reverses and the picture stays (no pop)"),
            FString::Printf(TEXT("live %d picture %d progress %.3f (before %.3f), capture shown %d"), stats.bLive,
            stats.bPictureDrawn, stats.Look.Progress, mProgressBefore, mCapture->GetState().bShown));
    }
    mWasRedrawDropout |= stats.Look.bVisible && !stats.bPictureDrawn;
    mWasWrongPicture |= stats.bPictureDrawn && !IsHeldBody(mEarth);
    if (!IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
    {
        return false;
    }
    Check(!mWasRedrawDropout && !mWasWrongPicture, TEXT("re-select during the draw-out: the picture never drops out "
        "and is always the selected target's"), FString::Printf(TEXT("dropout %d wrong target %d"), mWasRedrawDropout,
        mWasWrongPicture));
    CheckBack(TEXT("re-selected during the draw-out"));
    return true;
}

//////////////////////////////////////////////////////////////////////////
// One frame of the layout step: the clearances once the info card and the panel are open, then the screenshot
bool FSOLTargetZoomHudSmoke::RunLayout()
{
    if (mIsLayoutJudged)
    {
        // A few frames for the requested screenshot to be written before the smoke quits
        return mStepFrame >= mLayoutJudgedFrame + ZOOMHUD_SHOT_WAIT_FRAMES;
    }
    if (!IsStepLongEnough(ZOOMHUD_BACK_FRAMES, ZOOMHUD_BACK_S))
    {
        return false;
    }
    mIsLayoutJudged = true;
    mLayoutJudgedFrame = mStepFrame;

    // Every rect as the HUD drew it last frame: the cards (content plus padding), the radar's avoid box, the panel
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    const ASOLFlightHud::FSOLHudCardStats& info = mHud->GetLastCard(ESOLHudCard::Info);
    const ASOLFlightHud::FSOLHudCardStats& target = mHud->GetLastCard(ESOLHudCard::Target);
    const ASOLFlightHud::FSOLHudCardStats& speed = mHud->GetLastCard(ESOLHudCard::Speed);
    const int32 lines = mHud->GetLastInfoCardLineCount();
    Check(stats.bLive && stats.bFrameDrawn && stats.bPictureDrawn && stats.Look.Progress >= 1.0f && info.bDrawn
        && info.Look.Progress >= 1.0f && target.bDrawn && speed.bDrawn && lines == ZOOMHUD_INFO_LINES,
        TEXT("layout: the open panel with its picture, the target card, the speed card and a five-line info card"),
        FString::Printf(TEXT("panel live %d frame %d picture %d progress %.2f; info %d (%.2f, %d lines); target %d; "
        "speed %d"), stats.bLive, stats.bFrameDrawn, stats.bPictureDrawn, stats.Look.Progress, info.bDrawn,
        info.Look.Progress, lines, target.bDrawn, speed.bDrawn));

    // Clearance to each: the widest gap along x or y, negative by the overlap depth (0 = touching, no overlap)
    const FIntPoint size = ZoomHudViewportSize();
    const double uiScale = SOLHoloMenu::UiScaleForHeight(static_cast<float>(size.Y));
    const double reticleHalfPx = (SOL::HudGeometry::RETICLE_GAP_PX + SOL::HudGeometry::RETICLE_ARM_PX) * uiScale;
    const FVector2D centre(0.5 * size.X, 0.5 * size.Y);
    struct FZoomHudLayoutRect
    {
        const TCHAR* Name;
        FBox2D Rect;
        bool bIsInfo;
    };
    const FZoomHudLayoutRect others[] = { { TEXT("speed card"), ZoomHudToBox(speed.Rect), false },
        { TEXT("radar avoid box"), mHud->GetLastRadarAvoidBox(), false },
        { TEXT("target card"), ZoomHudToBox(target.Rect), false }, { TEXT("info card"), ZoomHudToBox(info.Rect), true },
        { TEXT("reticle"), FBox2D(centre - FVector2D(reticleHalfPx), centre + FVector2D(reticleHalfPx)), false } };
    // The card rects are layout maths (content plus padding), not measured ink: the tick strokes, the unscaled glow pad
    // and the glyphs are not in them. The info card must stay at least 2 UI px clear, the others not overlapped
    const FBox2D& panel = stats.PanelRect;
    double minOtherPx = TNumericLimits<double>::Max();
    for (const FZoomHudLayoutRect& other : others)
    {
        const double clearancePx = SOLTargetZoom::RectClearancePx(panel, other.Rect);
        const bool bIsInfo = other.bIsInfo;
        const double floorPx = bIsInfo ? ZOOMHUD_MIN_INFO_CLEARANCE_UI_PX * uiScale - ZOOMHUD_RECT_TOL_PX : 0.0;
        Check(panel.bIsValid && other.Rect.bIsValid && clearancePx >= floorPx, FString::Printf(TEXT("layout at %dx%d: "
            "the panel clears the %s%s"), size.X, size.Y, other.Name,
            bIsInfo ? TEXT(" by at least 2 UI px") : TEXT("")),
            FString::Printf(TEXT("clearance %.2f px = %.3f UI px; panel %s, %s %s"), clearancePx, clearancePx / uiScale,
            *ZoomHudRectText(panel), other.Name, *ZoomHudRectText(other.Rect)));
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud CLEARANCE %dx%d %s %.3f px %.3f s"), size.X, size.Y, other.Name,
            clearancePx, clearancePx / uiScale);
        if (!bIsInfo)
        {
            minOtherPx = FMath::Min(minOtherPx, clearancePx);
        }
    }
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud CLEARANCE %dx%d minimum of the other rects %.3f px %.3f s"), size.X,
        size.Y, minOtherPx, minOtherPx / uiScale);

    // SDD 61 D8: the info card moved up to 8 UI px under the TARGET card (INFO_CARD_TOP_PX 75), the same x range
    const double infoUnderTargetPx = info.Rect.Min.Y - target.Rect.Max.Y;
    Check(info.Rect.bIsValid && target.Rect.bIsValid && FMath::Abs(infoUnderTargetPx
        - ZOOMHUD_INFO_UNDER_TARGET_UI_PX * uiScale) <= ZOOMHUD_INFO_UNDER_TARGET_TOL_PX, FString::Printf(TEXT(
        "layout at %dx%d: the info card 8 UI px under the TARGET card"), size.X, size.Y), FString::Printf(TEXT(
        "gap %.2f px = %.3f UI px; info %s, target %s"), infoUnderTargetPx, infoUnderTargetPx / uiScale,
        *ZoomHudRectText(ZoomHudToBox(info.Rect)), *ZoomHudRectText(ZoomHudToBox(target.Rect))));

    // With -SOLZoomPanelDump=<folder>: the whole window (effects on) with the target selected, the open panel and the
    // five-line info card, as a PNG (delete after use)
    FString dumpFolder;
    if (FParse::Value(FCommandLine::Get(), SOL::CommandLine::SMOKE_TARGET_ZOOM_DUMP, dumpFolder)
        && !dumpFolder.IsEmpty())
    {
        const FString path = FPaths::Combine(dumpFolder, FString::Printf(TEXT("zoom_hud_%dx%d.png"), size.X, size.Y));
        FScreenshotRequest::RequestScreenshot(path, true, false);
        UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud: screenshot requested %s"), *path);
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Checks the panel is absent this frame: not drawn, nothing painted, the capture released
void FSOLTargetZoomHudSmoke::CheckAbsent(const TCHAR* label)
{
    // (a paused world does not tick the capture actor, so its release is judged only while the world runs)
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    const bool bPaused = mWorld.IsValid() && mWorld->IsPaused();
    const bool bReleased = !mCapture->GetState().bShown || bPaused;
    Check(!stats.bCalled && !stats.bPictureDrawn && !mHud->WasPicturePainted() && bReleased,
        FString::Printf(TEXT("%s: panel absent"), label), FString::Printf(TEXT("drawn %d picture %d painted %d capture "
        "shown %d (world paused %d), selected %d"), stats.bCalled, stats.bPictureDrawn, mHud->WasPicturePainted(),
        mCapture->GetState().bShown, bPaused, mTargeting->GetSelectedIndex()));
}

//////////////////////////////////////////////////////////////////////////
// Checks the panel is back, open, with its picture painted
void FSOLTargetZoomHudSmoke::CheckBack(const TCHAR* label)
{
    const ASOLFlightHud::FSOLZoomPanelStats& stats = mHud->GetLastZoomPanel();
    Check(stats.bLive && stats.bFrameDrawn && stats.bPictureDrawn && stats.Look.Progress >= 1.0f
        && mHud->WasPicturePainted(), FString::Printf(TEXT("%s: panel back with its picture"), label),
        FString::Printf(TEXT("live %d frame %d picture %d progress %.2f painted %d selected %d"), stats.bLive,
        stats.bFrameDrawn, stats.bPictureDrawn, stats.Look.Progress, mHud->WasPicturePainted(),
        mTargeting->GetSelectedIndex()));
}

//////////////////////////////////////////////////////////////////////////
// Receives the UI screenshot
void FSOLTargetZoomHudSmoke::OnScreenshot(const int32 width, const int32 height, const TArray<FColor>& bitmap)
{
    mShotWidth = width;
    mShotHeight = height;
    mShot = bitmap;
    mHasShot = true;

    // The shot holds this frame's render, after the capture actor's tick: what its render targets held then
    mShotCaptureCount = mCapture.IsValid() ? mCapture->GetState().CaptureCount : -1;
}

//////////////////////////////////////////////////////////////////////////
// Logs one check and counts it
void FSOLTargetZoomHudSmoke::Check(const bool bPassed, const FString& label, const FString& detail)
{
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud CHECK %s: %s (%s)"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *label,
        *detail);
    if (bPassed)
    {
        ++mChecksPassed;
        return;
    }
    ++mChecksFailed;
    mFailed += TEXT(" [") + label + TEXT("]");
}

//////////////////////////////////////////////////////////////////////////
// Logs the SUMMARY line, restores the overrides and quits
void FSOLTargetZoomHudSmoke::Finish(ASOLShipPawn& pawn)
{
    mIsFinished = true;
    if (mShotHandle.IsValid())
    {
        UGameViewportClient::OnScreenshotCaptured().Remove(mShotHandle);
        mShotHandle.Reset();
    }
    if (mHasPendingSettings && mSettings.IsValid())
    {
        mSettings->RevertPending();
        mHasPendingSettings = false;
    }
    if (mCapture.IsValid())
    {
        mCapture->SetQualityPresetOverride(INDEX_NONE);
    }
    if (mTargeting.IsValid())
    {
        mTargeting->ClearTarget();
    }
    const FString failures = mChecksFailed > 0 ? TEXT(" (FAILURES:") + mFailed + TEXT(")")
        : (mChecksPassed == 0 ? FString(TEXT(" (FAILURES: no checks ran)")) : FString());
    UE_LOG(LogSOL, Log, TEXT("SmokeTargetZoomHud SUMMARY: %d of %d checks passed after %.1f s%s"), mChecksPassed,
        mChecksPassed + mChecksFailed, mTotalTimeS, *failures);
    if (APlayerController* controller = pawn.GetWorld()->GetFirstPlayerController())
    {
        controller->ConsoleCommand(TEXT("quit"));
    }
}

#endif
