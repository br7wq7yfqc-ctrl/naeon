#pragma once

#include "GameFramework/GameModeBase.h"
#include "NaeonCore/Flight.h"

#include "NaeonGameMode.generated.h"

class ANaeonPlayerController;
class UNaeonPlayMode;

// Server side of the layers: owns the play modes and is the only one who moves players between them.
UCLASS()
class NAEONGAME_API ANaeonGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANaeonGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void RestartPlayer(AController* Controller) override;

	Naeon::Refusal ChangeLayer(ANaeonPlayerController& Player, FName Layer);

private:
	UPROPERTY(Config)
	TArray<TSoftClassPtr<UNaeonPlayMode>> PlayModes;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UNaeonPlayMode>> ModesByLayer;
};
