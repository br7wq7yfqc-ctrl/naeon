#include "NaeonGraybox.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UNaeonGraybox::UNaeonGraybox()
{
	// Same order as ENaeonShape. Every engine shape fits a one metre cube.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Shapes = {Cube.Object, Cylinder.Object, Cone.Object, Sphere.Object};
	BaseMaterial = Material.Object;
}

UStaticMeshComponent* UNaeonGraybox::AddPart(ENaeonShape Shape, const FVector& CenterM, const FVector& SizeM, const FLinearColor& Color, const FRotator& Rotation)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetStaticMesh(Shapes[static_cast<int32>(Shape)]);
	Part->SetMaterial(0, MakeMaterial(Color));
	Part->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	Part->SetupAttachment(this);
	Part->SetRelativeTransform(FTransform(Rotation, CenterM * 100.0, SizeM));
	Part->RegisterComponent();
	Part->PrecachePSOs();
	// A hidden owner still leaves registered parts in the visibility pass. Take them out until the actor is shown.
	if (GetOwner() && GetOwner()->IsHidden())
	{
		Part->UnregisterComponent();
	}
	return Part;
}

void UNaeonGraybox::SetPartsInScene(bool bInScene)
{
	TArray<USceneComponent*> Children;
	GetChildrenComponents(false, Children);
	for (USceneComponent* Child : Children)
	{
		UPrimitiveComponent* Part = Cast<UPrimitiveComponent>(Child);
		if (!Part)
		{
			continue;
		}
		if (bInScene && !Part->IsRegistered())
		{
			Part->RegisterComponent();
		}
		else if (!bInScene && Part->IsRegistered())
		{
			Part->UnregisterComponent();
		}
	}
}

UMaterialInstanceDynamic* UNaeonGraybox::MakeMaterial(const FLinearColor& Color)
{
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	return Material;
}
