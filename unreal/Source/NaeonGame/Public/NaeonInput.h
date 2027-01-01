#pragma once

#include "UObject/Object.h"

#include "NaeonInput.generated.h"

class UInputAction;
class UInputMappingContext;

// Actions and default keys. Created in code, so the project runs without binary assets.
UCLASS(Transient)
class NAEONGAME_API UNaeonInput : public UObject
{
	GENERATED_BODY()

public:
	static UNaeonInput* Create(UObject* Outer);

	UPROPERTY()
	TObjectPtr<UInputMappingContext> Keys;

	// X forward, Y right, Z up.
	UPROPERTY()
	TObjectPtr<UInputAction> Move;

	// Degrees: X turns right, Y up.
	UPROPERTY()
	TObjectPtr<UInputAction> Look;

	UPROPERTY()
	TObjectPtr<UInputAction> Roll;

	UPROPERTY()
	TObjectPtr<UInputAction> Run;

	// 1 HOVER, 2 SCM, 3 NAV, 4 CRUISE.
	UPROPERTY()
	TObjectPtr<UInputAction> Tier;

	UPROPERTY()
	TObjectPtr<UInputAction> Autopilot;

	UPROPERTY()
	TObjectPtr<UInputAction> NextDestination;

	// Out of the ship and back.
	UPROPERTY()
	TObjectPtr<UInputAction> ChangeLayer;

	UPROPERTY()
	TObjectPtr<UInputAction> SystemMap;

	UPROPERTY()
	TObjectPtr<UInputAction> GalaxyMap;

	// Starts a jump to the system chosen on the galaxy map.
	UPROPERTY()
	TObjectPtr<UInputAction> Jump;
};
