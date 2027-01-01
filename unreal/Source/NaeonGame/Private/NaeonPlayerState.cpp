#include "NaeonPlayerState.h"

#include "NaeonShip.h"

#include "Net/UnrealNetwork.h"

void ANaeonPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ANaeonPlayerState, Context);
	DOREPLIFETIME(ANaeonPlayerState, Ship);
}
