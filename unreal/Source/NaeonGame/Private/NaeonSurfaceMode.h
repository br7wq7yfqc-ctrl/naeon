#pragma once

#include "NaeonPlayMode.h"

#include "NaeonSurfaceMode.generated.h"

// On foot, third person. Entered from a landed ship.
UCLASS()
class UNaeonSurfaceMode : public UNaeonPlayMode
{
	GENERATED_BODY()

public:
	virtual FName GetLayer() const override;
	virtual Naeon::Refusal CanEnter(const ANaeonPlayerController& Player) const override;
	virtual void Enter(ANaeonPlayerController& Player) override;
};
