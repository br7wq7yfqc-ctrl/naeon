#pragma once

#include "GameFramework/HUD.h"

#include "NaeonHud.generated.h"

class ANaeonPlayerController;
class ANaeonShip;
class ANaeonWalker;
class APawn;

// Working HUD of the graybox: layer and place, flight numbers, the destination and the reason of a refusal.
UCLASS()
class ANaeonHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawPlace(const ANaeonPlayerController& Player, const APawn& Pawn);
	void DrawFlight(const ANaeonPlayerController& Player, const ANaeonShip& Ship);
	void DrawWalk(const ANaeonPlayerController& Player, const ANaeonWalker& Walker);
	void DrawDestination(const ANaeonPlayerController& Player, const APawn& Pawn);
	void DrawMap(const ANaeonPlayerController& Player, const APawn& Pawn);
	void DrawKeys(const FString& Keys);
	void Print(const FString& Line, double X, double Y, float Size, const FLinearColor& Color, bool bCentered = false);
	float LineWidth(const FString& Line, float Size) const;
};
