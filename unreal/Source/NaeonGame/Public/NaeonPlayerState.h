#pragma once

#include "GameFramework/PlayerState.h"
#include "NaeonTransitionContext.h"

#include "NaeonPlayerState.generated.h"

class ANaeonShip;
class ANaeonWalker;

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

	// Lives beside the ship while the pilot is aboard, so leaving does not spawn a pawn on that frame.
	UPROPERTY(Transient)
	TObjectPtr<ANaeonWalker> Walker;

	ANaeonWalker* EnsureWalker(const FTransform& Where);
	void HideWalker();
};
