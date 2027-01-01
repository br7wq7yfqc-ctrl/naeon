#include "NaeonPrecache.h"

#include "NaeonGraybox.h"

#include "Components/PrimitiveComponent.h"
#include "Components/TextRenderComponent.h"
#include "ProceduralMeshComponent.h"

ANaeonPrecache::ANaeonPrecache()
{
	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	Graybox->SetSolid(false);
	SetRootComponent(Graybox);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	Ground = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Graybox);
	Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ground->bUseAsyncCooking = true;

	Sign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Sign"));
	Sign->SetupAttachment(Graybox);
}

void ANaeonPrecache::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Color(0.2f, 0.2f, 0.2f);
	Graybox->AddPart(ENaeonShape::Cube, FVector::ZeroVector, FVector::OneVector, Color);
	Graybox->AddPart(ENaeonShape::Cylinder, FVector(2.0, 0.0, 0.0), FVector::OneVector, Color);
	Graybox->AddPart(ENaeonShape::Cone, FVector(4.0, 0.0, 0.0), FVector::OneVector, Color);
	Graybox->AddPart(ENaeonShape::Sphere, FVector(6.0, 0.0, 0.0), FVector::OneVector, Color);
	Ground->SetMaterial(0, Graybox->MakeMaterial(Color));
	// The ground that carries the ship is a colliding procedural mesh. The first landing must not compile that path.
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->CreateMeshSection(0, {FVector::ZeroVector, FVector(100.0, 0.0, 0.0), FVector(0.0, 100.0, 0.0)}, {0, 1, 2},
		{FVector::UpVector, FVector::UpVector, FVector::UpVector}, {}, {}, {}, true);
	Sign->SetText(FText::FromString(TEXT("Pad")));
	Ground->PrecachePSOs();
	Sign->PrecachePSOs();
	// The shapes have compiled their pipelines. A hidden actor still leaves registered parts in visibility.
	Graybox->SetPartsInScene(false);
	if (Ground->IsRegistered())
	{
		Ground->UnregisterComponent();
	}
	if (Sign->IsRegistered())
	{
		Sign->UnregisterComponent();
	}
}
