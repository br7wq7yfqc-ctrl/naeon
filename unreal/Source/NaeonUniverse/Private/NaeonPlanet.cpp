#include "NaeonPlanet.h"

#include "NaeonCore/CubeSphere.h"
#include "NaeonGraybox.h"
#include "NaeonUnits.h"

#include "Engine/CollisionProfile.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 PatchQuads = 32;
// Creating a mesh costs game thread time, so a burst of finished patches is spread over frames.
constexpr int32 MaxNewMeshesPerFrame = 2;
// Working budget: one upload may finish, the next waits for the following frame.
constexpr double MeshUploadBudgetS = 0.004;
// Destroying a released patch also cooks collision again, so the burst is spread out.
constexpr int32 MaxRetirePerFrame = 4;
constexpr int32 MaxPooledMeshes = 24;

FLinearColor GroundColor(Naeon::Faction Owner)
{
	switch (Owner)
	{
	case Naeon::Faction::Cybernex: return FLinearColor(0.13f, 0.10f, 0.07f);
	case Naeon::Faction::Grot: return FLinearColor(0.11f, 0.07f, 0.05f);
	default: return FLinearColor(0.10f, 0.10f, 0.11f);
	}
}
}

ANaeonPlanet::ANaeonPlanet()
{
	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	SetRootComponent(Graybox);
}

void ANaeonPlanet::Init(const TSharedRef<const Naeon::StarSystem, ESPMode::ThreadSafe>& InSystem, int32 InBody, bool bBuildRoots)
{
	System = InSystem;
	Body = InBody;
	Lod = MakeUnique<Naeon::PlanetLod>(GetGround());
	Material = Graybox->MakeMaterial(GroundColor(System->Bodies()[Body].Def.Owner));
	for (const std::uint32_t Index : Naeon::BuildPatchIndices(PatchQuads))
	{
		Triangles.Add(static_cast<int32>(Index));
	}
	if (!bBuildRoots)
	{
		return;
	}
	// Root geometry is built on worker threads, the same way as every finer patch.
	for (const Naeon::PatchId& Root : Naeon::PlanetLod::Roots())
	{
		Builds.Add({Root, UE::Tasks::Launch(UE_SOURCE_LOCATION, [Source = System, BodyIndex = Body, Root] {
			return BuildGeometry(Source->Bodies()[BodyIndex].Ground, Root);
		})});
	}
}

void ANaeonPlanet::AcceptRoot(const Naeon::PatchId& Id, FGeometry Geometry)
{
	ReadyRoots.Add({Id, MoveTemp(Geometry)});
}

void ANaeonPlanet::AdoptRootTask(const Naeon::PatchId& Id, UE::Tasks::TTask<FGeometry> Task)
{
	Builds.Add({Id, MoveTemp(Task)});
}

void ANaeonPlanet::QueueRoot(const Naeon::PatchId& Id)
{
	Builds.Add({Id, UE::Tasks::Launch(UE_SOURCE_LOCATION, [Source = System, BodyIndex = Body, Id] {
		return BuildGeometry(Source->Bodies()[BodyIndex].Ground, Id);
	})});
}

ANaeonPlanet::FGeometry ANaeonPlanet::BuildGeometry(const Naeon::Terrain& Ground, const Naeon::PatchId& Id)
{
	const Naeon::PatchMesh Source = Naeon::BuildPatchMesh(Ground, Id, PatchQuads);
	FGeometry Result;
	Result.CenterCm = NaeonUnits::ToCm(Source.Center);
	Result.Positions.Reserve(static_cast<int32>(Source.Positions.size()));
	Result.Normals.Reserve(static_cast<int32>(Source.Normals.size()));
	for (const Naeon::Vec3& Position : Source.Positions)
	{
		Result.Positions.Add(NaeonUnits::ToCm(Position));
	}
	for (const Naeon::Vec3& Normal : Source.Normals)
	{
		Result.Normals.Add(NaeonUnits::ToVector(Normal));
	}
	return Result;
}

void ANaeonPlanet::UpdateViewers(const std::vector<Naeon::Vec3>& BodyViewers)
{
	const double Started = FPlatformTime::Seconds();
	int32 NewMeshes = 0;
	const int32 Limit = FMath::Clamp(UploadLimit, 1, MaxNewMeshesPerFrame);
	while (ReadyRoots.Num() > 0 && NewMeshes < Limit)
	{
		if (NewMeshes > 0 && FPlatformTime::Seconds() - Started > MeshUploadBudgetS)
		{
			break;
		}
		AddMesh(ReadyRoots[0].Key, ReadyRoots[0].Value);
		Lod->MarkReady(ReadyRoots[0].Key);
		ReadyRoots.RemoveAt(0);
		++NewMeshes;
	}
	for (int32 Index = 0; Index < Builds.Num() && NewMeshes < Limit;)
	{
		if (!Builds[Index].Task.IsCompleted())
		{
			++Index;
			continue;
		}
		// The first finished patch of the frame is always handed over, so a slow upload cannot stall the ground.
		if (NewMeshes > 0 && FPlatformTime::Seconds() - Started > MeshUploadBudgetS)
		{
			break;
		}
		AddMesh(Builds[Index].Id, Builds[Index].Task.GetResult());
		Lod->MarkReady(Builds[Index].Id);
		Builds.RemoveAt(Index);
		++NewMeshes;
	}
	UploadMs = 1000.0 * (FPlatformTime::Seconds() - Started);

	const Naeon::PlanetLod::Changes Changes = Lod->Update(BodyViewers);
	for (const Naeon::PatchId& Id : Changes.Build)
	{
		// The task owns a reference to the system: it may outlive this actor.
		Builds.Add({Id, UE::Tasks::Launch(UE_SOURCE_LOCATION, [Source = System, BodyIndex = Body, Id] {
			return BuildGeometry(Source->Bodies()[BodyIndex].Ground, Id);
		})});
	}
	// Show before hide: for one frame two levels overlap, which is invisible, while a hole would not be.
	for (const Naeon::PatchId& Id : Changes.Show)
	{
		ShowMesh(Id, true);
	}
	for (const Naeon::PatchId& Id : Changes.Hide)
	{
		ShowMesh(Id, false);
	}
	for (const Naeon::PatchId& Id : Changes.Release)
	{
		DropMesh(Id);
	}
	EnableCookedCollision();
	RetireMeshes();
}

bool ANaeonPlanet::IsGroundReady(const Naeon::Vec3& UnitDirection) const
{
	if (!Lod || Lod->VisibleLevelAt(UnitDirection) != Lod->MaxLevel())
	{
		return false;
	}
	const TObjectPtr<UProceduralMeshComponent>* Mesh = Meshes.Find(Naeon::PatchAt(UnitDirection, Lod->MaxLevel()).Key());
	return Mesh && *Mesh && IsCollisionCooked(**Mesh);
}

void ANaeonPlanet::CountMeshes(int32& OutMeshes, int32& OutVisible, int32& OutBuilds, int32& OutRetired) const
{
	OutMeshes = Meshes.Num();
	OutVisible = 0;
	for (const TPair<uint64, TObjectPtr<UProceduralMeshComponent>>& Pair : Meshes)
	{
		OutVisible += Pair.Value && Pair.Value->IsRegistered() && Pair.Value->IsVisible() ? 1 : 0;
	}
	OutBuilds = Builds.Num() + ReadyRoots.Num();
	OutRetired = RetiredMeshes.Num() + FreeMeshes.Num();
}

UProceduralMeshComponent* ANaeonPlanet::MakeMesh()
{
	if (FreeMeshes.Num() > 0)
	{
		return FreeMeshes.Pop();
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->bUseAsyncCooking = true;
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetupAttachment(GetRootComponent());
	if (!Mesh->IsRegistered())
	{
		Mesh->RegisterComponent();
	}
	return Mesh;
}

bool ANaeonPlanet::IsCollisionCooked(const UProceduralMeshComponent& Mesh) const
{
	// Async cooking leaves the body empty until the worker finishes. Collision stays off until then.
	return Mesh.ProcMeshBodySetup && Mesh.ProcMeshBodySetup->bCreatedPhysicsMeshes;
}

void ANaeonPlanet::AddMesh(const Naeon::PatchId& Id, const FGeometry& Geometry)
{
	UProceduralMeshComponent* Mesh = MakeMesh();
	Mesh->SetVisibility(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeLocation(Geometry.CenterCm);
	Mesh->SetCastShadow(true);
	// From a kilometre up the local slopes are only a few degrees, and the lit ground reads as one sheet.
	// The shading normal is tilted farther from straight up. The mesh itself stays where the flight model lands.
	// Working value.
	constexpr double NormalGain = 5.0;
	TArray<FVector> Shaded;
	Shaded.Reserve(Geometry.Normals.Num());
	for (int32 Index = 0; Index < Geometry.Normals.Num(); ++Index)
	{
		const FVector Up = (Geometry.CenterCm + Geometry.Positions[Index]).GetSafeNormal();
		const FVector Normal = Geometry.Normals[Index].GetSafeNormal();
		Shaded.Add((Up + (Normal - Up) * NormalGain).GetSafeNormal());
	}
	Mesh->CreateMeshSection(0, Geometry.Positions, Triangles, Shaded, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), IsSolid(Id));
	Mesh->SetMaterial(0, Material);
	Mesh->PrecachePSOs();
	// The patch is not on screen yet. A hidden registered mesh is still walked by visibility.
	Mesh->UnregisterComponent();
	Meshes.Add(Id.Key(), Mesh);
}

void ANaeonPlanet::ShowMesh(const Naeon::PatchId& Id, bool bVisible)
{
	UProceduralMeshComponent* Mesh = Meshes.FindChecked(Id.Key());
	if (bVisible && !Mesh->IsRegistered())
	{
		Mesh->RegisterComponent();
	}
	Mesh->SetVisibility(bVisible);
	// Collision waits until the cook has finished. Turning it on earlier cooks the same mesh on the game thread.
	const bool bSolidReady = bVisible && IsSolid(Id) && IsCollisionCooked(*Mesh);
	Mesh->SetCollisionEnabled(bSolidReady ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (!bVisible && Mesh->IsRegistered())
	{
		Mesh->UnregisterComponent();
	}
}

void ANaeonPlanet::EnableCookedCollision()
{
	for (const TPair<uint64, TObjectPtr<UProceduralMeshComponent>>& Pair : Meshes)
	{
		UProceduralMeshComponent* Mesh = Pair.Value;
		if (!Mesh || !Mesh->IsRegistered() || !Mesh->IsVisible() || Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const Naeon::PatchId Id{
			static_cast<std::uint8_t>(Pair.Key >> 61),
			static_cast<std::uint8_t>((Pair.Key >> 56) & 0x1f),
			static_cast<std::uint32_t>((Pair.Key >> 28) & 0x0fffffff),
			static_cast<std::uint32_t>(Pair.Key & 0x0fffffff)};
		if (IsSolid(Id) && IsCollisionCooked(*Mesh))
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
}

void ANaeonPlanet::DropMesh(const Naeon::PatchId& Id)
{
	Builds.RemoveAll([&Id](const FBuild& Build) { return Build.Id == Id; });
	ReadyRoots.RemoveAll([&Id](const TPair<Naeon::PatchId, FGeometry>& Root) { return Root.Key == Id; });
	TObjectPtr<UProceduralMeshComponent> Mesh;
	if (Meshes.RemoveAndCopyValue(Id.Key(), Mesh))
	{
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Mesh->IsRegistered())
		{
			Mesh->UnregisterComponent();
		}
		RetiredMeshes.Add(Mesh);
	}
}

void ANaeonPlanet::BeginLeave()
{
	Builds.Reset();
	ReadyRoots.Reset();
	TArray<uint64> Keys;
	Meshes.GetKeys(Keys);
	for (const uint64 Key : Keys)
	{
		TObjectPtr<UProceduralMeshComponent> Mesh;
		if (Meshes.RemoveAndCopyValue(Key, Mesh) && Mesh)
		{
			Mesh->SetVisibility(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (Mesh->IsRegistered())
			{
				Mesh->UnregisterComponent();
			}
			RetiredMeshes.Add(Mesh);
		}
	}
	for (UProceduralMeshComponent* Mesh : FreeMeshes)
	{
		if (Mesh)
		{
			if (Mesh->IsRegistered())
			{
				Mesh->UnregisterComponent();
			}
			RetiredMeshes.Add(Mesh);
		}
	}
	FreeMeshes.Reset();
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

bool ANaeonPlanet::RetireLeave(int32& Budget)
{
	while (Budget > 0 && RetiredMeshes.Num() > 0)
	{
		UProceduralMeshComponent* Mesh = RetiredMeshes.Pop();
		if (Mesh)
		{
			Mesh->DestroyComponent();
		}
		--Budget;
	}
	return RetiredMeshes.Num() == 0 && Meshes.Num() == 0;
}

void ANaeonPlanet::RetireMeshes()
{
	const int32 Last = FMath::Min(MaxRetirePerFrame, RetiredMeshes.Num());
	for (int32 Index = 0; Index < Last; ++Index)
	{
		UProceduralMeshComponent* Mesh = RetiredMeshes[Index];
		Mesh->ClearAllMeshSections();
		if (Mesh->IsRegistered())
		{
			Mesh->UnregisterComponent();
		}
		if (FreeMeshes.Num() < MaxPooledMeshes)
		{
			FreeMeshes.Add(Mesh);
		}
		else
		{
			Mesh->DestroyComponent();
		}
	}
	RetiredMeshes.RemoveAt(0, Last);
}
