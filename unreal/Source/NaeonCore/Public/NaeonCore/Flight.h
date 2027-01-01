#pragma once

#include "NaeonCore/Math.h"
#include "NaeonCore/StarSystem.h"

#include <cstdint>

namespace Naeon
{
// CONCEPT.md 6.2. Order matters: a higher tier is faster and needs more room.
enum class TravelTier : std::uint8_t { Hover, Scm, Nav, Cruise };

enum class RefusalCode : std::uint8_t
{
	None,
	MassLock,        // metres left to the shell
	DenseAtmosphere, // altitude, metres
	TooHighToHover,  // altitude, metres
	NotHovering,
	TooHighToLand,   // altitude, metres
	TooFastToLand,   // metres per second
	GroundTooSteep,  // degrees
	NotLanded,
	TooFarFromShip,  // metres
	GateTooFast,     // metres per second
	GateDormant,
	JumpMassLock,    // metres left to the shell
	JumpNoSystem,
	JumpNeedsShip,
};

// A refusal always carries the numbers of the unmet condition so that the UI can name it.
struct Refusal
{
	RefusalCode Code = RefusalCode::None;
	double Actual = 0.0;
	double Required = 0.0;

	explicit operator bool() const { return Code != RefusalCode::None; }
};

struct FlightTuning
{
	double HoverMaxMs = 30.0;
	double HoverAccelMs2 = 20.0;
	double HoverCeilingM = 2000.0;
	// Sink rate in HOVER is held to SinkGain * clearance, so touchdown is soft without analogue input.
	double SinkGain = 0.35;
	double TouchdownMs = 1.2;

	double ScmMaxMs = 300.0;
	double ScmAccelMs2 = 60.0;

	// Above the floor the NAV limit grows by NavGain metres per second for every metre of altitude.
	double NavMaxMs = 30000.0;
	double NavGain = 0.12;
	double NavFloorM = 2000.0;

	// Outside the mass lock shell the CRUISE limit grows the same way. Superluminal by canon.
	double CruiseMaxMs = 2.0e9;
	double CruiseGain = 0.4;

	double GearHeightM = 2.5;
	double LandingMaxMs = 8.0;
	double LandingMaxSlopeDeg = 12.0;
	double BoardingRangeM = 12.0;
};

struct FlightState
{
	Vec3 Position;
	Vec3 Velocity;
	TravelTier Tier = TravelTier::Scm;
	bool bGroundContact = false;
	bool bLanded = false;
	double ImpactMs = 0.0;
};

struct FlightCommand
{
	Vec3 Direction;
	double Throttle = 0.0;
};

// Limits meet at the borders between tiers, so a forced change of tier never causes a jump in speed.
NAEONCORE_API double SpeedLimit(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning);

NAEONCORE_API Refusal CheckTier(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning);

// CRUISE drops to NAV inside a mass lock shell, NAV drops to SCM in the dense atmosphere, HOVER gives way to SCM above its ceiling.
NAEONCORE_API TravelTier AllowedTier(TravelTier Tier, const Surroundings& Place, const FlightTuning& Tuning);

NAEONCORE_API void StepFlight(FlightState& State, const FlightCommand& Command, const StarSystem& System, const FlightTuning& Tuning, double DeltaS);

NAEONCORE_API Refusal TryLand(FlightState& State, const StarSystem& System, const FlightTuning& Tuning);
NAEONCORE_API void TakeOff(FlightState& State);
NAEONCORE_API Refusal CheckBoarding(const FlightState& State, double ToShipM, const FlightTuning& Tuning);
// Open, infected and contested gates accept a slow ship. Infection stacks wait for combat.
NAEONCORE_API Refusal CheckGate(const GateDef& Gate, double SpeedMs);
// A jump needs open space: the drive does not charge inside a mass lock.
NAEONCORE_API Refusal CheckJump(const Surroundings& Place);

struct AutopilotOrder
{
	FlightCommand Command;
	TravelTier Tier = TravelTier::Scm;
};

// Flies to a location and sets the ship down on it, from anywhere in the system.
NAEONCORE_API AutopilotOrder FlyToLocation(const FlightState& State, const StarSystem& System, int Location, const FlightTuning& Tuning);

// Flies into a gate ring and stays under the crossing speed.
NAEONCORE_API AutopilotOrder FlyToGate(const FlightState& State, const StarSystem& System, int Gate, const FlightTuning& Tuning);
}
