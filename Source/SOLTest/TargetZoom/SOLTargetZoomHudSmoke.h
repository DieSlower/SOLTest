/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16Color.h"
#include "UObject/StrongObjectPtr.h"

class ASOLFlightHud;
class ASOLShipPawn;
class ASOLTargetZoomCapture;
class USOLBodyRegistrySubsystem;
class USOLCombatSubsystem;
class USOLInteractionSubsystem;
class USOLJumpSubsystem;
class USOLMenuSubsystem;
class USOLSettingsSubsystem;
class USOLShipSubsystem;
class USOLTargetingSubsystem;

/**
 * Verification-only smoke of the target zoom's HUD panel (-SOLSmokeTargetZoom -SOLZoomHud, SDD 56 4.2 and 4.10, part
 * 56g). Runs the real HUD and capture actor at the window's resolution: no panel without a target; on selecting Earth
 * the panel rect equals SOLTargetZoom::PanelRect (and the SDD table at 1280x720, 1920x1080, 2560x1440, 3840x2160 and
 * 1600x900), on whole pixels with the capture's side, the frame's card rect equals it, the frame draws alone until a
 * capture of the target exists, then the picture (opacity = the frame's fill fade), the 0.2 s draw-in, no backing
 * behind the opaque picture; the panel stands one gap above the radar's avoid box (as drawn, equal to
 * SOLRadar::ScreenLayout) at the automatic UI scale (height / 720, SDD 8 Amendment 4); the picture on screen (a UI
 * screenshot) against the display read-back of the same composite (a copy of the panel MID with OutputLinear 0, no
 * capture in between); a switch to the Moon replays the draw-in and shows the Moon's picture on the switch frame,
 * never the Earth's; on clearing, the picture fades out with the frame over 0.2 s, and nothing stale shows after; a
 * re-select during the draw-out keeps the picture (no pop); absent on the map, in the pause menu, with the HUD hidden
 * and in the jump warp, and back after each (after the warp, which clears the target, once reselected); last (part
 * 56g-2b), with a dropped target's five-line info card open, the panel's clearance to the speed, target and info
 * cards, the radar box and the reticle from the rects the HUD drew (none overlapped, the info card at least 2 UI px
 * clear, each logged). One CHECK line per check, a SUMMARY line, then quit. Settings are changed only as pending
 * values and reverted, never applied. A -ResX / -ResY larger than the desktop is set past it (the window size limit
 * lifted, as the profile smokes do).
 */
class SOLTEST_API FSOLTargetZoomHudSmoke
{
public:

    // Out of line, like the destructor
    FSOLTargetZoomHudSmoke();

    // Unbinds the screenshot delegate and restores the overrides if the script is torn down before it finished
    ~FSOLTargetZoomHudSmoke();

    // Remembers the world (the set-up runs on the first update, once the HUD and the capture actor exist)
    void Start(ASOLShipPawn& pawn);

    // Runs from the pawn's tick (before the capture actor's tick and the HUD draw); true once the SUMMARY is logged
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:

    // The script's steps, in order
    enum class EStep : uint8
    {
        Settle, NoTarget, Select, Compare, Switch, Clear, Reselect, RedrawIn, MapOpen, MapClosed, MenuOpen,
        MenuClosed, HudHidden, HudShown, Warp, WarpEnd, WarpReselect, Layout, Done
    };

    // Caches the HUD, the capture actor and the subsystems, teleports sunward of Earth and pins the capture preset
    void SetUp(ASOLShipPawn& pawn);

    // Returns whether the current step ran at least a number of frames and of real seconds
    bool IsStepLongEnough(int32 frames, double seconds) const;

    // Starts a step: the step's action and its counters
    void EnterStep(EStep step, ASOLShipPawn& pawn);

    // One frame of the select step: the first live frame, the picture's arrival, the draw-in time, the layout checks
    bool RunSelect();

    // One frame of the on-screen comparison: request a UI screenshot, then compare it to the read-back; true when done
    bool RunCompare();

    // One frame of the switch step (Earth to the Moon while open): the draw-in replays, the Moon's picture on the
    // switch frame, never the Earth's after it; true when done
    bool RunSwitch();

    // One frame of the clear step: the picture fades out with the frame over 0.2 s, nothing after; true when done
    bool RunClear();

    // One frame of the reselect step (from closed): the first live frame has no picture (nothing stale); true when done
    bool RunReselect();

    // One frame of the re-select during the draw-out: clear, re-select the same target a few frames in; the draw-out
    // reverses and the picture never drops out; true when done
    bool RunRedrawIn();

    // One frame of the layout step: with a dropped target's five-line info card open, the panel clears every HUD card,
    // the radar box and the reticle (clearances from the rects the HUD drew), then the optional screenshot; true when
    // done
    bool RunLayout();

    // Whether the capture's render targets hold a body's capture
    bool IsHeldBody(int32 bodyIndex) const;

    // Checks the panel is absent this frame (not drawn, nothing painted, the capture released); label names the state
    void CheckAbsent(const TCHAR* label);

    // Checks the panel is back with its picture after a hidden state; label names the state
    void CheckBack(const TCHAR* label);

    // Receives the UI screenshot (bound only while the comparison waits for it)
    void OnScreenshot(int32 width, int32 height, const TArray<FColor>& bitmap);

    // Logs one check and counts it
    void Check(bool bPassed, const FString& label, const FString& detail);

    // Logs the SUMMARY line, restores the overrides and quits
    void Finish(ASOLShipPawn& pawn);

    TWeakObjectPtr<UWorld> mWorld;
    TWeakObjectPtr<ASOLFlightHud> mHud;
    TWeakObjectPtr<ASOLTargetZoomCapture> mCapture;
    TWeakObjectPtr<USOLBodyRegistrySubsystem> mRegistry;
    TWeakObjectPtr<USOLTargetingSubsystem> mTargeting;
    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<USOLSettingsSubsystem> mSettings;
    TWeakObjectPtr<USOLMenuSubsystem> mMenu;
    TWeakObjectPtr<USOLInteractionSubsystem> mInteraction;
    TWeakObjectPtr<USOLJumpSubsystem> mJump;
    TWeakObjectPtr<USOLCombatSubsystem> mCombat;
    TStrongObjectPtr<UTextureRenderTarget2D> mReadTarget;       // The composite drawn by the smoke (FP16)
    TStrongObjectPtr<UMaterialInstanceDynamic> mReadMaterial;   // A copy of the panel MID, OutputLinear 0

    EStep mStep = EStep::Settle;
    bool mIsViewApplied = false;            // The -ResX / -ResY view was set past the desktop size (or not asked for)
    int32 mStepFrame = 0;
    double mStepStartS = 0.0;
    int32 mEarth = INDEX_NONE;
    int32 mMoon = INDEX_NONE;
    int32 mFirstLiveFrame = INDEX_NONE;     // Select: step frame of the first live HUD frame
    int32 mFirstPictureFrame = INDEX_NONE;  // Select: step frame of the first picture
    double mFirstLiveS = 0.0;
    double mOpenS = -1.0;                   // Select: real time the frame reached Open (-1: not yet)
    double mCloseS = -1.0;                  // Clear: real time the frame went (-1: not yet)
    bool mWasFirstFrameAlone = false;       // Select: the first live frame drew the frame without a picture
    bool mWasPaintedAfterPicture = false;   // Select: the shape layer painted the picture after it was set
    double mCostSumMs = 0.0;                // Select: DrawTargetZoom time over the open frames
    double mCostMaxMs = 0.0;
    int32 mCostFrames = 0;
    bool mWasPictureAfterClear = false;     // Clear: a picture was drawn after the frame closed
    bool mWasClearFadeWrong = false;        // Clear: a draw-out frame without the picture or off the fill fade
    int32 mClearFadeFrames = 0;             // Clear: draw-out frames with the picture below full opacity
    bool mWasWrongPicture = false;          // Switch / clear / redraw: a picture of another target than selected
    bool mWasSwitchChecked = false;         // Switch: the switch frame was judged
    double mSwitchS = -1.0;                 // Switch / redraw: real time of the selection
    float mProgressBefore = -1.0f;          // Redraw: the frame's progress on the last draw-out frame before
    bool mIsRedrawSelected = false;         // Redraw: the target was re-selected
    bool mWasRedrawDropout = false;         // Redraw: a visible frame without the picture after the re-select
    bool mIsLayoutJudged = false;           // Layout: the clearances were checked (the screenshot may follow)
    int32 mLayoutJudgedFrame = 0;           // Layout: step frame of that check
    int32 mCompareTries = 0;                // Compare: screenshots retried because a capture came in between
    bool mIsShotRequested = false;          // Compare: a UI screenshot was requested
    bool mHasShot = false;                  // Compare: the screenshot arrived
    int32 mShotWidth = 0;
    int32 mShotHeight = 0;
    int32 mShotTries = 0;
    int64 mShotCaptureCount = 0;            // Compare: the capture count when the screenshot arrived (its frame)
    FDelegateHandle mShotHandle;
    TArray<FColor> mShot;                   // The UI screenshot (smoke only)
    TArray<FFloat16Color> mReadPixels;      // The composite read-back (smoke only)
    double mTotalTimeS = 0.0;
    bool mIsSetUp = false;
    bool mIsDone = false;
    bool mIsFinished = false;
    bool mHasPendingSettings = false;       // Pending settings changed by the smoke (reverted at the end)
    int32 mChecksPassed = 0;
    int32 mChecksFailed = 0;
    FString mFailed;
};

#endif
