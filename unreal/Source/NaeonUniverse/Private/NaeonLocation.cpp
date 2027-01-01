#include "NaeonLocation.h"

#include "NaeonGraybox.h"
#include "NaeonUniverseLog.h"
#include "NaeonUnits.h"

#include "Components/TextRenderComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Math/RandomStream.h"

namespace
{
// A pad is a few dozen parts. Spreading them keeps the frame that first sees the pad from building them all at once.
constexpr int32 PartsPerFrame = 4;
}

ANaeonLocation::ANaeonLocation()
{
	PrimaryActorTick.bCanEverTick = true;
	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	SetRootComponent(Graybox);
	SetActorHiddenInGame(true);
}

void ANaeonLocation::Init(const Naeon::StarSystem& System, int32 Index)
{
	const Naeon::LocationDef& Def = System.Def().Locations[Index];
	if (!Def.Level.empty())
	{
		const FString LevelPath = UTF8_TO_TCHAR(Def.Level.c_str());
		ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), LevelPath, GetActorTransform());
		// The package, and the World Partition cells of a large location, load on the async thread.
		Params.bInitiallyVisible = false;
		bool bFound = false;
		Level = ULevelStreamingDynamic::LoadLevelInstance(Params, bFound);
		if (bFound && Level)
		{
			Level->bShouldBlockOnLoad = false;
			Level->SetShouldBeVisible(false);
			return;
		}
		// Levels come from the asset bucket, and this machine may not have them.
		Level = nullptr;
		UE_LOG(LogNaeonUniverse, Warning, TEXT("Level %s not found, %s is a graybox"), *LevelPath, UTF8_TO_TCHAR(Def.Id.c_str()));
	}
	QueueGraybox(Def, FindRoads(System, Index));
	bGraybox = true;
}

bool ANaeonLocation::IsReady() const
{
	return bReady || (Level && Level->IsLevelLoaded() && Level->IsLevelVisible());
}

void ANaeonLocation::Tick(float DeltaS)
{
	Super::Tick(DeltaS);
	if (bReady)
	{
		return;
	}
	if (Level)
	{
		if (Level->IsLevelLoaded())
		{
			Level->SetShouldBeVisible(true);
			SetActorHiddenInGame(false);
		}
		return;
	}
	if (!bGraybox)
	{
		return;
	}
	AddQueuedParts();
}

void ANaeonLocation::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Level)
	{
		Level->SetIsRequestingUnloadAndRemoval(true);
	}
	Super::EndPlay(Reason);
}

TArray<FVector> ANaeonLocation::FindRoads(const Naeon::StarSystem& System, int32 Index) const
{
	constexpr double WalkingDistanceM = 3000.0;
	const Naeon::Vec3 Here = System.Anchors()[Index].Position;
	TArray<FVector> Roads;
	for (const Naeon::StarSystem::Anchor& Other : System.Anchors())
	{
		const double AwayM = Naeon::Distance(Here, Other.Position);
		if (AwayM > 0.0 && AwayM < WalkingDistanceM)
		{
			Roads.Add(GetActorQuat().UnrotateVector(NaeonUnits::ToVector(Other.Position - Here)).GetSafeNormal2D());
		}
	}
	return Roads;
}

void ANaeonLocation::QueueGraybox(const Naeon::LocationDef& Def, const TArray<FVector>& Roads)
{
	const FLinearColor Concrete(0.16f, 0.17f, 0.18f);
	const FLinearColor Marking(0.55f, 0.32f, 0.05f);
	const FLinearColor Panel(0.30f, 0.33f, 0.36f);
	const FLinearColor Beacon(0.05f, 0.45f, 0.60f);

	// The plate stands a little above the ground so that the two surfaces do not fight for pixels.
	Pending.Add({ENaeonShape::Cylinder, FVector(0.0, 0.0, -0.45), FVector(60.0, 60.0, 1.0), Concrete});
	for (const double Side : {-1.0, 1.0})
	{
		Pending.Add({ENaeonShape::Cube, FVector(0.0, Side * 12.0, 0.06), FVector(24.0, 1.0, 0.02), Marking});
		Pending.Add({ENaeonShape::Cube, FVector(Side * 12.0, 0.0, 0.06), FVector(1.0, 24.0, 0.02), Marking});
	}

	// Buildings stand around the plate; the name of the location fixes the layout for every player.
	constexpr int32 Slots = 10;
	constexpr double RoadHalfWidthM = 30.0;
	FRandomStream Random(static_cast<int32>(GetTypeHash(FString(UTF8_TO_TCHAR(Def.Id.c_str())))));
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		const FRotator Facing(0.0, 360.0 * Slot / Slots + Random.FRandRange(-5.0, 5.0), 0.0);
		const double HeightM = Random.FRandRange(4.0, 16.0);
		const FVector SizeM(Random.FRandRange(8.0, 18.0), Random.FRandRange(10.0, 26.0), HeightM);
		const FVector PlaceM = Facing.Vector() * Random.FRandRange(50.0, 0.8 * Def.FlatRadiusM);
		const bool bOnRoad = Roads.ContainsByPredicate([&PlaceM](const FVector& Road) {
			return (PlaceM | Road) > 0.0 && FVector::VectorPlaneProject(PlaceM, Road).Size() < RoadHalfWidthM;
		});
		if (!bOnRoad)
		{
			Pending.Add({ENaeonShape::Cube, PlaceM + FVector(0.0, 0.0, HeightM * 0.5), SizeM, Panel, Facing});
		}
	}

	constexpr double MastM = 30.0;
	const FVector MastFoot(-34.0, 0.0, 0.0);
	Pending.Add({ENaeonShape::Cylinder, MastFoot + FVector(0.0, 0.0, MastM * 0.5), FVector(0.8, 0.8, MastM), Panel});
	Pending.Add({ENaeonShape::Sphere, MastFoot + FVector(0.0, 0.0, MastM), FVector(3.0, 3.0, 3.0), Beacon});
	SignText = UTF8_TO_TCHAR(Def.Id.c_str());
}

void ANaeonLocation::AddQueuedParts()
{
	const int32 Last = FMath::Min(NextPart + PartsPerFrame, Pending.Num());
	for (; NextPart < Last; ++NextPart)
	{
		const FPart& Part = Pending[NextPart];
		Graybox->AddPart(Part.Shape, Part.CenterM, Part.SizeM, Part.Color, Part.Rotation);
	}
	if (NextPart >= Pending.Num())
	{
		FinishGraybox();
	}
}

void ANaeonLocation::FinishGraybox()
{
	UTextRenderComponent* Sign = NewObject<UTextRenderComponent>(this);
	Sign->SetText(FText::FromString(SignText));
	Sign->SetHorizontalAlignment(EHTA_Center);
	Sign->SetWorldSize(400.0f);
	Sign->SetTextRenderColor(FColor(90, 220, 255));
	Sign->SetupAttachment(Graybox);
	Sign->SetRelativeLocation((FVector(-34.0, 0.0, 0.0) + FVector(1.0, 0.0, 20.0)) * 100.0);
	Sign->RegisterComponent();
	Graybox->SetPartsInScene(true);
	SetActorHiddenInGame(false);
	bReady = true;
}
