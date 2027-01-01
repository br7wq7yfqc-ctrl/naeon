#pragma once

#include "GameFramework/Actor.h"

#include "NaeonPrecache.generated.h"

class UNaeonGraybox;
class UProceduralMeshComponent;
class UTextRenderComponent;

// Draws every placeholder shape once, out of sight, so the first pad and the first pilot do not compile shaders mid-flight.
UCLASS(NotPlaceable, Transient)
class ANaeonPrecache : public AActor
{
	GENERATED_BODY()

public:
	ANaeonPrecache();

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Ground;

	UPROPERTY()
	TObjectPtr<UTextRenderComponent> Sign;
};
