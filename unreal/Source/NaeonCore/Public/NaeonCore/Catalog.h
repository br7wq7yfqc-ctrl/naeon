#pragma once

// An engine build expands NAEONCORE_API through a macro from this header. Without the engine there is no such file.
#if __has_include("HAL/Platform.h")
#include "HAL/Platform.h"
#endif

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Naeon
{
enum class Faction : std::uint8_t { Neutral, Cybernex, Grot };
enum class GateState : std::uint8_t { Open, Dormant, Infected, Contested };

struct OrbitDef
{
	double RadiusM = 0.0;
	double AngleDeg = 0.0;
	double InclinationDeg = 0.0;
};

struct StarDef
{
	std::string Id;
	double RadiusM = 0.0;
	double TemperatureK = 0.0;
};

struct TerrainDef
{
	std::uint32_t Seed = 0;
	double ReliefM = 0.0;
	double DetailM = 0.0;
};

struct BodyDef
{
	std::string Id;
	Faction Owner = Faction::Neutral;
	OrbitDef Orbit;
	double RadiusM = 0.0;
	double GravityMs2 = 0.0;
	double AtmosphereM = 0.0;
	double DenseAtmosphereM = 0.0;
	TerrainDef Terrain;
};

struct GateDef
{
	std::string ToSystem;
	GateState State = GateState::Dormant;
	OrbitDef Orbit;
};

// A place on a body. Level is an Unreal map path; when empty the client builds a graybox.
struct LocationDef
{
	std::string Id;
	std::string SitePin;
	std::string Body;
	std::string Level;
	double LatDeg = 0.0;
	double LonDeg = 0.0;
	double HeadingDeg = 0.0;
	double FlatRadiusM = 0.0;
	double BlendRadiusM = 0.0;
	double LoadRadiusM = 0.0;
	double UnloadRadiusM = 0.0;
};

// The player leaves the gate to the named system and has the destination set on the navigator.
struct SpawnDef
{
	std::string Gate;
	std::string Destination;
};

struct SystemDef
{
	std::string Id;
	StarDef Star;
	std::vector<BodyDef> Bodies;
	std::vector<GateDef> Gates;
	std::vector<LocationDef> Locations;
	SpawnDef Spawn;
};

// Half of the Unreal Large World Coordinates range is 44 million km; 4 million km stay in reserve.
inline constexpr double MaxSystemExtentM = 4.0e10;

// Mass lock shell: factor * (body radius + atmosphere), docs/design/GALAXY_LAYER_PLAN.md 4.3.
inline constexpr double MassLockFactor = 2.5;

// Parses and validates a system file (JSON). Returns false and a message naming the field on the first error.
NAEONCORE_API bool LoadSystem(std::string_view Text, SystemDef& Out, std::string& Error);

NAEONCORE_API bool IsKnownSystem(std::string_view Id);
NAEONCORE_API bool IsKnownSitePin(std::string_view Id);
// Closed list, in the order of the galaxy map. A system without a data file is still listed.
NAEONCORE_API int KnownSystemCount();
NAEONCORE_API std::string_view KnownSystem(int Index);
}
