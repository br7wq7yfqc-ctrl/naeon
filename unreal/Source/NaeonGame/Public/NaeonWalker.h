#pragma once

#include "GameFramework/Character.h"
#include "NaeonCore/SurfaceView.h"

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

protected:
	virtual void BeginPlay() override;

private:
	// Turns gravity, body and camera to the local vertical.
	void StandUpright();
	void Walk(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void SetRunning(const FInputActionValue& Value);

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Boom;

	Naeon::SurfaceView View;
};
