#pragma once

#include "GameFramework/Actor.h"
#include "NaeonCore/PlanetLod.h"
#include "NaeonCore/StarSystem.h"
#include "Tasks/Task.h"

#include "NaeonPlanet.generated.h"

class UMaterialInstanceDynamic;
class UNaeonGraybox;
class UProceduralMeshComponent;

// Ground of one body: turns the decisions of Naeon::PlanetLod into mesh components. Geometry is computed on worker
// threads, the game thread only hands it over.
UCLASS(NotPlaceable, Transient)
class ANaeonPlanet : public AActor
{
	GENERATED_BODY()

public:
	ANaeonPlanet();

	struct FGeometry
	{
		FVector CenterCm = FVector::ZeroVector;
		TArray<FVector> Positions;
		TArray<FVector> Normals;
	};

	void Init(const TSharedRef<const Naeon::StarSystem, ESPMode::ThreadSafe>& InSystem, int32 InBody, bool bBuildRoots = true);
	// Geometry already built while the ship was in the tunnel. The game thread only hands it over.
	void AcceptRoot(const Naeon::PatchId& Id, FGeometry Geometry);
	void AdoptRootTask(const Naeon::PatchId& Id, UE::Tasks::TTask<FGeometry> Task);
	void QueueRoot(const Naeon::PatchId& Id);
	void UpdateViewers(const std::vector<Naeon::Vec3>& BodyViewers);
	void SetUploadLimit(int32 Limit) { UploadLimit = Limit; }
	// The system is leaving. Meshes come down a few per frame, then the actor can go.
	void BeginLeave();
	bool RetireLeave(int32& Budget);

	static FGeometry BuildGeometry(const Naeon::Terrain& Ground, const Naeon::PatchId& Id);

	bool IsGroundReady(const Naeon::Vec3& UnitDirection) const;

	// Meshes still alive, meshes on screen, builds not handed over yet, and meshes waiting to be destroyed.
	void CountMeshes(int32& OutMeshes, int32& OutVisible, int32& OutBuilds, int32& OutRetired) const;
	double GetUploadMs() const { return UploadMs; }

private:
	struct FBuild
	{
		Naeon::PatchId Id;
		UE::Tasks::TTask<FGeometry> Task;
	};

	const Naeon::Terrain& GetGround() const { return System->Bodies()[Body].Ground; }
	bool IsSolid(const Naeon::PatchId& Id) const { return Id.Level + 1 >= Lod->MaxLevel(); }

	void AddMesh(const Naeon::PatchId& Id, const FGeometry& Geometry);
	void ShowMesh(const Naeon::PatchId& Id, bool bVisible);
	void DropMesh(const Naeon::PatchId& Id);
	void EnableCookedCollision();
	void RetireMeshes();
	bool IsCollisionCooked(const UProceduralMeshComponent& Mesh) const;
	UProceduralMeshComponent* MakeMesh();

	TSharedPtr<const Naeon::StarSystem, ESPMode::ThreadSafe> System;
	int32 Body = 0;
	TUniquePtr<Naeon::PlanetLod> Lod;
	TArray<int32> Triangles;
	TArray<FBuild> Builds;
	TArray<TPair<Naeon::PatchId, FGeometry>> ReadyRoots;
	int32 UploadLimit = 2;

	UPROPERTY()
	TObjectPtr<UNaeonGraybox> Graybox;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY(Transient)
	TMap<uint64, TObjectPtr<UProceduralMeshComponent>> Meshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> FreeMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> RetiredMeshes;

	double UploadMs = 0.0;
};
