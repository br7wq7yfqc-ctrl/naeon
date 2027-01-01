#pragma once

#include "CoreMinimal.h"
#include "NaeonCore/Flight.h"

// Every word a player reads, in one file until the localization tables arrive.
namespace NaeonText
{
FString LayerChip(FName Layer);
FString NoPawn();

FString Distance(double Metres);
FString FlightMode(const Naeon::FlightState& Flight, bool bAutopilot);
FString SpeedLine(double SpeedMs, double LimitMs);
FString AltitudeLine(double AltitudeM);
FString ToShipLine(double ToShipM);
FString GateSpoolLine(const FString& ToSystem, double LeftS);
FString JumpLine(const FString& ToSystem, double LeftS);
FString Reason(const Naeon::Refusal& Refusal);

FString ShipKeys();
FString WalkerKeys();
}
