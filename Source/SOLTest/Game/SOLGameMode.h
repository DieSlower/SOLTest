/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "SOLGameMode.generated.h"

class ASOLHologramVisuals;
class ASOLNpcVisuals;
class ASOLOrbitLineVisuals;
class ASOLShipPawn;
class ASOLTargetZoomCapture;
class ASOLThrusterRibbons;
class USOLCombatSubsystem;

/**
 * Game mode for the solar-system test map: spawns the body visuals and the star field and uses the ship pawn and the
 * flight HUD.
 */
UCLASS()
class SOLTEST_API ASOLGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:

    // Sets the default pawn and HUD classes
    ASOLGameMode();

    // Spawns the body, star-field, asteroid-belt, per-ring and combat visuals and the combat audio, arms the optional
    // smoke-test hooks, then starts play
    virtual void StartPlay() override;

    // Returns true for a Game or PIE world whose game mode (world override, else project default) is an ASOLGameMode
    static bool IsSOLGameWorld(const UWorld* world);

    // Takes the smoke-test screenshot and schedules the quit (verification runs only)
    void TakeSmokeScreenshot();

    // Takes a verification screenshot (Saved/Screenshots) without quitting
    void CaptureScreenshot();

    // Returns the world-space orbit-line actor spawned in StartPlay, or nullptr
    ASOLOrbitLineVisuals* GetOrbitLineVisuals() const { return OrbitLineVisuals; }

    // Returns the NPC presentation actor spawned in StartPlay (SDD 11, the lane lines of SDD 38), or nullptr
    ASOLNpcVisuals* GetNpcVisuals() const { return NpcVisuals; }

    // Returns the thruster ribbon store and renderers spawned in StartPlay (SDD 51 R7), or nullptr
    ASOLThrusterRibbons* GetThrusterRibbons() const { return ThrusterRibbons; }

    // Returns the map hologram look actor (SDD 20), or nullptr before StartPlay
    ASOLHologramVisuals* GetHologramVisuals() const { return HologramVisuals; }

    // Returns the target zoom capture actor (SDD 56 4.5), or nullptr before StartPlay
    ASOLTargetZoomCapture* GetTargetZoomCapture() const { return TargetZoomCapture; }

    // Returns the menu camera while the main menu shows, else the ship pawn (the debug spectator with -SOLSpectator)
    virtual UClass* GetDefaultPawnClassForController_Implementation(AController* controller) override;

protected:

    // Clears the smoke-test timers
    virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;

    // Keeps the pawn's initial look direction instead of the (absent) player start's rotation
    virtual void FinishRestartPlayer(AController* newPlayer, const FRotator& startRotation) override;

private:

    UPROPERTY(Transient)
    TObjectPtr<ASOLOrbitLineVisuals> OrbitLineVisuals;        // Spawned in StartPlay (SDD 17)

    UPROPERTY(Transient)
    TObjectPtr<ASOLHologramVisuals> HologramVisuals;          // Spawned in StartPlay (SDD 20 hologram look)

    UPROPERTY(Transient)
    TObjectPtr<ASOLNpcVisuals> NpcVisuals;                    // Spawned in StartPlay (SDD 11, SDD 38)

    UPROPERTY(Transient)
    TObjectPtr<ASOLThrusterRibbons> ThrusterRibbons;          // Spawned in StartPlay (SDD 51 R7)

    UPROPERTY(Transient)
    TObjectPtr<ASOLTargetZoomCapture> TargetZoomCapture;      // Spawned in StartPlay (SDD 56 4.5)

    // Phases of the -SOLCombatDemo script
    enum class ECombatDemoPhase : uint8
    {
        Drop,
        Fire,
        Rest,
    };

    // Quits the game after the smoke-test screenshot
    void QuitAfterSmokeTest();

    // Advances the -SOLCombatDemo script: drop a target, hold the trigger until it is destroyed, rest, repeat
    void StepCombatDemo();

    // -SOLCombatDemoHold: screenshots and strafes while the first target is held unshot, then puts the ship back where
    // it was relative to the target and ends the hold (sets mCombatDemoHoldSeconds to 0)
    void StepCombatDemoHold(ASOLShipPawn* pawn, const USOLCombatSubsystem* combat, double holdSeconds);

    // Ends the demo's fire phase: releases the trigger, logs the outcome and starts the rest
    void EndCombatDemoFire(ASOLShipPawn* pawn, double nowSeconds, double phaseSeconds, const TCHAR* outcome);

    // -SOLStarSmoke: sets the next FOV of the list, or screenshots the one set last step; quits after the last shot
    void StepStarSmoke();

    // -SOLCombatStress: tops the live bolts up toward the requested count, spread over one bolt lifetime so they
    // reach a steady state instead of expiring all at once, fired in a forward cone from the player ship
    void StepCombatStress();

    bool mSmokeConsoleRun = false; // Verification-only: the -SOLSmokeConsole commands have been run
    FTimerHandle mSmokeTimer; // Verification-only: -SOLSmokeShot=<seconds> screenshots, then quits
    FTimerHandle mCombatDemoTimer; // Verification-only: -SOLCombatDemo script steps
    FTimerHandle mStarSmokeTimer;  // Verification-only: -SOLStarSmoke steps
    TArray<float> mStarSmokeFovs;  // Verification-only: -SOLStarSmoke FOV list (deg)
    int32 mStarSmokeStep = 0;      // Verification-only: even = set FOV i/2, odd = screenshot it
    bool mStarSmokeLookLocked = false; // Verification-only: -SOLStarSmoke has locked look input (once)
    ECombatDemoPhase mCombatDemoPhase = ECombatDemoPhase::Drop;
    double mCombatDemoPhaseStartSeconds = 0.0;
    int32 mCombatDemoCycle = 0;    // Completed drop-and-kill cycles
    int32 mCombatDemoShots = 0;    // Screenshots taken in the first cycle
    int32 mCombatDemoSlot = INDEX_NONE;       // Slot of this cycle's target, once its drop has landed
    int32 mCombatDemoDropsBefore = 0;         // Subsystem drop count when this cycle's drop was requested
    int32 mCombatDemoKillsBefore = 0;         // Subsystem kill count then
    double mCombatDemoHoldSeconds = 0.0;      // -SOLCombatDemoHold=<s>: first cycle holds fire this long (0 = off)
    int32 mCombatDemoHoldShots = 0;           // Frame screenshots taken during that hold
    bool mHasCombatDemoHoldStart = false;     // The ship and target were recorded at the hold's start
    FVector3d mCombatDemoHoldShipPositionM = FVector3d::ZeroVector;  // Ship position then (Unreal-handed universe frame)
    FVector3d mCombatDemoHoldTargetM = FVector3d::ZeroVector;        // Target position then (ecliptic)
    int32 mCombatStressBolts = 0;             // -SOLCombatStress=<bolts>: extra live bolts to keep (0 = off)
    FRandomStream mCombatStressRandom{ 7 };   // Deterministic cone directions for the stress bolts
};
