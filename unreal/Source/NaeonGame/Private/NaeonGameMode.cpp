#include "NaeonGameMode.h"

#include "NaeonHud.h"
#include "NaeonPlayMode.h"
#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonUniverseSubsystem.h"

#include "Engine/World.h"

ANaeonGameMode::ANaeonGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ANaeonPlayerController::StaticClass();
	PlayerStateClass = ANaeonPlayerState::StaticClass();
	HUDClass = ANaeonHud::StaticClass();
}

void ANaeonGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (!GetWorld()->GetSubsystem<UNaeonUniverseSubsystem>()->IsLoaded())
	{
		ErrorMessage = TEXT("The star system is not loaded, see LogNaeonUniverse");
		return;
	}
	for (const TSoftClassPtr<UNaeonPlayMode>& Class : PlayModes)
	{
		if (UClass* Loaded = Class.LoadSynchronous())
		{
			UNaeonPlayMode* Mode = NewObject<UNaeonPlayMode>(this, Loaded);
			ModesByLayer.Add(Mode->GetLayer(), Mode);
		}
		else
		{
			ErrorMessage = FString::Printf(TEXT("Play mode %s not found"), *Class.ToString());
		}
	}
}

void ANaeonGameMode::RestartPlayer(AController* Controller)
{
	if (ANaeonPlayerController* Player = Cast<ANaeonPlayerController>(Controller))
	{
		ChangeLayer(*Player, NaeonLayer::Space);
	}
}

Naeon::Refusal ANaeonGameMode::ChangeLayer(ANaeonPlayerController& Player, FName Layer)
{
	FNaeonTransitionContext& Context = Player.GetPlayerState<ANaeonPlayerState>()->Context;
	UNaeonPlayMode* Mode = ModesByLayer.FindRef(Layer);
	if (!Mode || Layer == Context.ToLayer)
	{
		return {};
	}
	const Naeon::Refusal Refusal = Mode->CanEnter(Player);
	if (!Refusal)
	{
		Context.FromLayer = Context.ToLayer;
		Context.ToLayer = Layer;
		Mode->Enter(Player);
	}
	return Refusal;
}
