#pragma once

#include "GameFramework/Actor.h"
#include "NaeonCore/StarSystem.h"

#include "NaeonSky.generated.h"

class UDirectionalLightComponent;
class ULineBatchComponent;
class UNaeonUniverseSubsystem;
class USkyAtmosphereComponent;
class USkyLightComponent;

// Light of the star, atmosphere of the nearest body and the background stars as one viewer sees them.
// Local to the machine, absent on a dedicated server.
UCLASS(NotPlaceable, Transient)
class ANaeonSky : public AActor
{
	GENERATED_BODY()

public:
	ANaeonSky();

	void Follow(const UNaeonUniverseSubsystem& Universe, const Naeon::Vec3& Viewer);
	// The body index belongs to the system that was left.
	void ForgetBody();
	bool IsAtmosphereVisible() const;

private:
	struct FBackgroundStar
	{
		FVector Direction = FVector::ForwardVector;
		float SizePx = 1.0f;
		FLinearColor Color = FLinearColor::White;
	};

	void AimStarLight(const Naeon::StarDef& Star, const FVector& FromStar);
	void WrapAtmosphere(const UNaeonUniverseSubsystem& Universe, const Naeon::Vec3& Viewer, int32 Body);
	void DrawBackground(const Naeon::StarDef& Star, const FVector& Eye, const FVector& FromStar);

	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> StarLight;

	// Lights the side turned away from the star. The sky light stays black until the atmosphere is visible.
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> FillLight;

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY()
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> Background;

	TArray<FBackgroundStar> BackgroundStars;
	FVector BackgroundCenter = FVector::ZeroVector;
	FVector LightDirection = FVector::ZeroVector;
	int32 AtmosphereBody = INDEX_NONE;
};
