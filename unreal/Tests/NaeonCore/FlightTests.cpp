#include "Test.h"

#include "NaeonCore/Flight.h"
#include "NaeonCore/Frames.h"
#include "NaeonCore/Streaming.h"
#include "NaeonCore/SurfaceView.h"

using namespace Naeon;

namespace
{
const FlightTuning Tuning;

const StarSystem& Ark()
{
	static const StarSystem System(Test::LoadArk());
	return System;
}

// A point above the first pad of ARK.
Vec3 AbovePad(double HeightM)
{
	const StarSystem::Anchor& Pad = Ark().Anchors()[0];
	return Pad.Position + Pad.Frame.Up * HeightM;
}

double StopTime(FlightState State, TravelTier Tier, double TargetMs)
{
	State.Tier = Tier;
	double Time = 0.0;
	while (Length(State.Velocity) > TargetMs && Time < 300.0)
	{
		StepFlight(State, {State.Velocity, 1.0}, Ark(), Tuning, 1.0 / 60.0);
		Time += 1.0 / 60.0;
	}
	return Time;
}

// Around the plate of a pad stand buildings and a mast 32 m high; the way in and out is straight above the plate.
bool ClearsPads(const StarSystem& System, const Vec3& Position)
{
	const auto& Pads = System.Anchors();
	return std::none_of(Pads.begin(), Pads.end(), [&Position](const StarSystem::Anchor& Pad) {
		const Vec3 FromPad = Position - Pad.Position;
		const double AsideM = Length(RejectFrom(FromPad, Pad.Frame.Up));
		return Dot(FromPad, Pad.Frame.Up) < 35.0 && AsideM > 25.0 && AsideM < 110.0;
	});
}
}

NAEON_TEST(SpeedLimitsMeetAtTierBorders)
{
	Surroundings Shell;
	Shell.AltitudeM = 1.0e6;
	CHECK_NEAR(SpeedLimit(TravelTier::Cruise, Shell, Tuning), SpeedLimit(TravelTier::Nav, Shell, Tuning), 1e-6);

	Surroundings Dense;
	Dense.DenseAtmosphereM = 8000.0;
	Dense.AltitudeM = 8000.0;
	CHECK_NEAR(SpeedLimit(TravelTier::Nav, Dense, Tuning), SpeedLimit(TravelTier::Scm, Dense, Tuning), 1e-6);

	Surroundings Space;
	Space.AltitudeM = 1.0e10;
	Space.MassLockMarginM = 1.0e10;
	CHECK(SpeedLimit(TravelTier::Cruise, Space, Tuning) > 299792458.0);
}

NAEON_TEST(RefusalsCarryNumbers)
{
	const Refusal Locked = CheckTier(TravelTier::Cruise, Ark().Survey(AbovePad(100000.0)), Tuning);
	CHECK(Locked.Code == RefusalCode::MassLock);
	CHECK_NEAR(Locked.Actual, 1.5 * 630000.0 + 2.5 * 60000.0 - 100000.0, 10000.0);

	const Refusal Dense = CheckTier(TravelTier::Nav, Ark().Survey(AbovePad(5000.0)), Tuning);
	CHECK(Dense.Code == RefusalCode::DenseAtmosphere);
	CHECK_NEAR(Dense.Actual, 5000.0, 1.0);
	CHECK_NEAR(Dense.Required, 8000.0, 1e-9);

	CHECK(CheckTier(TravelTier::Hover, Ark().Survey(AbovePad(5000.0)), Tuning).Code == RefusalCode::TooHighToHover);
	CHECK(!CheckTier(TravelTier::Hover, Ark().Survey(AbovePad(500.0)), Tuning));
	CHECK(!CheckTier(TravelTier::Cruise, Ark().Survey(Ark().SpawnPosition()), Tuning));
}

NAEON_TEST(TiersGiveWayWhereTheyAreNotAllowed)
{
	const auto Above = [](TravelTier Tier, double HeightM) { return AllowedTier(Tier, Ark().Survey(AbovePad(HeightM)), Tuning); };
	CHECK(Above(TravelTier::Cruise, 100000.0) == TravelTier::Nav);
	CHECK(Above(TravelTier::Cruise, 5000.0) == TravelTier::Scm);
	CHECK(Above(TravelTier::Hover, 5000.0) == TravelTier::Scm);
	CHECK(Above(TravelTier::Hover, 500.0) == TravelTier::Hover);
}

NAEON_TEST(LandingNeedsHoverContactAndCare)
{
	FlightState State;
	State.Position = AbovePad(40.0);
	CHECK(TryLand(State, Ark(), Tuning).Code == RefusalCode::NotHovering);
	State.Tier = TravelTier::Hover;
	const Refusal High = TryLand(State, Ark(), Tuning);
	CHECK(High.Code == RefusalCode::TooHighToLand);
	CHECK_NEAR(High.Actual, 40.0, 0.01);

	const Vec3 Up = Ark().Anchors()[0].Frame.Up;
	while (!State.bGroundContact)
	{
		StepFlight(State, {-Up, 1.0}, Ark(), Tuning, 1.0 / 60.0);
	}
	CHECK(State.ImpactMs < 2.0);
	CHECK(!TryLand(State, Ark(), Tuning));
	CHECK(State.bLanded);
	CHECK(!CheckBoarding(State, 5.0, Tuning));
	CHECK(CheckBoarding(State, 50.0, Tuning).Code == RefusalCode::TooFarFromShip);

	const Vec3 Parked = State.Position;
	StepFlight(State, {Up, 1.0}, Ark(), Tuning, 1.0);
	CHECK(Distance(Parked, State.Position) == 0.0);

	TakeOff(State);
	CHECK(CheckBoarding(State, 5.0, Tuning).Code == RefusalCode::NotLanded);
	// Skimming the ground sideways is contact too, but not a landing.
	const Vec3 Side = Ark().Anchors()[0].Frame.Right;
	State.Velocity = Side * 25.0;
	StepFlight(State, {Side - Up, 1.0}, Ark(), Tuning, 1.0 / 60.0);
	CHECK(State.bGroundContact);
	CHECK(TryLand(State, Ark(), Tuning).Code == RefusalCode::TooFastToLand);
}

NAEON_TEST(GroundStopsAShipAtAnyFrameRate)
{
	for (const double Frame : {1.0 / 120.0, 1.0 / 30.0, 0.5})
	{
		FlightState State;
		State.Position = AbovePad(3000.0);
		for (double Time = 0.0; Time < 20.0; Time += Frame)
		{
			StepFlight(State, {-Ark().Anchors()[0].Frame.Up, 1.0}, Ark(), Tuning, Frame);
			CHECK(Ark().Survey(State.Position).AltitudeM > Tuning.GearHeightM - 1e-3);
		}
		CHECK(State.bGroundContact);
		CHECK(State.ImpactMs < 300.1);
	}
}

NAEON_TEST(LeavingCruiseByHandTakesSeconds)
{
	FlightState State;
	State.Position = Ark().SpawnPosition();
	State.Velocity = Normalized(-State.Position) * Tuning.CruiseMaxMs;
	const double Time = StopTime(State, TravelTier::Scm, Tuning.ScmMaxMs * 1.001);
	std::printf("    from %.1f light speeds to SCM in %.0f s\n", Tuning.CruiseMaxMs / 299792458.0, Time);
	CHECK(Time < 40.0);
}

NAEON_TEST(AutopilotReachesAnyPadFromAnyBody)
{
	SystemDef Def = Test::LoadArk();
	const auto AddPad = [&](const char* Id, const char* Body, double Lat, double Lon) {
		LocationDef Pad = Def.Locations[0];
		Pad.Id = Id;
		Pad.Body = Body;
		Pad.LatDeg = Lat;
		Pad.LonDeg = Lon;
		Def.Locations.push_back(Pad);
	};
	AddPad("Far_Side", "Nex-Prime", -20.0, 30.0);
	AddPad("Hive", "ROT-Hive", 33.0, 300.0);
	AddPad("Moon", "Shard-Moon", -60.0, 80.0);
	const StarSystem System(Def);

	FlightState State;
	State.Position = System.SpawnPosition();
	for (const char* Stop : {"Far_Side", "Pad_North", "Pad_Approach", "Pad_Flank", "Hive", "Moon", "Pad_North"})
	{
		const int Location = System.FindLocation(Stop);
		TakeOff(State);
		State.Tier = TravelTier::Scm;
		double Time = 0.0;
		while (!State.bLanded && Time < 600.0)
		{
			const AutopilotOrder Order = FlyToLocation(State, System, Location, Tuning);
			State.Tier = Order.Tier;
			StepFlight(State, Order.Command, System, Tuning, 1.0 / 30.0);
			CHECK(ClearsPads(System, State.Position));
			TryLand(State, System, Tuning);
			Time += 1.0 / 30.0;
		}
		const double Miss = Distance(State.Position, System.Anchors()[static_cast<std::size_t>(Location)].Position);
		std::printf("    %s: %.0f s, %.1f m from the centre\n", Stop, Time, Miss);
		CHECK(State.bLanded);
		CHECK(Miss < 20.0);
	}
}

NAEON_TEST(FastViewersGetLocationsEarlier)
{
	const StarSystem::Anchor& Pad = Ark().Anchors()[0];
	LocationStreamer Streamer(10.0);
	CHECK(Streamer.Update(Ark(), {{AbovePad(4000.0), {}}}).Load.empty());
	CHECK(!Streamer.Update(Ark(), {{AbovePad(4000.0), Pad.Frame.Up * -300.0}}).Load.empty());
	CHECK(Streamer.IsWanted(0));

	// Between the radii the state is kept, whatever it was.
	LocationStreamer Steady;
	CHECK(Steady.Update(Ark(), {{AbovePad(1700.0), {}}}).Load.empty());
	CHECK(!Steady.Update(Ark(), {{AbovePad(1400.0), {}}}).Load.empty());
	CHECK(Steady.Update(Ark(), {{AbovePad(1700.0), {}}}).Unload.empty());
	CHECK(!Steady.Update(Ark(), {{AbovePad(2500.0), {}}}).Unload.empty());
	CHECK(!Steady.IsWanted(0));
}

NAEON_TEST(ViewStaysUprightAroundTheBody)
{
	// A walk straight ahead over the pole and around the body comes back with the same heading.
	SurfaceView View;
	Vec3 Up = DirectionFromLatLon(0.0, 40.0);
	View.Forward = SurfaceBasis(Up, 0.0).Forward;
	View.Update(Up, 0.0, 20.0);
	const Vec3 Start = Up;
	const Vec3 StartForward = View.Forward;
	constexpr int Steps = 3600;
	for (int Step = 0; Step < Steps; ++Step)
	{
		const double Angle = 2.0 * Pi / Steps;
		Up = Normalized(Up * std::cos(Angle) + View.Forward * std::sin(Angle));
		View.Update(Up, 0.0, 0.0);
		CHECK_NEAR(Dot(View.Forward, Up), 0.0, 1e-9);
	}
	CHECK(Distance(Up, Start) < 1e-3);
	CHECK(Distance(View.Forward, StartForward) < 1e-3);
	CHECK_NEAR(Degrees(AngleBetween(View.LookDirection(Up), Up)), 70.0, 1e-3);

	View.Update(Up, 90.0, 500.0);
	CHECK_NEAR(View.PitchDeg, SurfaceView::MaxPitchDeg, 1e-9);
	CHECK_NEAR(Dot(View.Forward, Cross(Up, StartForward)), 1.0, 1e-3);
}
