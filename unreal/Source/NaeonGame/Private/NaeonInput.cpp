#include "NaeonInput.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
constexpr double DegreesPerMouseUnit = 2.0;

UInputAction* MakeAction(UObject* Outer, EInputActionValueType Type)
{
	UInputAction* Action = NewObject<UInputAction>(Outer);
	Action->ValueType = Type;
	return Action;
}

// A key gives 1 along X; it is moved to the wanted axis and scaled. The mouse gives X and Y at once.
void MapAxis(UInputMappingContext& Keys, const UInputAction* Action, const FKey& Key, const FVector& Axis)
{
	FEnhancedActionKeyMapping& Mapping = Keys.MapKey(Action, Key);
	if (Axis.X == 0.0)
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(&Keys);
		Swizzle->Order = Axis.Y != 0.0 ? EInputAxisSwizzle::YXZ : EInputAxisSwizzle::ZYX;
		Mapping.Modifiers.Add(Swizzle);
	}
	UInputModifierScalar* Scale = NewObject<UInputModifierScalar>(&Keys);
	Scale->Scalar = Axis;
	Mapping.Modifiers.Add(Scale);
}
}

UNaeonInput* UNaeonInput::Create(UObject* Outer)
{
	UNaeonInput* Input = NewObject<UNaeonInput>(Outer);
	Input->Keys = NewObject<UInputMappingContext>(Input);
	UInputMappingContext& Keys = *Input->Keys;

	Input->Move = MakeAction(Input, EInputActionValueType::Axis3D);
	MapAxis(Keys, Input->Move, EKeys::W, FVector(1.0, 0.0, 0.0));
	MapAxis(Keys, Input->Move, EKeys::S, FVector(-1.0, 0.0, 0.0));
	MapAxis(Keys, Input->Move, EKeys::D, FVector(0.0, 1.0, 0.0));
	MapAxis(Keys, Input->Move, EKeys::A, FVector(0.0, -1.0, 0.0));
	MapAxis(Keys, Input->Move, EKeys::SpaceBar, FVector(0.0, 0.0, 1.0));
	MapAxis(Keys, Input->Move, EKeys::LeftControl, FVector(0.0, 0.0, -1.0));

	Input->Look = MakeAction(Input, EInputActionValueType::Axis2D);
	MapAxis(Keys, Input->Look, EKeys::Mouse2D, FVector(DegreesPerMouseUnit, DegreesPerMouseUnit, 0.0));

	Input->Roll = MakeAction(Input, EInputActionValueType::Axis1D);
	MapAxis(Keys, Input->Roll, EKeys::E, FVector(1.0, 0.0, 0.0));
	MapAxis(Keys, Input->Roll, EKeys::Q, FVector(-1.0, 0.0, 0.0));

	Input->Run = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->Run, EKeys::LeftShift);

	Input->Tier = MakeAction(Input, EInputActionValueType::Axis1D);
	MapAxis(Keys, Input->Tier, EKeys::One, FVector(1.0, 0.0, 0.0));
	MapAxis(Keys, Input->Tier, EKeys::Two, FVector(2.0, 0.0, 0.0));
	MapAxis(Keys, Input->Tier, EKeys::Three, FVector(3.0, 0.0, 0.0));
	MapAxis(Keys, Input->Tier, EKeys::Four, FVector(4.0, 0.0, 0.0));

	Input->Autopilot = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->Autopilot, EKeys::T);
	Input->NextDestination = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->NextDestination, EKeys::Tab);
	Input->ChangeLayer = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->ChangeLayer, EKeys::F);
	Input->SystemMap = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->SystemMap, EKeys::M);
	Input->GalaxyMap = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->GalaxyMap, EKeys::N);
	Input->Jump = MakeAction(Input, EInputActionValueType::Boolean);
	Keys.MapKey(Input->Jump, EKeys::J);
	return Input;
}
