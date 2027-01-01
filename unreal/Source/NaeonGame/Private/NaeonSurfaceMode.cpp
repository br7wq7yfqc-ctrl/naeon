#include "NaeonSurfaceMode.h"

#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"
#include "NaeonWalker.h"

#include "Engine/World.h"
#include "HAL/PlatformTime.h"

FName UNaeonSurfaceMode::GetLayer() const
{
	return NaeonLayer::Surface;
}

Naeon::Refusal UNaeonSurfaceMode::CanEnter(const ANaeonPlayerController& Player) const
{
	const ANaeonShip* Ship = Player.GetPlayerState<ANaeonPlayerState>()->Ship;
	return Naeon::CheckBoarding(Ship->GetFlight(), 0.0, Ship->GetTuning());
}

void UNaeonSurfaceMode::Enter(ANaeonPlayerController& Player)
{
	ANaeonPlayerState* State = Player.GetPlayerState<ANaeonPlayerState>();
	const ANaeonShip& Ship = *State->Ship;
	UNaeonUniverseSubsystem& Universe = Player.GetUniverse();
	const Naeon::StarSystem& System = Universe.GetSystem();

	if (const int Pad = System.LocationAt(Ship.GetFlight().Position); Pad >= 0)
	{
		const Naeon::LocationDef& Def = System.Def().Locations[Pad];
		State->Context.DockOrPadId = UTF8_TO_TCHAR(Def.Id.c_str());
		State->Context.SitePinId = UTF8_TO_TCHAR(Def.SitePin.c_str());
	}

	// Past the tip of the wing and a little above the ground: a pad is slightly higher than the ground of the core.
	constexpr double AsideM = 9.0;
	constexpr double DropM = 0.2;
	const Naeon::Vec3 Aside = Ship.GetFlight().Position - NaeonUnits::ToVec3(Ship.GetActorRightVector()) * AsideM;
	const Naeon::Surroundings Place = System.Survey(Aside);
	const Naeon::Vec3 Start = Aside + Place.Up * (ANaeonWalker::HalfHeightM + DropM - Place.AltitudeM);
	const FQuat Facing = NaeonUnits::LookAlong(Ship.GetActorForwardVector(), NaeonUnits::ToVector(Place.Up));
	const FTransform Where(Facing, Universe.ToWorld(Start));
	const double Started = FPlatformTime::Seconds();
	ANaeonWalker* Walker = State->EnsureWalker(Where);
	if (Walker)
	{
		Walker->Wake(Where);
		Player.Possess(Walker);
	}
	Player.GetUniverse().NoteFrameCost(TEXT("layer"), 1000.0 * (FPlatformTime::Seconds() - Started));
}
