#include "Test.h"

#include "NaeonCore/Flight.h"
#include "NaeonCore/Frames.h"

using namespace Naeon;

namespace
{
SystemDef LoadArk()
{
	SystemDef System;
	std::string Error;
	if (!LoadSystem(Test::ReadData("Systems/ark.json"), System, Error))
	{
		std::printf("ark.json: %s\n", Error.c_str());
		std::exit(1);
	}
	return System;
}
}

NAEON_TEST(JumpNeedsOpenSpace)
{
	const StarSystem Ark(LoadArk());
	const Vec3 Gate = Ark.SpawnPosition();
	CHECK(!CheckJump(Ark.Survey(Gate)));
	const Surroundings Locked = Ark.Survey(Ark.Bodies()[0].Position + Vec3{Ark.Bodies()[0].Def.RadiusM + 1000.0, 0.0, 0.0});
	const Refusal Refusal = CheckJump(Locked);
	CHECK(Refusal.Code == RefusalCode::JumpMassLock);
	CHECK(Refusal.Actual > 0.0);
}

NAEON_TEST(JumpArrivesOutsideTheStarLock)
{
	const StarSystem Ark(LoadArk());
	const Surroundings Place = Ark.Survey(Ark.JumpArrival());
	CHECK(Place.MassLockMarginM > 0.0);
	CHECK(!CheckJump(Place));
	CHECK(KnownSystemCount() == 8);
	CHECK(KnownSystem(0) == "ARK");
	CHECK(IsKnownSystem("Helios Reach"));
}
