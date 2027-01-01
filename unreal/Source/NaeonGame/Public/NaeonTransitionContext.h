#pragma once

#include "CoreMinimal.h"

#include "NaeonTransitionContext.generated.h"

// Layer ids, docs/rules/18 section 2.
namespace NaeonLayer
{
inline const FName Space(TEXT("space"));
inline const FName Surface(TEXT("tps"));
}

USTRUCT()
struct FNaeonCargoItem
{
	GENERATED_BODY()

	UPROPERTY()
	FName ItemId;

	UPROPERTY()
	int32 Qty = 0;
};

// What a player keeps when the layer changes, docs/rules/18 section 3. Written by the server only. Fields of the
// contract join the struct together with the systems that fill them; form, party, alliance and match have none yet.
USTRUCT()
struct FNaeonTransitionContext
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SchemaVersion = 1;

	UPROPERTY()
	FName FromLayer;

	// The layer the player is in once the transition is over.
	UPROPERTY()
	FName ToLayer;

	UPROPERTY()
	TArray<FName> ActiveQuestIds;

	UPROPERTY()
	FName SitePinId;

	UPROPERTY()
	FName ClaimTargetId;

	UPROPERTY()
	FName ClaimState;

	UPROPERTY()
	float ClaimProgress = 0.0f;

	UPROPERTY()
	TArray<FNaeonCargoItem> CargoSnapshot;

	UPROPERTY()
	bool bCargoRisk = false;

	UPROPERTY()
	FName ShipId;

	// The location where the ship waits for its pilot.
	UPROPERTY()
	FName DockOrPadId;
};
