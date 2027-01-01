#include "NaeonCore/Flight.h"

#include "NaeonCore/Frames.h"

#include <limits>

namespace Naeon
{
namespace
{
constexpr double MaxStepS = 1.0 / 30.0;
// Speed limits shrink exponentially on approach at the rate gain * speed; engines must be stronger than that.
constexpr double BrakeReserve = 2.5;

constexpr double HoldHeightM = 200.0;
constexpr double GlideSlope = 0.25;
constexpr double DetourFactor = 1.5;

double NavFloor(const Surroundings& Place, const FlightTuning& Tuning)
{
	return std::max(Tuning.NavFloorM, Place.DenseAtmosphereM);
}

// Depends on the speed as well as on the tier: leaving CRUISE for SCM by hand must not take hours of braking.
double Acceleration(TravelTier Tier, double SpeedMs, const FlightTuning& Tuning)
{
	double Result = Tier == TravelTier::Hover ? Tuning.HoverAccelMs2 : Tuning.ScmAccelMs2;
	if (SpeedMs > Tuning.HoverMaxMs)
	{
		Result = Tuning.ScmAccelMs2;
	}
	if (Tier == TravelTier::Cruise)
	{
		Result = BrakeReserve * Tuning.NavGain * Tuning.NavMaxMs;
	}
	if (SpeedMs > Tuning.ScmMaxMs)
	{
		Result = std::max(Result, BrakeReserve * Tuning.NavGain * SpeedMs);
	}
	if (SpeedMs > Tuning.NavMaxMs)
	{
		Result = std::max(Result, BrakeReserve * Tuning.CruiseGain * SpeedMs);
	}
	return Result;
}

Vec3 MovedTowards(const Vec3& From, const Vec3& To, double MaxDelta)
{
	const Vec3 Delta = To - From;
	const double Size = Length(Delta);
	return Size <= MaxDelta ? To : From + Delta * (MaxDelta / Size);
}

void StepOnce(FlightState& State, const FlightCommand& Command, const StarSystem& System, const FlightTuning& Tuning, double DeltaS)
{
	const Surroundings Place = System.Survey(State.Position);
	State.Tier = AllowedTier(State.Tier, Place, Tuning);

	Vec3 Wanted = Normalized(Command.Direction, {}) * (std::clamp(Command.Throttle, 0.0, 1.0) * SpeedLimit(State.Tier, Place, Tuning));
	if (State.Tier == TravelTier::Hover)
	{
		const double MaxSinkMs = std::max(Tuning.TouchdownMs, Tuning.SinkGain * (Place.AltitudeM - Tuning.GearHeightM));
		Wanted += Place.Up * std::max(0.0, -Dot(Wanted, Place.Up) - MaxSinkMs);
	}
	State.Velocity = MovedTowards(State.Velocity, Wanted, Acceleration(State.Tier, Length(State.Velocity), Tuning) * DeltaS);
	State.Position += State.Velocity * DeltaS;

	State.bGroundContact = false;
	if (Place.Body >= 0)
	{
		const StarSystem::Body& Nearest = System.Bodies()[static_cast<std::size_t>(Place.Body)];
		const Vec3 Local = State.Position - Nearest.Position;
		const double Clearance = Nearest.Ground.Altitude(Local) - Tuning.GearHeightM;
		if (Clearance <= 0.0)
		{
			const Vec3 Up = Normalized(Local);
			State.bGroundContact = true;
			State.ImpactMs = Length(State.Velocity);
			State.Position += Up * -Clearance;
			State.Velocity += Up * std::max(0.0, -Dot(State.Velocity, Up));
		}
	}
}

// Nearest mass lock shell that crosses the way to the goal, widened by DetourFactor.
Vec3 CruiseHeading(const Vec3& From, const Vec3& Goal, const StarSystem& System)
{
	const Vec3 Straight = Normalized(Goal - From);
	const double GoalM = Distance(From, Goal);
	Vec3 Heading = Straight;
	double NearestM = std::numeric_limits<double>::max();
	const auto Consider = [&](const Vec3& Center, double ShellM) {
		const Vec3 ToCenter = Center - From;
		const double CenterM = Length(ToCenter);
		const double AlongM = Dot(ToCenter, Straight);
		const double RadiusM = DetourFactor * ShellM;
		if (AlongM > 0.0 && AlongM < GoalM && Length(RejectFrom(ToCenter, Straight)) < RadiusM && CenterM < NearestM)
		{
			NearestM = CenterM;
			const Vec3 Ahead = ToCenter / CenterM;
			const Vec3 Side = Normalized(RejectFrom(Straight, Ahead), SurfaceBasis(Ahead, 0.0).Forward);
			const double Sine = std::min(1.0, RadiusM / CenterM);
			Heading = Ahead * std::sqrt(1.0 - Sine * Sine) + Side * Sine;
		}
	};
	Consider({}, MassLockFactor * System.Def().Star.RadiusM);
	for (const StarSystem::Body& Obstacle : System.Bodies())
	{
		Consider(Obstacle.Position, MassLockRadius(Obstacle.Def));
	}
	return Heading;
}
}

double SpeedLimit(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning)
{
	switch (Tier)
	{
	case TravelTier::Hover: return Tuning.HoverMaxMs;
	case TravelTier::Scm: return Tuning.ScmMaxMs;
	case TravelTier::Nav:
		return std::clamp(Tuning.ScmMaxMs + Tuning.NavGain * (Place.AltitudeM - NavFloor(Place, Tuning)), Tuning.ScmMaxMs, Tuning.NavMaxMs);
	default: return std::clamp(Tuning.NavMaxMs + Tuning.CruiseGain * Place.MassLockMarginM, Tuning.NavMaxMs, Tuning.CruiseMaxMs);
	}
}

Refusal CheckTier(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning)
{
	if (Tier == TravelTier::Cruise && Place.MassLockMarginM <= 0.0)
	{
		return {RefusalCode::MassLock, -Place.MassLockMarginM, 0.0};
	}
	if (Tier == TravelTier::Nav && Place.AltitudeM < NavFloor(Place, Tuning))
	{
		return {RefusalCode::DenseAtmosphere, Place.AltitudeM, NavFloor(Place, Tuning)};
	}
	if (Tier == TravelTier::Hover && Place.AltitudeM > Tuning.HoverCeilingM)
	{
		return {RefusalCode::TooHighToHover, Place.AltitudeM, Tuning.HoverCeilingM};
	}
	return {};
}

TravelTier AllowedTier(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning)
{
	if (Tier == TravelTier::Cruise && CheckTier(Tier, Place, Tuning))
	{
		Tier = TravelTier::Nav;
	}
	if (Tier != TravelTier::Cruise && CheckTier(Tier, Place, Tuning))
	{
		Tier = TravelTier::Scm;
	}
	return Tier;
}

void StepFlight(FlightState& State, const FlightCommand& Command, const StarSystem& System, const FlightTuning& Tuning, double DeltaS)
{
	if (State.bLanded)
	{
		return;
	}
	// A long frame is split: the limits must keep up with the distance to the ground.
	const int Steps = std::max(1, static_cast<int>(std::ceil(DeltaS / MaxStepS)));
	for (int Step = 0; Step < Steps; ++Step)
	{
		StepOnce(State, Command, System, Tuning, DeltaS / Steps);
	}
}

Refusal TryLand(FlightState& State, const StarSystem& System, const FlightTuning& Tuning)
{
	if (State.bLanded)
	{
		return {};
	}
	if (State.Tier != TravelTier::Hover)
	{
		return {RefusalCode::NotHovering, 0.0, 0.0};
	}
	const Surroundings Place = System.Survey(State.Position);
	if (!State.bGroundContact)
	{
		return {RefusalCode::TooHighToLand, Place.AltitudeM, Tuning.GearHeightM};
	}
	if (State.ImpactMs > Tuning.LandingMaxMs)
	{
		return {RefusalCode::TooFastToLand, State.ImpactMs, Tuning.LandingMaxMs};
	}
	const Terrain& Ground = System.Bodies()[static_cast<std::size_t>(Place.Body)].Ground;
	const double SlopeDeg = Degrees(AngleBetween(Ground.Normal(Place.Up), Place.Up));
	if (SlopeDeg > Tuning.LandingMaxSlopeDeg)
	{
		return {RefusalCode::GroundTooSteep, SlopeDeg, Tuning.LandingMaxSlopeDeg};
	}
	State.bLanded = true;
	State.Velocity = {};
	return {};
}

void TakeOff(FlightState& State)
{
	State.bLanded = false;
	State.bGroundContact = false;
	State.Tier = TravelTier::Hover;
}

Refusal CheckBoarding(const FlightState& State, double ToShipM, const FlightTuning& Tuning)
{
	if (!State.bLanded)
	{
		return {RefusalCode::NotLanded, 0.0, 0.0};
	}
	return ToShipM > Tuning.BoardingRangeM ? Refusal{RefusalCode::TooFarFromShip, ToShipM, Tuning.BoardingRangeM} : Refusal{};
}

AutopilotOrder FlyToLocation(const FlightState& State, const StarSystem& System, int Location, const FlightTuning& Tuning)
{
	const StarSystem::Anchor& Pad = System.Anchors()[static_cast<std::size_t>(Location)];
	const StarSystem::Body& Home = System.Bodies()[static_cast<std::size_t>(Pad.Body)];
	const Surroundings Place = System.Survey(State.Position);
	const Vec3& PadUp = Pad.Frame.Up;

	if (Place.MassLockMarginM > 0.0)
	{
		const Vec3 Entry = Home.Position + PadUp * (0.98 * MassLockRadius(Home.Def));
		return {{CruiseHeading(State.Position, Entry, System), 1.0}, TravelTier::Cruise};
	}

	const TravelTier Tier = AllowedTier(TravelTier::Nav, Place, Tuning);
	if (Place.Body != Pad.Body)
	{
		return {{Place.Up, 1.0}, Tier};
	}

	const Vec3 FromPad = State.Position - Pad.Position;
	const Vec3 Aside = RejectFrom(FromPad, PadUp);
	const double HeightM = Length(State.Position - Home.Position) - Length(Pad.Position - Home.Position);
	if (HeightM < 2.0 * HoldHeightM && Length(Aside) < HoldHeightM)
	{
		// Centre over the pad first, then straight down; HOVER itself holds a safe sink rate.
		const double SinkMs = Length(Aside) < 15.0 ? Tuning.HoverMaxMs : 0.0;
		const Vec3 Velocity = Aside * -0.4 - PadUp * SinkMs;
		return {{Velocity, Length(Velocity) / Tuning.HoverMaxMs}, TravelTier::Hover};
	}

	const double AngleToPad = AngleBetween(Place.Up, PadUp);
	const double HorizonAngle = std::acos(std::min(1.0, Home.Def.RadiusM / Length(State.Position - Home.Position)));
	const double GlideM = HoldHeightM + GlideSlope * Home.Def.RadiusM * std::min(AngleToPad, Pi / 2.0);
	if (HeightM < GlideM || AngleToPad > HorizonAngle)
	{
		// Up first, then over the relief towards the pad.
		const double Climb = std::clamp(4.0 * (GlideM - HeightM) / GlideM, 0.0, 4.0);
		return {{Normalized(RejectFrom(PadUp, Place.Up), {}) + Place.Up * Climb, 1.0}, Tier};
	}

	const Vec3 ToHold = Pad.Position + PadUp * HoldHeightM - State.Position;
	const double StoppingMs = std::sqrt(0.8 * Tuning.ScmAccelMs2 * Length(ToHold));
	return {{ToHold, Tier == TravelTier::Nav ? 1.0 : StoppingMs / Tuning.ScmMaxMs}, Tier};
}
}
