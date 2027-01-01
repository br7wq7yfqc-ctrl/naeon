#pragma once

#include "GameFramework/PlayerState.h"
#include "NaeonTransitionContext.h"

#include "NaeonPlayerState.generated.h"

class ANaeonShip;

// Everything that outlives the pawn of a player.
UCLASS()
class NAEONGAME_API ANaeonPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated)
	FNaeonTransitionContext Context;

	UPROPERTY(Replicated)
	TObjectPtr<ANaeonShip> Ship;
};
