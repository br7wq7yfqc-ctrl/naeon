#pragma once

#include "GameFramework/Actor.h"
#include "NaeonCore/StarSystem.h"

#include "NaeonLocation.generated.h"

class ULevelStreamingDynamic;
class UNaeonGraybox;

// A place on a body while it is in memory. Stands on the anchor of the location, so its content is authored on a flat
// floor with Z up and comes out upright anywhere on the globe.
UCLASS(NotPlaceable, Transient)
class NAEONUNIVERSE_API ANaeonLocation : public AActor
{
	GENERATED_BODY()

public:
	ANaeonLocation();

	void Init(const Naeon::StarSystem& System, int32 Index);

	// The content is visible and can be walked on.
	bool IsReady() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// Unit directions to the locations within walking distance, in the frame of this one.
	TArray<FVector> FindRoads(const Naeon::StarSystem& System, int32 Index) const;
	void BuildGraybox(const Naeon::LocationDef& Def, const TArray<FVector>& Roads);

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> Level;

	bool bReady = false;
};
