#include "Test.h"

#include "NaeonCore/Flight.h"
#include "NaeonCore/Frames.h"

using namespace Naeon;

namespace
{
SystemDef LoadHelios()
{
	SystemDef System;
	std::string Error;
	if (!LoadSystem(Test::ReadData("Systems/helios-reach.json"), System, Error))
	{
		std::printf("helios-reach.json: %s\n", Error.c_str());
		std::exit(1);
	}
	return System;
}
}

// Working layout: lore names the system and the Dawn Scaffold site, not the body sizes.
NAEON_TEST(HeliosReachPairsWithArk)
{
	const SystemDef Helios = LoadHelios();
	CHECK(Helios.Id == "Helios Reach");
	CHECK(Helios.Gates.size() == 1 && Helios.Gates[0].ToSystem == "ARK" && Helios.Gates[0].State == GateState::Open);
	CHECK(Helios.Locations.size() == 1 && Helios.Locations[0].SitePin == "SITE_HELIOS_DAWN_SCAFFOLD");
	CHECK(Helios.Spawn.Gate == "ARK" && Helios.Spawn.Destination == "Pad_Dawn");

	const StarSystem Ark(Test::LoadArk());
	const StarSystem Reach(Helios);
	CHECK(Ark.FindGate("Helios Reach") >= 0);
	CHECK(Reach.FindGate("ARK") >= 0);
	CHECK(Ark.GateAt(Ark.SpawnPosition()) == Ark.FindGate("Helios Reach"));
	CHECK(Reach.GateAt(Reach.GateArrival(Reach.FindGate("ARK"))) < 0);
}

NAEON_TEST(GateAcceptsOnlyASlowOpenRing)
{
	GateDef Open;
	Open.State = GateState::Open;
	CHECK(!CheckGate(Open, GateMaxSpeedMs));
	const Refusal Fast = CheckGate(Open, GateMaxSpeedMs + 1.0);
	CHECK(Fast.Code == RefusalCode::GateTooFast);
	CHECK_NEAR(Fast.Actual, GateMaxSpeedMs + 1.0, 1e-9);
	CHECK_NEAR(Fast.Required, GateMaxSpeedMs, 1e-9);

	GateDef Dormant;
	Dormant.State = GateState::Dormant;
	CHECK(CheckGate(Dormant, 0.0).Code == RefusalCode::GateDormant);

	GateDef Infected;
	Infected.State = GateState::Infected;
	CHECK(!CheckGate(Infected, 10.0));
}

NAEON_TEST(AutopilotEntersTheGateBelowTheCrossingSpeed)
{
	const StarSystem Ark(Test::LoadArk());
	const FlightTuning Tuning;
	const int Gate = Ark.FindGate("Helios Reach");
	FlightState State;
	State.Position = Ark.GatePosition(Gate) + Vec3{40000.0, 0.0, 0.0};
	State.Tier = TravelTier::Scm;

	bool bInside = false;
	for (int Step = 0; Step < 30 * 180 && !bInside; ++Step)
	{
		const AutopilotOrder Order = FlyToGate(State, Ark, Gate, Tuning);
		State.Tier = Order.Tier;
		StepFlight(State, Order.Command, Ark, Tuning, 1.0 / 30.0);
		bInside = Ark.GateAt(State.Position) == Gate;
	}
	CHECK(bInside);
	CHECK(Length(State.Velocity) < GateMaxSpeedMs);
	CHECK(!CheckGate(Ark.Def().Gates[static_cast<std::size_t>(Gate)], Length(State.Velocity)));
}

// The return starts on the pad, so the ship has to climb clear of the body before it can fly to the gate.
NAEON_TEST(AutopilotLeavesThePadAndEntersTheGate)
{
	SystemDef Def;
	std::string Error;
	CHECK(LoadSystem(Test::ReadData("Systems/helios-reach.json"), Def, Error));
	const StarSystem Helios(Def);
	const FlightTuning Tuning;
	const int Gate = Helios.FindGate("ARK");
	const int Pad = Helios.FindLocation("Pad_Dawn");
	const StarSystem::Anchor& Anchor = Helios.Anchors()[static_cast<std::size_t>(Pad)];

	FlightState State;
	State.Position = Anchor.Position + Anchor.Frame.Up * Tuning.GearHeightM;
	State.bLanded = true;
	TakeOff(State);

	double Time = 0.0;
	double InsideS = 0.0;
	bool bCrossed = false;
	while (Time < 400.0 && !bCrossed)
	{
		const AutopilotOrder Order = FlyToGate(State, Helios, Gate, Tuning);
		State.Tier = Order.Tier;
		StepFlight(State, Order.Command, Helios, Tuning, 1.0 / 30.0);
		if (Helios.GateAt(State.Position) == Gate && Length(State.Velocity) <= GateMaxSpeedMs)
		{
			InsideS += 1.0 / 30.0;
			bCrossed = InsideS >= GateSpoolS;
		}
		else
		{
			InsideS = 0.0;
		}
		Time += 1.0 / 30.0;
	}
	std::printf("    Pad_Dawn to the ARK gate: %.0f s\n", Time);
	CHECK(bCrossed);
}
