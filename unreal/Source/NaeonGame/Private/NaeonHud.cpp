#include "NaeonHud.h"

#include "NaeonCore/Catalog.h"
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
	const bool bMapOpen = Player->GetMap() != ANaeonPlayerController::EMap::None;
	if (const ANaeonShip* Ship = Cast<ANaeonShip>(Pawn))
	{
		if (bMapOpen)
		{
			DrawKeys(NaeonText::ShipKeys());
		}
		else
		{
			DrawFlight(*Player, *Ship);
		}
	}
	else if (const ANaeonWalker* Walker = Cast<ANaeonWalker>(Pawn))
	{
		if (bMapOpen)
		{
			DrawKeys(NaeonText::WalkerKeys());
		}
		else
		{
			DrawWalk(*Player, *Walker);
		}
	}
	if (const Naeon::Refusal Refusal = Player->GetRefusalOnScreen())
	{
		Print(NaeonText::Reason(Refusal), 0.5 * Canvas->SizeX, 0.22 * Canvas->SizeY, 16.0f, Warning, true);
	}
	DrawMap(*Player, *Pawn);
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
	const double KeysTop = Canvas->SizeY - MarginPx - 28.0;
	Print(NaeonText::FlightMode(Flight, Ship.IsOnAutopilot()), MarginPx, KeysTop - 88.0, 18.0f, Accent);
	Print(NaeonText::SpeedLine(Naeon::Length(Flight.Velocity), Naeon::SpeedLimit(Flight.Tier, Place, Ship.GetTuning())), MarginPx, KeysTop - 58.0, 14.0f, Plain);
	Print(NaeonText::AltitudeLine(Place.AltitudeM), MarginPx, KeysTop - 34.0, 14.0f, Plain);
	if (Ship.GetJumpLeftS() > 0.0)
	{
		Print(NaeonText::JumpLine(Ship.GetJumpTarget(), Ship.GetJumpLeftS()), MarginPx, KeysTop - 112.0, 14.0f, Accent);
	}
	else if (Ship.GetGateSpoolS() > 0.0)
	{
		Print(NaeonText::GateSpoolLine(Ship.GetGateTarget(), Ship.GetGateSpoolS()), MarginPx, KeysTop - 112.0, 14.0f, Accent);
	}
	DrawKeys(NaeonText::ShipKeys());
}

void ANaeonHud::DrawWalk(const ANaeonPlayerController& Player, const ANaeonWalker& Walker)
{
	const double KeysTop = Canvas->SizeY - MarginPx - 28.0;
	if (const ANaeonShip* Ship = Player.GetPlayerState<ANaeonPlayerState>()->Ship)
	{
		Print(NaeonText::ToShipLine(Walker.GetDistanceTo(Ship) / NaeonUnits::CmPerM), MarginPx, KeysTop - 34.0, 14.0f, Plain);
	}
	DrawKeys(NaeonText::WalkerKeys());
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

void ANaeonHud::DrawKeys(const FString& Keys)
{
	// The line stays inside the frame: it wraps, and the last line sits a full glyph above the bottom edge.
	constexpr float Size = 10.0f;
	constexpr float Step = 14.0f;
	const float Width = static_cast<float>(Canvas->SizeX - 2.0 * MarginPx);
	TArray<FString> Lines;
	FString Current;
	TArray<FString> Words;
	Keys.ParseIntoArrayWS(Words);
	for (const FString& Word : Words)
	{
		const FString Next = Current.IsEmpty() ? Word : Current + TEXT(" ") + Word;
		if (!Current.IsEmpty() && LineWidth(Next, Size) > Width)
		{
			Lines.Add(Current);
			Current = Word;
		}
		else
		{
			Current = Next;
		}
	}
	if (!Current.IsEmpty())
	{
		Lines.Add(Current);
	}
	double Y = Canvas->SizeY - MarginPx - Step * Lines.Num();
	for (const FString& Line : Lines)
	{
		Print(Line, MarginPx, Y, Size, Dim);
		Y += Step;
	}
}

void ANaeonHud::DrawMap(const ANaeonPlayerController& Player, const APawn& Pawn)
{
	if (Player.GetMap() == ANaeonPlayerController::EMap::None || !Player.GetUniverse().IsLoaded())
	{
		return;
	}
	const UNaeonUniverseSubsystem& Universe = Player.GetUniverse();
	const Naeon::StarSystem& System = Universe.GetSystem();
	const Naeon::Vec3 Here = Universe.ToSystem(Pawn.GetActorLocation());
	// The list sits on its own plate: otherwise the flight lines and the stars run through the names.
	const double PanelTop = 64.0;
	const double PanelHeight = FMath::Max(80.0, Canvas->SizeY - PanelTop - 72.0);
	DrawRect(FLinearColor(0.02f, 0.03f, 0.04f, 1.0f), static_cast<float>(MarginPx - 12.0), static_cast<float>(PanelTop), 430.0f, static_cast<float>(PanelHeight));
	double Y = PanelTop + 12.0;
	if (Player.GetMap() == ANaeonPlayerController::EMap::System)
	{
		Print(TEXT("Система ") + FString(UTF8_TO_TCHAR(System.Def().Id.c_str())), MarginPx, Y, 16.0f, Accent);
		Y += 24.0;
		Print(TEXT("Звезда ") + FString(UTF8_TO_TCHAR(System.Def().Star.Id.c_str())) + TEXT("  ") + NaeonText::Distance(Naeon::Length(Here)), MarginPx, Y, 13.0f, Plain);
		Y += 20.0;
		for (const Naeon::StarSystem::Body& Body : System.Bodies())
		{
			Print(FString(UTF8_TO_TCHAR(Body.Def.Id.c_str())) + TEXT("  ") + NaeonText::Distance(Naeon::Distance(Here, Body.Position)), MarginPx, Y, 13.0f, Plain);
			Y += 18.0;
		}
		for (int32 Index = 0; Index < static_cast<int32>(System.Def().Gates.size()); ++Index)
		{
			const Naeon::GateDef& Gate = System.Def().Gates[static_cast<std::size_t>(Index)];
			Print(TEXT("Гейт в ") + FString(UTF8_TO_TCHAR(Gate.ToSystem.c_str())) + TEXT("  ") + NaeonText::Distance(Naeon::Distance(Here, System.GatePosition(Index))), MarginPx, Y, 13.0f, Plain);
			Y += 18.0;
		}
		for (int32 Index = 0; Index < static_cast<int32>(System.Def().Locations.size()); ++Index)
		{
			Print(FString(UTF8_TO_TCHAR(System.Def().Locations[static_cast<std::size_t>(Index)].Id.c_str())) + TEXT("  ") + NaeonText::Distance(Naeon::Distance(Here, System.Anchors()[Index].Position)), MarginPx, Y, 13.0f, Plain);
			Y += 18.0;
		}
		return;
	}

	Print(TEXT("Галактика"), MarginPx, Y, 16.0f, Accent);
	Y += 24.0;
	const FString Current = UTF8_TO_TCHAR(System.Def().Id.c_str());
	for (int32 Index = 0; Index < Naeon::KnownSystemCount(); ++Index)
	{
		const FString Id = UTF8_TO_TCHAR(Naeon::KnownSystem(Index).data());
		const bool bHere = Id.Equals(Current, ESearchCase::CaseSensitive);
		const bool bPicked = Index == Player.GetGalaxyPick();
		const bool bFile = Universe.HasSystemFile(Id);
		FString Line = Id;
		if (bHere)
		{
			Line += TEXT("  вы здесь");
		}
		else if (!bFile)
		{
			Line += TEXT("  файла нет");
		}
		if (bPicked)
		{
			Line = TEXT("> ") + Line;
		}
		Print(Line, MarginPx, Y, 13.0f, bPicked ? Accent : (bFile ? Plain : Dim));
		Y += 18.0;
	}
	Print(TEXT("Tab выбирает систему, J начинает прыжок"), MarginPx, Y + 8.0, 12.0f, Dim);
}

float ANaeonHud::LineWidth(const FString& Line, float Size) const
{
	UFont* Font = GEngine->GetMediumFont();
	const float Scale = Size / FMath::Max(1.0f, Font->GetMaxCharHeight());
	return Font->GetStringSize(*Line) * Scale;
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
