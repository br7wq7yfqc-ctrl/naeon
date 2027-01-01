#include "Test.h"

#include "NaeonCore/Frames.h"

using namespace Naeon;

namespace
{
std::string Replaced(std::string Text, const std::string& From, const std::string& To)
{
	const std::size_t At = Text.find(From);
	CHECK(At != std::string::npos);
	return At == std::string::npos ? Text : Text.replace(At, From.size(), To);
}

std::string ErrorAfter(const char* From, const char* To)
{
	SystemDef System;
	std::string Error;
	CHECK(!LoadSystem(Replaced(Test::ReadData("Systems/ark.json"), From, To), System, Error));
	return Error;
}

bool Contains(const std::string& Text, const char* Part) { return Text.find(Part) != std::string::npos; }
}

// docs/design/GALAXY_LAYER_PLAN.md: orbits and radii keep the proportions of the approved table.
NAEON_TEST(ArkKeepsCanonProportions)
{
	constexpr double OrbitScale = 2.0e6;
	constexpr double RadiusScale = 450.0;
	const SystemDef Ark = Test::LoadArk();
	CHECK(Ark.Id == "ARK");
	CHECK(Ark.Bodies.size() == 3 && Ark.Gates.size() == 3);

	const auto Body = [&](std::size_t Index, const char* Id, Faction Owner, double Orbit, double Angle, double Inclination, double Radius, double Gravity) {
		const BodyDef& Def = Ark.Bodies[Index];
		CHECK(Def.Id == Id && Def.Owner == Owner);
		CHECK_NEAR(Def.Orbit.RadiusM, Orbit * OrbitScale, 1.0);
		CHECK_NEAR(Def.Orbit.AngleDeg, Angle, 1e-9);
		CHECK_NEAR(Def.Orbit.InclinationDeg, Inclination, 1e-9);
		CHECK_NEAR(Def.RadiusM, Radius * RadiusScale, 1.0);
		CHECK_NEAR(Def.GravityMs2, Gravity, 1e-9);
	};
	Body(0, "Nex-Prime", Faction::Cybernex, 3800, 24, 0, 1400, 9.0);
	Body(1, "ROT-Hive", Faction::Grot, 7400, 158, 6.5, 1100, 8.4);
	Body(2, "Shard-Moon", Faction::Neutral, 11800, 268, -9, 420, 2.2);

	const auto Gate = [&](std::size_t Index, const char* To, GateState State, double Orbit, double Angle, double Inclination) {
		const GateDef& Def = Ark.Gates[Index];
		CHECK(Def.ToSystem == To && Def.State == State);
		CHECK_NEAR(Def.Orbit.RadiusM, Orbit * OrbitScale, 1.0);
		CHECK_NEAR(Def.Orbit.AngleDeg, Angle, 1e-9);
		CHECK_NEAR(Def.Orbit.InclinationDeg, Inclination, 1e-9);
	};
	Gate(0, "ROT-Prime", GateState::Open, 13600, 312, 3);
	Gate(1, "Helios Reach", GateState::Open, 13600, 84, -4);
	Gate(2, "Echo Ruins", GateState::Dormant, 15200, 200, 11);
}

NAEON_TEST(BrokenSystemFilesAreRejected)
{
	CHECK(Contains(ErrorAfter("\"radius_km\": 630", "\"radius_km\": -630"), "bodies[0].radius_km is out of range"));
	CHECK(Contains(ErrorAfter("\"radius_km\": 630", "\"radius_km\": NaN"), "expected a value"));
	CHECK(Contains(ErrorAfter("\"gravity_ms2\": 9.0,", ""), "bodies[0].gravity_ms2 is missing"));
	CHECK(Contains(ErrorAfter("\"gravity_ms2\": 9.0", "\"gravity_ms2\": \"9.0\""), "bodies[0].gravity_ms2 has a wrong type"));
	CHECK(Contains(ErrorAfter("\"seed\": 24117", "\"seed\": 24117, \"sed\": 1"), "bodies[0].terrain has an unknown field"));
	CHECK(Contains(ErrorAfter("\"id\": \"ROT-Hive\"", "\"id\": \"Nex-Prime\""), "duplicate body id"));
	CHECK(Contains(ErrorAfter("\"to\": \"ROT-Prime\"", "\"to\": \"Sol\""), "gate to Sol"));
	CHECK(Contains(ErrorAfter("\"id\": \"Pad_Flank\"", "\"id\": \"Pad_Flank\", \"site_pin\": \"SITE_MADE_UP\""), "SITE_PIN_CATALOG"));
	CHECK(Contains(ErrorAfter("\"id\": \"Pad_Flank\"", "\"id\": \"SITE_ARK_RING\""), "local name"));
	CHECK(Contains(ErrorAfter("\"lat_deg\": 27.77915", "\"lat_deg\": 27.9"), "blend zone"));
	CHECK(Contains(ErrorAfter("\"unload_radius_m\": 1750", "\"unload_radius_m\": 1400"), "load < unload"));
	CHECK(Contains(ErrorAfter("\"destination\": \"Pad_North\"", "\"destination\": \"Pad_South\""), "Pad_South"));
	CHECK(Contains(ErrorAfter("\"star\": {", "\"star\": {,"), "line 3"));
	CHECK(Contains(ErrorAfter("\"id\": \"ARK\",", "\"id\": \"ARK\", \"id\": \"ARK\","), "duplicate field"));
}

NAEON_TEST(SurfaceFramesFollowTheCompass)
{
	for (const double Lat : {-80.0, -12.0, 0.0, 45.0, 89.0})
	{
		for (const double Lon : {0.0, 77.0, 205.0, 350.0})
		{
			const Vec3 Up = DirectionFromLatLon(Lat, Lon);
			const Basis North = SurfaceBasis(Up, 0.0);
			CHECK_NEAR(Length(Cross(North.Forward, North.Right) - North.Up), 0.0, 1e-12);
			CHECK(Dot(DirectionFromLatLon(Lat + 0.1, Lon) - Up, North.Forward) > 0.0);
			CHECK(Dot(DirectionFromLatLon(Lat, Lon + 0.1) - Up, North.Right) > 0.0);
			CHECK_NEAR(Dot(SurfaceBasis(Up, 90.0).Forward, North.Right), 1.0, 1e-12);
		}
	}
	const Basis Pole = SurfaceBasis({0.0, 0.0, 1.0}, 30.0);
	CHECK_NEAR(Length(Cross(Pole.Forward, Pole.Right) - Pole.Up), 0.0, 1e-12);
}
