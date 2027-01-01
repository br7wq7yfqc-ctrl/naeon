#pragma once

#include "NaeonCore/StarSystem.h"
#include "NaeonCore/Streaming.h"
#include "NaeonPrepare.h"
#include "NaeonUnits.h"
#include "Subsystems/WorldSubsystem.h"

#include "NaeonUniverseSubsystem.generated.h"

class ANaeonGate;
class ANaeonLocation;
class ANaeonPlanet;
class ANaeonSky;
class UProceduralMeshComponent;

// Keeps one star system in a world: ground, sky, gates and the locations around every player. The world itself is never
// reloaded while players travel inside the system or cross a gate.
UCLASS(Config = Game)
class NAEONUNIVERSE_API UNaeonUniverseSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UNaeonUniverseSubsystem();
	virtual ~UNaeonUniverseSubsystem() override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaS) override;
	virtual TStatId GetStatId() const override;

	// False when the system file is missing or broken; the log names the reason.
	bool IsLoaded() const { return System.IsValid(); }
	const Naeon::StarSystem& GetSystem() const { return *System; }

	// Replaces the planets, gates and locations. The world stays the same. False when the file is missing or broken.
	// A gate crossing also needs a gate back; a jump does not.
	bool EnterSystem(const FString& Id, bool bNeedReturnGate = true);
	bool HasSystemFile(const FString& Id) const;
	// Builds the destination on a worker while the tunnel or the gate spool is still running.
	void PrepareSystem(const FString& Id);

	// The only crossing between world and system positions. The star is at the world origin.
	FVector ToWorld(const Naeon::Vec3& SystemM) const { return NaeonUnits::ToCm(SystemM); }
	Naeon::Vec3 ToSystem(const FVector& WorldCm) const { return NaeonUnits::ToMetres(WorldCm); }

	// The finest ground is on screen under this point, and its collision has finished cooking.
	bool IsGroundReady(const Naeon::Vec3& SystemM) const;
	bool IsLocationReady(int32 Location) const;

	// One line for the automation log: what is still loaded, and how many actors still tick.
	FString DescribeLoad() const;
	// Cheap timings of the frame that just ended. No walk over actors or meshes.
	FString DescribeFrame() const;
	void NoteFrameCost(const TCHAR* Scope, double Ms);
	void ClearFrameCosts();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	std::vector<Naeon::Viewer> CollectViewers() const;
	void StreamLocations(const std::vector<Naeon::Viewer>& Viewers);
	bool ReadSystem(const FString& Id, Naeon::SystemDef& Out) const;
	void SpawnSystem();
	void ClearSystem();
	void TickLeave();
	void TickPrepare();
	void DropPrepare();
	void WarmPreparedMesh();
	void BindFrameScopes();
	void NoteEngineFrame();

	UPROPERTY(Config)
	FString SystemId;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ANaeonPlanet>> Planets;

	// By index in the system file; null while the location is not in memory.
	UPROPERTY(Transient)
	TArray<TObjectPtr<ANaeonLocation>> Locations;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ANaeonGate>> Gates;

	// Hidden actors of the system that was left. Destroyed a few meshes per frame.
	UPROPERTY(Transient)
	TArray<TObjectPtr<ANaeonPlanet>> LeavingPlanets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> LeavingActors;

	UPROPERTY(Transient)
	TObjectPtr<ANaeonSky> Sky;

	// Shared with the worker threads that build the ground.
	TSharedPtr<const Naeon::StarSystem, ESPMode::ThreadSafe> System;
	Naeon::LocationStreamer Streamer;
	double LastTickMs = 0.0;
	bool bDescribeAfterSwap = false;
	int32 ArrivalFrames = 0;

	TMap<FName, double> FrameCosts;
	TMap<FName, double> LastFrameCosts;
	mutable double FlushSeenMs = 0.0;
	double LastFlushMs = 0.0;
	double GcStartedS = 0.0;
	FDelegateHandle PreGcHandle;
	FDelegateHandle PostGcHandle;
	FDelegateHandle EndFrameHandle;

	TUniquePtr<FNaeonPrepare> Prepare;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> WarmMesh;
};
