#include "NaeonSky.h"

#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Math/RandomStream.h"

namespace
{
// Stays inside the Large World Coordinates range from any point of a system.
constexpr double BackgroundDistanceCm = 3.0e11;
constexpr int32 BackgroundStarCount = 900;
// From this far the rim of an atmosphere is about two pixels wide, so switching it on is not noticeable.
constexpr double AtmosphereRangeInRadii = 50.0;
// Scale heights of the Earth relative to its 60 km atmosphere, the engine defaults.
constexpr double RayleighShare = 8.0 / 60.0;
constexpr double MieShare = 1.2 / 60.0;
}

ANaeonSky::ANaeonSky()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	StarLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("StarLight"));
	StarLight->SetupAttachment(Root);
	StarLight->SetMobility(EComponentMobility::Movable);
	StarLight->SetIntensity(8.0f);
	StarLight->SetUseTemperature(true);
	StarLight->SetAtmosphereSunLight(true);
	StarLight->SetForwardShadingPriority(1);
	// Needed for views from space: every pixel gets its own path through the atmosphere.
	StarLight->bPerPixelAtmosphereTransmittance = true;

	FillLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("FillLight"));
	FillLight->SetupAttachment(Root);
	FillLight->SetMobility(EComponentMobility::Movable);
	// A strong fill lifts every slope to the same brightness. From the approach camera the ground then reads as one sheet.
	FillLight->SetIntensity(0.9f);
	FillLight->SetCastShadows(false);
	FillLight->SetAtmosphereSunLight(false);
	FillLight->SetForwardShadingPriority(0);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	// Real-time capture needs a visible atmosphere. In open space the engine draws a warning instead, so capture waits.
	SkyLight->bRealTimeCapture = false;
	// Full sky light fills the valleys. Working value: enough to keep a shadowed pad readable on foot.
	SkyLight->SetIntensity(0.45f);
	// "Lower" means world -Z, which is an arbitrary side of a globe.
	SkyLight->bLowerHemisphereIsBlack = false;

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(Root);
	Atmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform;
	Atmosphere->SetVisibility(false);

	Background = CreateDefaultSubobject<ULineBatchComponent>(TEXT("Background"));
	Background->SetupAttachment(Root);

	FRandomStream Random(1);
	for (int32 Index = 0; Index < BackgroundStarCount; ++Index)
	{
		const float Brightness = FMath::Pow(Random.FRand(), 3.0f);
		FBackgroundStar& Star = BackgroundStars.AddDefaulted_GetRef();
		Star.Direction = Random.VRand();
		Star.SizePx = 1.0f + 2.0f * Brightness;
		Star.Color = FMath::Lerp(FLinearColor(1.0f, 0.8f, 0.6f), FLinearColor(0.7f, 0.85f, 1.0f), Random.FRand()) * (0.15f + Brightness);
	}
}

void ANaeonSky::ForgetBody()
{
	AtmosphereBody = INDEX_NONE;
	Atmosphere->SetVisibility(false);
	SkyLight->SetRealTimeCapture(false);
	LightDirection = FVector::ZeroVector;
}

bool ANaeonSky::IsAtmosphereVisible() const
{
	return Atmosphere && Atmosphere->GetVisibleFlag();
}

void ANaeonSky::Follow(const UNaeonUniverseSubsystem& Universe, const Naeon::Vec3& Viewer)
{
	const Naeon::StarSystem& System = Universe.GetSystem();
	const Naeon::StarDef& Star = System.Def().Star;
	const FVector Eye = Universe.ToWorld(Viewer);
	const FVector FromStar = Eye - Universe.ToWorld({});
	AimStarLight(Star, FromStar);

	const Naeon::Surroundings Place = System.Survey(Viewer);
	// The engine draws sun shadows only within 400 m. The approach camera hangs more than a kilometre up,
	// so the ground under it gets no shadow and the descent reads as one flat sheet. Working reach.
	const double ShadowReachM = Place.Body >= 0 ? FMath::Clamp(Place.AltitudeM * 4.0 + 600.0, 400.0, 20000.0) : 400.0;
	// Steps of 50 m keep a slow descent from throwing the shadow maps away on every frame.
	const float ShadowCm = static_cast<float>(FMath::RoundToDouble(ShadowReachM / 50.0) * 50.0 * NaeonUnits::CmPerM);
	StarLight->SetDynamicShadowDistanceMovableLight(ShadowCm);
	bool bSeeBackground = true;
	if (Place.Body >= 0)
	{
		WrapAtmosphere(Universe, Viewer, Place.Body);
		// Daylight in the air hides the stars.
		const double StarElevation = -(FromStar.GetSafeNormal() | NaeonUnits::ToVector(Place.Up));
		bSeeBackground = Place.AltitudeM > 0.7 * System.Bodies()[Place.Body].Def.AtmosphereM || StarElevation < -0.12;
	}
	Background->SetVisibility(bSeeBackground);
	if (bSeeBackground)
	{
		DrawBackground(Star, Eye, FromStar);
	}
}

void ANaeonSky::AimStarLight(const Naeon::StarDef& Star, const FVector& FromStar)
{
	// Tiny turns, about 0.01 degree, are skipped: every one of them would throw away cached shadows.
	constexpr double MinTurn = 0.0002;
	const FVector Direction = FromStar.GetSafeNormal();
	if (FVector::Dist(Direction, LightDirection) > MinTurn)
	{
		LightDirection = Direction;
		StarLight->SetWorldRotation(Direction.Rotation());
		FillLight->SetWorldRotation((-Direction).Rotation());
		StarLight->SetTemperature(static_cast<float>(Star.TemperatureK));
		StarLight->SetLightSourceAngle(static_cast<float>(2.0 * FMath::RadiansToDegrees(FMath::Atan(Star.RadiusM * NaeonUnits::CmPerM / FromStar.Size()))));
	}
}

void ANaeonSky::WrapAtmosphere(const UNaeonUniverseSubsystem& Universe, const Naeon::Vec3& Viewer, int32 Body)
{
	const Naeon::StarSystem::Body& Nearest = Universe.GetSystem().Bodies()[Body];
	const bool bWanted = Nearest.Def.AtmosphereM > 0.0 && Naeon::Distance(Viewer, Nearest.Position) < AtmosphereRangeInRadii * Nearest.Def.RadiusM;
	if (bWanted && AtmosphereBody != Body)
	{
		AtmosphereBody = Body;
		const double HeightKm = Nearest.Def.AtmosphereM / 1000.0;
		Atmosphere->SetWorldLocation(Universe.ToWorld(Nearest.Position));
		Atmosphere->SetBottomRadius(static_cast<float>(Nearest.Def.RadiusM / 1000.0));
		Atmosphere->SetAtmosphereHeight(static_cast<float>(HeightKm));
		Atmosphere->SetRayleighExponentialDistribution(static_cast<float>(RayleighShare * HeightKm));
		Atmosphere->SetMieExponentialDistribution(static_cast<float>(MieShare * HeightKm));
		// Default aerial perspective paints the ground white already a few kilometres out. Working value.
		Atmosphere->SetAerialPespectiveViewDistanceScale(0.35f);
	}
	if (Atmosphere->GetVisibleFlag() != bWanted)
	{
		Atmosphere->SetVisibility(bWanted);
		SkyLight->SetRealTimeCapture(bWanted);
	}
}

void ANaeonSky::DrawBackground(const Naeon::StarDef& Star, const FVector& Eye, const FVector& FromStar)
{
	if (FVector::Dist(Eye, BackgroundCenter) < 0.0005 * BackgroundDistanceCm)
	{
		return;
	}
	BackgroundCenter = Eye;
	Background->Flush();
	// A positive life time would make the points expire.
	constexpr float Forever = -1.0f;
	for (const FBackgroundStar& Point : BackgroundStars)
	{
		Background->DrawPoint(Eye + Point.Direction * BackgroundDistanceCm, Point.Color, Point.SizePx, SDPG_World, Forever);
	}
	// The star of the system: the width of its disc on a 1920 pixel screen with a 90 degree view.
	const double DiscPx = FMath::Max(4.0, 1920.0 * Star.RadiusM * NaeonUnits::CmPerM / FromStar.Size());
	Background->DrawPoint(Eye - FromStar.GetSafeNormal() * BackgroundDistanceCm, FLinearColor(20.0f, 17.0f, 13.0f), static_cast<float>(DiscPx), SDPG_World, Forever);
}
