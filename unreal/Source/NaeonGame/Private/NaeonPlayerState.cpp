#include "NaeonPlayerState.h"

#include "NaeonShip.h"
#include "NaeonWalker.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

void ANaeonPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ANaeonPlayerState, Context);
	DOREPLIFETIME(ANaeonPlayerState, Ship);
}

ANaeonWalker* ANaeonPlayerState::EnsureWalker(const FTransform& Where)
{
	if (Walker)
	{
		return Walker;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Walker = World->SpawnActor<ANaeonWalker>(ANaeonWalker::StaticClass(), Where, Parameters);
	if (Walker)
	{
		Walker->Sleep();
	}
	return Walker;
}

void ANaeonPlayerState::HideWalker()
{
	if (Walker)
	{
		Walker->Sleep();
	}
}
