#pragma once

#include "NaeonCore/Catalog.h"
#include "NaeonCore/Math.h"

#include <vector>

namespace Naeon
{
// Ground of a body as a pure function of direction: the same on the client, on the server and in CI.
// Meshes are only a view of it; gameplay asks this class.
class NAEONCORE_API Terrain
{
public:
	Terrain(const BodyDef& Body, const std::vector<LocationDef>& Locations);

	// Metres above the reference radius, with location sites levelled.
	double Height(const Vec3& UnitDirection) const;

	// Metres from a body-frame point straight down to the ground.
	double Altitude(const Vec3& BodyPosition) const;

	Vec3 Normal(const Vec3& UnitDirection, double StepM = 2.0) const;
	double RadiusM() const { return Radius; }

private:
	struct Site
	{
		Vec3 Direction;
		double FlatM = 0.0;
		double OuterM = 0.0;
		double HeightM = 0.0;
	};

	double NaturalHeight(const Vec3& UnitDirection) const;

	double Radius;
	TerrainDef Def;
	std::vector<Site> Sites;
};
}
