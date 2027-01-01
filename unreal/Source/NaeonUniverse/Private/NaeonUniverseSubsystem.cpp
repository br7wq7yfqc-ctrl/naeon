#include "NaeonUniverseSubsystem.h"

#include "NaeonLocation.h"
#include "NaeonPlanet.h"
#include "NaeonSky.h"
#include "NaeonUniverseLog.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Stats/Stats.h"

void UNaeonUniverseSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Here and not in OnWorldBeginPlay: players are spawned in between and need the system to find their place.
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/Systems") / SystemId.ToLower().Replace(TEXT(" "), TEXT("-")) + TEXT(".json");
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		UE_LOG(LogNaeonUniverse, Error, TEXT("Cannot read star system %s"), *File);
		return;
	}
	Naeon::SystemDef Def;
	std::string Error;
	if (!Naeon::LoadSystem(std::string_view(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<std::size_t>(Bytes.Num())), Def, Error))
	{
		UE_LOG(LogNaeonUniverse, Error, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Error.c_str()));
		return;
	}
	System = MakeShared<Naeon::StarSystem, ESPMode::ThreadSafe>(MoveTemp(Def));
}

void UNaeonUniverseSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!IsLoaded())
	{
		return;
	}

	// The default KillZ is ten kilometres below the star, and so is half of the system.
	World.GetWorldSettings()->bEnableWorldBoundsChecks = false;

	const int32 BodyCount = static_cast<int32>(System->Bodies().size());
	for (int32 Index = 0; Index < BodyCount; ++Index)
	{
		ANaeonPlanet* Planet = World.SpawnActor<ANaeonPlanet>(ToWorld(System->Bodies()[Index].Position), FRotator::ZeroRotator);
		Planet->Init(System.ToSharedRef(), Index);
		Planets.Add(Planet);
	}
	Locations.SetNum(static_cast<int32>(System->Anchors().size()));
	if (World.GetNetMode() != NM_DedicatedServer)
	{
		Sky = World.SpawnActor<ANaeonSky>();
	}
}

void UNaeonUniverseSubsystem::Tick(float DeltaS)
{
	Super::Tick(DeltaS);
	if (!IsLoaded())
	{
		return;
	}

	const std::vector<Naeon::Viewer> Viewers = CollectViewers();
	for (int32 Index = 0; Index < Planets.Num(); ++Index)
	{
		std::vector<Naeon::Vec3> BodyViewers;
		for (const Naeon::Viewer& Eye : Viewers)
		{
			BodyViewers.push_back(Eye.Position - System->Bodies()[Index].Position);
		}
		Planets[Index]->UpdateViewers(BodyViewers);
	}
	StreamLocations(Viewers);
	if (Sky && !Viewers.empty())
	{
		Sky->Follow(*this, Viewers.front().Position);
	}
}

TStatId UNaeonUniverseSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNaeonUniverseSubsystem, STATGROUP_Tickables);
}

bool UNaeonUniverseSubsystem::IsGroundReady(const Naeon::Vec3& SystemM) const
{
	const Naeon::Surroundings Place = System->Survey(SystemM);
	return Planets.IsValidIndex(Place.Body) && Planets[Place.Body]->IsGroundReady(Place.Up);
}

bool UNaeonUniverseSubsystem::IsLocationReady(int32 Location) const
{
	return Locations.IsValidIndex(Location) && Locations[Location] && Locations[Location]->IsReady();
}

bool UNaeonUniverseSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

std::vector<Naeon::Viewer> UNaeonUniverseSubsystem::CollectViewers() const
{
	std::vector<Naeon::Viewer> Viewers;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (Pawn)
		{
			FVector Eye;
			FRotator Look;
			Player->GetPlayerViewPoint(Eye, Look);
			Viewers.push_back({ToSystem(Eye), NaeonUnits::ToMetres(Pawn->GetVelocity())});
		}
	}
	return Viewers;
}

void UNaeonUniverseSubsystem::StreamLocations(const std::vector<Naeon::Viewer>& Viewers)
{
	const Naeon::LocationStreamer::Changes Changes = Streamer.Update(*System, Viewers);
	for (const int Index : Changes.Load)
	{
		const Naeon::StarSystem::Anchor& Anchor = System->Anchors()[Index];
		const FTransform Transform(NaeonUnits::ToQuat(Anchor.Frame), ToWorld(Anchor.Position));
		ANaeonLocation* Location = GetWorld()->SpawnActor<ANaeonLocation>(ANaeonLocation::StaticClass(), Transform);
		Location->Init(*System, Index);
		Locations[Index] = Location;
		UE_LOG(LogNaeonUniverse, Log, TEXT("%s is in memory"), UTF8_TO_TCHAR(System->Def().Locations[Index].Id.c_str()));
	}
	for (const int Index : Changes.Unload)
	{
		Locations[Index]->Destroy();
		Locations[Index] = nullptr;
		UE_LOG(LogNaeonUniverse, Log, TEXT("%s is released"), UTF8_TO_TCHAR(System->Def().Locations[Index].Id.c_str()));
	}
}
