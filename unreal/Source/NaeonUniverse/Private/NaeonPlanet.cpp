#include "NaeonPlanet.h"

#include "NaeonGraybox.h"
#include "NaeonUnits.h"

#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 PatchQuads = 32;
// Creating a mesh costs game thread time, so a burst of finished patches is spread over frames.
constexpr int32 MaxNewMeshesPerFrame = 4;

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

void ANaeonPlanet::Init(const TSharedRef<const Naeon::StarSystem, ESPMode::ThreadSafe>& InSystem, int32 InBody)
{
	System = InSystem;
	Body = InBody;
	Lod = MakeUnique<Naeon::PlanetLod>(GetGround());
	Material = Graybox->MakeMaterial(GroundColor(System->Bodies()[Body].Def.Owner));
	for (const std::uint32_t Index : Naeon::BuildPatchIndices(PatchQuads))
	{
		Triangles.Add(static_cast<int32>(Index));
	}
	// Root geometry is built on worker threads, the same way as every finer patch.
	for (const Naeon::PatchId& Root : Naeon::PlanetLod::Roots())
	{
		Builds.Add({Root, UE::Tasks::Launch(UE_SOURCE_LOCATION, [Source = System, BodyIndex = Body, Root] {
			return BuildGeometry(Source->Bodies()[BodyIndex].Ground, Root);
		})});
	}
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
	int32 NewMeshes = 0;
	for (int32 Index = 0; Index < Builds.Num() && NewMeshes < MaxNewMeshesPerFrame;)
	{
		if (!Builds[Index].Task.IsCompleted())
		{
			++Index;
			continue;
		}
		AddMesh(Builds[Index].Id, Builds[Index].Task.GetResult());
		Lod->MarkReady(Builds[Index].Id);
		Builds.RemoveAt(Index);
		++NewMeshes;
	}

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
}

bool ANaeonPlanet::IsGroundReady(const Naeon::Vec3& UnitDirection) const
{
	return Lod && Lod->VisibleLevelAt(UnitDirection) == Lod->MaxLevel();
}

void ANaeonPlanet::AddMesh(const Naeon::PatchId& Id, const FGeometry& Geometry)
{
	UProceduralMeshComponent* Mesh = nullptr;
	if (FreeMeshes.Num() > 0)
	{
		Mesh = FreeMeshes.Pop();
	}
	else
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->bUseAsyncCooking = true;
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->RegisterComponent();
	}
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
	Meshes.Add(Id.Key(), Mesh);
}

void ANaeonPlanet::ShowMesh(const Naeon::PatchId& Id, bool bVisible)
{
	UProceduralMeshComponent* Mesh = Meshes.FindChecked(Id.Key());
	Mesh->SetVisibility(bVisible);
	Mesh->SetCollisionEnabled(bVisible && IsSolid(Id) ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void ANaeonPlanet::DropMesh(const Naeon::PatchId& Id)
{
	Builds.RemoveAll([&Id](const FBuild& Build) { return Build.Id == Id; });
	TObjectPtr<UProceduralMeshComponent> Mesh;
	if (Meshes.RemoveAndCopyValue(Id.Key(), Mesh))
	{
		Mesh->ClearAllMeshSections();
		FreeMeshes.Add(Mesh);
	}
}
