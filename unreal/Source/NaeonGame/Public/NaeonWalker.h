#pragma once

#include "GameFramework/Character.h"
#include "NaeonCore/SurfaceView.h"
#include "NaeonGraybox.h"

#include "NaeonWalker.generated.h"

class UNaeonGraybox;
class USpringArmComponent;
struct FInputActionValue;

// The player on foot. "Down" is the centre of the nearest body, so walking works anywhere on a globe.
UCLASS()
class NAEONGAME_API ANaeonWalker : public ACharacter
{
	GENERATED_BODY()

public:
	static constexpr double HalfHeightM = 0.9;

	ANaeonWalker();

	virtual void Tick(float DeltaS) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Component) override;

	// Hidden until the pilot leaves the ship. Spawn and the first physics step happen before that.
	void Sleep();
	void Prime(const FTransform& Where);
	void Wake(const FTransform& Where);
	bool IsAwake() const { return bAwake; }
	bool IsWarm() const { return PendingParts.Num() == 0 && bPartsQueued; }

protected:
	virtual void BeginPlay() override;

private:
	// Turns gravity, body and camera to the local vertical.
	void StandUpright();
	void QueueParts();
	void AddPendingParts(int32 Limit);
	void Walk(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void SetRunning(const FInputActionValue& Value);

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Boom;

	Naeon::SurfaceView View;

	struct FPart
	{
		ENaeonShape Shape = ENaeonShape::Cube;
		FVector CenterM = FVector::ZeroVector;
		FVector SizeM = FVector::OneVector;
		FLinearColor Color = FLinearColor::White;
	};
	TArray<FPart> PendingParts;
	bool bPartsQueued = false;
	bool bAwake = true;
};
