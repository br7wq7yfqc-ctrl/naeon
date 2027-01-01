#pragma once

#include "GameFramework/PlayerController.h"
#include "NaeonCore/Flight.h"

#include "NaeonPlayerController.generated.h"

class UNaeonInput;
class UNaeonUniverseSubsystem;

// The player between pawns: keys shared by all layers, the destination and the requests to the server.
UCLASS()
class NAEONGAME_API ANaeonPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	const UNaeonInput& GetInput() const { return *Input; }
	const UNaeonUniverseSubsystem& GetUniverse() const;
	UNaeonUniverseSubsystem& GetUniverse();

	// Locations first, then gates. -1 when the system has neither.
	int32 GetDestination() const { return Destination; }
	void SetDestination(int32 Target) { Destination = Target; }
	bool DestinationIsGate() const;
	int32 DestinationIndex() const;

	// The answer is a new pawn or a refusal on the screen.
	void RequestLayer(FName Layer) { ServerRequestLayer(Layer); }

	void ShowRefusal(const Naeon::Refusal& Refusal);
	// Code is None when there is nothing to show.
	Naeon::Refusal GetRefusalOnScreen() const;

	enum class EMap : uint8 { None, System, Galaxy };
	EMap GetMap() const { return Map; }
	void SetMap(EMap Which) { Map = Which; }
	int32 GetGalaxyPick() const { return GalaxyPick; }
	FString GalaxyPickId() const;

	// The answer is a tunnel or a refusal on the screen.
	void RequestJump(const FString& SystemId) { ServerRequestJump(SystemId); }

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void UpdateRotation(float DeltaS) override;
	virtual void AutoManageActiveCameraTarget(AActor* Target) override;

private:
	UFUNCTION(Server, Reliable)
	void ServerRequestLayer(FName Layer);

	UFUNCTION(Server, Reliable)
	void ServerRequestJump(const FString& SystemId);

	UFUNCTION(Client, Reliable)
	void ClientRefuse(uint8 Code, double Actual, double Required);

	void ChangeLayer();
	void SelectNextDestination();
	void ToggleSystemMap();
	void ToggleGalaxyMap();
	void StartJump();

	UPROPERTY(Transient)
	TObjectPtr<UNaeonInput> Input;

	int32 Destination = INDEX_NONE;
	Naeon::Refusal LastRefusal;
	double LastRefusalTime = 0.0;
	EMap Map = EMap::None;
	int32 GalaxyPick = 0;
};
