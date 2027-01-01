#include "NaeonWalker.h"

#include "NaeonGraybox.h"
#include "NaeonInput.h"
#include "NaeonPlayerController.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"

namespace
{
constexpr float WalkCmS = 600.0f;
constexpr float RunCmS = 1000.0f;
constexpr double EarthGravityMs2 = 9.8;
}

ANaeonWalker::ANaeonWalker()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(35.0f, static_cast<float>(HalfHeightM * NaeonUnits::CmPerM));

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = WalkCmS;
	Movement->JumpZVelocity = 500.0f;
	Movement->AirControl = 0.2f;
	Movement->SetWalkableFloorAngle(50.0f);

	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	Graybox->SetupAttachment(GetCapsuleComponent());
	Graybox->SetSolid(false);

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(GetCapsuleComponent());
	Boom->SetUsingAbsoluteRotation(true);
	Boom->TargetArmLength = 380.0f;
	Boom->SocketOffset = FVector(0.0, 60.0, 60.0);
	UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
}

void ANaeonWalker::BeginPlay()
{
	Super::BeginPlay();
	View.Forward = NaeonUnits::ToVec3(GetActorForwardVector());
	StandUpright();

	const FLinearColor Suit(0.14f, 0.15f, 0.16f);
	const FLinearColor Plate(0.28f, 0.30f, 0.32f);
	const FLinearColor Accent(0.05f, 0.45f, 0.60f);
	for (const double Side : {-1.0, 1.0})
	{
		Graybox->AddPart(ENaeonShape::Cylinder, FVector(0.0, Side * 0.13, -0.45), FVector(0.18, 0.18, 0.9), Suit);
		Graybox->AddPart(ENaeonShape::Cylinder, FVector(0.0, Side * 0.33, 0.2), FVector(0.13, 0.13, 0.65), Suit);
	}
	Graybox->AddPart(ENaeonShape::Cube, FVector(0.0, 0.0, 0.27), FVector(0.3, 0.5, 0.58), Plate);
	Graybox->AddPart(ENaeonShape::Cube, FVector(-0.24, 0.0, 0.3), FVector(0.2, 0.36, 0.46), Suit);
	Graybox->AddPart(ENaeonShape::Sphere, FVector(0.0, 0.0, 0.72), FVector(0.3, 0.28, 0.32), Plate);
	Graybox->AddPart(ENaeonShape::Cube, FVector(0.13, 0.0, 0.73), FVector(0.05, 0.2, 0.07), Accent);
}

void ANaeonWalker::SetupPlayerInputComponent(UInputComponent* Component)
{
	Super::SetupPlayerInputComponent(Component);
	const UNaeonInput& Input = CastChecked<ANaeonPlayerController>(Controller)->GetInput();
	UEnhancedInputComponent* Actions = CastChecked<UEnhancedInputComponent>(Component);
	Actions->BindAction(Input.Move, ETriggerEvent::Triggered, this, &ANaeonWalker::Walk);
	Actions->BindAction(Input.Look, ETriggerEvent::Triggered, this, &ANaeonWalker::Look);
	Actions->BindAction(Input.Run, ETriggerEvent::Started, this, &ANaeonWalker::SetRunning);
	Actions->BindAction(Input.Run, ETriggerEvent::Completed, this, &ANaeonWalker::SetRunning);
}

void ANaeonWalker::Tick(float DeltaS)
{
	Super::Tick(DeltaS);
	StandUpright();
}

void ANaeonWalker::StandUpright()
{
	const UNaeonUniverseSubsystem& Universe = *GetWorld()->GetSubsystem<UNaeonUniverseSubsystem>();
	const Naeon::Vec3 Position = Universe.ToSystem(GetActorLocation());
	const Naeon::Surroundings Place = Universe.GetSystem().Survey(Position);
	const FVector Up = NaeonUnits::ToVector(Place.Up);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->SetGravityDirection(-Up);
	Movement->GravityScale = static_cast<float>(Place.GravityMs2 / EarthGravityMs2);

	// Collision of fresh ground is cooked in the background. Whoever gets there first is held by the ground of the core.
	constexpr double ToleranceM = 0.5;
	if (Place.AltitudeM < HalfHeightM - ToleranceM)
	{
		SetActorLocation(Universe.ToWorld(Position + Place.Up * (HalfHeightM - Place.AltitudeM)));
		Movement->StopMovementImmediately();
	}

	View.Update(Place.Up, 0.0, 0.0);
	SetActorRotation(NaeonUnits::LookAlong(NaeonUnits::ToVector(View.Forward), Up));
	Boom->SetWorldRotation(NaeonUnits::LookAlong(NaeonUnits::ToVector(View.LookDirection(Place.Up)), Up));
}

void ANaeonWalker::Walk(const FInputActionValue& Value)
{
	const FVector Wanted = Value.Get<FVector>();
	AddMovementInput(GetActorForwardVector(), static_cast<float>(Wanted.X));
	AddMovementInput(GetActorRightVector(), static_cast<float>(Wanted.Y));
	if (Wanted.Z > 0.0)
	{
		Jump();
	}
}

void ANaeonWalker::Look(const FInputActionValue& Value)
{
	const FVector2D Degrees = Value.Get<FVector2D>();
	View.Update(NaeonUnits::ToVec3(GetActorUpVector()), Degrees.X, Degrees.Y);
}

void ANaeonWalker::SetRunning(const FInputActionValue& Value)
{
	GetCharacterMovement()->MaxWalkSpeed = Value.Get<bool>() ? RunCmS : WalkCmS;
}
