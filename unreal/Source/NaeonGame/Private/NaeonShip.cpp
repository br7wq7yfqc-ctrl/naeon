#include "NaeonShip.h"

#include "NaeonCore/Catalog.h"
#include "NaeonCore/Frames.h"
#include "NaeonGraybox.h"
#include "NaeonInput.h"
#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"
#include "NaeonWalker.h"

#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/PlatformTime.h"
#include "InputActionValue.h"

#include <string>

ANaeonShip::ANaeonShip()
{
	PrimaryActorTick.bCanEverTick = true;

	// Smaller than the gear height, so the hull never touches the ground that the flight model lands on.
	USphereComponent* Hull = CreateDefaultSubobject<USphereComponent>(TEXT("Hull"));
	Hull->InitSphereRadius(150.0f);
	Hull->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	SetRootComponent(Hull);

	Graybox = CreateDefaultSubobject<UNaeonGraybox>(TEXT("Graybox"));
	Graybox->SetupAttachment(Hull);
	Graybox->SetSolid(false);

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(Hull);
	Boom->SetUsingAbsoluteRotation(true);
	Boom->bDoCollisionTest = false;
	Boom->TargetArmLength = 2600.0f;
	Boom->SocketOffset = FVector(0.0, 0.0, 600.0);
	UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
}

void ANaeonShip::BeginPlay()
{
	Super::BeginPlay();
	Flight.Position = GetWorld()->GetSubsystem<UNaeonUniverseSubsystem>()->ToSystem(GetActorLocation());
	View = GetActorQuat();
	Boom->SetWorldRotation(View);

	const FLinearColor Plating(0.20f, 0.22f, 0.25f);
	const FLinearColor Dark(0.05f, 0.055f, 0.06f);
	const FLinearColor Accent(0.05f, 0.45f, 0.60f);
	const FRotator AlongHull(-90.0, 0.0, 0.0);
	Graybox->AddPart(ENaeonShape::Cube, FVector(0.0, 0.0, 0.0), FVector(11.0, 2.6, 1.8), Plating);
	Graybox->AddPart(ENaeonShape::Cone, FVector(7.2, 0.0, 0.0), FVector(1.8, 2.6, 3.4), Plating, AlongHull);
	Graybox->AddPart(ENaeonShape::Sphere, FVector(3.6, 0.0, 0.9), FVector(3.0, 1.5, 1.1), Dark);
	Graybox->AddPart(ENaeonShape::Cube, FVector(-2.5, 0.0, 0.2), FVector(4.5, 12.0, 0.35), Plating);
	Graybox->AddPart(ENaeonShape::Cylinder, FVector(3.5, 0.0, -1.6), FVector(0.3, 0.3, 1.8), Dark);
	for (const double Side : {-1.0, 1.0})
	{
		Graybox->AddPart(ENaeonShape::Cube, FVector(-4.8, Side * 4.5, 1.2), FVector(2.2, 0.3, 2.0), Accent);
		Graybox->AddPart(ENaeonShape::Cylinder, FVector(-5.8, Side * 1.9, 0.0), FVector(1.5, 1.5, 3.0), Dark, AlongHull);
		Graybox->AddPart(ENaeonShape::Cylinder, FVector(-3.0, Side * 2.2, -1.6), FVector(0.3, 0.3, 1.8), Dark);
	}
}

void ANaeonShip::SetupPlayerInputComponent(UInputComponent* Component)
{
	Super::SetupPlayerInputComponent(Component);
	const UNaeonInput& Input = CastChecked<ANaeonPlayerController>(Controller)->GetInput();
	UEnhancedInputComponent* Actions = CastChecked<UEnhancedInputComponent>(Component);
	Actions->BindActionValue(Input.Move);
	Actions->BindActionValue(Input.Look);
	Actions->BindActionValue(Input.Roll);
	Actions->BindAction(Input.Move, ETriggerEvent::Started, this, &ANaeonShip::TakeControls);
	Actions->BindAction(Input.Tier, ETriggerEvent::Started, this, &ANaeonShip::SelectTier);
	Actions->BindAction(Input.Autopilot, ETriggerEvent::Started, this, &ANaeonShip::ToggleAutopilot);
}

void ANaeonShip::Tick(float DeltaS)
{
	const double Started = FPlatformTime::Seconds();
	Super::Tick(DeltaS);
	ANaeonPlayerController* Pilot = GetController<ANaeonPlayerController>();
	if (!Pilot)
	{
		return;
	}
	if (ANaeonPlayerState* State = Pilot->GetPlayerState<ANaeonPlayerState>())
	{
		State->EnsureWalker(GetActorTransform());
		const double AltitudeM = Pilot->GetUniverse().IsLoaded() ? Pilot->GetUniverse().GetSystem().Survey(Flight.Position).AltitudeM : 1.0e9;
		if (State->Walker && (Flight.bLanded || AltitudeM < 400.0))
		{
			if (!State->Walker->IsAwake())
			{
				State->Walker->Prime(GetActorTransform());
			}
		}
		else if (State->Walker && State->Walker->IsAwake() && State->Walker->IsHidden())
		{
			State->Walker->Sleep();
		}
	}
	if (JumpLeftS > 0.0)
	{
		WatchJump(*Pilot, DeltaS);
		Pilot->GetUniverse().NoteFrameCost(TEXT("ship"), 1000.0 * (FPlatformTime::Seconds() - Started));
		return;
	}
	const Naeon::StarSystem& System = Pilot->GetUniverse().GetSystem();
	const Naeon::Vec3 Up = System.Survey(Flight.Position).Up;
	const Naeon::FlightCommand Command = bAutopilot ? FollowAutopilot(*Pilot, Up, DeltaS) : ReadControls(*Pilot, Up, DeltaS);
	if (!Flight.bLanded)
	{
		Naeon::StepFlight(Flight, Command, System, Tuning, DeltaS);
		MoveHull(*Pilot);
		if (Flight.bGroundContact && Naeon::Dot(Command.Direction, Up) <= 0.0)
		{
			if (const Naeon::Refusal Refusal = Naeon::TryLand(Flight, System, Tuning))
			{
				Pilot->ShowRefusal(Refusal);
			}
			bAutopilot &= !Flight.bLanded;
		}
		// Crossing replaces the system, so nothing below may use the reference taken at the start of the tick.
		WatchGate(*Pilot, DeltaS);
	}
	Pose(Up, DeltaS);
	Pilot->GetUniverse().NoteFrameCost(TEXT("ship"), 1000.0 * (FPlatformTime::Seconds() - Started));
}

FVector ANaeonShip::GetVelocity() const
{
	return NaeonUnits::ToCm(Flight.Velocity);
}

Naeon::FlightCommand ANaeonShip::ReadControls(const ANaeonPlayerController& Pilot, const Naeon::Vec3& Up, float DeltaS)
{
	const UEnhancedInputComponent* Actions = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Actions)
	{
		return {};
	}
	const UNaeonInput& Input = Pilot.GetInput();
	const FVector Move = Actions->GetBoundActionValue(Input.Move).Get<FVector>();
	const FVector2D Look = Actions->GetBoundActionValue(Input.Look).Get<FVector2D>();
	if (Flight.bLanded && Move.Z > 0.0)
	{
		Naeon::TakeOff(Flight);
	}

	FQuat Frame;
	if (IsLevel())
	{
		LookLevel(Up, Look.X, Look.Y);
		Frame = NaeonUnits::LookAlong(NaeonUnits::ToVector(LevelView.Forward), NaeonUnits::ToVector(Up));
	}
	else
	{
		constexpr double RollDegPerS = 60.0;
		const double Roll = Actions->GetBoundActionValue(Input.Roll).Get<float>() * RollDegPerS * DeltaS;
		LookFree(View * FRotator(Look.Y, Look.X, Roll).Quaternion(), Up);
		Frame = View;
	}
	return {NaeonUnits::ToVec3(Frame.RotateVector(Move)), FMath::Min(1.0, Move.Size())};
}

Naeon::FlightCommand ANaeonShip::FollowAutopilot(const ANaeonPlayerController& Pilot, const Naeon::Vec3& Up, float DeltaS)
{
	if (Flight.bLanded)
	{
		Naeon::TakeOff(Flight);
	}
	const Naeon::StarSystem& System = Pilot.GetUniverse().GetSystem();
	Naeon::AutopilotOrder Order = Pilot.DestinationIsGate()
		? Naeon::FlyToGate(Flight, System, Pilot.DestinationIndex(), Tuning)
		: Naeon::FlyToLocation(Flight, System, Pilot.DestinationIndex(), Tuning);
	if (!Pilot.DestinationIsGate() && !Flight.bLanded)
	{
		const int32 Pad = Pilot.DestinationIndex();
		const Naeon::Surroundings Place = System.Survey(Flight.Position);
		const double ToPadM = Naeon::Distance(Flight.Position, System.Anchors()[static_cast<std::size_t>(Pad)].Position);
		// A 32 m patch splits only when a viewer is closer than 48 m, so the hold has to sit inside that range.
		// The test asks for the finest ground below 30 m. Working height.
		constexpr double HoldUntilReadyM = 55.0;
		const bool bClose = Place.Body == System.Anchors()[static_cast<std::size_t>(Pad)].Body && ToPadM < 2500.0 && Place.AltitudeM < HoldUntilReadyM;
		if (bClose && (!Pilot.GetUniverse().IsGroundReady(Flight.Position) || !Pilot.GetUniverse().IsLocationReady(Pad)))
		{
			Order = {{Place.Up, 0.0}, Naeon::TravelTier::Hover};
		}
	}
	Flight.Tier = Order.Tier;
	if (IsLevel())
	{
		constexpr double PadPitchDeg = -35.0;
		LookLevel(Up, 0.0, (PadPitchDeg - LevelView.PitchDeg) * FMath::Min(1.0f, DeltaS));
	}
	else
	{
		// The horizon is a reference only while it is not at the nose or at the tail.
		const FVector Ahead = NaeonUnits::ToVector(Order.Command.Direction).GetSafeNormal();
		const FVector Horizon = FVector::VectorPlaneProject(NaeonUnits::ToVector(Up), Ahead);
		const FQuat Wanted = NaeonUnits::LookAlong(Ahead, Horizon.Size() > 0.2 ? Horizon : View.GetUpVector());
		LookFree(FMath::QInterpTo(View, Wanted, DeltaS, 1.5f), Up);
	}
	return Order.Command;
}

void ANaeonShip::MoveHull(const ANaeonPlayerController& Pilot)
{
	// At higher speeds there is nothing to hit, and a sweep would be kilometres long.
	const bool bSweep = Naeon::Length(Flight.Velocity) < 2.0 * Tuning.ScmMaxMs;
	FHitResult Hit;
	SetActorLocation(Pilot.GetUniverse().ToWorld(Flight.Position), bSweep, &Hit, bSweep ? ETeleportType::None : ETeleportType::TeleportPhysics);
	if (Hit.bBlockingHit)
	{
		const Naeon::Vec3 Normal = NaeonUnits::ToVec3(Hit.ImpactNormal);
		Flight.Position = Pilot.GetUniverse().ToSystem(GetActorLocation());
		Flight.Velocity += Normal * FMath::Max(0.0, -Naeon::Dot(Flight.Velocity, Normal));
	}
}

void ANaeonShip::WatchGate(ANaeonPlayerController& Pilot, float DeltaS)
{
	const Naeon::StarSystem& System = Pilot.GetUniverse().GetSystem();
	const int32 Inside = System.GateAt(Flight.Position);
	if (Inside < 0)
	{
		bLeftGate = true;
		SpoolGate = INDEX_NONE;
		SpoolLeftS = 0.0;
		RefusedGate = INDEX_NONE;
		GateTarget.Reset();
		return;
	}
	if (!bLeftGate || Flight.bLanded)
	{
		return;
	}

	const Naeon::GateDef& Gate = System.Def().Gates[static_cast<std::size_t>(Inside)];
	if (const Naeon::Refusal Refusal = Naeon::CheckGate(Gate, Naeon::Length(Flight.Velocity)))
	{
		SpoolGate = INDEX_NONE;
		SpoolLeftS = 0.0;
		GateTarget.Reset();
		if (RefusedGate != Inside)
		{
			Pilot.ShowRefusal(Refusal);
			RefusedGate = Inside;
		}
		return;
	}

	if (SpoolGate != Inside)
	{
		SpoolGate = Inside;
		SpoolLeftS = Naeon::GateSpoolS;
		GateTarget = UTF8_TO_TCHAR(Gate.ToSystem.c_str());
		Pilot.GetUniverse().PrepareSystem(GateTarget);
	}
	SpoolLeftS -= DeltaS;
	if (SpoolLeftS <= 0.0)
	{
		CrossGate(Pilot, Inside);
	}
}

void ANaeonShip::CrossGate(ANaeonPlayerController& Pilot, int32 Gate)
{
	UNaeonUniverseSubsystem& Universe = Pilot.GetUniverse();
	const FString From = UTF8_TO_TCHAR(Universe.GetSystem().Def().Id.c_str());
	const FString To = UTF8_TO_TCHAR(Universe.GetSystem().Def().Gates[static_cast<std::size_t>(Gate)].ToSystem.c_str());
	const double SpeedMs = FMath::Clamp(Naeon::Length(Flight.Velocity), 20.0, Naeon::GateMaxSpeedMs);
	SpoolGate = INDEX_NONE;
	SpoolLeftS = 0.0;
	GateTarget.Reset();
	if (!Universe.EnterSystem(To))
	{
		return;
	}

	const Naeon::StarSystem& Arrived = Universe.GetSystem();
	const int32 Paired = Arrived.FindGate(std::string(TCHAR_TO_UTF8(*From)));
	Flight.Position = Arrived.GateArrival(Paired);
	Flight.Velocity = Naeon::Normalized(Flight.Position) * SpeedMs;
	Flight.Tier = Naeon::TravelTier::Scm;
	Flight.bLanded = false;
	SetActorLocation(Universe.ToWorld(Flight.Position), false, nullptr, ETeleportType::TeleportPhysics);
	bLeftGate = true;
	RefusedGate = INDEX_NONE;
	Pilot.SetDestination(Arrived.FindLocation(Arrived.Def().Spawn.Destination));
	bAutopilot = false;
}

Naeon::Refusal ANaeonShip::StartJump(const FString& ToSystem)
{
	ANaeonPlayerController* Pilot = GetController<ANaeonPlayerController>();
	if (!Pilot)
	{
		return {Naeon::RefusalCode::JumpNeedsShip, 0.0, 0.0};
	}
	if (JumpLeftS > 0.0)
	{
		return {};
	}
	UNaeonUniverseSubsystem& Universe = Pilot->GetUniverse();
	const FString Here = UTF8_TO_TCHAR(Universe.GetSystem().Def().Id.c_str());
	if (!Naeon::IsKnownSystem(TCHAR_TO_UTF8(*ToSystem)) || ToSystem.Equals(Here, ESearchCase::CaseSensitive) || !Universe.HasSystemFile(ToSystem))
	{
		return {Naeon::RefusalCode::JumpNoSystem, 0.0, 0.0};
	}
	if (const Naeon::Refusal Refusal = Naeon::CheckJump(Universe.GetSystem().Survey(Flight.Position)))
	{
		return Refusal;
	}
	JumpTarget = ToSystem;
	JumpLeftS = Naeon::JumpTunnelS;
	Universe.PrepareSystem(ToSystem);
	bAutopilot = false;
	SpoolLeftS = 0.0;
	GateTarget.Reset();
	return {};
}

void ANaeonShip::WatchJump(ANaeonPlayerController& Pilot, float DeltaS)
{
	JumpLeftS -= DeltaS;
	if (JumpLeftS <= 0.0)
	{
		FinishJump(Pilot);
	}
}

void ANaeonShip::FinishJump(ANaeonPlayerController& Pilot)
{
	UNaeonUniverseSubsystem& Universe = Pilot.GetUniverse();
	const FString To = JumpTarget;
	JumpLeftS = 0.0;
	JumpTarget.Reset();
	if (!Universe.EnterSystem(To, false))
	{
		Pilot.ShowRefusal({Naeon::RefusalCode::JumpNoSystem, 0.0, 0.0});
		return;
	}
	const Naeon::StarSystem& Arrived = Universe.GetSystem();
	Flight.Position = Arrived.JumpArrival();
	Flight.Velocity = Naeon::Normalized(Flight.Position) * 100.0;
	Flight.Tier = Naeon::TravelTier::Scm;
	Flight.bLanded = false;
	Flight.bGroundContact = false;
	SetActorLocation(Universe.ToWorld(Flight.Position), false, nullptr, ETeleportType::TeleportPhysics);
	bLeftGate = true;
	Pilot.SetDestination(Arrived.FindLocation(Arrived.Def().Spawn.Destination));
	bAutopilot = false;
}

void ANaeonShip::Pose(const Naeon::Vec3& Up, float DeltaS)
{
	const FQuat Wanted = IsLevel() ? NaeonUnits::LookAlong(NaeonUnits::ToVector(LevelView.Forward), NaeonUnits::ToVector(Up)) : View;
	SetActorRotation(FMath::QInterpTo(GetActorQuat(), Wanted, DeltaS, 4.0f));
	Boom->SetWorldRotation(FMath::QInterpTo(Boom->GetComponentQuat(), View, DeltaS, 12.0f));
}

void ANaeonShip::LookLevel(const Naeon::Vec3& Up, double TurnDeg, double TiltDeg)
{
	LevelView.Update(Up, TurnDeg, TiltDeg);
	View = NaeonUnits::LookAlong(NaeonUnits::ToVector(LevelView.LookDirection(Up)), NaeonUnits::ToVector(Up));
}

void ANaeonShip::LookFree(const FQuat& NewView, const Naeon::Vec3& Up)
{
	View = NewView.GetNormalized();
	LevelView.Forward = NaeonUnits::ToVec3(View.GetForwardVector());
	LevelView.PitchDeg = 90.0 - Naeon::Degrees(Naeon::AngleBetween(LevelView.Forward, Up));
}

void ANaeonShip::SelectTier(const FInputActionValue& Value)
{
	ANaeonPlayerController* Pilot = GetController<ANaeonPlayerController>();
	if (Flight.bLanded || !Pilot)
	{
		return;
	}
	const Naeon::TravelTier Tier = static_cast<Naeon::TravelTier>(FMath::RoundToInt32(Value.Get<float>()) - 1);
	if (const Naeon::Refusal Refusal = Naeon::CheckTier(Tier, Pilot->GetUniverse().GetSystem().Survey(Flight.Position), Tuning))
	{
		Pilot->ShowRefusal(Refusal);
		return;
	}
	Flight.Tier = Tier;
	bAutopilot = false;
}
