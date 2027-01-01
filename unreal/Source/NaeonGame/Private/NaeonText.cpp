// The byte order mark is deliberate: without it MSVC may read Cyrillic literals in the code page of the machine.
#include "NaeonText.h"

#include "NaeonTransitionContext.h"

namespace
{
constexpr double LightSpeedMs = 299792458.0;

FString Number(double Value, int32 Decimals)
{
	const FString Result = Decimals == 0 ? FString::Printf(TEXT("%.0f"), Value)
		: Decimals == 1 ? FString::Printf(TEXT("%.1f"), Value)
		: FString::Printf(TEXT("%.2f"), Value);
	return Result.Replace(TEXT("."), TEXT(","));
}

FString Speed(double Ms)
{
	if (Ms < 1000.0)
	{
		return Number(Ms, 0) + TEXT(" м/с");
	}
	if (Ms < 0.1 * LightSpeedMs)
	{
		return Number(Ms / 1000.0, Ms < 100000.0 ? 1 : 0) + TEXT(" км/с");
	}
	return Number(Ms / LightSpeedMs, 1) + TEXT(" скорости света");
}

const TCHAR* TierName(Naeon::TravelTier Tier)
{
	switch (Tier)
	{
	case Naeon::TravelTier::Hover: return TEXT("HOVER");
	case Naeon::TravelTier::Scm: return TEXT("SCM");
	case Naeon::TravelTier::Nav: return TEXT("NAV");
	default: return TEXT("CRUISE");
	}
}
}

FString NaeonText::LayerChip(FName Layer)
{
	return Layer == NaeonLayer::Space ? TEXT("SPACE") : Layer == NaeonLayer::Surface ? TEXT("SURFACE") : Layer.ToString().ToUpper();
}

FString NaeonText::NoPawn()
{
	return TEXT("Звёздная система не загружена, причина в журнале LogNaeonUniverse");
}

FString NaeonText::Distance(double Metres)
{
	if (Metres < 1000.0)
	{
		return Number(Metres, 0) + TEXT(" м");
	}
	if (Metres < 1.0e6)
	{
		return Number(Metres / 1000.0, Metres < 1.0e5 ? 1 : 0) + TEXT(" км");
	}
	if (Metres < 1.0e9)
	{
		return Number(Metres / 1.0e6, 0) + TEXT(" тыс. км");
	}
	return Number(Metres / 1.0e9, 2) + TEXT(" млн км");
}

FString NaeonText::FlightMode(const Naeon::FlightState& Flight, bool bAutopilot)
{
	if (Flight.bLanded)
	{
		return TEXT("На грунте");
	}
	return FString(TierName(Flight.Tier)) + (bAutopilot ? TEXT(", автопилот") : TEXT(""));
}

FString NaeonText::SpeedLine(double SpeedMs, double LimitMs)
{
	return TEXT("Скорость ") + Speed(SpeedMs) + TEXT(", предел ") + Speed(LimitMs);
}

FString NaeonText::AltitudeLine(double AltitudeM)
{
	return TEXT("Высота над грунтом ") + Distance(AltitudeM);
}

FString NaeonText::ToShipLine(double ToShipM)
{
	return TEXT("До корабля ") + Distance(ToShipM);
}

FString NaeonText::GateSpoolLine(const FString& ToSystem, double LeftS)
{
	return TEXT("Гейт в ") + ToSystem + TEXT(", раскрутка ") + Number(LeftS, 1) + TEXT(" с");
}

FString NaeonText::JumpLine(const FString& ToSystem, double LeftS)
{
	return TEXT("Прыжок в ") + ToSystem + TEXT(", тоннель ") + Number(LeftS, 1) + TEXT(" с");
}

FString NaeonText::Reason(const Naeon::Refusal& Refusal)
{
	const double Actual = Refusal.Actual;
	const double Required = Refusal.Required;
	switch (Refusal.Code)
	{
	case Naeon::RefusalCode::MassLock:
		return TEXT("CRUISE заперт: до границы mass lock ещё ") + Distance(Actual);
	case Naeon::RefusalCode::DenseAtmosphere:
		return TEXT("NAV заперт: высота ") + Distance(Actual) + TEXT(", нужно не меньше ") + Distance(Required);
	case Naeon::RefusalCode::TooHighToHover:
		return TEXT("HOVER держит корабль не выше ") + Distance(Required) + TEXT(", сейчас ") + Distance(Actual);
	case Naeon::RefusalCode::NotHovering:
		return TEXT("Садиться можно только в режиме HOVER, клавиша 1");
	case Naeon::RefusalCode::TooHighToLand:
		return TEXT("До грунта ещё ") + Distance(Actual);
	case Naeon::RefusalCode::TooFastToLand:
		return TEXT("Касание на ") + Speed(Actual) + TEXT(", шасси держит не больше ") + Speed(Required);
	case Naeon::RefusalCode::GroundTooSteep:
		return TEXT("Склон ") + Number(Actual, 0) + TEXT("°, шасси держит не больше ") + Number(Required, 0) + TEXT("°");
	case Naeon::RefusalCode::NotLanded:
		return TEXT("Выйти можно только после посадки");
	case Naeon::RefusalCode::TooFarFromShip:
		return TEXT("До корабля ") + Distance(Actual) + TEXT(", на борт можно подняться с ") + Distance(Required);
	case Naeon::RefusalCode::GateTooFast:
		return TEXT("Гейт принимает не быстрее ") + Speed(Required) + TEXT(", сейчас ") + Speed(Actual);
	case Naeon::RefusalCode::GateDormant:
		return TEXT("Гейт спит, пройти через него пока нельзя");
	case Naeon::RefusalCode::JumpMassLock:
		return TEXT("Прыжок заперт: до границы mass lock ещё ") + Distance(Actual);
	case Naeon::RefusalCode::JumpNoSystem:
		return TEXT("Этой системы нет в данных, прыжок не начат");
	case Naeon::RefusalCode::JumpNeedsShip:
		return TEXT("Прыжок начинается только с корабля");
	default:
		return {};
	}
}

FString NaeonText::ShipKeys()
{
	return TEXT("W A S D, Space, Ctrl: тяга    мышь: поворот    Q E: крен    1 HOVER  2 SCM  3 NAV  4 CRUISE    T: автопилот    Tab: цель    F: выйти    M: система    N: галактика    J: прыжок");
}

FString NaeonText::WalkerKeys()
{
	return TEXT("W A S D: идти    Shift: бежать    Space: прыгнуть    мышь: осмотреться    Tab: цель    F: сесть в корабль    M: система    N: галактика");
}
