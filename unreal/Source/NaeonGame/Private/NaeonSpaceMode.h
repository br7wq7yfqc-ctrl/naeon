#pragma once

#include "NaeonPlayMode.h"

#include "NaeonSpaceMode.generated.h"

// Flying the own ship. New players start here, at the gate named in the system file.
UCLASS()
class UNaeonSpaceMode : public UNaeonPlayMode
{
	GENERATED_BODY()

public:
	virtual FName GetLayer() const override;
	virtual Naeon::Refusal CanEnter(const ANaeonPlayerController& Player) const override;
	virtual void Enter(ANaeonPlayerController& Player) override;
};
