#pragma once

#include "NaeonCore/Catalog.h"
#include "NaeonCore/Math.h"
#include "NaeonCore/Terrain.h"

#include <string_view>
#include <vector>

namespace Naeon
{
// docs/design/GALAXY_LAYER_PLAN.md 6.4. The ring radius is a working value until a gate model exists.
inline constexpr double GateRingRadiusM = 800.0;
inline constexpr double GateMaxSpeedMs = 100.0;
inline constexpr double GateSpoolS = 2.0;
// Arrival sits outside the ring, so the ship does not fall straight back through.
inline constexpr double GateArrivalOffsetM = 2000.0;

// docs/ue5/ARCHITECTURE.md: the swap is covered by a three second tunnel. Working value until a drive model exists.
inline constexpr double JumpTunnelS = 3.0;
// Arrival sits outside the star mass lock. 1.6 times the lock radius is a working value.
inline constexpr double JumpArrivalLockShare = 1.6;

// What a ship or a walker needs to know about the place it is in.
struct Surroundings
{
	int Body = -1;
	// Away from the centre of the nearest body.
	Vec3 Up{0.0, 0.0, 1.0};
	double AltitudeM = 0.0;
	double DenseAtmosphereM = 0.0;
	double GravityMs2 = 0.0;
	// Distance to the nearest mass lock shell of any body or the star; negative inside it.
	double MassLockMarginM = 0.0;
};

// A loaded star system. All positions are in the system frame.
class NAEONCORE_API StarSystem
{
public:
	struct Body
	{
		BodyDef Def;
		Vec3 Position;
		Terrain Ground;
	};

	struct Anchor
	{
		int Body = -1;
		Vec3 Position;
		Basis Frame;
	};

	explicit StarSystem(SystemDef InDef);

	const SystemDef& Def() const { return Definition; }
	const std::vector<Body>& Bodies() const { return BodyList; }
	// Same order as Def().Locations.
	const std::vector<Anchor>& Anchors() const { return AnchorList; }

	int FindLocation(std::string_view Id) const;
	// The location on whose levelled ground the point is, -1 between locations.
	int LocationAt(const Vec3& Position) const;
	int FindGate(std::string_view ToSystem) const;
	Vec3 GatePosition(int Gate) const;
	// Gate whose ring contains the point, -1 outside every ring.
	int GateAt(const Vec3& Position) const;
	Vec3 GateArrival(int Gate) const;
	// Near the star, outside its mass lock, so a jump never drops the ship into a body.
	Vec3 JumpArrival() const;
	Vec3 SpawnPosition() const;
	Surroundings Survey(const Vec3& Position) const;

private:
	SystemDef Definition;
	std::vector<Body> BodyList;
	std::vector<Anchor> AnchorList;
};
}
