#include "NaeonCore/Frames.h"
#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "NaeonFrameWatch.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
UWorld* FindGameWorld()
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game)
		{
			return Context.World();
		}
	}
	return nullptr;
}

// Leaves the spawn gate, crosses to Helios Reach, lands there, and comes back. The world is not reloaded.
class FCrossGate : public IAutomationLatentCommand
{
public:
	explicit FCrossGate(FAutomationTestBase& InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (!Player.IsValid())
		{
			return WaitForPlayer();
		}
		const double Now = World->GetTimeSeconds();
		const double Frame = Now - LastTime;
		if (Frame <= 0.0)
		{
			return false;
		}
		LastTime = Now;
		const double FrameS = FApp::GetDeltaTime();
		Watch.Note(&Test, false, Universe().DescribeFrame());
		if (FrameS > FNaeonFrameWatch::LongFrameS)
		{
			Test.AddInfo(Universe().DescribeLoad());
		}
		Universe().ClearFrameCosts();
		++Frames;
		Test.TestTrue(TEXT("The world is never reloaded"), FindGameWorld() == World.Get());
		if (SystemId() != LastSystem)
		{
			LastPosition = Position();
			LastSystem = SystemId();
			Test.AddInfo(FString::Printf(TEXT("Now in %s: %s"), *LastSystem, *Universe().DescribeLoad()));
		}
		else
		{
			CheckMotion(Frame);
		}
		return Step();
	}

private:
	static constexpr double WarmUpS = 5.0;

	UNaeonUniverseSubsystem& Universe() const { return Player->GetUniverse(); }
	const Naeon::StarSystem& System() const { return Universe().GetSystem(); }
	Naeon::Vec3 Position() const { return Universe().ToSystem(Player->GetPawn()->GetActorLocation()); }
	ANaeonPlayerState& State() const { return *Player->GetPlayerState<ANaeonPlayerState>(); }
	FString SystemId() const { return UTF8_TO_TCHAR(System().Def().Id.c_str()); }
	ANaeonShip& Ship() const { return *CastChecked<ANaeonShip>(Player->GetPawn()); }

	int32 GateTarget(const char* ToSystem) const
	{
		return static_cast<int32>(System().Anchors().size()) + System().FindGate(ToSystem);
	}

	bool WaitForPlayer()
	{
		UWorld* Found = FindGameWorld();
		ANaeonPlayerController* Candidate = Found ? Found->GetFirstPlayerController<ANaeonPlayerController>() : nullptr;
		if (!Candidate || !Cast<ANaeonShip>(Candidate->GetPawn()) || Found->GetTimeSeconds() < WarmUpS)
		{
			return !Test.TestTrue(TEXT("A player gets a ship within a minute"), FPlatformTime::Seconds() - StartedAt < 60.0);
		}
		World = Found;
		Player = Candidate;
		LastTime = Found->GetTimeSeconds();
		LastPosition = Position();
		LastSystem = SystemId();
		State().Context.ActiveQuestIds = {TEXT("CQ-CX-IV-02")};
		State().Context.CargoSnapshot = {FNaeonCargoItem{TEXT("ore_basic"), 12}};
		Player->SetDestination(System().FindLocation("Pad_North"));
		Ship().SetAutopilot(true);
		PhaseStart = LastTime;
		return false;
	}

	bool Step()
	{
		switch (Phase)
		{
		case 0: return LeaveSpawnGate();
		case 1: return EnterGate("Helios Reach", "ARK");
		case 2: return LandOnDawn();
		case 3: return EnterGate("ARK", "Helios Reach");
		default: return true;
		}
	}

	bool LeaveSpawnGate()
	{
		const int Gate = System().FindGate("Helios Reach");
		const double AwayM = Naeon::Distance(Position(), System().GatePosition(Gate));
		if (AwayM < Naeon::GateRingRadiusM + 3000.0)
		{
			return !Test.TestTrue(TEXT("The ship leaves the spawn gate"), LastTime - PhaseStart < 60.0);
		}
		Player->SetDestination(GateTarget("Helios Reach"));
		Ship().SetAutopilot(true);
		Phase = 1;
		PhaseStart = LastTime;
		return false;
	}

	bool EnterGate(const char* ExpectSystem, const char* FromSystem)
	{
		if (SystemId() == UTF8_TO_TCHAR(ExpectSystem))
		{
			FinishPhase(UTF8_TO_TCHAR(ExpectSystem));
			const int Paired = System().FindGate(FromSystem);
			Test.TestTrue(TEXT("The ship arrives at the paired gate"), Paired >= 0 && Naeon::Distance(Position(), System().GateArrival(Paired)) < 50.0);
			Test.TestTrue(TEXT("The ship arrives outside the ring"), System().GateAt(Position()) < 0);
			Test.TestTrue(TEXT("The ship arrives moving"), Naeon::Length(Ship().GetFlight().Velocity) > 1.0);
			CheckContext();
			if (Phase == 1)
			{
				Player->SetDestination(System().FindLocation("Pad_Dawn"));
				Ship().SetAutopilot(true);
				Phase = 2;
			}
			else
			{
				return true;
			}
			return false;
		}
		return !Test.TestTrue(TEXT("The gate crossing finishes"), LastTime - PhaseStart < 400.0);
	}

	bool LandOnDawn()
	{
		if (!Ship().GetFlight().bLanded)
		{
			if (System().Survey(Position()).AltitudeM < 30.0)
			{
				Test.TestTrue(TEXT("The finest ground is ready before the ship comes down"), Universe().IsGroundReady(Position()));
			}
			return !Test.TestTrue(TEXT("The ship lands in Helios Reach"), LastTime - PhaseStart < 400.0);
		}
		FinishPhase(TEXT("Helios Reach to Pad_Dawn"));
		Test.TestEqual(TEXT("The ship stands on Pad_Dawn"), System().LocationAt(Position()), System().FindLocation("Pad_Dawn"));
		Player->SetDestination(GateTarget("ARK"));
		Ship().SetAutopilot(true);
		Phase = 3;
		PhaseStart = LastTime;
		return false;
	}

	void CheckMotion(double Frame)
	{
		const Naeon::Vec3 Here = Position();
		const double SpeedMs = Naeon::Length(NaeonUnits::ToMetres(Player->GetPawn()->GetVelocity()));
		const double MovedM = Naeon::Distance(Here, LastPosition);
		if (MovedM > 1.5 * FMath::Max(SpeedMs, LastSpeedMs) * Frame + 1.0)
		{
			Test.AddError(FString::Printf(TEXT("Jump of %.1f m at %.1f m/s"), MovedM, SpeedMs));
		}
		LastPosition = Here;
		LastSpeedMs = SpeedMs;
	}

	void CheckContext()
	{
		const FNaeonTransitionContext& Context = State().Context;
		Test.TestTrue(TEXT("Quests are kept"), Context.ActiveQuestIds == TArray<FName>{TEXT("CQ-CX-IV-02")});
		Test.TestTrue(TEXT("The cargo is kept"), Context.CargoSnapshot.Num() == 1 && Context.CargoSnapshot[0].Qty == 12);
	}

	void FinishPhase(const TCHAR* Name)
	{
		const double TookS = LastTime - PhaseStart;
		Test.AddInfo(Universe().DescribeLoad());
		Watch.Finish(Test, Name, TookS, Frames);
		PhaseStart = LastTime;
		Frames = 0;
	}

	FAutomationTestBase& Test;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<ANaeonPlayerController> Player;
	const double StartedAt = FPlatformTime::Seconds();
	double LastTime = 0.0;
	double PhaseStart = 0.0;
	FNaeonFrameWatch Watch;
	int32 Frames = 0;
	int32 Phase = 0;
	Naeon::Vec3 LastPosition;
	double LastSpeedMs = 0.0;
	FString LastSystem;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNaeonGateTest, "Naeon.Gate.ArkToHeliosAndBack", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FNaeonGateTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCrossGate(*this));
	return true;
}

#endif
