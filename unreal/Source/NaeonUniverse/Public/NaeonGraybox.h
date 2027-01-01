#pragma once

#include "Components/SceneComponent.h"

#include "NaeonGraybox.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UENUM()
enum class ENaeonShape : uint8
{
	Cube,
	Cylinder,
	Cone,
	Sphere
};

// Placeholder geometry from engine shapes until the generated assets arrive. Sizes are in metres.
UCLASS()
class NAEONUNIVERSE_API UNaeonGraybox : public USceneComponent
{
	GENERATED_BODY()

public:
	UNaeonGraybox();

	UStaticMeshComponent* AddPart(ENaeonShape Shape, const FVector& CenterM, const FVector& SizeM, const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator);

	// Hidden parts stay out of the scene. Visibility still walks a registered primitive that is only hidden.
	void SetPartsInScene(bool bInScene);

	// Collision of the parts added after the call. Solid by default.
	void SetSolid(bool bInSolid) { bSolid = bInSolid; }

	UMaterialInstanceDynamic* MakeMaterial(const FLinearColor& Color);

private:
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> Shapes;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BaseMaterial;

	bool bSolid = true;
};
