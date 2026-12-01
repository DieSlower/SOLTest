/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

class ASOLOrbitLineVisuals;
class ASOLShipPawn;
class USOLAnchorSubsystem;
class USOLBodyRegistrySubsystem;
class USOLNpcSubsystem;
class USOLShipSubsystem;
struct FSOLNpcCpuShip;

/**
 * Verification-only gas-burst look capture (-SOLSmokeThrusterLook, SDD 55 part 55j). Takes HUD-free screenshot
 * sequences into the folder given by -SOLThrusterLookDir= (never the engine's screenshot folder), one section per run
 * (-SOLThrusterLookPart=player | eclipse | npc | switch | battle):
 * - player: close camera rigs around the player ship (spring arm folded, the camera placed in the arm frame) through
 *   reverse, strafe left / right, up, down and the pitch, yaw and roll start, steady spin and stop, plus a chase view;
 * - eclipse: the same reverse and strafe puffs sunlit, then after a teleport into Earth's umbra;
 * - npc: rides beside the nearest Full AI cone hull battle ship (from above, the camera orientation fixed so a yaw turn
 *   swings the drawn nose in the picture, then from its side and ahead of its nose) and a box hull ship (three-quarter,
 *   side and nose views), the player ship hidden; a hidden or lost target is re-picked; each ride frame logs a LOOKPOSE
 *   line (heading, top, the projected nose and top marker, the fired jets' port and gas-tip points) for the rotation
 *   sense check;
 * - uturn: rides above a lane ship from just before its U-turn into the turn (rotation puffs only);
 * - switch: a slow dolly away from a battle ship through the hull-to-dot switch of the applied preset, the lane lines
 *   and tunnels off, every frame shot (the LOOKPOSE line carries the render tier, the reference size and the
 *   recomputed glow brightness);
 * - battle: the spawn view (the battles puffing) at the default chase camera, then a ride inside a battle;
 * - spot: the player reverse and strafe scenes only (resolution spot checks).
 * The eclipse section also renders the shadow puffs at the burst material's ambient floor 0.1, 0.25 and 0.4 (set on the
 * pawn's material instances in memory only, read back into each LOOKSHOT line).
 * -SOLThrusterLookQuality=<0-4> sets the quality preset in memory first (a smoke slot run, so nothing the player saved
 * is written). Each shot logs one LOOKSHOT line (file, scene time, world time, the bursts, the target's screen points,
 * render tier, preset scale and the ship's sun transmittance) for cropping. Then a SUMMARY line, and the game quits.
 */
class SOLTEST_API FSOLThrusterLookSmoke
{
public:
    // Caches the subsystems, applies the in-memory overrides and builds the section's scenes
    void Start(ASOLShipPawn& pawn);

    // Runs one frame of the script (from the pawn's tick); returns true once it has finished
    bool Update(ASOLShipPawn& pawn, float realDeltaSeconds);

private:
    // What a scene drives
    enum class ESOLLookAction : uint8
    {
        None,           // Nothing held
        Thrust,         // A translation command held during the hold window
        TurnStick,      // The stick (pitch or yaw) full during the hold, centred in the steady window, stop spin after
        TurnRoll,       // Roll full during the hold, released in the steady window, stop spin after
        NpcRide,        // Rides with an NPC at a fixed offset and a fixed camera orientation
        NpcDolly,       // ...with the offset growing linearly over the scene (the hull-to-dot switch)
        Still,          // The default camera, a few spaced shots
    };

    // One scene of a section
    struct FSOLLookScene
    {
        FString Name;
        ESOLLookAction Action = ESOLLookAction::None;
        FVector3d CameraOffsetM = FVector3d::ZeroVector;    // Player rigs: camera in the arm frame (X nose, Y right,
                                                            // Z up)
        FVector3d Command = FVector3d::ZeroVector;          // Thrust command, or the stick direction (X yaw, Y pitch)
        double PreS = 0.6;                                  // Settle before the capture, nothing held
        double HoldS = 0.5;                                 // The command held
        double SteadyS = 0.0;                               // Turns: the steady spin window
        double TailS = 0.6;                                 // Captured after the release (stop spin for turns)
        int32 Stride = 2;                                   // Capture every Nth frame
        int32 Faction = 0;                                  // NPC scenes: 0 cone hull, 1 box hull
        double RideM = 100.0;                               // NPC scenes: ride distance (the dolly's start)
        double RideEndM = 100.0;                            // ...the dolly's end
        uint8 Rig = 0;                                      // NPC scenes: 0 above, 1 three-quarter, 2 right side,
                                                            // 3 nose
        bool bUTurn = false;                                // NPC scenes: a lane ship entering a U-turn
        bool bEclipse = false;                              // Teleport into Earth's umbra before this scene
        float Ambient = -1.0f;                              // The burst material's ambient floor (negative: unchanged)
    };

    // Builds the scenes of the -SOLThrusterLookPart= section
    void BuildScenes(const FString& part);

    // Starts a scene: the camera rig, the NPC pick, the eclipse teleport
    void EnterScene(ASOLShipPawn& pawn);

    // Applies the scene's held inputs for this frame
    void ApplyInputs(ASOLShipPawn& pawn);

    // Pins the player ship beside the ride target (fixed orientation, the target's velocity)
    void PinRide(double distanceM);

    // Places the camera in the arm frame (folded arm) looking at the ship's centre; the default chase rig when zero
    void SetCameraRig(ASOLShipPawn& pawn, const FVector3d& offsetM) const;

    // Requests one HUD-free screenshot into the look folder and logs its LOOKSHOT line
    void TakeShot(ASOLShipPawn& pawn);

    // Returns the nearest live hull-drawn Full AI ship of a faction with flame data, or INDEX_NONE (CPU ship index)
    int32 PickNpc(int32 faction) const;

    // Returns the CPU ship index of an NPC this frame, or INDEX_NONE
    int32 FindCpuShip(int32 npcIndex) const;

    // Returns a lane ship (rail index) whose U-turn starts a little ahead, else one in a U-turn now, or INDEX_NONE
    int32 PickUTurn() const;

    // Sets the ride direction and the picture's up from the target's hull (the scene's rig) or its lane frame
    void AimRide(int32 cpu);

    // Logs this frame's LOOKPOSE line for the ride target
    void LogPose(const ASOLShipPawn& pawn, bool bShot) const;

    // Projects a point given in the target hull's frame (metres, X nose, Y right, Z top, Unreal axes); false behind
    bool ProjectHull(const ASOLShipPawn& pawn, const FSOLNpcCpuShip& ship, const FVector3d& hullM, FVector2D& outPx)
        const;

    // Sets the burst material's ambient floor on the pawn's material instances (in memory); returns the read-back
    float ApplyAmbient(ASOLShipPawn& pawn, float ambient) const;

    // Projects a universe position (ecliptic m) through the pawn's camera; false behind it
    bool Project(const ASOLShipPawn& pawn, const FVector3d& positionM, FVector2D& outPx) const;

    // Projects a render-space location (cm) through the pawn's camera; false behind it
    bool ProjectRender(const ASOLShipPawn& pawn, const FVector& locationCm, FVector2D& outPx) const;

    // Returns the sun transmittance at the player ship (1 without the body visuals)
    double SunTransmittance(const ASOLShipPawn& pawn) const;

    // Logs the SUMMARY line, restores the in-memory overrides and quits
    void Finish(ASOLShipPawn& pawn);

    TWeakObjectPtr<USOLShipSubsystem> mShips;
    TWeakObjectPtr<USOLNpcSubsystem> mNpcs;
    TWeakObjectPtr<USOLAnchorSubsystem> mAnchor;
    TWeakObjectPtr<USOLBodyRegistrySubsystem> mRegistry;
    TWeakObjectPtr<ASOLOrbitLineVisuals> mOrbitLines;       // Its verification override ends at Finish
    int32 mLaneCvarBefore = INDEX_NONE;                     // sol.NpcLanes / sol.NpcTunnel before the switch part set
    int32 mTunnelCvarBefore = INDEX_NONE;                   // them to 0 (restored at Finish; INDEX_NONE = untouched)
    TArray<FSOLLookScene> mScenes;
    FString mDir;                           // Output folder (absolute)
    int32 mScene = INDEX_NONE;
    double mSceneTimeS = 0.0;
    int32 mSceneFrames = 0;
    int32 mShotIndex = 0;                   // Per scene
    int32 mShotsTaken = 0;
    double mQualityScale = 1.0;
    int32 mQualityPreset = INDEX_NONE;
    bool mIsSteerToggled = false;
    bool mIsDone = false;
    // NPC ride
    int32 mTargetNpc = INDEX_NONE;
    FVector3d mRideDir = FVector3d::UnitZ();       // Ecliptic, from the target to the camera
    FVector3d mRideUp = FVector3d::UnitX();        // Ecliptic, the picture's up
    FVector3d mTargetPrevM = FVector3d::ZeroVector;
    double mTargetPrevRailS = 0.0;          // The rail time of mTargetPrevM
    bool mHasTargetPrev = false;
    double mTotalTimeS = 0.0;
    double mPopulatedAtS = -1.0;            // When the population was first complete (-1 until then)
    float mAmbientReadBack = -1.0f;         // The ambient floor read back from the pawn's burst material (-1 unknown)
    int32 mRepicks = 0;                     // Ride targets re-picked after being hidden or lost
};
