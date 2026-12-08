/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Interaction/SOLObjectRef.h"

class APlayerController;
class ASOLFlightHud;
class ASOLShipPawn;
class USOLBodyRegistrySubsystem;
class USOLCombatSubsystem;
class USOLHoloMenuSubsystem;
class USOLInteractionSubsystem;
class USOLSettingsSubsystem;
class USOLShipSubsystem;
class USOLTargetingSubsystem;

/**
 * Verification-only smoke of the HUD key menu (-SOLSmokeKeyMenu, SDD 61 section 9, part 61e). One run walks the same
 * script at 1280x720, 1920x1080, 2560x1440 and 3840x2160 (r.SetRes, windowed, the window size limit lifted), with the
 * scripted flight cursor and REAL Fire presses through the pawn's HandleFire (never a bus command): the icon is
 * IconRect(the drawn date card) with and without the surface-lock line and clear of the date card; the drawn card
 * matches the layout computed from the HUD's cached widths and from widths measured by the smoke itself (Slate font
 * service, within 1 UI px), lies within a band around the 461 x 173 UI px mockup (SOL::KeyMenu::SMOKE_CARD_*) and
 * clears the speed card; hover lights the icon; a press on the icon opens and closes the card (IsKeyMenuOpen flips, the
 * rects are handed over), a press inside the open card fires no bolt, a press outside fires and leaves the card alone;
 * while steering a press fires and the card keeps its state, the icon still drawn (open or idle look, D15); the map
 * hides the icon and card, a press there neither toggles the card nor fires and the card comes back as left (D18), an
 * info card over the map clears the map hint lines; with the HUD hidden (showhud, no DrawHUD, and the "Show flight
 * HUD" setting) nothing is drawn and a press at the icon's place does not reach the card; Alt+O flips the drawn orbit
 * row; Fire rebound to K draws K, a wide key name on Fire is shrunk inside its key cell and a wider one on a column-1
 * action is clipped to its cell at the floor, the card unchanged (D20), then the defaults are back; the open cue count
 * rises by exactly one per open and not on close, hover or the return from the map (D19); the info card is 8 UI px
 * under the TARGET card; with the radial menu, the info, TARGET and key cards open nothing is dropped and the
 * menu layer's peak counts are logged (fail above 448 shapes). The overlaps of the open card with the top-centre
 * autopilot block, the steering ring and the "controls changed" notice are reported in px, not judged (D17).
 * Screenshots (closed, open, info under TARGET) at 1920x1080 and 3840x2160 go to Saved/KeyMenuSmoke and are kept. One
 * "SmokeKeyMenu CHECK" line per check, a "SmokeKeyMenu TIMEOUT" warning per step or run timeout, a "SmokeKeyMenu:
 * done" verdict line (with the expected check count), then quit. The "Show flight HUD" setting is changed only as a
 * pending value and reverted; the rebinds and Alt+O are applied and put back (the default keys, the orbit lines as
 * found at the start), also after a run timeout or an unfinished teardown; the run uses the smoke settings slot.
 */
class SOLTEST_API FSOLKeyMenuSmoke
{
public:

    // Puts back what the script changed if it is torn down unfinished (world-scoped state only while its world lives)
    ~FSOLKeyMenuSmoke();

    // Caches the controller, HUD and subsystems, scripts the flight cursor and starts the first step
    void Start(ASOLShipPawn& pawn);

    // Runs one frame of the script from the pawn's tick; true once the verdict is logged and the quit requested
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // The script's steps for one size, in order (Setup only before the first size)
    enum class EStep : uint8
    {
        Setup,              // Sunward of Earth, at rest, facing it
        View,               // r.SetRes to the size until the viewport has it
        Park,               // Cursor away, card closed: the icon as drawn, idle, clear of the date card
        ShotClosed,         // Screenshot with the card closed (1920x1080, 3840x2160)
        Hover,              // Cursor on the icon: hover look, no cue
        PressOpen,          // Real press on the icon: the card opens, one cue, rects handed over
        CardSize,           // Drawn card vs the layout from this size's widths; clear of the speed card
        ShotOpen,           // Screenshot with the card open
        CardCursor,         // Cursor into the card
        PressInCard,        // Real press in the card: swallowed, no bolt
        OutsideCursor,      // Cursor away from the icon, the card and the overlay icons
        PressOutside,       // Real press outside: fires, the card stays open
        SteerOpen,          // Steer hold on, cursor in the card
        SteerPressOpen,     // Real press while steering: fires, still open, open look drawn
        SteerEndOpen,       // Steer hold off
        MapOpen,            // Map open: no icon, no card, no rects
        MapPress,           // Real press at the icon's place: nothing
        MapClose,           // Map closed: the card back as left, no cue
        MapInfo,            // Map open again with an info card: clear of the map hint lines
        MapInfoClose,       // Map closed, info cleared
        OrbitToggle,        // Alt+O: the drawn orbit row flips
        OrbitBack,          // Alt+O again: back as before
        RebindK,            // Fire rebound to K: the Fire entry draws K
        RebindWide,         // Fire on a wide key name (shrunk in its cell), a column-1 action on a wider one (clipped
                            // at the floor), the card unchanged
        RebindRestore,      // The default keys back
        Overlap,            // Autopilot (top block) and the controls notice shown: overlaps reported
        OverlapEnd,         // Autopilot off, notice off, back to the standoff
        IconCursor,         // Cursor on the icon
        PressClose,         // Real press on the icon: the card closes, no cue
        SteerClosed,        // Steer hold on, cursor on the icon
        SteerPressClosed,   // Real press while steering: fires, still closed, idle look drawn
        SteerEndClosed,     // Steer hold off
        ShowHudOff,         // showhud off (no DrawHUD), cursor on the icon: stale rects, no hover
        ShowHudPress,       // Real press at the icon's place: the card untouched
        ShowHudOn,          // showhud on: the icon back
        SettingHidden,      // "Show flight HUD" off (pending): no icon, no rects
        SettingPress,       // Real press at the icon's place: the card untouched
        SettingShown,       // The setting reverted: the icon back
        Drop,               // A target dropped ahead
        TargetInfo,         // Target selected, its info card, cursor on the icon
        KeyOpenAgain,       // Real press on the icon: the card opens
        InfoUnderTarget,    // The info card 8 UI px under the TARGET card; screenshot
        RadialCursor,       // Cursor on Earth's icon (the same 11-action radial at every size)
        RadialOpen,         // Press held: the radial menu with the info, TARGET and key cards, nothing dropped
        RadialCancel,       // Release in the centre; target, info and card cleared
        Lock,               // Near Earth's surface: the surface-lock line, the icon follows the date card
        LockBack,           // Back to the standoff
        Count
    };

    // Starts a step: its action and its before-values
    void EnterStep(EStep step, ASOLShipPawn& pawn);

    // Ends a step: its checks (and the presses it holds released)
    void ExitStep(EStep step, ASOLShipPawn& pawn);

    // Returns whether the step's wait is over (time, frames, or its condition)
    bool IsStepDone(EStep step, ASOLShipPawn& pawn) const;

    // Moves the ship sunward of Earth (altitude above the surface), at rest in Earth's frame, facing Earth
    void PlaceNearEarth(double altitudeM) const;

    // Records the menu layer's counts of the last frame into the peaks
    void TrackMenuLayer();

    // Returns the open cue requests so far (-1 without the hologram menu subsystem)
    int32 GetOpenCues() const;

    // Returns the live bolt count (-1 without the combat subsystem)
    int32 GetBolts() const;

    // Returns the drawn key card rect of the last frame (invalid when not drawn)
    FBox2D GetDrawnCard() const;

    // Requests a window screenshot with the UI into Saved/KeyMenuSmoke (only at the sizes that keep them)
    void TakeShot(const TCHAR* name) const;

    // Logs one check and counts it
    void Check(const TCHAR* label, bool bPassed, const FString& detail);

    // Logs the verdict line, restores the script's changes and quits
    void Finish(ASOLShipPawn& pawn);

    // Puts back what the script changed and has not put back yet: settings and orbit lines always, the HUD, autopilot,
    // target, info and card state only when bWorldAlive
    void RestoreScriptState(bool bWorldAlive);

    TWeakObjectPtr<APlayerController> mController;
    TWeakObjectPtr<ASOLFlightHud> mHud;
    TWeakObjectPtr<USOLInteractionSubsystem> mInteraction;
    TWeakObjectPtr<USOLSettingsSubsystem> mSettings;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<USOLCombatSubsystem> mCombat;
    TWeakObjectPtr<USOLTargetingSubsystem> mTargeting;
    TWeakObjectPtr<USOLHoloMenuSubsystem> mHolo;
    TWeakObjectPtr<USOLBodyRegistrySubsystem> mRegistry;

    EStep mStep = EStep::Setup;
    int32 mSize = 0;                        // Index into the sizes table
    double mStepTimeS = 0.0;
    int32 mStepFrames = 0;
    double mTotalTimeS = 0.0;
    int32 mViewMatchFrames = 0;             // View: frames since the viewport reached the size
    int32 mEarth = INDEX_NONE;
    int32 mSun = INDEX_NONE;

    // Before-values of the current step
    int32 mCuesBefore = 0;
    int32 mBoltsBefore = 0;
    bool mWasOpenBefore = false;
    bool mWasIconHovered = false;           // The icon was hovered (pawn tick) when the press came
    bool mWasCardHovered = false;           // The card was hovered (pawn tick) when the press came
    FVector2D mIconCenterPx = FVector2D::ZeroVector;
    int32 mCuesBeforeMap = 0;               // Open cues before the map opened (D19: +0 on the return)
    FBox2D mOpenCardRect = FBox2D(ForceInit);       // The drawn card at this size before the map and the rebinds
    double mPlainDateBottomPx = 0.0;        // Date card bottom without the surface-lock line (this size)
    double mPlainIconTopPx = 0.0;           // Icon top without the surface-lock line (this size)
    FString mOrbitLabelBefore;              // The drawn orbit row label before Alt+O
    int32 mRebindResult = -1;               // SOLKeyBindings::ERebindResult of the last rebind
    int32 mFloorRebindResult = -1;          // ... of the floor binding's rebind (RebindWide)
    FSOLObjectRef mTarget;                  // The dropped target (this size)
    FSOLObjectRef mRadialObject;            // The object the radial menu is opened on (Earth)
    FVector2D mRadialPx = FVector2D::ZeroVector;

    // Menu layer counts (D12 budgets)
    int32 mPeakShapes = 0;
    int32 mPeakTexts = 0;
    int32 mSizePeakShapes = 0;
    int32 mSizePeakTexts = 0;
    int32 mDroppedShapes = 0;               // Dropped over the whole run (per-frame counts summed)
    int32 mDroppedTexts = 0;

    bool mIsRebound = false;                // Keys not at the defaults (restored at teardown)
    bool mHasPendingSettings = false;       // Pending settings changed (reverted at teardown)
    bool mIsHudHiddenBySmoke = false;       // showhud turned off by the script (turned back at teardown)
    bool mIsNoticeShownBySmoke = false;     // The controls notice shown by the script (ended at teardown)
    bool mIsAutopilotBySmoke = false;       // The Move To autopilot engaged by the script (disengaged at teardown)
    bool mHasOrbitStart = false;            // The orbit lines' state at the start is known
    bool mOrbitShownAtStart = false;        // ... and was on (put back at teardown)
    bool mIsFinished = false;
    int32 mChecksPassed = 0;
    int32 mChecksFailed = 0;
};

#endif
