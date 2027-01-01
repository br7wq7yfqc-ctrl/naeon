#include "NaeonHud.h"

#include "NaeonCore/Frames.h"
#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonText.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"
#include "NaeonWalker.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

namespace
{
const FLinearColor Plain(0.75f, 0.85f, 0.90f);
const FLinearColor Dim(0.42f, 0.50f, 0.55f);
const FLinearColor Accent(0.20f, 0.80f, 0.95f);
const FLinearColor Warning(0.95f, 0.50f, 0.15f);
constexpr double MarginPx = 32.0;
}

void ANaeonHud::DrawHUD()
{
	Super::DrawHUD();
	const ANaeonPlayerController* Player = Cast<ANaeonPlayerController>(GetOwningPlayerController());
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Pawn)
	{
		Print(NaeonText::NoPawn(), 0.5 * Canvas->SizeX, 0.5 * Canvas->SizeY, 16.0f, Warning, true);
		return;
	}

	DrawPlace(*Player, *Pawn);
	DrawDestination(*Player, *Pawn);
	if (const ANaeonShip* Ship = Cast<ANaeonShip>(Pawn))
	{
		DrawFlight(*Player, *Ship);
	}
	else if (const ANaeonWalker* Walker = Cast<ANaeonWalker>(Pawn))
	{
		DrawWalk(*Player, *Walker);
	}
	if (const Naeon::Refusal Refusal = Player->GetRefusalOnScreen())
	{
		Print(NaeonText::Reason(Refusal), 0.5 * Canvas->SizeX, 0.22 * Canvas->SizeY, 16.0f, Warning, true);
	}
}

void ANaeonHud::DrawPlace(const ANaeonPlayerController& Player, const APawn& Pawn)
{
	const UNaeonUniverseSubsystem& Universe = Player.GetUniverse();
	const Naeon::StarSystem& System = Universe.GetSystem();
	const Naeon::Vec3 Position = Universe.ToSystem(Pawn.GetActorLocation());
	FString Place = UTF8_TO_TCHAR(System.Def().Id.c_str());
	for (const Naeon::StarSystem::Body& Body : System.Bodies())
	{
		if (Naeon::Distance(Position, Body.Position) < Naeon::MassLockRadius(Body.Def))
		{
			Place += TEXT(" / ") + FString(UTF8_TO_TCHAR(Body.Def.Id.c_str()));
		}
	}
	if (const int Location = System.LocationAt(Position); Location >= 0)
	{
		Place += TEXT(" / ") + FString(UTF8_TO_TCHAR(System.Def().Locations[Location].Id.c_str()));
	}
	Print(NaeonText::LayerChip(Player.GetPlayerState<ANaeonPlayerState>()->Context.ToLayer), MarginPx, MarginPx, 14.0f, Accent);
	Print(Place, MarginPx + 110.0, MarginPx, 14.0f, Plain);
}

void ANaeonHud::DrawFlight(const ANaeonPlayerController& Player, const ANaeonShip& Ship)
{
	const Naeon::FlightState& Flight = Ship.GetFlight();
	const Naeon::Surroundings Place = Player.GetUniverse().GetSystem().Survey(Flight.Position);
	const double Bottom = Canvas->SizeY - MarginPx;
	Print(NaeonText::FlightMode(Flight, Ship.IsOnAutopilot()), MarginPx, Bottom - 104.0, 18.0f, Accent);
	Print(NaeonText::SpeedLine(Naeon::Length(Flight.Velocity), Naeon::SpeedLimit(Flight.Tier, Place, Ship.GetTuning())), MarginPx, Bottom - 74.0, 14.0f, Plain);
	Print(NaeonText::AltitudeLine(Place.AltitudeM), MarginPx, Bottom - 50.0, 14.0f, Plain);
	if (Ship.GetGateSpoolS() > 0.0)
	{
		Print(NaeonText::GateSpoolLine(Ship.GetGateTarget(), Ship.GetGateSpoolS()), MarginPx, Bottom - 128.0, 14.0f, Accent);
	}
	Print(NaeonText::ShipKeys(), MarginPx, Bottom - 16.0, 10.0f, Dim);
}

void ANaeonHud::DrawWalk(const ANaeonPlayerController& Player, const ANaeonWalker& Walker)
{
	const double Bottom = Canvas->SizeY - MarginPx;
	if (const ANaeonShip* Ship = Player.GetPlayerState<ANaeonPlayerState>()->Ship)
	{
		Print(NaeonText::ToShipLine(Walker.GetDistanceTo(Ship) / NaeonUnits::CmPerM), MarginPx, Bottom - 50.0, 14.0f, Plain);
	}
	Print(NaeonText::WalkerKeys(), MarginPx, Bottom - 16.0, 10.0f, Dim);
}

void ANaeonHud::DrawDestination(const ANaeonPlayerController& Player, const APawn& Pawn)
{
	const UNaeonUniverseSubsystem& Universe = Player.GetUniverse();
	const Naeon::StarSystem& System = Universe.GetSystem();
	const int32 Index = Player.GetDestination();
	if (Index < 0)
	{
		return;
	}
	const bool bGate = Player.DestinationIsGate();
	const int32 Target = Player.DestinationIndex();
	const Naeon::Vec3 Mark = bGate ? System.GatePosition(Target) : System.Anchors()[Target].Position + System.Anchors()[Target].Frame.Up * 12.0;
	const FVector OnScreen = Project(Universe.ToWorld(Mark), false);
	if (OnScreen.Z <= 0.0)
	{
		return;
	}
	constexpr float HalfPx = 9.0f;
	const float X = static_cast<float>(OnScreen.X);
	const float Y = static_cast<float>(OnScreen.Y);
	DrawLine(X - HalfPx, Y, X, Y - HalfPx, Accent, 2.0f);
	DrawLine(X, Y - HalfPx, X + HalfPx, Y, Accent, 2.0f);
	DrawLine(X + HalfPx, Y, X, Y + HalfPx, Accent, 2.0f);
	DrawLine(X, Y + HalfPx, X - HalfPx, Y, Accent, 2.0f);
	const double AwayM = Naeon::Distance(Universe.ToSystem(Pawn.GetActorLocation()), bGate ? System.GatePosition(Target) : System.Anchors()[Target].Position);
	const FString Name = bGate
		? FString(UTF8_TO_TCHAR(System.Def().Gates[Target].ToSystem.c_str()))
		: FString(UTF8_TO_TCHAR(System.Def().Locations[Target].Id.c_str()));
	Print(Name + TEXT("  ") + NaeonText::Distance(AwayM), X, Y + 14.0, 11.0f, Accent, true);
}

void ANaeonHud::Print(const FString& Line, double X, double Y, float Size, const FLinearColor& Color, bool bCentered)
{
	// The canvas draws a UFont. A Slate font has no UFont, and the canvas then skips the line without a word.
	// Roboto falls back to Droid Sans, which has Cyrillic.
	UFont* Font = GEngine->GetMediumFont();
	const float Scale = Size / FMath::Max(1.0f, Font->GetMaxCharHeight());
	FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Line), Font, Color);
	Item.Scale = FVector2D(Scale, Scale);
	Item.bCentreX = bCentered;
	Item.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(Item);
}
