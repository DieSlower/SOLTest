/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#include "UI/SOLKeyMenuSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Combat/SOLCombatSubsystem.h"
#include "Interaction/SOLInteractionSubsystem.h"
#include "Level/SOLSurfaceLock.h"
#include "Menu/SOLKeyBindings.h"
#include "Menu/SOLMenuText.h"
#include "Menu/SOLSettingsSubsystem.h"
#include "Ship/SOLShipPawn.h"
#include "Ship/SOLShipSubsystem.h"
#include "SOLConstants.h"
#include "SOLTest.h"
#include "TargetZoom/SOLTargetZoomMath.h"
#include "Targeting/SOLTargetingSubsystem.h"
#include "UI/SOLFlightHud.h"
#include "UI/SOLHoloMenuSubsystem.h"
#include "UI/SOLHudShapeBatch.h"
#include "UI/SOLHudShapeMath.h"
#include "UI/SOLHudTextList.h"
#include "UI/SOLKeyMenu.h"
#include "Universe/SOLBodyRegistrySubsystem.h"
#include "Universe/SOLRenderPlacement.h"

#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace
{
    // The sizes the script runs at, in order, and whether their screenshots are kept for the user
    struct FKeyMenuSmokeSize
    {
        int32 WidthPx;
        int32 HeightPx;
        bool bShots;
    };
    const FKeyMenuSmokeSize KEYMENUSMOKE_SIZES[] = { { 1280, 720, false }, { 1920, 1080, true },
        { 2560, 1440, false }, { 3840, 2160, true } };
    constexpr int32 KEYMENUSMOKE_SIZE_COUNT = UE_ARRAY_COUNT(KEYMENUSMOKE_SIZES);

    constexpr double KEYMENUSMOKE_STEP_S = 0.5;            // Step length (real seconds) and minimum frames
    constexpr int32 KEYMENUSMOKE_MIN_FRAMES = 5;
    constexpr double KEYMENUSMOKE_SETUP_S = 3.0;           // The first placement settles (rebasing, visuals)
    constexpr double KEYMENUSMOKE_PLACE_S = 1.5;           // After a placement, a map change or a view change
    constexpr int32 KEYMENUSMOKE_PLACE_FRAMES = 45;
    constexpr double KEYMENUSMOKE_SHOT_S = 1.0;            // A screenshot step (written within it)
    constexpr int32 KEYMENUSMOKE_VIEW_FRAMES = 30;         // View: frames at the size before the first check
    constexpr double KEYMENUSMOKE_STEP_TIMEOUT_S = 30.0;   // A step whose condition never holds ends (and fails)
    constexpr double KEYMENUSMOKE_TIMEOUT_S = 1500.0;      // The whole run
    constexpr float KEYMENUSMOKE_MAX_WINDOW_PX = 16384.0f; // The lifted window size limit
    constexpr double KEYMENUSMOKE_STANDOFF_ALT_M = 3.4e7;  // Sunward of Earth, past every surface-lock range
    constexpr double KEYMENUSMOKE_LOCK_RANGE_FRACTION = 0.5;   // Lock step: altitude, part of the manual range
    constexpr double KEYMENUSMOKE_RECT_TOL_PX = 0.05;      // As-drawn rects against their formula (float rects)
    constexpr double KEYMENUSMOKE_CARD_TOL_UI_PX = 1.0;    // D16 / 61c N6: the drawn card against its layout
    constexpr int32 KEYMENUSMOKE_MAX_MENU_SHAPES = SOL::HoloMenu::MENU_LAYER_MAX_SHAPES
        - SOL::HoloMenu::MENU_LAYER_MAX_SHAPES / SOL::KeyMenu::SMOKE_MENU_SHAPE_HEADROOM_DIVISOR;  // 448
    constexpr double KEYMENUSMOKE_INFO_GAP_UI_PX = 8.0;    // D8: info rect top under the TARGET rect
    constexpr double KEYMENUSMOKE_INFO_GAP_TOL_PX = 1.0;   // ... within this many device px
    constexpr double KEYMENUSMOKE_FIT_TOL_PX = 0.5;        // A shrunk key text inside its key cell
    constexpr double KEYMENUSMOKE_OUTSIDE_Y = 0.9;         // Press-outside point: bottom middle (as the interact smoke)
    const TCHAR* const KEYMENUSMOKE_REBIND_KEY = TEXT("K");
    const TCHAR* const KEYMENUSMOKE_WIDE_KEY = TEXT("ThumbMouseButton2");   // Shown as is: wider than any key cell
    // D20 floor: a column-1 action (key cells sized by "Space", a chordless binding the script never drives) on a
    // key name about three times wider, so its fit lands below the floor and the text is clipped to its cell
    constexpr SOLKeyBindings::EBinding KEYMENUSMOKE_FLOOR_BINDING = SOLKeyBindings::EBinding::RecenterStick;
    const TCHAR* const KEYMENUSMOKE_FLOOR_KEY = TEXT("ThumbMouseButton");
    const TCHAR* const KEYMENUSMOKE_SHOT_FOLDER = TEXT("KeyMenuSmoke");     // Under Saved/, kept for the user
    constexpr int32 KEYMENUSMOKE_CHECKS_PER_SIZE = 39;     // Asserted checks per size (the verdict's expected total
    constexpr int32 KEYMENUSMOKE_RUN_CHECKS = 2;           // adds the set-up and the run peak)

    // The step names for the TIMEOUT lines, in EStep order (checked against EStep::Count where they are used)
    const TCHAR* const KEYMENUSMOKE_STEP_NAMES[] = { TEXT("Setup"), TEXT("View"), TEXT("Park"), TEXT("ShotClosed"),
        TEXT("Hover"), TEXT("PressOpen"), TEXT("CardSize"), TEXT("ShotOpen"), TEXT("CardCursor"), TEXT("PressInCard"),
        TEXT("OutsideCursor"), TEXT("PressOutside"), TEXT("SteerOpen"), TEXT("SteerPressOpen"), TEXT("SteerEndOpen"),
        TEXT("MapOpen"), TEXT("MapPress"), TEXT("MapClose"), TEXT("MapInfo"), TEXT("MapInfoClose"),
        TEXT("OrbitToggle"), TEXT("OrbitBack"), TEXT("RebindK"), TEXT("RebindWide"), TEXT("RebindRestore"),
        TEXT("Overlap"), TEXT("OverlapEnd"), TEXT("IconCursor"), TEXT("PressClose"), TEXT("SteerClosed"),
        TEXT("SteerPressClosed"), TEXT("SteerEndClosed"), TEXT("ShowHudOff"), TEXT("ShowHudPress"), TEXT("ShowHudOn"),
        TEXT("SettingHidden"), TEXT("SettingPress"), TEXT("SettingShown"), TEXT("Drop"), TEXT("TargetInfo"),
        TEXT("KeyOpenAgain"), TEXT("InfoUnderTarget"), TEXT("RadialCursor"), TEXT("RadialOpen"), TEXT("RadialCancel"),
        TEXT("Lock"), TEXT("LockBack") };

    //////////////////////////////////////////////////////////////////////////
    // Returns the game viewport's size in pixels (the HUD canvas), zero without one
    FIntPoint KeyMenuSmokeViewportSize()
    {
        return GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr
            ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    }

    //////////////////////////////////////////////////////////////////////////
    // Converts a card stats rect to a canvas box (invalid stays invalid)
    FBox2D KeyMenuSmokeToBox(const FBox2f& rect)
    {
        return rect.bIsValid ? FBox2D(FVector2D(rect.Min), FVector2D(rect.Max)) : FBox2D(ForceInit);
    }

    //////////////////////////////////////////////////////////////////////////
    // Formats a rect for a CHECK line
    FString KeyMenuSmokeRectText(const FBox2D& box)
    {
        return box.bIsValid ? FString::Printf(TEXT("(%.2f, %.2f)-(%.2f, %.2f)"), box.Min.X, box.Min.Y, box.Max.X,
            box.Max.Y) : FString(TEXT("invalid"));
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns whether two rects are valid and match corner by corner within a tolerance (px)
    bool KeyMenuSmokeRectsNear(const FBox2D& a, const FBox2D& b, const double tolerancePx)
    {
        return a.bIsValid && b.bIsValid && FVector2D::Distance(a.Min, b.Min) <= tolerancePx
            && FVector2D::Distance(a.Max, b.Max) <= tolerancePx;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the key menu entry whose first binding is bindingId (INDEX_NONE if the table has none)
    int32 KeyMenuSmokeEntryOf(const TCHAR* bindingId)
    {
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            if (FCString::Strcmp(SOLMenuText::KEY_MENU_ENTRIES[entry].BindingIds[0], bindingId) == 0)
            {
                return entry;
            }
        }
        return INDEX_NONE;
    }

    //////////////////////////////////////////////////////////////////////////
    // Measures the key card's native widths with the Slate font service at a UI scale, apart from the HUD's cache:
    // the Small HUD font with the glow outline, measured at the scale and divided by it (as the HUD measures); the
    // default keys, the current keys, the labels (the orbit row the wider of ON / OFF) and the line height. False
    // without Slate, its renderer or the font
    bool KeyMenuSmokeMeasureWidths(const TArray<FString>& appliedKeys, const float uiScale, FSOLKeyMenuWidths& out)
    {
        const UFont* engineFont = GEngine != nullptr ? GEngine->GetSmallFont() : nullptr;
        if (engineFont == nullptr || !FSlateApplication::IsInitialized()
            || FSlateApplication::Get().GetRenderer() == nullptr || !FMath::IsFinite(uiScale) || uiScale <= 0.0f)
        {
            return false;
        }
        FSlateFontInfo fontInfo = engineFont->GetLegacySlateFontInfo();
        fontInfo.OutlineSettings.OutlineSize = SOL::Hologram::HUD_TEXT_GLOW_OUTLINE;
        const TSharedRef<FSlateFontMeasure> measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

        // Returns one text's native width (UI px at s = 1)
        const auto nativeWidth = [&measure, &fontInfo, uiScale](const FString& text)
        {
            return static_cast<float>(measure->Measure(text, fontInfo, uiScale).X / uiScale);
        };

        // The texts as the HUD builds them: the default keys size the caps, the current keys are fitted into them
        FSOLKeyMenuTexts defaults;
        FSOLKeyMenuTexts current;
        SOLKeyMenu::BuildEntryTexts(SOLKeyBindings::DefaultKeys(), defaults);
        SOLKeyMenu::BuildEntryTexts(appliedKeys, current);
        for (int32 entry = 0; entry < SOL::KeyMenu::ENTRY_COUNT; ++entry)
        {
            out.DefaultKeyPx[entry] = nativeWidth(defaults.Keys[entry]);
            out.KeyPx[entry] = nativeWidth(current.Keys[entry]);
            out.LabelPx[entry] = nativeWidth(entry == SOL::KeyMenu::ORBIT_ENTRY ? current.OrbitsOn
                : current.Labels[entry]);
        }
        out.LabelPx[SOL::KeyMenu::ORBIT_ENTRY] = FMath::Max(out.LabelPx[SOL::KeyMenu::ORBIT_ENTRY],
            nativeWidth(current.OrbitsOff));
        out.KeyFontPx = static_cast<float>(measure->GetMaxCharacterHeight(fontInfo, uiScale)) / uiScale;
        return true;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the widest default key text of a card column (native UI px), as the measured widths give it
    float KeyMenuSmokeColumnKeyPx(const FSOLKeyMenuWidths& widths, const int32 column)
    {
        float widest = 0.0f;
        for (int32 row = 0; row < SOL::KeyMenu::ROWS; ++row)
        {
            widest = FMath::Max(widest, widths.DefaultKeyPx[column * SOL::KeyMenu::ROWS + row]);
        }
        return widest;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the first drawn menu-layer text equal to text whose position lies in within (nullptr when none) and
    // counts every such text
    const FSOLHudTextItem* KeyMenuSmokeFindText(const FSOLHudTextList* texts, const FString& text,
        const FBox2D& within, int32& outCount)
    {
        outCount = 0;
        const FSOLHudTextItem* found = nullptr;
        if (texts == nullptr || !within.bIsValid)
        {
            return nullptr;
        }
        for (const FSOLHudTextItem& item : texts->GetItems())
        {
            if (within.IsInsideOrOn(FVector2D(item.Position)) && item.Text.ToString() == text)
            {
                ++outCount;
                found = found != nullptr ? found : &item;
            }
        }
        return found;
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns the drawn orbit row label in the card ("orbits ON" / "orbits OFF"), empty when not exactly one is drawn
    FString KeyMenuSmokeOrbitLabel(const FSOLHudTextList* texts, const FBox2D& card)
    {
        int32 onCount = 0;
        int32 offCount = 0;
        KeyMenuSmokeFindText(texts, SOLMenuText::KEY_MENU_ORBITS_ON, card, onCount);
        KeyMenuSmokeFindText(texts, SOLMenuText::KEY_MENU_ORBITS_OFF, card, offCount);
        if (onCount + offCount != 1)
        {
            return FString();
        }
        return onCount == 1 ? FString(SOLMenuText::KEY_MENU_ORBITS_ON) : FString(SOLMenuText::KEY_MENU_ORBITS_OFF);
    }

    //////////////////////////////////////////////////////////////////////////
    // Returns how far a circle (the steering ring) stays clear of a rect: the distance from its centre to the rect
    // less its radius, negative by the depth it reaches into the rect
    double KeyMenuSmokeRingClearancePx(const FBox2D& rect, const FVector2D& centre, const double radiusPx)
    {
        if (!rect.bIsValid)
        {
            return TNumericLimits<double>::Max();
        }
        const FVector2D nearest(FMath::Clamp(centre.X, rect.Min.X, rect.Max.X),
            FMath::Clamp(centre.Y, rect.Min.Y, rect.Max.Y));
        return FVector2D::Distance(centre, nearest) - radiusPx;
    }
}

//////////////////////////////////////////////////////////////////////////
// Reverts pending settings, restores the keys and the HUD's visibility if the script is torn down unfinished
FSOLKeyMenuSmoke::~FSOLKeyMenuSmoke()
{
    // Torn down unfinished (the pawn's EndPlay resets the script after its settings flush): the persisted changes are
    // put back always, the world-scoped ones only while the HUD's world is not tearing down (they die with it)
    if (mIsFinished)
    {
        return;
    }
    const UWorld* world = mHud.IsValid() ? mHud->GetWorld() : nullptr;
    RestoreScriptState(world != nullptr && !world->bIsTearingDown);
}

//////////////////////////////////////////////////////////////////////////
// Puts back what the script changed and has not put back yet: pending settings, the keys, the orbit lines as found at
// the start (all persisted in the smoke slot), then, when bWorldAlive, showhud, the controls notice, the autopilot,
// the target, the info card and the card's open state
void FSOLKeyMenuSmoke::RestoreScriptState(const bool bWorldAlive)
{
    // Settings (a game-instance subsystem: it outlives the world). ApplyPending at teardown was reviewed: with only
    // the keys changed it pushes no engine graphics, and its key broadcast reaches only UObject-bound listeners (the
    // pawn unbound in its EndPlay before the script is reset, the HUD's binding is weak and removed in its EndPlay);
    // the weak pointer is false for a subsystem already being destroyed
    if (mSettings.IsValid() && !mSettings->HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed))
    {
        if (mHasPendingSettings || mIsRebound)
        {
            mSettings->RevertPending();
            if (mIsRebound)
            {
                mSettings->ResetKeysToDefaults();
                mSettings->ApplyPending();
            }
        }
        if (mHasOrbitStart && mSettings->AreOrbitLinesShown() != mOrbitShownAtStart)
        {
            mSettings->SetOrbitLinesShown(mOrbitShownAtStart);
        }
    }
    mHasPendingSettings = false;
    mIsRebound = false;
    if (!bWorldAlive)
    {
        return;
    }

    // World-scoped state the script may have left on (a run timeout between a step and the one that ends it)
    if (mHud.IsValid())
    {
        mHud->bShowHUD = mHud->bShowHUD || mIsHudHiddenBySmoke;
        if (mIsNoticeShownBySmoke)
        {
            mHud->ShowControlsNoticeForVerification(false);
        }
        mHud->SetKeyMenuOpenForVerification(false);
    }
    if (mIsAutopilotBySmoke && mShips.IsValid())
    {
        mShips->DisengageAutopilot();
    }
    if (mTarget.IsValid() && mTargeting.IsValid())
    {
        mTargeting->ClearTarget();
    }
    if (mInteraction.IsValid())
    {
        mInteraction->ClearInfo();
    }
    mIsHudHiddenBySmoke = false;
    mIsNoticeShownBySmoke = false;
    mIsAutopilotBySmoke = false;
    mTarget = FSOLObjectRef();
}

//////////////////////////////////////////////////////////////////////////
// Caches the controller, HUD and subsystems, scripts the flight cursor and starts the first step
void FSOLKeyMenuSmoke::Start(ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    mController = pawn.GetController<APlayerController>();
    mHud = mController.IsValid() ? mController->GetHUD<ASOLFlightHud>() : nullptr;
    mInteraction = world->GetSubsystem<USOLInteractionSubsystem>();
    mSettings = USOLSettingsSubsystem::Get(&pawn);
    mShips = world->GetSubsystem<USOLShipSubsystem>();
    mCombat = world->GetSubsystem<USOLCombatSubsystem>();
    mTargeting = world->GetSubsystem<USOLTargetingSubsystem>();
    mHolo = world->GetSubsystem<USOLHoloMenuSubsystem>();
    mRegistry = world->GetSubsystem<USOLBodyRegistrySubsystem>();
    mHasOrbitStart = mSettings.IsValid();
    mOrbitShownAtStart = mHasOrbitStart && mSettings->AreOrbitLinesShown();
    pawn.SetFlightCursorScripted(true);
    UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: started (%d sizes, real presses through HandleFire)"),
        KEYMENUSMOKE_SIZE_COUNT);
    mStep = EStep::Setup;
    EnterStep(mStep, pawn);
}

//////////////////////////////////////////////////////////////////////////
// Runs one frame of the script from the pawn's tick; true once the verdict is logged and the quit requested
bool FSOLKeyMenuSmoke::Update(ASOLShipPawn& pawn, const float realDeltaSeconds)
{
    if (mIsFinished)
    {
        return true;
    }
    if (!mHud.IsValid() && mController.IsValid())
    {
        mHud = mController->GetHUD<ASOLFlightHud>();
    }
    static_assert(UE_ARRAY_COUNT(KEYMENUSMOKE_STEP_NAMES) == static_cast<int32>(EStep::Count),
        "KEYMENUSMOKE_STEP_NAMES must name every FSOLKeyMenuSmoke::EStep in order");
    const TCHAR* const stepName = KEYMENUSMOKE_STEP_NAMES[static_cast<int32>(mStep)];
    mTotalTimeS += realDeltaSeconds;
    if (mTotalTimeS > KEYMENUSMOKE_TIMEOUT_S)
    {
        UE_LOG(LogSOL, Warning, TEXT("SmokeKeyMenu TIMEOUT: the run passed %.0f s at step %s, size %d; finishing"),
            KEYMENUSMOKE_TIMEOUT_S, stepName, mSize);
        Check(TEXT("z-run-timeout"), false, FString::Printf(TEXT("run over %.0f s at step %s, size %d"),
            KEYMENUSMOKE_TIMEOUT_S, stepName, mSize));
        Finish(pawn);
        return true;
    }
    TrackMenuLayer();

    // Each step lasts its time and frames (or until its condition holds), then checks and moves on; after the last
    // step of a size the next size starts at its View step, after the last size the verdict
    mStepTimeS += realDeltaSeconds;
    ++mStepFrames;
    if (mStep == EStep::View)
    {
        const FKeyMenuSmokeSize& size = KEYMENUSMOKE_SIZES[mSize];
        mViewMatchFrames = KeyMenuSmokeViewportSize() == FIntPoint(size.WidthPx, size.HeightPx)
            ? mViewMatchFrames + 1 : 0;
    }
    if (!IsStepDone(mStep, pawn))
    {
        return false;
    }
    if (mStepTimeS >= KEYMENUSMOKE_STEP_TIMEOUT_S)
    {
        // Logged, not counted: the step's own checks judge the state it was left in
        UE_LOG(LogSOL, Warning, TEXT("SmokeKeyMenu TIMEOUT: step %s at %dx%d ran out after %.0f s (its wait condition "
            "never held); its checks judge the state as it is"), stepName, KEYMENUSMOKE_SIZES[mSize].WidthPx,
            KEYMENUSMOKE_SIZES[mSize].HeightPx, KEYMENUSMOKE_STEP_TIMEOUT_S);
    }
    ExitStep(mStep, pawn);
    mStepTimeS = 0.0;
    mStepFrames = 0;
    EStep next = static_cast<EStep>(static_cast<uint8>(mStep) + 1);
    if (next == EStep::Count)
    {
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: menu layer peak at %dx%d: %d shapes, %d texts"),
            KEYMENUSMOKE_SIZES[mSize].WidthPx, KEYMENUSMOKE_SIZES[mSize].HeightPx, mSizePeakShapes, mSizePeakTexts);
        mSizePeakShapes = 0;
        mSizePeakTexts = 0;
        ++mSize;
        if (mSize >= KEYMENUSMOKE_SIZE_COUNT)
        {
            Finish(pawn);
            return true;
        }
        next = EStep::View;
    }
    mStep = next;
    EnterStep(mStep, pawn);
    return false;
}

//////////////////////////////////////////////////////////////////////////
// Returns whether the step's wait is over (time, frames, or its condition)
bool FSOLKeyMenuSmoke::IsStepDone(const EStep step, ASOLShipPawn& pawn) const
{
    if (mStepTimeS >= KEYMENUSMOKE_STEP_TIMEOUT_S)
    {
        return true;
    }
    const bool bShots = KEYMENUSMOKE_SIZES[mSize].bShots;
    switch (step)
    {
    case EStep::Setup:
        return mStepTimeS >= KEYMENUSMOKE_SETUP_S && mStepFrames >= KEYMENUSMOKE_PLACE_FRAMES;
    case EStep::View:
        return mViewMatchFrames >= KEYMENUSMOKE_VIEW_FRAMES && mStepTimeS >= KEYMENUSMOKE_PLACE_S;
    case EStep::SteerPressOpen:
    case EStep::SteerPressClosed:
        // A plain step: the wait for the steering to be on happened in SteerOpen / SteerClosed before it
        return mStepTimeS >= KEYMENUSMOKE_STEP_S && mStepFrames >= KEYMENUSMOKE_MIN_FRAMES;
    case EStep::MapOpen:
    case EStep::MapClose:
    case EStep::MapInfo:
    case EStep::MapInfoClose:
    case EStep::OverlapEnd:
    case EStep::Lock:
    case EStep::LockBack:
    case EStep::Drop:
        return mStepTimeS >= KEYMENUSMOKE_PLACE_S && mStepFrames >= KEYMENUSMOKE_PLACE_FRAMES;
    case EStep::ShotClosed:
    case EStep::ShotOpen:
    case EStep::InfoUnderTarget:
    case EStep::Overlap:
        return mStepTimeS >= (bShots || step == EStep::Overlap ? KEYMENUSMOKE_SHOT_S : KEYMENUSMOKE_STEP_S)
            && mStepFrames >= KEYMENUSMOKE_MIN_FRAMES;
    case EStep::SteerOpen:
    case EStep::SteerClosed:
        // Until the pawn steers (or the step times out, which the press step's check reports)
        return pawn.IsSteering() && mStepTimeS >= KEYMENUSMOKE_STEP_S && mStepFrames >= KEYMENUSMOKE_MIN_FRAMES;
    case EStep::SteerEndOpen:
    case EStep::SteerEndClosed:
        return !pawn.IsSteering() && mStepTimeS >= KEYMENUSMOKE_STEP_S && mStepFrames >= KEYMENUSMOKE_MIN_FRAMES;
    default:
        return mStepTimeS >= KEYMENUSMOKE_STEP_S && mStepFrames >= KEYMENUSMOKE_MIN_FRAMES;
    }
}

//////////////////////////////////////////////////////////////////////////
// Moves the ship sunward of Earth (altitude above the surface), at rest in Earth's frame, facing Earth
void FSOLKeyMenuSmoke::PlaceNearEarth(const double altitudeM) const
{
    if (!mShips.IsValid() || !mRegistry.IsValid() || mEarth == INDEX_NONE || mSun == INDEX_NONE)
    {
        return;
    }
    const FSOLBodyRegistry& registry = mRegistry->GetRegistry();
    const TConstArrayView<FVector3d> positions = registry.GetPositionsM();
    const FVector3d positionM = positions[mEarth] + (positions[mSun] - positions[mEarth]).GetSafeNormal()
        * (registry.GetRadiusM(mEarth) + altitudeM);
    mShips->DisengageAutopilot();
    FSOLShipState state = mShips->GetState();
    state.PositionM = SOLRender::EclipticToUnreal(positionM);
    state.VelocityMps = SOLRender::EclipticToUnreal(registry.GetVelocityMps(mEarth));
    state.AngularVelocityRadPerS = FVector3d::ZeroVector;
    state.Orientation = FRotationMatrix::MakeFromX(SOLRender::EclipticToUnreal(positions[mEarth] - positionM)
        .GetSafeNormal()).ToQuat();
    mShips->SetState(state);
}

//////////////////////////////////////////////////////////////////////////
// Records the menu layer's counts of the last frame into the peaks
void FSOLKeyMenuSmoke::TrackMenuLayer()
{
    if (!mHud.IsValid())
    {
        return;
    }
    const FSOLHudShapeBatch* batch = mHud->GetMenuLayerBatch();
    const FSOLHudTextList* texts = mHud->GetMenuLayerTexts();
    const int32 shapes = mHud->GetLastMenuShapeCount();
    const int32 lines = texts != nullptr ? texts->Num() : 0;
    mPeakShapes = FMath::Max(mPeakShapes, shapes);
    mPeakTexts = FMath::Max(mPeakTexts, lines);
    mSizePeakShapes = FMath::Max(mSizePeakShapes, shapes);
    mSizePeakTexts = FMath::Max(mSizePeakTexts, lines);
    mDroppedShapes += batch != nullptr ? batch->GetDroppedCount() : 0;
    mDroppedTexts += texts != nullptr ? texts->GetDroppedCount() : 0;
}

//////////////////////////////////////////////////////////////////////////
// Returns the open cue requests so far (-1 without the hologram menu subsystem)
int32 FSOLKeyMenuSmoke::GetOpenCues() const
{
    return mHolo.IsValid() ? mHolo->GetCueRequestCount(ESOLHoloCue::Open) : -1;
}

//////////////////////////////////////////////////////////////////////////
// Returns the live bolt count (-1 without the combat subsystem)
int32 FSOLKeyMenuSmoke::GetBolts() const
{
    return mCombat.IsValid() ? mCombat->GetBoltCount() : -1;
}

//////////////////////////////////////////////////////////////////////////
// Returns the drawn key card rect of the last frame (invalid when not drawn)
FBox2D FSOLKeyMenuSmoke::GetDrawnCard() const
{
    if (!mHud.IsValid())
    {
        return FBox2D(ForceInit);
    }
    const ASOLFlightHud::FSOLHudCardStats& stats = mHud->GetLastCard(ESOLHudCard::KeyMenu);
    return stats.bDrawn ? KeyMenuSmokeToBox(stats.Rect) : FBox2D(ForceInit);
}

//////////////////////////////////////////////////////////////////////////
// Requests a window screenshot with the UI into Saved/KeyMenuSmoke (only at the sizes that keep them)
void FSOLKeyMenuSmoke::TakeShot(const TCHAR* name) const
{
    const FKeyMenuSmokeSize& size = KEYMENUSMOKE_SIZES[mSize];
    if (!size.bShots)
    {
        return;
    }
    const FString path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / KEYMENUSMOKE_SHOT_FOLDER
        / FString::Printf(TEXT("KeyMenuSmoke_%s_%dx%d.png"), name, size.WidthPx, size.HeightPx));
    FScreenshotRequest::RequestScreenshot(path, true, false);
    UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: screenshot with UI %s"), *path);
}

//////////////////////////////////////////////////////////////////////////
// Runs the step's action at its start
void FSOLKeyMenuSmoke::EnterStep(const EStep step, ASOLShipPawn& pawn)
{
    UWorld* world = pawn.GetWorld();
    mCuesBefore = GetOpenCues();
    mBoltsBefore = GetBolts();
    mWasOpenBefore = mHud.IsValid() && mHud->IsKeyMenuOpen();
    int32 width = 0;
    int32 height = 0;
    if (mController.IsValid())
    {
        mController->GetViewportSize(width, height);
    }
    const FVector2D outsidePx(width * 0.5, height * KEYMENUSMOKE_OUTSIDE_Y);
    const FBox2D drawnCard = GetDrawnCard();

    // A real press: the hover flags the pawn's own tick computed for this cursor, then Fire down through HandleFire
    const auto pressDown = [this, &pawn]()
    {
        mWasIconHovered = mInteraction.IsValid() && mInteraction->IsKeyMenuIconHovered();
        mWasCardHovered = mInteraction.IsValid() && mInteraction->IsKeyMenuCardHovered();
        pawn.HandleFire(true);
    };
    switch (step)
    {
    case EStep::Setup:
    {
        // Earth and the Sun by name, the ship at the standoff sunward of Earth, the cursor away from the HUD
        const FSOLBodyRegistry* registry = mRegistry.IsValid() ? &mRegistry->GetRegistry() : nullptr;
        mEarth = registry != nullptr ? registry->FindByName(FName(SOL::BodyNames::EARTH)) : INDEX_NONE;
        mSun = registry != nullptr ? registry->FindByName(FName(SOL::BodyNames::SUN)) : INDEX_NONE;
        PlaceNearEarth(KEYMENUSMOKE_STANDOFF_ALT_M);
        pawn.HandleFlightCursorMoved(outsidePx);
        break;
    }
    case EStep::View:
    {
        // r.SetRes windowed, past the desktop size if need be (the window size limit lifted, as the zoom HUD smoke)
        const FKeyMenuSmokeSize& size = KEYMENUSMOKE_SIZES[mSize];
        mViewMatchFrames = 0;
        const TSharedPtr<SWindow> window = GEngine != nullptr && GEngine->GameViewport != nullptr
            ? GEngine->GameViewport->GetWindow() : nullptr;
        if (window.IsValid())
        {
            window->SetSizeLimits(FWindowSizeLimits().SetMaxWidth(KEYMENUSMOKE_MAX_WINDOW_PX)
                .SetMaxHeight(KEYMENUSMOKE_MAX_WINDOW_PX));
        }
        if (GEngine != nullptr && KeyMenuSmokeViewportSize() != FIntPoint(size.WidthPx, size.HeightPx))
        {
            GEngine->Exec(world, *FString::Printf(TEXT("r.SetRes %dx%dw"), size.WidthPx, size.HeightPx));
        }
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: view %dx%d requested"), size.WidthPx, size.HeightPx);
        break;
    }
    case EStep::Park:
    case EStep::OutsideCursor:
        pawn.HandleFlightCursorMoved(outsidePx);
        break;
    case EStep::ShotClosed:
        TakeShot(TEXT("Closed"));
        break;
    case EStep::ShotOpen:
        TakeShot(TEXT("Open"));
        break;
    case EStep::Hover:
    case EStep::IconCursor:
    case EStep::SteerClosed:
        // The cursor on the icon; the hover flag comes from the pawn's tick (the real free-cursor gate and stamp)
        if (mHud.IsValid() && mHud->WasKeyMenuIconDrawn())
        {
            mIconCenterPx = mHud->GetLastKeyMenuIconRect().GetCenter();
        }
        pawn.HandleFlightCursorMoved(mIconCenterPx);
        if (step == EStep::SteerClosed)
        {
            pawn.HandleSteerHold(true);
        }
        break;
    case EStep::CardCursor:
    case EStep::SteerOpen:
        pawn.HandleFlightCursorMoved(drawnCard.bIsValid ? drawnCard.GetCenter() : outsidePx);
        if (step == EStep::SteerOpen)
        {
            pawn.HandleSteerHold(true);
        }
        break;
    case EStep::PressOpen:
    case EStep::PressClose:
    case EStep::KeyOpenAgain:
        // A press and its release in the same frame, as a click (the release finds no radial menu open)
        pressDown();
        pawn.HandleFire(false);
        break;
    case EStep::PressInCard:
    case EStep::PressOutside:
    case EStep::SteerPressOpen:
    case EStep::SteerPressClosed:
    case EStep::MapPress:
    case EStep::ShowHudPress:
    case EStep::SettingPress:
        // Held through the step, so the trigger (or its absence) shows at the exit; released there. On the map the
        // press lands where the icon was drawn before it opened
        if (step == EStep::MapPress)
        {
            pawn.HandleFlightCursorMoved(mIconCenterPx);
        }
        pressDown();
        break;
    case EStep::SteerEndOpen:
    case EStep::SteerEndClosed:
        pawn.HandleSteerHold(false);
        break;
    case EStep::MapOpen:
        mCuesBeforeMap = mCuesBefore;
        pawn.HandleOpenMap(false);
        break;
    case EStep::MapClose:
    case EStep::MapInfoClose:
        pawn.HandleCloseMap();
        break;
    case EStep::MapInfo:
    {
        // The map again, with Earth's info card opened through the interaction subsystem (not the list menu)
        pawn.HandleOpenMap(false);
        FSOLObjectRef earth;
        earth.Kind = ESOLObjectKind::Body;
        earth.Index = mEarth;
        if (mInteraction.IsValid() && mEarth != INDEX_NONE)
        {
            mInteraction->Execute(earth, ESOLAction::Info);
        }
        break;
    }
    case EStep::OrbitToggle:
    case EStep::OrbitBack:
        mOrbitLabelBefore = mHud.IsValid() ? KeyMenuSmokeOrbitLabel(mHud->GetMenuLayerTexts(), drawnCard) : FString();
        pawn.HandleToggleOrbitLines();
        break;
    case EStep::RebindK:
    case EStep::RebindWide:
        if (mSettings.IsValid())
        {
            // The settings path the Controls page uses (CaptureKey -> RebindKey, Apply -> ApplyPending), from the
            // defaults: Fire on K, or Fire on the wide key (shrunk) and the floor binding on a wider one (clipped)
            int32 conflict = INDEX_NONE;
            mSettings->RevertPending();
            mSettings->ResetKeysToDefaults();
            mRebindResult = static_cast<int32>(mSettings->RebindKey(static_cast<int32>(SOLKeyBindings::EBinding::Fire),
                step == EStep::RebindK ? KEYMENUSMOKE_REBIND_KEY : KEYMENUSMOKE_WIDE_KEY, conflict));
            mFloorRebindResult = step == EStep::RebindWide ? static_cast<int32>(mSettings->RebindKey(
                static_cast<int32>(KEYMENUSMOKE_FLOOR_BINDING), KEYMENUSMOKE_FLOOR_KEY, conflict)) : -1;
            mSettings->ApplyPending();
            mIsRebound = true;
        }
        break;
    case EStep::RebindRestore:
        if (mSettings.IsValid())
        {
            mSettings->ResetKeysToDefaults();
            mSettings->ApplyPending();
        }
        break;
    case EStep::Overlap:
    {
        // The top-centre block (here a Move To order to Earth; chase and route variants are not measured) and the
        // one-time notice
        FSOLObjectRef earth;
        earth.Kind = ESOLObjectKind::Body;
        earth.Index = mEarth;
        if (mInteraction.IsValid() && mEarth != INDEX_NONE)
        {
            mInteraction->Execute(earth, ESOLAction::MoveTo);
            mIsAutopilotBySmoke = true;
        }
        if (mHud.IsValid())
        {
            mHud->ShowControlsNoticeForVerification(true);
            mIsNoticeShownBySmoke = true;
        }
        break;
    }
    case EStep::OverlapEnd:
        if (mHud.IsValid())
        {
            mHud->ShowControlsNoticeForVerification(false);
        }
        mIsNoticeShownBySmoke = false;
        PlaceNearEarth(KEYMENUSMOKE_STANDOFF_ALT_M);
        mIsAutopilotBySmoke = false;
        break;
    case EStep::ShowHudOff:
        // The cursor on the icon and the HUD hidden in the same frame: this frame's hover still counts the last
        // DrawHUD's rects, from the next frame on nothing may (the frame stamp, 61b review)
        pawn.HandleFlightCursorMoved(mIconCenterPx);
        if (mHud.IsValid() && mHud->bShowHUD)
        {
            mHud->ShowHUD();
            mIsHudHiddenBySmoke = true;
        }
        break;
    case EStep::SettingHidden:
        // The cursor on the icon's place and "Show flight HUD" off as a pending (previewed, never applied) value
        pawn.HandleFlightCursorMoved(mIconCenterPx);
        if (mSettings.IsValid())
        {
            SOLSettingsModel::FSettingsValues values = mSettings->GetLiveValues();
            values.bHudVisible = false;
            mSettings->SetPendingValues(values);
            mHasPendingSettings = true;
        }
        break;
    case EStep::Drop:
        if (mShips.IsValid())
        {
            // At rest in the reference frame, so the target (dropped at rest in it) stays ahead and on screen
            mShips->DisengageAutopilot();
            FSOLShipState state = mShips->GetState();
            state.VelocityMps = mShips->GetReferenceVelocityMps();
            mShips->SetState(state);
        }
        pawn.HandleDropTarget();
        break;
    case EStep::TargetInfo:
    {
        // The dropped target: selected (TARGET card) and its info card; then the cursor on the key icon
        mTarget = FSOLObjectRef();
        if (mInteraction.IsValid())
        {
            for (const FSOLIconHit& hit : mInteraction->GetIconHits())
            {
                if (hit.Object.Kind == ESOLObjectKind::DroppedTarget)
                {
                    mTarget = hit.Object;
                }
            }
            if (mTarget.IsValid())
            {
                mInteraction->Execute(mTarget, ESOLAction::Target);
                mInteraction->Execute(mTarget, ESOLAction::Info);
            }
        }
        if (mHud.IsValid() && mHud->WasKeyMenuIconDrawn())
        {
            mIconCenterPx = mHud->GetLastKeyMenuIconRect().GetCenter();
        }
        pawn.HandleFlightCursorMoved(mIconCenterPx);
        break;
    }
    case EStep::InfoUnderTarget:
        TakeShot(TEXT("InfoUnderTarget"));
        break;
    case EStep::RadialCursor:
    {
        // Earth's icon (a pointer hit at its centre, Earth being large on screen), so every size opens the same
        // 11-action radial; else any drawn icon away from the key menu. Not the selected dropped target: once it is
        // large on screen its icon fades and the selected target keeps no hit (SOLOverlayIconLayer)
        FSOLObjectRef earth;
        earth.Kind = ESOLObjectKind::Body;
        earth.Index = mEarth;
        mRadialObject = FSOLObjectRef();
        mRadialPx = FVector2D::ZeroVector;
        const FBox2D iconHit = mHud.IsValid() ? SOLKeyMenu::IconHitRect(mHud->GetLastKeyMenuIconRect(),
            mHud->GetUiScale()) : FBox2D(ForceInit);
        for (const FSOLIconHit& hit : mInteraction.IsValid() ? mInteraction->GetIconHits()
            : TConstArrayView<FSOLIconHit>())
        {
            const bool bAway = !(drawnCard.bIsValid && drawnCard.IsInsideOrOn(hit.CenterPx))
                && !(iconHit.bIsValid && iconHit.IsInsideOrOn(hit.CenterPx));
            if (bAway && (hit.Object == earth || !mRadialObject.IsValid()))
            {
                mRadialObject = hit.Object;
                mRadialPx = hit.CenterPx;
            }
        }
        pawn.HandleFlightCursorMoved(mRadialPx);
        break;
    }
    case EStep::RadialOpen:
        if (mInteraction.IsValid())
        {
            UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: radial press at (%.1f, %.1f) on %d:%d; hovered %d:%d, %d icon "
                "hits, key menu press %d"), pawn.GetFlightCursorPx().X, pawn.GetFlightCursorPx().Y,
                static_cast<int32>(mRadialObject.Kind), mRadialObject.Index,
                static_cast<int32>(mInteraction->GetHovered().Kind),
                mInteraction->GetHovered().Index, mInteraction->GetIconHits().Num(),
                static_cast<int32>(mInteraction->ClassifyKeyMenuPress(pawn.GetFlightCursorPx())));
        }
        pawn.HandleFire(true);
        break;
    case EStep::Lock:
        // Half the manual surface-lock range above Earth: the date card gains its surface-lock line
        if (mShips.IsValid() && mRegistry.IsValid() && mEarth != INDEX_NONE)
        {
            PlaceNearEarth(KEYMENUSMOKE_LOCK_RANGE_FRACTION * SOLSurfaceLock::ComputeManualRangeM(
                mRegistry->GetRegistry().GetRadiusM(mEarth), mShips->GetSurfaceLockParams()));
        }
        break;
    case EStep::LockBack:
        PlaceNearEarth(KEYMENUSMOKE_STANDOFF_ALT_M);
        break;
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Runs the step's checks at its end
void FSOLKeyMenuSmoke::ExitStep(const EStep step, ASOLShipPawn& pawn)
{
    const ASOLFlightHud* hud = mHud.Get();
    const USOLInteractionSubsystem* interaction = mInteraction.Get();
    if (hud == nullptr || interaction == nullptr || !mSettings.IsValid() || !mCombat.IsValid() || !mShips.IsValid())
    {
        Check(TEXT("set-up"), false, TEXT("HUD, interaction, settings, combat or ship subsystem missing"));
        return;
    }
    const FIntPoint view = KeyMenuSmokeViewportSize();
    const float s = hud->GetUiScale();
    const int32 cues = GetOpenCues() - mCuesBefore;
    const int32 bolts = GetBolts();
    const bool bOpen = hud->IsKeyMenuOpen();
    const bool bTrigger = mCombat->IsPlayerTriggerHeld();
    const FBox2D icon = hud->GetLastKeyMenuIconRect();
    const FBox2D date = KeyMenuSmokeToBox(hud->GetLastCard(ESOLHudCard::DateAnchor).Rect);
    const FBox2D card = GetDrawnCard();
    const ESOLKeyMenuIconState look = hud->GetLastKeyMenuIconState();
    const TCHAR* lookText = look == ESOLKeyMenuIconState::Open ? TEXT("open")
        : look == ESOLKeyMenuIconState::Hover ? TEXT("hover") : TEXT("idle");
    const FSOLKeyMenuRects& rects = interaction->GetKeyMenuRects();
    const bool bRectsFresh = SOLKeyMenu::AreRectsFresh(interaction->GetKeyMenuRectsFrame(), GFrameCounter);
    const int32 fireEntry = KeyMenuSmokeEntryOf(TEXT("Fire"));
    const FSOLKeyMenuLayout& layout = hud->GetKeyMenuLayout();
    const FString pressText = FString::Printf(TEXT("card %s -> %s, icon hovered %d, card hovered %d, trigger %s, "
        "bolts %d -> %d, open cues +%d"), mWasOpenBefore ? TEXT("open") : TEXT("closed"), bOpen ? TEXT("open")
        : TEXT("closed"), mWasIconHovered ? 1 : 0, mWasCardHovered ? 1 : 0, bTrigger ? TEXT("held") : TEXT("released"),
        mBoltsBefore, bolts, cues);
    switch (step)
    {
    case EStep::Setup:
        Check(TEXT("set-up"), mEarth != INDEX_NONE && mSun != INDEX_NONE && hud->HasMenuLayer(),
            FString::Printf(TEXT("Earth %d, Sun %d, menu layer %d"), mEarth, mSun, hud->HasMenuLayer() ? 1 : 0));
        break;
    case EStep::View:
    {
        const FKeyMenuSmokeSize& size = KEYMENUSMOKE_SIZES[mSize];
        Check(TEXT("view"), view == FIntPoint(size.WidthPx, size.HeightPx), FString::Printf(TEXT("r.SetRes %dx%d: "
            "viewport %dx%d, UI scale %.3f"), size.WidthPx, size.HeightPx, view.X, view.Y, s));
        break;
    }
    case EStep::Park:
    {
        // (a) and (h): the icon as drawn = IconRect(the drawn date card), idle, closed, below the date card
        const FBox2D want = SOLKeyMenu::IconRect(date, s);
        const double dateClearPx = SOLTargetZoom::RectClearancePx(icon, date);
        mPlainDateBottomPx = date.Max.Y;
        mPlainIconTopPx = icon.Min.Y;
        Check(TEXT("a-icon-rect"), hud->WasKeyMenuIconDrawn() && KeyMenuSmokeRectsNear(icon, want,
            KEYMENUSMOKE_RECT_TOL_PX) && hud->GetLastSurfaceLockLine() == ASOLFlightHud::ESOLSurfaceLockHudLine::None
            && look == ESOLKeyMenuIconState::Idle && !bOpen && !card.bIsValid, FString::Printf(TEXT("drawn %s, "
            "IconRect(date %s) %s, surface-lock line %d, look %s, card %s"), *KeyMenuSmokeRectText(icon),
            *KeyMenuSmokeRectText(date), *KeyMenuSmokeRectText(want), static_cast<int32>(hud->GetLastSurfaceLockLine()),
            lookText, bOpen ? TEXT("OPEN") : TEXT("closed")));
        Check(TEXT("h-icon-clear-of-date"), icon.bIsValid && date.bIsValid && dateClearPx > 0.0,
            FString::Printf(TEXT("clearance %.2f px = %.2f UI px"), dateClearPx, dateClearPx / s));
        break;
    }
    case EStep::Hover:
        Check(TEXT("c-hover-lights"), interaction->IsKeyMenuIconHovered() && look == ESOLKeyMenuIconState::Hover
            && !bOpen && cues == 0, FString::Printf(TEXT("hovered %d, drawn look %s, card %s, open cues +%d"),
            interaction->IsKeyMenuIconHovered() ? 1 : 0, lookText, bOpen ? TEXT("OPEN") : TEXT("closed"), cues));
        break;
    case EStep::PressOpen:
        // (d) and (i): IsKeyMenuOpen flips on the real press, the card drawn and its rect handed over, one cue
        Check(TEXT("d-press-icon-opens"), !mWasOpenBefore && bOpen && mWasIconHovered && cues == 1 && !bTrigger
            && card.bIsValid && KeyMenuSmokeRectsNear(rects.Card, card, KEYMENUSMOKE_RECT_TOL_PX)
            && KeyMenuSmokeRectsNear(rects.Icon, icon, KEYMENUSMOKE_RECT_TOL_PX) && bRectsFresh
            && look == ESOLKeyMenuIconState::Open, FString::Printf(TEXT("%s; drawn card %s, handed card %s, icon look "
            "%s"), *pressText, *KeyMenuSmokeRectText(card), *KeyMenuSmokeRectText(rects.Card), lookText));
        break;
    case EStep::CardSize:
    {
        // (b) D16 / 61c N6: the drawn card against the layout from the HUD's cached widths at this size, within 1 UI
        // px (catches a stale layout cache); the mockup's size logged
        using namespace SOL::KeyMenu;
        FSOLKeyMenuLayout expected;
        SOLKeyMenu::ComputeLayout(icon, s, hud->GetKeyMenuWidths(), expected);
        const FVector2D drawnUi = card.bIsValid ? card.GetSize() / s : FVector2D::ZeroVector;
        const FVector2D wantUi = expected.Card.bIsValid ? expected.Card.GetSize() / s : FVector2D::ZeroVector;
        const bool bNear = card.bIsValid && expected.Card.bIsValid
            && FVector2D::Distance(card.Min, expected.Card.Min) <= KEYMENUSMOKE_CARD_TOL_UI_PX * s
            && FMath::Abs(drawnUi.X - wantUi.X) <= KEYMENUSMOKE_CARD_TOL_UI_PX
            && FMath::Abs(drawnUi.Y - SMOKE_CARD_HEIGHT_REFERENCE_PX) <= KEYMENUSMOKE_CARD_TOL_UI_PX;
        Check(TEXT("b-card-size"), bNear, FString::Printf(TEXT("drawn %.2f x %.2f UI px %s; layout from this size's "
            "widths %.2f x %.2f UI px %s; mockup %.0f x %.0f (width off by %+.2f UI px); key font %.2f px"),
            drawnUi.X, drawnUi.Y, *KeyMenuSmokeRectText(card), wantUi.X, wantUi.Y,
            *KeyMenuSmokeRectText(expected.Card), SMOKE_CARD_WIDTH_REFERENCE_PX, SMOKE_CARD_HEIGHT_REFERENCE_PX,
            drawnUi.X - SMOKE_CARD_WIDTH_REFERENCE_PX, hud->GetKeyMenuWidths().KeyFontPx));
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu CARD %dx%d drawn %.2f x %.2f UI px, layout %.2f x %.2f UI px, mockup "
            "%.0f x %.0f"), view.X, view.Y, drawnUi.X, drawnUi.Y, wantUi.X, wantUi.Y, SMOKE_CARD_WIDTH_REFERENCE_PX,
            SMOKE_CARD_HEIGHT_REFERENCE_PX);

        // (b) independent of the HUD: the drawn size within a band around the mockup (the D16 deviation per size is
        // an open question for the user, see SMOKE_CARD_WIDTH_BAND_PX)
        const double widthOffUi = drawnUi.X - SMOKE_CARD_WIDTH_REFERENCE_PX;
        const double heightOffUi = drawnUi.Y - SMOKE_CARD_HEIGHT_REFERENCE_PX;
        Check(TEXT("b-card-width-band"), card.bIsValid && FMath::Abs(widthOffUi) <= SMOKE_CARD_WIDTH_BAND_PX
            && FMath::Abs(heightOffUi) <= SMOKE_CARD_HEIGHT_BAND_PX, FString::Printf(TEXT("drawn %.2f x %.2f UI px: "
            "width %+.2f UI px from %.0f (band +-%.0f), height %+.2f UI px from %.0f (band +-%.0f)"), drawnUi.X,
            drawnUi.Y, widthOffUi, SMOKE_CARD_WIDTH_REFERENCE_PX, SMOKE_CARD_WIDTH_BAND_PX, heightOffUi,
            SMOKE_CARD_HEIGHT_REFERENCE_PX, SMOKE_CARD_HEIGHT_BAND_PX));

        // (b) independent of the HUD's cache: the texts measured here with the Slate font service at this size, the
        // layout they imply, and the drawn card within 1 UI px of it; each column's widest default key logged
        FSOLKeyMenuWidths measured;
        FSOLKeyMenuLayout measuredLayout;
        const bool bMeasured = KeyMenuSmokeMeasureWidths(mSettings->GetAppliedKeys(), s, measured);
        if (bMeasured)
        {
            SOLKeyMenu::ComputeLayout(icon, s, measured, measuredLayout);
        }
        const FVector2D measuredUi = measuredLayout.Card.bIsValid ? measuredLayout.Card.GetSize() / s
            : FVector2D::ZeroVector;
        Check(TEXT("b-card-measured"), bMeasured && card.bIsValid && measuredLayout.Card.bIsValid
            && FVector2D::Distance(card.Min, measuredLayout.Card.Min) <= KEYMENUSMOKE_CARD_TOL_UI_PX * s
            && FMath::Abs(drawnUi.X - measuredUi.X) <= KEYMENUSMOKE_CARD_TOL_UI_PX
            && FMath::Abs(drawnUi.Y - measuredUi.Y) <= KEYMENUSMOKE_CARD_TOL_UI_PX, FString::Printf(TEXT("drawn %.2f "
            "x %.2f UI px, layout from the widths measured here %.2f x %.2f UI px (%+.2f); widest default key per "
            "column %.2f / %.2f / %.2f UI px, key font %.2f px"), drawnUi.X, drawnUi.Y, measuredUi.X, measuredUi.Y,
            drawnUi.X - measuredUi.X, KeyMenuSmokeColumnKeyPx(measured, 0), KeyMenuSmokeColumnKeyPx(measured, 1),
            KeyMenuSmokeColumnKeyPx(measured, 2), measured.KeyFontPx));
        const FBox2D speed = KeyMenuSmokeToBox(hud->GetLastCard(ESOLHudCard::Speed).Rect);
        const double speedClearPx = SOLTargetZoom::RectClearancePx(card, speed);
        Check(TEXT("h-card-clear-of-speed"), card.bIsValid && speed.bIsValid && speedClearPx > 0.0,
            FString::Printf(TEXT("clearance %.2f px = %.2f UI px; card %s, speed card %s"), speedClearPx,
            speedClearPx / s, *KeyMenuSmokeRectText(card), *KeyMenuSmokeRectText(speed)));
        mOpenCardRect = card;
        break;
    }
    case EStep::PressInCard:
        Check(TEXT("d-press-in-card-no-bolt"), mWasOpenBefore && bOpen && mWasCardHovered && !mWasIconHovered
            && !bTrigger && bolts <= mBoltsBefore && cues == 0, pressText);
        pawn.HandleFire(false);
        break;
    case EStep::PressOutside:
        Check(TEXT("d-press-outside-fires"), mWasOpenBefore && bOpen && !mWasCardHovered && !mWasIconHovered
            && bTrigger && bolts > mBoltsBefore && cues == 0, pressText);
        pawn.HandleFire(false);
        break;
    case EStep::SteerPressOpen:
        // (e) D15: steering (cursor hidden): the press in the card fires, the card stays open, the icon still drawn
        // in the open look
        Check(TEXT("e-steer-press-open"), pawn.IsSteering() && mWasOpenBefore && bOpen && bTrigger
            && bolts > mBoltsBefore && hud->WasKeyMenuIconDrawn() && look == ESOLKeyMenuIconState::Open && cues == 0,
            FString::Printf(TEXT("steering %d; %s; icon drawn %d look %s"), pawn.IsSteering() ? 1 : 0, *pressText,
            hud->WasKeyMenuIconDrawn() ? 1 : 0, lookText));
        pawn.HandleFire(false);
        break;
    case EStep::SteerPressClosed:
        Check(TEXT("e-steer-press-closed"), pawn.IsSteering() && !mWasOpenBefore && !bOpen && bTrigger
            && bolts > mBoltsBefore && hud->WasKeyMenuIconDrawn() && look == ESOLKeyMenuIconState::Idle && cues == 0
            && !interaction->IsKeyMenuIconHovered(), FString::Printf(TEXT("steering %d; %s; icon drawn %d look %s"),
            pawn.IsSteering() ? 1 : 0, *pressText, hud->WasKeyMenuIconDrawn() ? 1 : 0, lookText));
        pawn.HandleFire(false);
        break;
    case EStep::SteerEndOpen:
    case EStep::SteerEndClosed:
        Check(TEXT("e-steer-released"), !pawn.IsSteering() && pawn.IsInteractCursorFree() && bOpen == mWasOpenBefore,
            FString::Printf(TEXT("steering %d, cursor free %d, card %s"), pawn.IsSteering() ? 1 : 0,
            pawn.IsInteractCursorFree() ? 1 : 0, bOpen ? TEXT("open") : TEXT("closed")));
        break;
    case EStep::MapOpen:
        // (j) D18: with the map open no icon, no card, nothing handed over
        Check(TEXT("j-map-hides"), pawn.IsMapOpen() && bOpen && !hud->WasKeyMenuIconDrawn() && !card.bIsValid
            && !rects.Icon.bIsValid && !rects.Card.bIsValid, FString::Printf(TEXT("map %d, card state %s, icon drawn "
            "%d, card drawn %d, handed icon %s"), pawn.IsMapOpen() ? 1 : 0, bOpen ? TEXT("open") : TEXT("closed"),
            hud->WasKeyMenuIconDrawn() ? 1 : 0, card.bIsValid ? 1 : 0, *KeyMenuSmokeRectText(rects.Icon)));
        break;
    case EStep::MapPress:
        // (j) D18: the press at the icon's place neither toggles the card nor fires
        Check(TEXT("j-map-press-nothing"), pawn.IsMapOpen() && mWasOpenBefore && bOpen && cues == 0 && !bTrigger
            && bolts <= mBoltsBefore && interaction->ClassifyKeyMenuPress(pawn.GetFlightCursorPx())
            == ESOLKeyMenuPress::None,
            FString::Printf(TEXT("map %d at the icon's place (%.0f, %.0f); %s"), pawn.IsMapOpen() ? 1 : 0,
            pawn.GetFlightCursorPx().X, pawn.GetFlightCursorPx().Y, *pressText));
        pawn.HandleFire(false);
        break;
    case EStep::MapClose:
    {
        // (j) and (i): the card back as it was left, no draw-in replay, no cue since the map opened
        const int32 mapCues = GetOpenCues() - mCuesBeforeMap;
        const float progress = hud->GetLastCard(ESOLHudCard::KeyMenu).Look.Progress;
        Check(TEXT("j-map-return-as-left"), !pawn.IsMapOpen() && bOpen && KeyMenuSmokeRectsNear(card, mOpenCardRect,
            KEYMENUSMOKE_RECT_TOL_PX) && progress >= 1.0f && mapCues == 0 && hud->WasKeyMenuIconDrawn(),
            FString::Printf(TEXT("map %d, card %s (before the map %s), progress %.2f, open cues since the map +%d"),
            pawn.IsMapOpen() ? 1 : 0, *KeyMenuSmokeRectText(card), *KeyMenuSmokeRectText(mOpenCardRect), progress,
            mapCues));
        break;
    }
    case EStep::MapInfo:
    {
        // (j): an info card over the map clears the map hint lines (reported in px, judged at every size)
        const FBox2D info = KeyMenuSmokeToBox(hud->GetLastCard(ESOLHudCard::Info).Rect);
        const FBox2D hints = hud->GetLastHintsRect();
        const double clearPx = SOLTargetZoom::RectClearancePx(info, hints);
        Check(TEXT("j-map-info-clear-of-hints"), pawn.IsMapOpen() && info.bIsValid && hints.bIsValid && clearPx > 0.0
            && !hud->WasKeyMenuIconDrawn(), FString::Printf(TEXT("clearance %.2f px = %.2f UI px; info %s, hints %s"),
            clearPx, clearPx / s, *KeyMenuSmokeRectText(info), *KeyMenuSmokeRectText(hints)));
        if (mInteraction.IsValid())
        {
            mInteraction->ClearInfo();
        }
        break;
    }
    case EStep::OrbitToggle:
    case EStep::OrbitBack:
    {
        // (g): Alt+O flips the orbit row as drawn, the second press puts it back
        const FString after = KeyMenuSmokeOrbitLabel(hud->GetMenuLayerTexts(), card);
        const FString want = mSettings->AreOrbitLinesShown() ? FString(SOLMenuText::KEY_MENU_ORBITS_ON)
            : FString(SOLMenuText::KEY_MENU_ORBITS_OFF);
        Check(step == EStep::OrbitToggle ? TEXT("g-alt-o-flips") : TEXT("g-alt-o-back"), bOpen
            && !mOrbitLabelBefore.IsEmpty() && !after.IsEmpty() && after != mOrbitLabelBefore && after == want,
            FString::Printf(TEXT("drawn \"%s\" -> \"%s\" (orbit lines now %s)"), *mOrbitLabelBefore, *after,
            mSettings->AreOrbitLinesShown() ? TEXT("on") : TEXT("off")));
        break;
    }
    case EStep::RebindK:
    {
        // (f): Fire on K draws K in the Fire key cell, the card unchanged
        int32 count = 0;
        const FBox2D within = fireEntry != INDEX_NONE ? layout.KeyCells[fireEntry].ExpandBy(FVector2D(
            SOL::KeyMenu::CAP_PAD_PX * s, SOL::KeyMenu::ROW_PX * s)) : FBox2D(ForceInit);
        const FSOLHudTextItem* item = KeyMenuSmokeFindText(hud->GetMenuLayerTexts(), KEYMENUSMOKE_REBIND_KEY, within,
            count);
        const FString key = fireEntry != INDEX_NONE ? hud->GetKeyMenuTexts().Keys[fireEntry] : FString();
        Check(TEXT("f-rebind-fire-k"), mRebindResult == static_cast<int32>(SOLKeyBindings::ERebindResult::Bound)
            && key == KEYMENUSMOKE_REBIND_KEY && item != nullptr && count == 1 && bOpen
            && KeyMenuSmokeRectsNear(card, mOpenCardRect, KEYMENUSMOKE_RECT_TOL_PX),
            FString::Printf(TEXT("rebind result %d, entry %d key \"%s\", drawn in its cell %d time(s), card %s"),
            mRebindResult, fireEntry, *key, count, *KeyMenuSmokeRectText(card)));
        break;
    }
    case EStep::RebindWide:
    {
        // (f) D20: Fire's wide key name shrinks inside its key cell (clip = the cell widened by at most the outline's
        // draw shift on each side); the card, its cells and caps unchanged
        const FString wide = SOLKeyBindings::BindingDisplayName(static_cast<int32>(SOLKeyBindings::EBinding::Fire),
            mSettings->GetAppliedKeys());
        int32 count = 0;
        const FBox2D cell = fireEntry != INDEX_NONE ? layout.KeyCells[fireEntry] : FBox2D(ForceInit);
        const FBox2D within = cell.bIsValid ? cell.ExpandBy(FVector2D(SOL::KeyMenu::CAP_PAD_PX * s,
            SOL::KeyMenu::ROW_PX * s)) : FBox2D(ForceInit);
        const FSOLHudTextItem* item = KeyMenuSmokeFindText(hud->GetMenuLayerTexts(), wide, within, count);
        const FSOLKeyMenuTextFit fit = fireEntry != INDEX_NONE ? layout.KeyFit[fireEntry] : FSOLKeyMenuTextFit();
        const double nativePx = fireEntry != INDEX_NONE ? hud->GetKeyMenuWidths().KeyPx[fireEntry] : 0.0;
        const double drawnPx = item != nullptr ? nativePx * item->Scale : 0.0;
        const FBox2D clip = item != nullptr ? KeyMenuSmokeToBox(item->Clip) : FBox2D(ForceInit);
        const double shiftPx = item != nullptr ? SOLHudShapeMath::TextOutlineShiftPx(item->Scale, true) : 0.0;
        const double clipLeftPx = clip.bIsValid && cell.bIsValid ? cell.Min.X - clip.Min.X : -1.0;
        const double clipRightPx = clip.bIsValid && cell.bIsValid ? clip.Max.X - cell.Max.X : -1.0;
        const double tol = KEYMENUSMOKE_RECT_TOL_PX;
        const bool bClipOnCell = clip.bIsValid && cell.bIsValid && clipLeftPx >= -tol && clipLeftPx <= shiftPx + tol
            && FMath::Abs(clipRightPx - clipLeftPx) <= tol && FMath::Abs(clip.Min.Y - cell.Min.Y) <= tol
            && FMath::Abs(clip.Max.Y - cell.Max.Y) <= tol;
        Check(TEXT("f-wide-key-shrinks"), mRebindResult == static_cast<int32>(SOLKeyBindings::ERebindResult::Bound)
            && item != nullptr && count == 1 && fit.Scale < 1.0f && !fit.bClipped && FMath::IsNearlyEqual(item->Scale,
            s * fit.Scale, SOL::KeyMenu::SMOKE_TEXT_SCALE_TOLERANCE * s)
            && drawnPx <= cell.GetSize().X + KEYMENUSMOKE_FIT_TOL_PX && bClipOnCell && bOpen
            && KeyMenuSmokeRectsNear(card, mOpenCardRect, KEYMENUSMOKE_RECT_TOL_PX), FString::Printf(TEXT("\"%s\" "
            "native %.2f px, fit %.3f, drawn %.2f px in a %.2f px key cell, clip %s on cell %s (widened %.2f / %.2f "
            "px, outline shift up to %.2f), card %s (default %s)"), *wide, nativePx, fit.Scale, drawnPx,
            cell.GetSize().X, *KeyMenuSmokeRectText(clip), *KeyMenuSmokeRectText(cell), clipLeftPx, clipRightPx, shiftPx,
            *KeyMenuSmokeRectText(card), *KeyMenuSmokeRectText(mOpenCardRect)));

        // (f) D20 floor: the column-1 binding's wider key name fits below the floor, so it is drawn at the floor
        // factor from its cell's left edge and clipped to the cell exactly; the card unchanged
        const int32 floorEntry = KeyMenuSmokeEntryOf(SOLKeyBindings::GetDef(static_cast<int32>(
            KEYMENUSMOKE_FLOOR_BINDING)).Id);
        const FString floorText = SOLKeyBindings::BindingDisplayName(static_cast<int32>(KEYMENUSMOKE_FLOOR_BINDING),
            mSettings->GetAppliedKeys());
        int32 floorCount = 0;
        const FBox2D floorCell = floorEntry != INDEX_NONE ? layout.KeyCells[floorEntry] : FBox2D(ForceInit);
        const FSOLHudTextItem* floorItem = KeyMenuSmokeFindText(hud->GetMenuLayerTexts(), floorText,
            floorCell.bIsValid ? floorCell.ExpandBy(FVector2D(SOL::KeyMenu::CAP_PAD_PX * s, SOL::KeyMenu::ROW_PX * s))
            : FBox2D(ForceInit), floorCount);
        const FSOLKeyMenuTextFit floorFit = floorEntry != INDEX_NONE ? layout.KeyFit[floorEntry]
            : FSOLKeyMenuTextFit();
        const double floorNativePx = floorEntry != INDEX_NONE ? hud->GetKeyMenuWidths().KeyPx[floorEntry] : 0.0;
        const double floorCellNativePx = floorCell.bIsValid ? floorCell.GetSize().X / s : 0.0;
        const double plainFit = floorNativePx > 0.0 ? floorCellNativePx / floorNativePx : 0.0;
        // The floor factor at this size: a text that cannot fit at all is drawn at exactly the floor
        const double floorFactor = SOLKeyMenu::FitTextToCell(1.0e6f, 0.0f, hud->GetKeyMenuWidths().KeyFontPx).Scale;
        const FBox2D floorClip = floorItem != nullptr ? KeyMenuSmokeToBox(floorItem->Clip) : FBox2D(ForceInit);
        Check(TEXT("f-floor-key-clips"), mFloorRebindResult == static_cast<int32>(SOLKeyBindings::ERebindResult::Bound)
            && floorItem != nullptr && floorCount == 1 && floorFit.bClipped
            && FMath::IsNearlyEqual(floorItem->Scale, s * floorFit.Scale, SOL::KeyMenu::SMOKE_TEXT_SCALE_TOLERANCE * s)
            && floorNativePx * floorItem->Scale > floorCell.GetSize().X && KeyMenuSmokeRectsNear(floorClip, floorCell,
            tol) && FMath::Abs(floorItem->Position.X - floorCell.Min.X) <= tol && bOpen
            && KeyMenuSmokeRectsNear(card, mOpenCardRect, KEYMENUSMOKE_RECT_TOL_PX), FString::Printf(TEXT("entry %d "
            "\"%s\" native %.2f px in a %.2f UI px cell: plain fit %.3f, floor %.3f, drawn at %.3f%s (%.2f px wide), "
            "text x %.2f, clip %s, cell %s, card %s"), floorEntry, *floorText, floorNativePx, floorCellNativePx,
            plainFit, floorFactor, floorFit.Scale, floorFit.bClipped ? TEXT(" CLIPPED") : TEXT(" not clipped"),
            floorItem != nullptr ? floorNativePx * floorItem->Scale : 0.0,
            floorItem != nullptr ? floorItem->Position.X : 0.0f, *KeyMenuSmokeRectText(floorClip),
            *KeyMenuSmokeRectText(floorCell), *KeyMenuSmokeRectText(card)));
        break;
    }
    case EStep::RebindRestore:
    {
        // (f): every applied key back at its default and Fire's default key drawn once in its cell, the card unchanged
        const TArray<FString> defaults = SOLKeyBindings::DefaultKeys();
        const FString want = SOLKeyBindings::BindingDisplayName(static_cast<int32>(SOLKeyBindings::EBinding::Fire),
            defaults);
        int32 count = 0;
        const FBox2D within = fireEntry != INDEX_NONE ? layout.KeyCells[fireEntry].ExpandBy(FVector2D(
            SOL::KeyMenu::CAP_PAD_PX * s, SOL::KeyMenu::ROW_PX * s)) : FBox2D(ForceInit);
        KeyMenuSmokeFindText(hud->GetMenuLayerTexts(), want, within, count);
        const bool bDefaults = mSettings->GetAppliedKeys() == defaults;
        mIsRebound = !bDefaults;
        Check(TEXT("f-keys-restored"), bDefaults && count == 1 && KeyMenuSmokeRectsNear(card, mOpenCardRect,
            KEYMENUSMOKE_RECT_TOL_PX), FString::Printf(TEXT("applied keys at the defaults %d, Fire draws \"%s\" %d "
            "time(s)"), bDefaults ? 1 : 0, *want, count));
        break;
    }
    case EStep::Overlap:
    {
        // (h) D17: reported in px, not judged (negative = overlap depth); the inputs must exist so the report is real
        const double pad = SOL::Hologram::HUD_PANEL_PADDING_PX * s;
        const FBox2D topBlock = hud->GetLastTopBlockRect();
        const FBox2D notice = hud->GetLastControlsNoticeRect();
        const FBox2D topPanel = topBlock.bIsValid ? topBlock.ExpandBy(pad) : FBox2D(ForceInit);
        const FBox2D noticePanel = notice.bIsValid ? notice.ExpandBy(pad) : FBox2D(ForceInit);
        const double ringRadiusPx = pawn.GetStickRadiusPixels();
        const FVector2D centre(0.5 * view.X, 0.5 * view.Y);
        const double topClearPx = SOLTargetZoom::RectClearancePx(card, topPanel);
        const double noticeClearPx = SOLTargetZoom::RectClearancePx(card, noticePanel);
        const double ringClearPx = KeyMenuSmokeRingClearancePx(card, centre, ringRadiusPx);
        Check(TEXT("h-overlap-report-inputs"), bOpen && card.bIsValid && topBlock.bIsValid && notice.bIsValid
            && ringRadiusPx > 0.0, FString::Printf(TEXT("card %s, top block panel %s, notice panel %s, ring r %.1f px "
            "at (%.0f, %.0f)"), *KeyMenuSmokeRectText(card), *KeyMenuSmokeRectText(topPanel),
            *KeyMenuSmokeRectText(noticePanel), ringRadiusPx, centre.X, centre.Y));
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu OVERLAP %dx%d top-centre block: %.2f px = %.2f UI px (%s)"), view.X,
            view.Y, topClearPx, topClearPx / s, topClearPx < 0.0 ? TEXT("OVERLAPS") : TEXT("clear"));
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu OVERLAP %dx%d steering ring: %.2f px = %.2f UI px (%s)"), view.X,
            view.Y, ringClearPx, ringClearPx / s, ringClearPx < 0.0 ? TEXT("CROSSES") : TEXT("clear"));
        UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu OVERLAP %dx%d controls notice: %.2f px = %.2f UI px (%s)"), view.X,
            view.Y, noticeClearPx, noticeClearPx / s, noticeClearPx < 0.0 ? TEXT("OVERLAPS") : TEXT("clear"));
        break;
    }
    case EStep::PressClose:
        Check(TEXT("d-press-icon-closes"), mWasOpenBefore && !bOpen && mWasIconHovered && cues == 0 && !bTrigger,
            pressText);
        break;
    case EStep::ShowHudOff:
    {
        // (k): no DrawHUD from the next frame on: the rects go stale, no hover, the shape layers stop painting
        const uint64 menuFrame = hud->GetMenuLayerBatchFrame();
        Check(TEXT("k-showhud-hidden"), !hud->bShowHUD && !bRectsFresh && !interaction->IsKeyMenuIconHovered()
            && GFrameCounter - menuFrame > 1, FString::Printf(TEXT("showhud %d, rects fresh %d, hovered %d, frames "
            "since the menu layer was filled %llu"), hud->bShowHUD ? 1 : 0, bRectsFresh ? 1 : 0,
            interaction->IsKeyMenuIconHovered() ? 1 : 0, GFrameCounter - menuFrame));
        break;
    }
    case EStep::ShowHudPress:
    case EStep::SettingPress:
        // (k): the press at the icon's place does not reach the card (it fires instead)
        Check(step == EStep::ShowHudPress ? TEXT("k-showhud-press-nothing") : TEXT("k-setting-press-nothing"),
            !mWasOpenBefore && !bOpen && !mWasIconHovered && cues == 0 && bTrigger
            && interaction->ClassifyKeyMenuPress(pawn.GetFlightCursorPx()) == ESOLKeyMenuPress::None, pressText);
        pawn.HandleFire(false);
        if (step == EStep::ShowHudPress && mIsHudHiddenBySmoke && mHud.IsValid())
        {
            mHud->ShowHUD();
            mIsHudHiddenBySmoke = false;
        }
        if (step == EStep::SettingPress && mHasPendingSettings)
        {
            mSettings->RevertPending();
            mHasPendingSettings = false;
        }
        break;
    case EStep::ShowHudOn:
    case EStep::SettingShown:
        Check(step == EStep::ShowHudOn ? TEXT("k-showhud-back") : TEXT("k-setting-back"), hud->bShowHUD
            && hud->WasKeyMenuIconDrawn() && bRectsFresh && rects.Icon.bIsValid, FString::Printf(TEXT("showhud %d, "
            "icon drawn %d, rects fresh %d"), hud->bShowHUD ? 1 : 0, hud->WasKeyMenuIconDrawn() ? 1 : 0,
            bRectsFresh ? 1 : 0));
        break;
    case EStep::SettingHidden:
        Check(TEXT("k-setting-hidden"), !hud->WasKeyMenuIconDrawn() && !rects.Icon.bIsValid
            && !interaction->IsKeyMenuIconHovered() && !hud->WasFlightHudDrawn(), FString::Printf(TEXT("flight HUD "
            "drawn %d, icon drawn %d, handed icon %s, hovered %d"), hud->WasFlightHudDrawn() ? 1 : 0,
            hud->WasKeyMenuIconDrawn() ? 1 : 0, *KeyMenuSmokeRectText(rects.Icon),
            interaction->IsKeyMenuIconHovered() ? 1 : 0));
        break;
    case EStep::TargetInfo:
        Check(TEXT("m-target-and-info"), mTarget.IsValid() && mTargeting.IsValid()
            && interaction->GetInfoObject() == mTarget && hud->GetLastCard(ESOLHudCard::Target).bDrawn
            && hud->GetLastCard(ESOLHudCard::Info).bDrawn, FString::Printf(TEXT("dropped target %d, info object %d, "
            "TARGET card %d, info card %d"), mTarget.Index, interaction->GetInfoObject().Index,
            hud->GetLastCard(ESOLHudCard::Target).bDrawn ? 1 : 0, hud->GetLastCard(ESOLHudCard::Info).bDrawn ? 1 : 0));
        break;
    case EStep::KeyOpenAgain:
        // (i) D19: exactly one open cue for this open (the info card's cue came in TargetInfo, before mCuesBefore)
        Check(TEXT("m-key-card-open"), !mWasOpenBefore && bOpen && mWasIconHovered && card.bIsValid && cues == 1,
            pressText);
        break;
    case EStep::InfoUnderTarget:
    {
        // (l) D8: the info card rect 8 UI px (within 1 px) under the TARGET card rect
        const FBox2D info = KeyMenuSmokeToBox(hud->GetLastCard(ESOLHudCard::Info).Rect);
        const FBox2D target = KeyMenuSmokeToBox(hud->GetLastCard(ESOLHudCard::Target).Rect);
        const double gapPx = info.bIsValid && target.bIsValid ? info.Min.Y - target.Max.Y : 0.0;
        Check(TEXT("l-info-under-target"), info.bIsValid && target.bIsValid
            && FMath::Abs(gapPx - KEYMENUSMOKE_INFO_GAP_UI_PX * s) <= KEYMENUSMOKE_INFO_GAP_TOL_PX,
            FString::Printf(TEXT("gap %.2f px = %.3f UI px; info %s, TARGET %s"), gapPx, gapPx / s,
            *KeyMenuSmokeRectText(info), *KeyMenuSmokeRectText(target)));
        break;
    }
    case EStep::RadialOpen:
    {
        // (m): radial, info, TARGET and key cards all open in the judged frame; nothing dropped, shapes under 448
        const FSOLHudShapeBatch* batch = hud->GetMenuLayerBatch();
        const FSOLHudTextList* texts = hud->GetMenuLayerTexts();
        const int32 shapes = hud->GetLastMenuShapeCount();
        const int32 lines = texts != nullptr ? texts->Num() : -1;
        const int32 droppedShapes = batch != nullptr ? batch->GetDroppedCount() : -1;
        const int32 droppedTexts = texts != nullptr ? texts->GetDroppedCount() : -1;
        const bool bAll = interaction->IsRadialOpen() && hud->GetLastRadialSectorCount() > 0 && card.bIsValid
            && hud->GetLastCard(ESOLHudCard::Info).bDrawn && hud->GetLastCard(ESOLHudCard::Target).bDrawn;
        Check(TEXT("m-all-open-nothing-dropped"), bAll && droppedShapes == 0 && droppedTexts == 0
            && shapes <= KEYMENUSMOKE_MAX_MENU_SHAPES, FString::Printf(TEXT("radial %d (%d sectors), key card %d, info "
            "%d, TARGET %d; menu layer %d shapes (fail above %d), %d texts (of %d), dropped %d shapes %d texts"),
            interaction->IsRadialOpen() ? 1 : 0, hud->GetLastRadialSectorCount(), card.bIsValid ? 1 : 0,
            hud->GetLastCard(ESOLHudCard::Info).bDrawn ? 1 : 0, hud->GetLastCard(ESOLHudCard::Target).bDrawn ? 1 : 0,
            shapes, KEYMENUSMOKE_MAX_MENU_SHAPES, lines, SOL::HoloMenu::MENU_LAYER_MAX_TEXTS, droppedShapes,
            droppedTexts));

        // Cancel: the release in the radial's centre
        pawn.HandleFlightCursorMoved(interaction->GetRadial().CenterPx);
        mInteraction->MovePointer(pawn.GetFlightCursorPx());
        pawn.HandleFire(false);
        break;
    }
    case EStep::RadialCancel:
        Check(TEXT("m-radial-cancelled"), !interaction->IsRadialOpen() && !bTrigger, FString::Printf(TEXT("radial %d, "
            "trigger %s"), interaction->IsRadialOpen() ? 1 : 0, bTrigger ? TEXT("HELD") : TEXT("released")));
        if (mTargeting.IsValid())
        {
            mTargeting->ClearTarget();
        }
        mInteraction->ClearInfo();
        mHud->SetKeyMenuOpenForVerification(false);
        break;
    case EStep::Lock:
    {
        // (a) with the surface-lock line: the icon follows the taller date card exactly
        const FBox2D want = SOLKeyMenu::IconRect(date, s);
        const double dateDeltaPx = date.Max.Y - mPlainDateBottomPx;
        const double iconDeltaPx = icon.Min.Y - mPlainIconTopPx;
        Check(TEXT("a-icon-rect-surface-lock"), hud->WasKeyMenuIconDrawn() && KeyMenuSmokeRectsNear(icon, want,
            KEYMENUSMOKE_RECT_TOL_PX) && hud->GetLastSurfaceLockLine() != ASOLFlightHud::ESOLSurfaceLockHudLine::None
            && dateDeltaPx > 0.0 && FMath::Abs(iconDeltaPx - dateDeltaPx) <= KEYMENUSMOKE_RECT_TOL_PX,
            FString::Printf(TEXT("surface-lock line %d; drawn %s, IconRect(date %s) %s; date bottom +%.2f px = %.2f UI "
            "px, icon +%.2f px"), static_cast<int32>(hud->GetLastSurfaceLockLine()), *KeyMenuSmokeRectText(icon),
            *KeyMenuSmokeRectText(date), *KeyMenuSmokeRectText(want), dateDeltaPx, dateDeltaPx / s, iconDeltaPx));
        break;
    }
    default:
        break;
    }
}

//////////////////////////////////////////////////////////////////////////
// Logs one check and counts it
void FSOLKeyMenuSmoke::Check(const TCHAR* label, const bool bPassed, const FString& detail)
{
    const FKeyMenuSmokeSize& size = KEYMENUSMOKE_SIZES[FMath::Min(mSize, KEYMENUSMOKE_SIZE_COUNT - 1)];
    mChecksPassed += bPassed ? 1 : 0;
    mChecksFailed += bPassed ? 0 : 1;
    UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu CHECK %s@%dx%d %s: %s"), label, size.WidthPx, size.HeightPx,
        bPassed ? TEXT("PASS") : TEXT("FAIL"), *detail);
}

//////////////////////////////////////////////////////////////////////////
// Logs the verdict line, restores the script's changes and quits
void FSOLKeyMenuSmoke::Finish(ASOLShipPawn& pawn)
{
    // (m) over the whole run: the menu layer's peaks, nothing ever dropped
    Check(TEXT("m-menu-layer-peak"), mDroppedShapes == 0 && mDroppedTexts == 0
        && mPeakShapes <= KEYMENUSMOKE_MAX_MENU_SHAPES, FString::Printf(TEXT("peak %d shapes (fail above %d), %d "
        "texts (of %d); dropped over the run %d shapes, %d texts"), mPeakShapes, KEYMENUSMOKE_MAX_MENU_SHAPES,
        mPeakTexts, SOL::HoloMenu::MENU_LAYER_MAX_TEXTS, mDroppedShapes, mDroppedTexts));

    // Put back what is still changed (all of it after a run timeout), then the pawn's held inputs and the map. The
    // window size and r.SetRes are left as the last size: the process quits next (a -game run)
    RestoreScriptState(true);
    mIsFinished = true;
    pawn.HandleFire(false);
    pawn.HandleSteerHold(false);
    if (pawn.IsMapOpen())
    {
        pawn.HandleCloseMap();
    }
    pawn.SetFlightCursorScripted(false);
    const int32 total = mChecksPassed + mChecksFailed;
    const int32 expected = KEYMENUSMOKE_RUN_CHECKS + KEYMENUSMOKE_SIZE_COUNT * KEYMENUSMOKE_CHECKS_PER_SIZE;
    UE_LOG(LogSOL, Log, TEXT("SmokeKeyMenu: done, %d passed, %d failed (%d/%d checks passed, %d expected)"),
        mChecksPassed, mChecksFailed, mChecksPassed, total, expected);
    UKismetSystemLibrary::QuitGame(pawn.GetWorld(), nullptr, EQuitPreference::Quit, false);
}

#endif
