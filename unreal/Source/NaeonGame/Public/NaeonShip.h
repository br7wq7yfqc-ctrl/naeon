#pragma once

#include "GameFramework/Pawn.h"
#include "NaeonCore/Flight.h"
#include "NaeonCore/SurfaceView.h"

#include "NaeonShip.generated.h"

class ANaeonPlayerController;
class UNaeonGraybox;
class USpringArmComponent;
struct FInputActionValue;

// A ship flown by the flight model of the core. Stays where it landed while the pilot is away.
UCLASS()
class NAEONGAME_API ANaeonShip : public APawn
{
	GENERATED_BODY()

public:
	ANaeonShip();

	const Naeon::FlightState& GetFlight() const { return Flight; }
	const Naeon::FlightTuning& GetTuning() const { return Tuning; }

	// Flies to the destination of the pilot and lands there.
	bool IsOnAutopilot() const { return bAutopilot; }
	void SetAutopilot(bool bOn) { bAutopilot = bOn; }

	// Seconds left of the gate spool, 0 when the gate is idle. ToSystem is empty then.
	double GetGateSpoolS() const { return SpoolLeftS; }
	const FString& GetGateTarget() const { return GateTarget; }

	// Seconds left of the jump tunnel, 0 when the ship is not jumping.
	double GetJumpLeftS() const { return JumpLeftS; }
	const FString& GetJumpTarget() const { return JumpTarget; }
	// Server only. Starts the tunnel, or returns the refusal.
	Naeon::Refusal StartJump(const FString& ToSystem);

	virtual void Tick(float DeltaS) override;
	virtual FVector GetVelocity() const override;
	virtual void SetupPlayerInputComponent(UInputComponent* Component) override;

protected:
	virtual void BeginPlay() override;

private:
	Naeon::FlightCommand ReadControls(const ANaeonPlayerController& Pilot, const Naeon::Vec3& Up, float DeltaS);
	Naeon::FlightCommand FollowAutopilot(const ANaeonPlayerController& Pilot, const Naeon::Vec3& Up, float DeltaS);
	void MoveHull(const ANaeonPlayerController& Pilot);
	void WatchGate(ANaeonPlayerController& Pilot, float DeltaS);
	void CrossGate(ANaeonPlayerController& Pilot, int32 Gate);
	void WatchJump(ANaeonPlayerController& Pilot, float DeltaS);
	void FinishJump(ANaeonPlayerController& Pilot);
	void Pose(const Naeon::Vec3& Up, float DeltaS);

	bool IsLevel() const { return Flight.Tier == Naeon::TravelTier::Hover; }
	void LookLevel(const Naeon::Vec3& Up, double TurnDeg, double TiltDeg);
	void LookFree(const FQuat& NewView, const Naeon::Vec3& Up);

	void SelectTier(const FInputActionValue& Value);
	void ToggleAutopilot() { bAutopilot = !bAutopilot; }
	void TakeControls() { bAutopilot = false; }

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Boom;

	Naeon::FlightState Flight;
	Naeon::FlightTuning Tuning;

	// Where the pilot looks. Free in flight; in HOVER and on the ground it is LevelView, which keeps the horizon.
	FQuat View = FQuat::Identity;
	Naeon::SurfaceView LevelView;
	bool bAutopilot = false;

	// Spawn puts the ship inside the gate, so a crossing starts only after the ship has left the ring.
	bool bLeftGate = false;
	int32 SpoolGate = INDEX_NONE;
	double SpoolLeftS = 0.0;
	int32 RefusedGate = INDEX_NONE;
	FString GateTarget;

	double JumpLeftS = 0.0;
	FString JumpTarget;
};
