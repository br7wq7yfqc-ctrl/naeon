#include "NaeonCore/Catalog.h"

#include "Json.h"
#include "NaeonCore/Frames.h"

#include <algorithm>
#include <array>
#include <optional>

namespace Naeon
{
namespace
{
constexpr double Kilometre = 1000.0;

constexpr std::array<std::string_view, 8> KnownSystems = {
	"ARK", "ROT-Prime", "Shattered Corridor", "Helios Reach", "Veil Reach", "Mirror Expanse", "Forge Depths", "Echo Ruins"};

// Closed list, docs/lore/SITE_PIN_CATALOG.md. New pins appear there first.
constexpr std::array<std::string_view, 16> KnownSitePins = {
	"SITE_ARK_VAULT_CROWN", "SITE_ARK_RING", "SITE_ROT_SPIRE", "SITE_ROT_KILNS",
	"SITE_SHATTERED_TWIN_MOON_A", "SITE_SHATTERED_HAULERS_TEETH", "SITE_HELIOS_DAWN_SCAFFOLD", "SITE_HELIOS_SOLAR_BLIND",
	"SITE_VEIL_FIRST_BLEED", "SITE_VEIL_UNINDEXED_ARCHIVE", "SITE_MIRROR_GREY_SPINDLE", "SITE_MIRROR_SILENT_CUSTOMS",
	"SITE_FORGE_ANVIL", "SITE_FORGE_SLAG_CHOIR", "SITE_ECHO_MEMORY_WELL", "SITE_ECHO_GHOST_SWITCHYARD"};

template <typename EnumType, std::size_t Count>
std::optional<EnumType> FindName(const std::array<std::string_view, Count>& Names, std::string_view Name)
{
	const auto It = std::find(Names.begin(), Names.end(), Name);
	return It == Names.end() ? std::nullopt : std::optional(static_cast<EnumType>(It - Names.begin()));
}

// Reads one JSON object. Keeps the first error; a field nobody asked for is an error too, so typos do not pass silently.
class ObjectReader
{
public:
	ObjectReader(const Json::Value& InValue, std::string InPath, std::string& InError)
		: Value(InValue), Path(std::move(InPath)), Error(InError)
	{
		if (Value.Type != Json::Kind::Object)
		{
			Fail("", "expected an object");
		}
	}

	const Json::Value* Find(std::string_view Key, Json::Kind Type, bool bRequired = true)
	{
		const auto It = std::find(Value.Keys.begin(), Value.Keys.end(), Key);
		if (It == Value.Keys.end())
		{
			if (bRequired)
			{
				Fail(Key, "is missing");
			}
			return nullptr;
		}
		++UsedFields;
		const Json::Value& Field = Value.Items[static_cast<std::size_t>(It - Value.Keys.begin())];
		if (Field.Type != Type)
		{
			Fail(Key, "has a wrong type");
			return nullptr;
		}
		return &Field;
	}

	void Number(std::string_view Key, double& Out, double Min, double Max, double UnitM = 1.0)
	{
		if (const Json::Value* Field = Find(Key, Json::Kind::Number))
		{
			if (Field->Number < Min || Field->Number > Max)
			{
				Fail(Key, "is out of range");
			}
			Out = Field->Number * UnitM;
		}
	}

	void Text(std::string_view Key, std::string& Out, bool bRequired = true)
	{
		if (const Json::Value* Field = Find(Key, Json::Kind::String, bRequired))
		{
			if (Field->String.empty() && bRequired)
			{
				Fail(Key, "is empty");
			}
			Out = Field->String;
		}
	}

	template <typename EnumType, std::size_t Count>
	void Enum(std::string_view Key, EnumType& Out, const std::array<std::string_view, Count>& Names)
	{
		std::string Name;
		Text(Key, Name);
		if (const std::optional<EnumType> Found = FindName<EnumType>(Names, Name))
		{
			Out = *Found;
		}
		else
		{
			Fail(Key, "has an unknown value");
		}
	}

	void Fail(std::string_view Key, const char* Message)
	{
		if (Error.empty())
		{
			Error = Path + (Key.empty() || Path.empty() ? "" : ".") + std::string(Key) + " " + Message;
		}
	}

	bool Done()
	{
		if (UsedFields != Value.Keys.size())
		{
			Fail("", "has an unknown field");
		}
		return Error.empty();
	}

private:
	const Json::Value& Value;
	std::string Path;
	std::string& Error;
	std::size_t UsedFields = 0;
};

void ReadOrbit(ObjectReader& Reader, OrbitDef& Out)
{
	Reader.Number("orbit_km", Out.RadiusM, 1.0, MaxSystemExtentM / Kilometre, Kilometre);
	Reader.Number("angle_deg", Out.AngleDeg, 0.0, 360.0);
	Reader.Number("inclination_deg", Out.InclinationDeg, -90.0, 90.0);
}

bool ReadStar(const Json::Value& Value, StarDef& Out, std::string& Error)
{
	ObjectReader Reader(Value, "star", Error);
	Reader.Text("id", Out.Id);
	Reader.Number("radius_km", Out.RadiusM, 1.0, 1.0e6, Kilometre);
	Reader.Number("temperature_k", Out.TemperatureK, 1000.0, 50000.0);
	return Reader.Done();
}

bool ReadBody(const Json::Value& Value, const std::string& Path, BodyDef& Out, std::string& Error)
{
	static constexpr std::array<std::string_view, 3> Owners = {"Neutral", "Cybernex", "gROT"};
	ObjectReader Reader(Value, Path, Error);
	Reader.Text("id", Out.Id);
	Reader.Enum("owner", Out.Owner, Owners);
	ReadOrbit(Reader, Out.Orbit);
	// USkyAtmosphereComponent clamps the ground radius to 10000 km.
	Reader.Number("radius_km", Out.RadiusM, 1.0, 10000.0, Kilometre);
	Reader.Number("gravity_ms2", Out.GravityMs2, 0.1, 50.0);
	Reader.Number("atmosphere_km", Out.AtmosphereM, 0.0, 200.0, Kilometre);
	Reader.Number("dense_atmosphere_km", Out.DenseAtmosphereM, 0.0, 200.0, Kilometre);
	if (const Json::Value* Terrain = Reader.Find("terrain", Json::Kind::Object))
	{
		ObjectReader TerrainReader(*Terrain, Path + ".terrain", Error);
		double Seed = 0.0;
		TerrainReader.Number("seed", Seed, 0.0, 4294967295.0);
		Out.Terrain.Seed = static_cast<std::uint32_t>(Seed);
		TerrainReader.Number("relief_m", Out.Terrain.ReliefM, 0.0, 20000.0);
		TerrainReader.Number("detail_m", Out.Terrain.DetailM, 0.0, 200.0);
		TerrainReader.Done();
	}
	return Reader.Done();
}

bool ReadGate(const Json::Value& Value, const std::string& Path, GateDef& Out, std::string& Error)
{
	static constexpr std::array<std::string_view, 4> States = {"open", "dormant", "infected", "contested"};
	ObjectReader Reader(Value, Path, Error);
	Reader.Text("to", Out.ToSystem);
	Reader.Enum("state", Out.State, States);
	ReadOrbit(Reader, Out.Orbit);
	return Reader.Done();
}

bool ReadLocation(const Json::Value& Value, const std::string& Path, LocationDef& Out, std::string& Error)
{
	ObjectReader Reader(Value, Path, Error);
	Reader.Text("id", Out.Id);
	Reader.Text("site_pin", Out.SitePin, false);
	Reader.Text("body", Out.Body);
	Reader.Text("level", Out.Level, false);
	Reader.Number("lat_deg", Out.LatDeg, -90.0, 90.0);
	Reader.Number("lon_deg", Out.LonDeg, -180.0, 360.0);
	Reader.Number("heading_deg", Out.HeadingDeg, 0.0, 360.0);
	Reader.Number("flat_radius_m", Out.FlatRadiusM, 1.0, 20000.0);
	Reader.Number("blend_radius_m", Out.BlendRadiusM, 1.0, 40000.0);
	Reader.Number("load_radius_m", Out.LoadRadiusM, 1.0, 100000.0);
	Reader.Number("unload_radius_m", Out.UnloadRadiusM, 1.0, 200000.0);
	return Reader.Done();
}

bool ReadSpawn(const Json::Value& Value, SpawnDef& Out, std::string& Error)
{
	ObjectReader Reader(Value, "spawn", Error);
	Reader.Text("gate", Out.Gate);
	Reader.Text("destination", Out.Destination);
	return Reader.Done();
}

template <typename ItemType, typename ReadFunction>
void ReadList(ObjectReader& Reader, const char* Key, std::vector<ItemType>& Out, std::string& Error, ReadFunction Read)
{
	if (const Json::Value* List = Reader.Find(Key, Json::Kind::Array))
	{
		for (std::size_t Index = 0; Index < List->Items.size() && Error.empty(); ++Index)
		{
			Read(List->Items[Index], std::string(Key) + "[" + std::to_string(Index) + "]", Out.emplace_back(), Error);
		}
	}
}

template <typename ItemType>
const ItemType* FindById(const std::vector<ItemType>& Items, std::string_view Id)
{
	const auto It = std::find_if(Items.begin(), Items.end(), [Id](const ItemType& Item) { return Item.Id == Id; });
	return It == Items.end() ? nullptr : &*It;
}

std::string CheckBodies(const SystemDef& System)
{
	for (const BodyDef& Body : System.Bodies)
	{
		if (FindById(System.Bodies, Body.Id) != &Body)
		{
			return Body.Id + ": duplicate body id";
		}
		if (Body.DenseAtmosphereM > Body.AtmosphereM)
		{
			return Body.Id + ": dense atmosphere is higher than the atmosphere";
		}
		if (Body.Orbit.RadiusM - MassLockRadius(Body) <= System.Star.RadiusM)
		{
			return Body.Id + ": mass lock shell touches the star";
		}
		for (const BodyDef& Other : System.Bodies)
		{
			if (&Other != &Body && Distance(OrbitPosition(Body.Orbit), OrbitPosition(Other.Orbit)) <= MassLockRadius(Body) + MassLockRadius(Other))
			{
				return Body.Id + ": mass lock shell overlaps " + Other.Id;
			}
		}
	}
	return {};
}

std::string CheckLocations(const SystemDef& System)
{
	for (const LocationDef& Location : System.Locations)
	{
		const BodyDef* Body = FindById(System.Bodies, Location.Body);
		if (!Body)
		{
			return Location.Id + ": unknown body " + Location.Body;
		}
		if (FindById(System.Locations, Location.Id) != &Location)
		{
			return Location.Id + ": duplicate location id";
		}
		if (!Location.SitePin.empty() && !IsKnownSitePin(Location.SitePin))
		{
			return Location.Id + ": site pin " + Location.SitePin + " is not in SITE_PIN_CATALOG.md";
		}
		if (Location.Id.rfind("SITE_", 0) == 0)
		{
			return Location.Id + ": SITE_* belongs in site_pin, the id is a local name";
		}
		if (Location.LoadRadiusM < Location.FlatRadiusM + Location.BlendRadiusM || Location.UnloadRadiusM <= Location.LoadRadiusM)
		{
			return Location.Id + ": expected flat + blend <= load < unload";
		}
		for (const LocationDef& Other : System.Locations)
		{
			const double Gap = SurfaceDistance(Body->RadiusM, DirectionFromLatLon(Location.LatDeg, Location.LonDeg), DirectionFromLatLon(Other.LatDeg, Other.LonDeg));
			if (&Other != &Location && Other.Body == Location.Body && Gap < Location.FlatRadiusM + Location.BlendRadiusM + Other.FlatRadiusM)
			{
				return Location.Id + ": its blend zone reaches the flat zone of " + Other.Id;
			}
		}
	}
	return {};
}

std::string CheckLinks(const SystemDef& System)
{
	if (!IsKnownSystem(System.Id))
	{
		return System.Id + ": unknown star system";
	}
	for (const GateDef& Gate : System.Gates)
	{
		if (!IsKnownSystem(Gate.ToSystem) || Gate.ToSystem == System.Id)
		{
			return "gate to " + Gate.ToSystem + ": unknown or same star system";
		}
	}
	const bool bGateFound = std::any_of(System.Gates.begin(), System.Gates.end(), [&System](const GateDef& Gate) { return Gate.ToSystem == System.Spawn.Gate; });
	if (!bGateFound)
	{
		return "spawn.gate: no gate to " + System.Spawn.Gate;
	}
	if (!FindById(System.Locations, System.Spawn.Destination))
	{
		return "spawn.destination: unknown location " + System.Spawn.Destination;
	}
	return {};
}
}

bool LoadSystem(std::string_view Text, SystemDef& Out, std::string& Error)
{
	Error.clear();
	Out = {};
	Json::Value Root;
	if (!Json::Parse(Text, Root, Error))
	{
		return false;
	}

	ObjectReader Reader(Root, "", Error);
	Reader.Text("id", Out.Id);
	if (const Json::Value* Star = Reader.Find("star", Json::Kind::Object))
	{
		ReadStar(*Star, Out.Star, Error);
	}
	ReadList(Reader, "bodies", Out.Bodies, Error, ReadBody);
	ReadList(Reader, "gates", Out.Gates, Error, ReadGate);
	ReadList(Reader, "locations", Out.Locations, Error, ReadLocation);
	if (const Json::Value* Spawn = Reader.Find("spawn", Json::Kind::Object))
	{
		ReadSpawn(*Spawn, Out.Spawn, Error);
	}
	if (!Reader.Done())
	{
		return false;
	}

	for (const auto Check : {CheckBodies, CheckLocations, CheckLinks})
	{
		Error = Check(Out);
		if (!Error.empty())
		{
			return false;
		}
	}
	return true;
}

bool IsKnownSystem(std::string_view Id)
{
	return std::find(KnownSystems.begin(), KnownSystems.end(), Id) != KnownSystems.end();
}

int KnownSystemCount()
{
	return static_cast<int>(KnownSystems.size());
}

std::string_view KnownSystem(int Index)
{
	return Index >= 0 && Index < KnownSystemCount() ? KnownSystems[static_cast<std::size_t>(Index)] : std::string_view{};
}

bool IsKnownSitePin(std::string_view Id)
{
	return std::find(KnownSitePins.begin(), KnownSitePins.end(), Id) != KnownSitePins.end();
}
}
