#include "NaeonCore/StarSystem.h"

#include "NaeonCore/Frames.h"

#include <limits>

namespace Naeon
{
StarSystem::StarSystem(SystemDef InDef)
	: Definition(std::move(InDef))
{
	BodyList.reserve(Definition.Bodies.size());
	for (const BodyDef& Planet : Definition.Bodies)
	{
		BodyList.push_back({Planet, OrbitPosition(Planet.Orbit), Terrain(Planet, Definition.Locations)});
	}

	AnchorList.reserve(Definition.Locations.size());
	for (const LocationDef& Location : Definition.Locations)
	{
		const auto It = std::find_if(BodyList.begin(), BodyList.end(), [&Location](const Body& Item) { return Item.Def.Id == Location.Body; });
		const Vec3 Up = DirectionFromLatLon(Location.LatDeg, Location.LonDeg);
		const Vec3 Position = It->Position + Up * (It->Def.RadiusM + It->Ground.Height(Up));
		AnchorList.push_back({static_cast<int>(It - BodyList.begin()), Position, SurfaceBasis(Up, Location.HeadingDeg)});
	}
}

int StarSystem::FindLocation(std::string_view Id) const
{
	const auto& Locations = Definition.Locations;
	const auto It = std::find_if(Locations.begin(), Locations.end(), [Id](const LocationDef& Location) { return Location.Id == Id; });
	return It == Locations.end() ? -1 : static_cast<int>(It - Locations.begin());
}

int StarSystem::LocationAt(const Vec3& Position) const
{
	for (std::size_t Index = 0; Index < AnchorList.size(); ++Index)
	{
		if (Distance(Position, AnchorList[Index].Position) < Definition.Locations[Index].FlatRadiusM)
		{
			return static_cast<int>(Index);
		}
	}
	return -1;
}

int StarSystem::FindGate(std::string_view ToSystem) const
{
	const auto& Gates = Definition.Gates;
	const auto It = std::find_if(Gates.begin(), Gates.end(), [ToSystem](const GateDef& Gate) { return Gate.ToSystem == ToSystem; });
	return It == Gates.end() ? -1 : static_cast<int>(It - Gates.begin());
}

Vec3 StarSystem::GatePosition(int Gate) const
{
	return OrbitPosition(Definition.Gates[static_cast<std::size_t>(Gate)].Orbit);
}

int StarSystem::GateAt(const Vec3& Position) const
{
	for (std::size_t Index = 0; Index < Definition.Gates.size(); ++Index)
	{
		if (Distance(Position, GatePosition(static_cast<int>(Index))) < GateRingRadiusM)
		{
			return static_cast<int>(Index);
		}
	}
	return -1;
}

Vec3 StarSystem::GateArrival(int Gate) const
{
	const Vec3 Position = GatePosition(Gate);
	return Position + Normalized(Position) * (GateRingRadiusM + GateArrivalOffsetM);
}

Vec3 StarSystem::JumpArrival() const
{
	const double AwayM = JumpArrivalLockShare * MassLockFactor * Definition.Star.RadiusM;
	return {AwayM, 0.0, 0.0};
}

Vec3 StarSystem::SpawnPosition() const
{
	const int Gate = FindGate(Definition.Spawn.Gate);
	return Gate < 0 ? Vec3{} : GatePosition(Gate);
}

Surroundings StarSystem::Survey(const Vec3& Position) const
{
	Surroundings Result;
	Result.MassLockMarginM = Length(Position) - MassLockFactor * Definition.Star.RadiusM;
	double Nearest = std::numeric_limits<double>::max();
	for (std::size_t Index = 0; Index < BodyList.size(); ++Index)
	{
		const Body& Item = BodyList[Index];
		const double ToCenter = Distance(Position, Item.Position);
		Result.MassLockMarginM = std::min(Result.MassLockMarginM, ToCenter - MassLockRadius(Item.Def));
		if (ToCenter - Item.Def.RadiusM < Nearest)
		{
			Nearest = ToCenter - Item.Def.RadiusM;
			Result.Body = static_cast<int>(Index);
		}
	}
	if (Result.Body >= 0)
	{
		const Body& Item = BodyList[static_cast<std::size_t>(Result.Body)];
		const Vec3 Local = Position - Item.Position;
		Result.Up = Normalized(Local);
		Result.AltitudeM = Item.Ground.Altitude(Local);
		Result.DenseAtmosphereM = Item.Def.DenseAtmosphereM;
		Result.GravityMs2 = Item.Def.GravityMs2;
	}
	return Result;
}
}
