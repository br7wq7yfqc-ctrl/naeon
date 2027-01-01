#include "NaeonGate.h"

#include "NaeonCore/StarSystem.h"
#include "NaeonGraybox.h"

ANaeonGate::ANaeonGate()
{
	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	Graybox->SetSolid(false);
	SetRootComponent(Graybox);
}

void ANaeonGate::Init(const Naeon::GateDef& Def)
{
	const FLinearColor Color = Def.State == Naeon::GateState::Dormant ? FLinearColor(0.25f, 0.25f, 0.28f) : FLinearColor(0.15f, 0.55f, 0.70f);
	constexpr int32 Parts = 16;
	const double RadiusM = Naeon::GateRingRadiusM;
	for (int32 Index = 0; Index < Parts; ++Index)
	{
		const double Angle = 2.0 * PI * Index / Parts;
		const FVector Center(0.0, RadiusM * FMath::Cos(Angle), RadiusM * FMath::Sin(Angle));
		Graybox->AddPart(ENaeonShape::Cube, Center, FVector(8.0, 18.0, 18.0), Color, FRotator(0.0, 0.0, FMath::RadiansToDegrees(Angle)));
	}
}
