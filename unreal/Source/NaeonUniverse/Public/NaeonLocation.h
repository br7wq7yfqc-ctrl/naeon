#pragma once

#include "GameFramework/Actor.h"
#include "NaeonCore/StarSystem.h"
#include "NaeonGraybox.h"

#include "NaeonLocation.generated.h"

class ULevelStreamingDynamic;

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

	virtual void Tick(float DeltaS) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FPart
	{
		ENaeonShape Shape = ENaeonShape::Cube;
		FVector CenterM = FVector::ZeroVector;
		FVector SizeM = FVector::OneVector;
		FLinearColor Color = FLinearColor::White;
		FRotator Rotation = FRotator::ZeroRotator;
	};

	// Unit directions to the locations within walking distance, in the frame of this one.
	TArray<FVector> FindRoads(const Naeon::StarSystem& System, int32 Index) const;
	void QueueGraybox(const Naeon::LocationDef& Def, const TArray<FVector>& Roads);
	void AddQueuedParts();
	void FinishGraybox();

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> Level;

	TArray<FPart> Pending;
	int32 NextPart = 0;
	FString SignText;
	bool bReady = false;
	bool bGraybox = false;
};
