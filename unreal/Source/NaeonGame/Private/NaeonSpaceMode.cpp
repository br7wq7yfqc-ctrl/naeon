#include "NaeonSpaceMode.h"

#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"

#include "NaeonWalker.h"

#include "Engine/World.h"
#include "HAL/PlatformTime.h"

namespace
{
ANaeonShip* LaunchAtGate(ANaeonPlayerController& Player)
{
	const UNaeonUniverseSubsystem& Universe = Player.GetUniverse();
	const Naeon::StarSystem& System = Universe.GetSystem();
	const int Destination = System.FindLocation(System.Def().Spawn.Destination);
	const FVector Gate = Universe.ToWorld(System.SpawnPosition());
	const FVector Ahead = Universe.ToWorld(System.Anchors()[Destination].Position) - Gate;
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return Player.GetWorld()->SpawnActor<ANaeonShip>(ANaeonShip::StaticClass(), FTransform(Ahead.Rotation(), Gate), Parameters);
}
}

FName UNaeonSpaceMode::GetLayer() const
{
	return NaeonLayer::Space;
}

Naeon::Refusal UNaeonSpaceMode::CanEnter(const ANaeonPlayerController& Player) const
{
	const ANaeonShip* Ship = Player.GetPlayerState<ANaeonPlayerState>()->Ship;
	const APawn* Walker = Player.GetPawn();
	if (!Ship || !Walker)
	{
		return {};
	}
	const double ToShipM = FVector::Dist(Walker->GetActorLocation(), Ship->GetActorLocation()) / NaeonUnits::CmPerM;
	return Naeon::CheckBoarding(Ship->GetFlight(), ToShipM, Ship->GetTuning());
}

void UNaeonSpaceMode::Enter(ANaeonPlayerController& Player)
{
	ANaeonPlayerState* State = Player.GetPlayerState<ANaeonPlayerState>();
	if (!State->Ship)
	{
		State->Ship = LaunchAtGate(Player);
		State->Context.ShipId = TEXT("starter_hull");
	}
	State->Context.DockOrPadId = NAME_None;

	const double Started = FPlatformTime::Seconds();
	APawn* Leaving = Player.GetPawn();
	Player.Possess(State->Ship);
	if (ANaeonWalker* Walker = Cast<ANaeonWalker>(Leaving))
	{
		State->Walker = Walker;
		State->HideWalker();
	}
	else if (Leaving && Leaving != State->Ship)
	{
		Leaving->Destroy();
	}
	Player.GetUniverse().NoteFrameCost(TEXT("layer"), 1000.0 * (FPlatformTime::Seconds() - Started));
}
