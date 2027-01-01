#include "NaeonUniverseSubsystem.h"

#include "NaeonGate.h"
#include "NaeonLocation.h"
#include "NaeonPlanet.h"
#include "NaeonPrecache.h"
#include "NaeonSky.h"
#include "NaeonUniverseLog.h"

#include "Engine/CollisionProfile.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Stats/Stats.h"
#include "WorldPartition/WorldPartition.h"

#include <string>

namespace
{
ANaeonPlanet::FGeometry ToPlanetGeometry(const FNaeonPrepare::FGeometry& Source)
{
	ANaeonPlanet::FGeometry Result;
	Result.CenterCm = Source.CenterCm;
	Result.Positions = Source.Positions;
	Result.Normals = Source.Normals;
	return Result;
}

bool ReadSystemFile(const FString& Id, Naeon::SystemDef& Out)
{
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/Systems") / Id.ToLower().Replace(TEXT(" "), TEXT("-")) + TEXT(".json");
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		UE_LOG(LogNaeonUniverse, Error, TEXT("Cannot read star system %s"), *File);
		return false;
	}
	std::string Error;
	if (!Naeon::LoadSystem(std::string_view(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<std::size_t>(Bytes.Num())), Out, Error))
	{
		UE_LOG(LogNaeonUniverse, Error, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Error.c_str()));
		return false;
	}
	return true;
}
}

UNaeonUniverseSubsystem::UNaeonUniverseSubsystem() = default;

UNaeonUniverseSubsystem::~UNaeonUniverseSubsystem() = default;

void UNaeonUniverseSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Here and not in OnWorldBeginPlay: players are spawned in between and need the system to find their place.
	Naeon::SystemDef Def;
	if (ReadSystem(SystemId, Def))
	{
		System = MakeShared<Naeon::StarSystem, ESPMode::ThreadSafe>(MoveTemp(Def));
	}
}

bool UNaeonUniverseSubsystem::ReadSystem(const FString& Id, Naeon::SystemDef& Out) const
{
	return ReadSystemFile(Id, Out);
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
	SpawnSystem();
	if (World.GetNetMode() != NM_DedicatedServer)
	{
		Sky = World.SpawnActor<ANaeonSky>();
		World.SpawnActor<ANaeonPrecache>();
	}
}

void UNaeonUniverseSubsystem::SpawnSystem()
{
	UWorld& World = *GetWorld();
	const bool bPrepared = Prepare && Prepare->System && Prepare->Id.Equals(UTF8_TO_TCHAR(System->Def().Id.c_str()), ESearchCase::CaseSensitive);
	const int32 BodyCount = static_cast<int32>(System->Bodies().size());
	for (int32 Index = 0; Index < BodyCount; ++Index)
	{
		ANaeonPlanet* Planet = World.SpawnActor<ANaeonPlanet>(ToWorld(System->Bodies()[Index].Position), FRotator::ZeroRotator);
		Planet->Init(System.ToSharedRef(), Index, !bPrepared);
		if (bPrepared)
		{
			for (const Naeon::PatchId& Root : Naeon::PlanetLod::Roots())
			{
				FNaeonPrepare::FRoot* Found = Prepare->Roots.FindByPredicate([Index, Root](const FNaeonPrepare::FRoot& Item) {
					return Item.Body == Index && Item.Patch == Root;
				});
				if (Found && Found->Build.IsValid() && Found->Build.IsCompleted())
				{
					Planet->AcceptRoot(Root, ToPlanetGeometry(Found->Build.GetResult()));
				}
				else
				{
					Planet->QueueRoot(Root);
				}
			}
		}
		Planets.Add(Planet);
	}
	Locations.SetNum(static_cast<int32>(System->Anchors().size()));
	const int32 GateCount = static_cast<int32>(System->Def().Gates.size());
	for (int32 Index = 0; Index < GateCount; ++Index)
	{
		ANaeonGate* Gate = World.SpawnActor<ANaeonGate>(ToWorld(System->GatePosition(Index)), FRotator::ZeroRotator);
		Gate->Init(System->Def().Gates[static_cast<std::size_t>(Index)]);
		Gates.Add(Gate);
	}
}

void UNaeonUniverseSubsystem::ClearSystem()
{
	for (ANaeonLocation* Location : Locations)
	{
		if (Location)
		{
			Location->Destroy();
		}
	}
	Locations.Reset();
	for (ANaeonPlanet* Planet : Planets)
	{
		if (Planet)
		{
			Planet->Destroy();
		}
	}
	Planets.Reset();
	for (ANaeonGate* Gate : Gates)
	{
		if (Gate)
		{
			Gate->Destroy();
		}
	}
	Gates.Reset();
	Streamer = Naeon::LocationStreamer();
}

bool UNaeonUniverseSubsystem::HasSystemFile(const FString& Id) const
{
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/Systems") / Id.ToLower().Replace(TEXT(" "), TEXT("-")) + TEXT(".json");
	return FPaths::FileExists(File);
}

bool UNaeonUniverseSubsystem::EnterSystem(const FString& Id, bool bNeedReturnGate)
{
	if (!IsLoaded() || !GetWorld() || !GetWorld()->HasBegunPlay())
	{
		return false;
	}
	if (Id.Equals(UTF8_TO_TCHAR(System->Def().Id.c_str()), ESearchCase::CaseSensitive))
	{
		return true;
	}
	const double Started = FPlatformTime::Seconds();
	TickPrepare();
	const bool bPrepared = Prepare && Prepare->System && Prepare->Id.Equals(Id, ESearchCase::CaseSensitive);
	Naeon::SystemDef Def;
	if (!bPrepared && !ReadSystem(Id, Def))
	{
		return false;
	}
	const FString Leaving = UTF8_TO_TCHAR(System->Def().Id.c_str());
	TSharedPtr<Naeon::StarSystem, ESPMode::ThreadSafe> Built;
	if (!bPrepared)
	{
		Built = MakeShared<Naeon::StarSystem, ESPMode::ThreadSafe>(MoveTemp(Def));
	}
	const Naeon::StarSystem& Next = bPrepared ? *Prepare->System : *Built;
	const FString Back = UTF8_TO_TCHAR(System->Def().Id.c_str());
	if (bNeedReturnGate && Next.FindGate(std::string(TCHAR_TO_UTF8(*Back))) < 0)
	{
		UE_LOG(LogNaeonUniverse, Error, TEXT("%s has no gate back to %s"), *Id, *Leaving);
		return false;
	}
	ClearSystem();
	System = bPrepared ? Prepare->System : Built;
	SpawnSystem();
	ArrivalFrames = 8;
	if (Sky)
	{
		Sky->ForgetBody();
	}
	UE_LOG(LogNaeonUniverse, Log, TEXT("Entered %s from %s"), *Id, *Leaving);
	UE_LOG(LogNaeonUniverse, Log, TEXT("%s"), *DescribeLoad());
	// Destroy finishes at the end of the frame. The next tick shows whether the old system is really gone.
	bDescribeAfterSwap = true;
	DropPrepare();
	NoteFrameCost(TEXT("swap"), 1000.0 * (FPlatformTime::Seconds() - Started));
	return true;
}

void UNaeonUniverseSubsystem::Tick(float DeltaS)
{
	Super::Tick(DeltaS);
	if (!IsLoaded())
	{
		return;
	}
	const double Started = FPlatformTime::Seconds();
	TickPrepare();

	const std::vector<Naeon::Viewer> Viewers = CollectViewers();
	const double PlanetsStarted = FPlatformTime::Seconds();
	double UploadMs = 0.0;
	const int32 UploadLimit = ArrivalFrames > 0 ? 1 : 2;
	if (ArrivalFrames > 0)
	{
		--ArrivalFrames;
	}
	for (int32 Index = 0; Index < Planets.Num(); ++Index)
	{
		std::vector<Naeon::Vec3> BodyViewers;
		for (const Naeon::Viewer& Eye : Viewers)
		{
			BodyViewers.push_back(Eye.Position - System->Bodies()[Index].Position);
		}
		Planets[Index]->SetUploadLimit(UploadLimit);
		Planets[Index]->UpdateViewers(BodyViewers);
		UploadMs += Planets[Index]->GetUploadMs();
	}
	NoteFrameCost(TEXT("planets"), 1000.0 * (FPlatformTime::Seconds() - PlanetsStarted));
	NoteFrameCost(TEXT("upload"), UploadMs);
	const double StreamStarted = FPlatformTime::Seconds();
	StreamLocations(Viewers);
	NoteFrameCost(TEXT("stream"), 1000.0 * (FPlatformTime::Seconds() - StreamStarted));
	const double SkyStarted = FPlatformTime::Seconds();
	if (Sky && !Viewers.empty())
	{
		Sky->Follow(*this, Viewers.front().Position);
	}
	NoteFrameCost(TEXT("sky"), 1000.0 * (FPlatformTime::Seconds() - SkyStarted));
	LastTickMs = 1000.0 * (FPlatformTime::Seconds() - Started);
	NoteFrameCost(TEXT("universe"), LastTickMs);
	if (bDescribeAfterSwap)
	{
		bDescribeAfterSwap = false;
		UE_LOG(LogNaeonUniverse, Log, TEXT("After the swap: %s"), *DescribeLoad());
	}
}

FString UNaeonUniverseSubsystem::DescribeLoad() const
{
	UWorld* World = GetWorld();
	int32 Meshes = 0;
	int32 Visible = 0;
	int32 Builds = 0;
	int32 Retired = 0;
	double UploadMs = 0.0;
	for (const ANaeonPlanet* Planet : Planets)
	{
		if (!Planet)
		{
			continue;
		}
		int32 PlanetMeshes = 0;
		int32 PlanetVisible = 0;
		int32 PlanetBuilds = 0;
		int32 PlanetRetired = 0;
		Planet->CountMeshes(PlanetMeshes, PlanetVisible, PlanetBuilds, PlanetRetired);
		Meshes += PlanetMeshes;
		Visible += PlanetVisible;
		Builds += PlanetBuilds;
		Retired += PlanetRetired;
		UploadMs += Planet->GetUploadMs();
	}
	int32 LoadedLocations = 0;
	for (const ANaeonLocation* Location : Locations)
	{
		LoadedLocations += Location ? 1 : 0;
	}
	int32 Actors = 0;
	int32 Ticking = 0;
	int32 PlanetsAlive = 0;
	int32 GatesAlive = 0;
	int32 LocationsAlive = 0;
	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			++Actors;
			Ticking += It->PrimaryActorTick.IsTickFunctionEnabled() ? 1 : 0;
			PlanetsAlive += It->IsA<ANaeonPlanet>() && !It->IsActorBeingDestroyed() ? 1 : 0;
			GatesAlive += It->IsA<ANaeonGate>() && !It->IsActorBeingDestroyed() ? 1 : 0;
			LocationsAlive += It->IsA<ANaeonLocation>() && !It->IsActorBeingDestroyed() ? 1 : 0;
		}
	}
	int32 Streaming = 0;
	int32 StreamingLoaded = 0;
	if (World)
	{
		for (ULevelStreaming* Level : World->GetStreamingLevels())
		{
			if (Level)
			{
				++Streaming;
				StreamingLoaded += Level->IsLevelLoaded() ? 1 : 0;
			}
		}
	}
	const TCHAR* Partition = World && World->GetWorldPartition() ? TEXT("world partition") : TEXT("no world partition");
	const TCHAR* Air = Sky && Sky->IsAtmosphereVisible() ? TEXT("on") : TEXT("off");
	return FString::Printf(
		TEXT("%s: planets %d, gates %d, locations %d, meshes %d visible %d, builds %d, retired %d, upload %.1f ms, tick %.1f ms, atmosphere %s, actors %d, ticking %d, streamed levels %d/%d, %s"),
		*FString(UTF8_TO_TCHAR(System->Def().Id.c_str())), PlanetsAlive, GatesAlive, LocationsAlive,
		Meshes, Visible, Builds, Retired, UploadMs, LastTickMs, Air, Actors, Ticking, StreamingLoaded, Streaming, Partition);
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
			const Naeon::Vec3 Speed = NaeonUnits::ToMetres(Pawn->GetVelocity());
			Viewers.push_back({ToSystem(Eye), Speed});
			// The camera hangs behind the hull. The ground under the ship has to be ready before the camera gets there.
			const Naeon::Vec3 Hull = ToSystem(Pawn->GetActorLocation());
			if (Naeon::Distance(Hull, Viewers.back().Position) > 1.0)
			{
				Viewers.push_back({Hull, Speed});
			}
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

void UNaeonUniverseSubsystem::PrepareSystem(const FString& Id)
{
	if (!IsLoaded() || Id.IsEmpty() || Id.Equals(UTF8_TO_TCHAR(System->Def().Id.c_str()), ESearchCase::CaseSensitive))
	{
		return;
	}
	if (Prepare && Prepare->Id.Equals(Id, ESearchCase::CaseSensitive))
	{
		return;
	}
	DropPrepare();
	Prepare = MakeUnique<FNaeonPrepare>();
	Prepare->Id = Id;
	Prepare->Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Id]() -> TSharedPtr<Naeon::StarSystem, ESPMode::ThreadSafe> {
		Naeon::SystemDef Def;
		if (!ReadSystemFile(Id, Def))
		{
			return nullptr;
		}
		return MakeShared<Naeon::StarSystem, ESPMode::ThreadSafe>(MoveTemp(Def));
	});
}

void UNaeonUniverseSubsystem::TickPrepare()
{
	if (!Prepare)
	{
		return;
	}
	if (!Prepare->System && Prepare->Task.IsValid() && Prepare->Task.IsCompleted())
	{
		Prepare->System = Prepare->Task.GetResult();
		Prepare->Task = {};
	}
	if (!Prepare->System || Prepare->bRootsStarted)
	{
		WarmPreparedMesh();
		return;
	}
	Prepare->bRootsStarted = true;
	const int32 BodyCount = static_cast<int32>(Prepare->System->Bodies().size());
	for (int32 Body = 0; Body < BodyCount; ++Body)
	{
		for (const Naeon::PatchId& Root : Naeon::PlanetLod::Roots())
		{
			FNaeonPrepare::FRoot Item;
			Item.Body = Body;
			Item.Patch = Root;
			Item.Build = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Source = Prepare->System, Body, Root] {
				const ANaeonPlanet::FGeometry Built = ANaeonPlanet::BuildGeometry(Source->Bodies()[Body].Ground, Root);
				FNaeonPrepare::FGeometry Geometry;
				Geometry.CenterCm = Built.CenterCm;
				Geometry.Positions = Built.Positions;
				Geometry.Normals = Built.Normals;
				return Geometry;
			});
			Prepare->Roots.Add(MoveTemp(Item));
		}
	}
	WarmPreparedMesh();
}

void UNaeonUniverseSubsystem::WarmPreparedMesh()
{
	if (!Prepare || Prepare->bMeshWarmed || !Sky)
	{
		return;
	}
	FNaeonPrepare::FRoot* Ready = Prepare->Roots.FindByPredicate([](const FNaeonPrepare::FRoot& Item) {
		return Item.Build.IsValid() && Item.Build.IsCompleted();
	});
	if (!Ready)
	{
		return;
	}
	Prepare->bMeshWarmed = true;
	const FNaeonPrepare::FGeometry& Geometry = Ready->Build.GetResult();
	if (!WarmMesh)
	{
		WarmMesh = NewObject<UProceduralMeshComponent>(Sky);
		WarmMesh->SetupAttachment(Sky->GetRootComponent());
		WarmMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WarmMesh->SetVisibility(false);
		WarmMesh->RegisterComponent();
	}
	TArray<int32> Triangles;
	if (Geometry.Positions.Num() >= 3)
	{
		Triangles = {0, 1, 2};
	}
	WarmMesh->CreateMeshSection(0, Geometry.Positions, Triangles, Geometry.Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	WarmMesh->PrecachePSOs();
}

void UNaeonUniverseSubsystem::DropPrepare()
{
	Prepare.Reset();
	if (WarmMesh)
	{
		WarmMesh->DestroyComponent();
		WarmMesh = nullptr;
	}
}

void UNaeonUniverseSubsystem::NoteFrameCost(const TCHAR* Scope, double Ms)
{
	FrameCosts.FindOrAdd(FName(Scope)) += Ms;
}

void UNaeonUniverseSubsystem::ClearFrameCosts()
{
	FrameCosts.Reset();
}

FString UNaeonUniverseSubsystem::DescribeFrame() const
{
	static const TCHAR* Order[] = {TEXT("swap"), TEXT("layer"), TEXT("ship"), TEXT("walk"), TEXT("planets"), TEXT("upload"), TEXT("stream"), TEXT("sky"), TEXT("universe")};
	FString Line;
	for (const TCHAR* Scope : Order)
	{
		if (const double* Ms = FrameCosts.Find(FName(Scope)))
		{
			if (!Line.IsEmpty())
			{
				Line += TEXT(", ");
			}
			Line += FString::Printf(TEXT("%s %.1f"), Scope, *Ms);
		}
	}
	return Line.IsEmpty() ? TEXT("no timed scope") : Line;
}
