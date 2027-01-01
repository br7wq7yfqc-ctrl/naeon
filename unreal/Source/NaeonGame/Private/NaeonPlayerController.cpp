#include "NaeonPlayerController.h"

#include "NaeonCore/Catalog.h"
#include "NaeonGameMode.h"
#include "NaeonInput.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"

const UNaeonUniverseSubsystem& ANaeonPlayerController::GetUniverse() const
{
	return *GetWorld()->GetSubsystem<UNaeonUniverseSubsystem>();
}

UNaeonUniverseSubsystem& ANaeonPlayerController::GetUniverse()
{
	return *GetWorld()->GetSubsystem<UNaeonUniverseSubsystem>();
}

bool ANaeonPlayerController::DestinationIsGate() const
{
	return GetUniverse().IsLoaded() && Destination >= static_cast<int32>(GetUniverse().GetSystem().Anchors().size());
}

int32 ANaeonPlayerController::DestinationIndex() const
{
	const int32 Locations = static_cast<int32>(GetUniverse().GetSystem().Anchors().size());
	return DestinationIsGate() ? Destination - Locations : Destination;
}

void ANaeonPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (GetUniverse().IsLoaded())
	{
		const Naeon::StarSystem& System = GetUniverse().GetSystem();
		Destination = System.FindLocation(System.Def().Spawn.Destination);
	}
	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void ANaeonPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	Input = UNaeonInput::Create(this);
	UEnhancedInputComponent* Actions = CastChecked<UEnhancedInputComponent>(InputComponent);
	Actions->BindAction(Input->ChangeLayer, ETriggerEvent::Started, this, &ANaeonPlayerController::ChangeLayer);
	Actions->BindAction(Input->NextDestination, ETriggerEvent::Started, this, &ANaeonPlayerController::SelectNextDestination);
	Actions->BindAction(Input->SystemMap, ETriggerEvent::Started, this, &ANaeonPlayerController::ToggleSystemMap);
	Actions->BindAction(Input->GalaxyMap, ETriggerEvent::Started, this, &ANaeonPlayerController::ToggleGalaxyMap);
	Actions->BindAction(Input->Jump, ETriggerEvent::Started, this, &ANaeonPlayerController::StartJump);
	ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())->AddMappingContext(Input->Keys, 0);
}

void ANaeonPlayerController::UpdateRotation(float DeltaS)
{
	// Empty on purpose: control rotation has a fixed world "up", which means nothing on a globe. Pawns turn themselves.
}

void ANaeonPlayerController::AutoManageActiveCameraTarget(AActor* Target)
{
	// Leaving a ship or boarding it is one continuous shot, anything farther is a cut.
	const bool bNear = PlayerCameraManager && FVector::Dist(PlayerCameraManager->GetCameraLocation(), Target->GetActorLocation()) < 10000.0;
	SetViewTargetWithBlend(Target, bNear ? 0.8f : 0.0f, VTBlend_Cubic, 0.0f, bNear);
}

void ANaeonPlayerController::ServerRequestLayer_Implementation(FName Layer)
{
	const Naeon::Refusal Refusal = GetWorld()->GetAuthGameMode<ANaeonGameMode>()->ChangeLayer(*this, Layer);
	if (Refusal)
	{
		ClientRefuse(static_cast<uint8>(Refusal.Code), Refusal.Actual, Refusal.Required);
	}
}

void ANaeonPlayerController::ClientRefuse_Implementation(uint8 Code, double Actual, double Required)
{
	ShowRefusal({static_cast<Naeon::RefusalCode>(Code), Actual, Required});
}

void ANaeonPlayerController::ShowRefusal(const Naeon::Refusal& Refusal)
{
	LastRefusal = Refusal;
	LastRefusalTime = GetWorld()->GetTimeSeconds();
}

Naeon::Refusal ANaeonPlayerController::GetRefusalOnScreen() const
{
	constexpr double ShownForS = 4.0;
	return GetWorld()->GetTimeSeconds() - LastRefusalTime < ShownForS ? LastRefusal : Naeon::Refusal{};
}

void ANaeonPlayerController::ChangeLayer()
{
	const ANaeonPlayerState* State = GetPlayerState<ANaeonPlayerState>();
	RequestLayer(State->Context.ToLayer == NaeonLayer::Space ? NaeonLayer::Surface : NaeonLayer::Space);
}

void ANaeonPlayerController::SelectNextDestination()
{
	if (Map == EMap::Galaxy)
	{
		const int32 Count = Naeon::KnownSystemCount();
		GalaxyPick = Count > 0 ? (GalaxyPick + 1) % Count : 0;
		return;
	}
	if (GetUniverse().IsLoaded())
	{
		const Naeon::StarSystem& System = GetUniverse().GetSystem();
		const int32 Count = static_cast<int32>(System.Anchors().size() + System.Def().Gates.size());
		Destination = Count > 0 ? (Destination + 1) % Count : INDEX_NONE;
	}
}

void ANaeonPlayerController::ToggleSystemMap()
{
	Map = Map == EMap::System ? EMap::None : EMap::System;
}

void ANaeonPlayerController::ToggleGalaxyMap()
{
	Map = Map == EMap::Galaxy ? EMap::None : EMap::Galaxy;
}

FString ANaeonPlayerController::GalaxyPickId() const
{
	return UTF8_TO_TCHAR(Naeon::KnownSystem(GalaxyPick).data());
}

void ANaeonPlayerController::StartJump()
{
	RequestJump(GalaxyPickId());
}

void ANaeonPlayerController::ServerRequestJump_Implementation(const FString& SystemId)
{
	ANaeonShip* Ship = Cast<ANaeonShip>(GetPawn());
	if (!Ship)
	{
		ClientRefuse(static_cast<uint8>(Naeon::RefusalCode::JumpNeedsShip), 0.0, 0.0);
		return;
	}
	if (const Naeon::Refusal Refusal = Ship->StartJump(SystemId))
	{
		ClientRefuse(static_cast<uint8>(Refusal.Code), Refusal.Actual, Refusal.Required);
	}
}
