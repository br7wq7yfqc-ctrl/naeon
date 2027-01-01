#pragma once

#include "GameFramework/Actor.h"
#include "NaeonCore/Catalog.h"

#include "NaeonGate.generated.h"

class UNaeonGraybox;

// A ring the ship flies through. Placeholder geometry until a generated gate arrives.
UCLASS(NotPlaceable, Transient)
class ANaeonGate : public AActor
{
	GENERATED_BODY()

public:
	ANaeonGate();

	void Init(const Naeon::GateDef& Def);

private:
	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;
};
