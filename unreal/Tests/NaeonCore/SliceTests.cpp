#include "Test.h"

#include "NaeonCore/Flight.h"
#include "NaeonCore/Frames.h"
#include "NaeonCore/PlanetLod.h"
#include "NaeonCore/Streaming.h"

#include <deque>

using namespace Naeon;

// The first vertical slice without the engine: gate -> CRUISE -> NAV -> SCM -> HOVER -> touchdown -> on foot to the
// neighbouring pad. Ground patches are built at a limited rate, as on the client.
NAEON_TEST(SliceFromGateToNeighbourPad)
{
	constexpr double Frame = 1.0 / 30.0;
	constexpr int BuildsPerFrame = 4;
	const StarSystem Ark(Test::LoadArk());
	const FlightTuning Tuning;
	const int North = Ark.FindLocation("Pad_North");
	const int Approach = Ark.FindLocation("Pad_Approach");
	const int Flank = Ark.FindLocation("Pad_Flank");
	CHECK(Ark.Def().Spawn.Destination == "Pad_North");

	const StarSystem::Body& Planet = Ark.Bodies()[static_cast<std::size_t>(Ark.Anchors()[static_cast<std::size_t>(North)].Body)];
	PlanetLod Lod(Planet.Ground);
	for (const PatchId& Root : PlanetLod::Roots())
	{
		Lod.MarkReady(Root);
	}
	LocationStreamer Streamer;
	std::deque<PatchId> Queue;
	std::size_t LongestQueue = 0;
	const auto Stream = [&](const Vec3& Position, const Vec3& Velocity) {
		for (int Done = 0; Done < BuildsPerFrame && !Queue.empty(); ++Done)
		{
			Lod.MarkReady(Queue.front());
			Queue.pop_front();
		}
		const PlanetLod::Changes Patches = Lod.Update({Position - Planet.Position});
		Queue.insert(Queue.end(), Patches.Build.begin(), Patches.Build.end());
		LongestQueue = std::max(LongestQueue, Queue.size());
		return Streamer.Update(Ark, {{Position, Velocity}});
	};

	FlightState Ship;
	Ship.Position = Ark.SpawnPosition();
	TravelTier Slowest = TravelTier::Cruise;
	double TierTime[4] = {};
	double Time = 0.0;
	double PadLoadedAtM = 0.0;
	int PadLoads = 0;
	while (!Ship.bLanded && Time < 600.0)
	{
		const AutopilotOrder Order = FlyToLocation(Ship, Ark, North, Tuning);
		Ship.Tier = Order.Tier;
		const double SpeedBefore = Length(Ship.Velocity);
		StepFlight(Ship, Order.Command, Ark, Tuning, Frame);
		CHECK(Ship.Tier <= Slowest);
		CHECK(Length(Ship.Velocity) < 1.1 * SpeedBefore + 10000.0 * Frame);
		Slowest = std::min(Slowest, Ship.Tier);
		TierTime[static_cast<int>(Ship.Tier)] += Frame;
		const LocationStreamer::Changes Places = Stream(Ship.Position, Ship.Velocity);
		if (std::find(Places.Load.begin(), Places.Load.end(), North) != Places.Load.end())
		{
			PadLoadedAtM = Distance(Ship.Position, Ark.Anchors()[static_cast<std::size_t>(North)].Position);
			++PadLoads;
		}
		TryLand(Ship, Ark, Tuning);
		Time += Frame;
	}
	std::printf("    cruise %.0f s, nav %.0f s, scm %.0f s, hover %.0f s\n", TierTime[3], TierTime[2], TierTime[1], TierTime[0]);
	std::printf("    pad requested %.0f m before touchdown, longest build queue %zu patches\n", PadLoadedAtM, LongestQueue);
	CHECK(Ship.bLanded);
	CHECK(Streamer.IsWanted(North) && Streamer.IsWanted(Approach));
	CHECK(!Streamer.IsWanted(Flank));
	CHECK(PadLoads == 1);
	CHECK(PadLoadedAtM > 1500.0);
	CHECK(Lod.VisibleLevelAt(Ark.Survey(Ship.Position).Up) == Lod.MaxLevel());
	CHECK(Ark.LocationAt(Ship.Position) == North);

	// On foot: the neighbour is in memory before the first step, the next one arrives on the way.
	Vec3 Walker = Ship.Position;
	Time = 0.0;
	const Vec3 Goal = Ark.Anchors()[static_cast<std::size_t>(Approach)].Position;
	bool bLeftNorth = false;
	while (Distance(Walker, Goal) > 5.0 && Time < 600.0)
	{
		const Surroundings Place = Ark.Survey(Walker);
		const Vec3 Step = Normalized(RejectFrom(Goal - Walker, Place.Up)) * 6.0;
		Walker += Step * Frame;
		Walker += Ark.Survey(Walker).Up * -Ark.Survey(Walker).AltitudeM;
		const LocationStreamer::Changes Places = Stream(Walker, Step);
		CHECK(Places.Unload.empty());
		CHECK(Lod.VisibleLevelAt(Ark.Survey(Walker).Up) == Lod.MaxLevel());
		bLeftNorth |= Ark.LocationAt(Walker) < 0;
		Time += Frame;
	}
	std::printf("    %.0f s on foot to Pad_Approach\n", Time);
	CHECK(Distance(Walker, Goal) <= 5.0);
	CHECK(bLeftNorth && Ark.LocationAt(Walker) == Approach);
	CHECK(Streamer.IsWanted(North) && Streamer.IsWanted(Approach) && Streamer.IsWanted(Flank));
}
