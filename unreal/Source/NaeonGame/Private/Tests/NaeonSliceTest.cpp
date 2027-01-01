#include "NaeonCore/Frames.h"
#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"
#include "NaeonUnits.h"
#include "NaeonWalker.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "NaeonFrameWatch.h"
#include "UnrealClient.h"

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

// Plays the first vertical slice through the calls a player makes: the autopilot, leaving and boarding the ship, walking.
class FPlaySlice : public IAutomationLatentCommand
{
public:
	explicit FPlaySlice(FAutomationTestBase& InTest) : Test(InTest) {}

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
		const bool bCapture = Watch.ShotLeft > 0 || FScreenshotRequest::IsScreenshotRequested();
		const double FrameS = FApp::GetDeltaTime();
		Watch.Note(&Test, bCapture, Universe().DescribeFrame());
		if (!bCapture && FrameS > FNaeonFrameWatch::LongFrameS)
		{
			Test.AddInfo(Universe().DescribeLoad());
		}
		Universe().ClearFrameCosts();
		++Frames;
		Test.TestTrue(TEXT("The world is never reloaded"), FindGameWorld() == World.Get());
		CheckMotion(Frame);
		return bFlying ? Fly() : Walk();
	}

private:
	static constexpr double WarmUpS = 5.0;

	UNaeonUniverseSubsystem& Universe() const { return Player->GetUniverse(); }
	const Naeon::StarSystem& System() const { return Universe().GetSystem(); }
	Naeon::Vec3 Position() const { return Universe().ToSystem(Player->GetPawn()->GetActorLocation()); }
	ANaeonPlayerState& State() const { return *Player->GetPlayerState<ANaeonPlayerState>(); }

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
		North = System().FindLocation("Pad_North");
		Approach = System().FindLocation("Pad_Approach");
		State().Context.ActiveQuestIds = {TEXT("CQ-CX-II-02")};
		State().Context.ClaimTargetId = TEXT("pillar_a");
		State().Context.CargoSnapshot = {FNaeonCargoItem{TEXT("ore_basic"), 12}};
		Player->SetDestination(North);
		CastChecked<ANaeonShip>(Player->GetPawn())->SetAutopilot(true);
		PhaseStart = LastTime;
		Shoot(TEXT("1-gate"));
		return false;
	}

	bool Fly()
	{
		const ANaeonShip* Ship = CastChecked<ANaeonShip>(Player->GetPawn());
		const double AltitudeM = System().Survey(Position()).AltitudeM;
		ShootOnceBelow(AltitudeM, 2.0e6, TEXT("2-orbit"));
		ShootOnceBelow(AltitudeM, 3.0e4, TEXT("3-atmosphere"));
		ShootOnceBelow(AltitudeM, 1.5e3, TEXT("4-approach"));
		if (!Universe().IsLocationReady(North))
		{
			PadReadyAtM = 0.0;
		}
		else if (PadReadyAtM == 0.0)
		{
			PadReadyAtM = Naeon::Distance(Position(), System().Anchors()[North].Position);
		}
		// The finest patches are built for a camera closer than 90 metres, and the camera hangs above the ship.
		if (AltitudeM < 30.0)
		{
			Test.TestTrue(TEXT("The finest ground is ready before the ship comes down"), Universe().IsGroundReady(Position()));
		}
		if (!Ship->GetFlight().bLanded)
		{
			return !Test.TestTrue(TEXT("The ship lands in time"), LastTime - PhaseStart < 400.0);
		}

		FinishPhase(TEXT("Gate to touchdown"));
		Test.AddInfo(FString::Printf(TEXT("Pad_North was ready %.0f m before touchdown"), PadReadyAtM));
		Test.TestTrue(TEXT("The pad is ready before the ship is"), PadReadyAtM > 1000.0);
		Test.TestEqual(TEXT("The ship stands on the pad"), System().LocationAt(Position()), North);

		Player->RequestLayer(NaeonLayer::Surface);
		Test.TestTrue(TEXT("The pilot leaves the ship"), Player->GetPawn()->IsA<ANaeonWalker>());
		Player->RequestLayer(NaeonLayer::Space);
		Test.TestTrue(TEXT("The pilot is back on board"), Player->GetPawn()->IsA<ANaeonShip>());
		Player->RequestLayer(NaeonLayer::Surface);
		Test.TestTrue(TEXT("The pilot leaves again"), Player->GetPawn()->IsA<ANaeonWalker>());
		CheckContext();
		Test.TestEqual(TEXT("The pad is remembered"), State().Context.DockOrPadId, FName(TEXT("Pad_North")));
		Test.TestTrue(TEXT("The neighbour is ready before the first step"), Universe().IsLocationReady(Approach));
		Player->SetDestination(Approach);
		LastPosition = Position();
		bFlying = false;
		return false;
	}

	bool Walk()
	{
		// The last screenshot is written at the end of the frame that asked for it.
		if (Shots.Contains(TEXT("6-neighbour")))
		{
			return true;
		}
		const Naeon::Surroundings Place = System().Survey(Position());
		const Naeon::Vec3 ToGoal = System().Anchors()[Approach].Position - Position();
		const double OnFootS = LastTime - PhaseStart;
		if (OnFootS > 2.0)
		{
			Test.TestTrue(TEXT("The walker stays on the ground"), Place.AltitudeM > 0.5 && Place.AltitudeM < 3.0);
			ShootOnce(TEXT("5-on-foot"));
		}
		if (Naeon::Length(Naeon::RejectFrom(ToGoal, Place.Up)) > 15.0)
		{
			Player->GetPawn()->AddMovementInput(NaeonUnits::ToVector(Naeon::Normalized(Naeon::RejectFrom(ToGoal, Place.Up))));
			return !Test.TestTrue(TEXT("The walker arrives in time"), OnFootS < 240.0);
		}

		FinishPhase(TEXT("On foot to the neighbour"));
		Test.TestEqual(TEXT("The walker is in the neighbouring location"), System().LocationAt(Position()), Approach);
		CheckContext();
		Player->RequestLayer(NaeonLayer::Space);
		Test.TestTrue(TEXT("The ship is out of reach and the refusal says so"), Player->GetRefusalOnScreen().Code == Naeon::RefusalCode::TooFarFromShip);
		ShootOnce(TEXT("6-neighbour"));
		return false;
	}

	// Nothing may teleport the player, neither the streaming nor a change of layer.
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
		Test.TestTrue(TEXT("Quests are kept"), Context.ActiveQuestIds == TArray<FName>{TEXT("CQ-CX-II-02")});
		Test.TestEqual(TEXT("The claim is kept"), Context.ClaimTargetId, FName(TEXT("pillar_a")));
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

	void ShootOnceBelow(double AltitudeM, double LimitM, const TCHAR* Name)
	{
		if (AltitudeM < LimitM)
		{
			ShootOnce(Name);
		}
	}

	void ShootOnce(const TCHAR* Name)
	{
		if (!Shots.Contains(Name))
		{
			Shoot(Name);
		}
	}

	void Shoot(const TCHAR* Name)
	{
		Shots.Add(Name);
		if (FApp::CanEverRender())
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Slice") / Name) + TEXT(".png");
			FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
			Watch.MarkScreenshot();
		}
	}

	FAutomationTestBase& Test;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<ANaeonPlayerController> Player;
	const double StartedAt = FPlatformTime::Seconds();
	double LastTime = 0.0;
	double PhaseStart = 0.0;
	FNaeonFrameWatch Watch;
	int32 Frames = 0;
	Naeon::Vec3 LastPosition;
	double LastSpeedMs = 0.0;
	double PadReadyAtM = 0.0;
	int North = INDEX_NONE;
	int Approach = INDEX_NONE;
	bool bFlying = true;
	TSet<FString> Shots;
};
}

// Run in a game process: UnrealEditor-Cmd Naeon.uproject -game -ExecCmds="Automation RunTest Naeon;Quit"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNaeonSliceTest, "Naeon.Slice.GateToNeighbourPad", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FNaeonSliceTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FPlaySlice(*this));
	return true;
}

#endif
