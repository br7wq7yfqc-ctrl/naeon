#include "NaeonPlayerController.h"
#include "NaeonPlayerState.h"
#include "NaeonShip.h"
#include "NaeonUniverseSubsystem.h"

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

// Jumps from ARK to Helios Reach and back. The world is not reloaded, and the three second tunnel covers the swap.
class FJumpSystems : public IAutomationLatentCommand
{
public:
	explicit FJumpSystems(FAutomationTestBase& InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (!Player.IsValid())
		{
			return WaitForPlayer();
		}
		const double Now = World->GetTimeSeconds();
		if (Now - LastTime <= 0.0)
		{
			return false;
		}
		LastTime = Now;
		const bool bCapture = Watch.ShotLeft > 0 || FScreenshotRequest::IsScreenshotRequested();
		const double FrameS = FApp::GetDeltaTime();
		Watch.Note(&Test, bCapture, Player->GetUniverse().DescribeFrame());
		if (!bCapture && FrameS > FNaeonFrameWatch::LongFrameS)
		{
			Test.AddInfo(Player->GetUniverse().DescribeLoad());
		}
		Player->GetUniverse().ClearFrameCosts();
		++Frames;
		Test.TestTrue(TEXT("The world is never reloaded"), FindGameWorld() == World.Get());
		return Step();
	}

private:
	static constexpr double WarmUpS = 5.0;

	FString SystemId() const { return UTF8_TO_TCHAR(Player->GetUniverse().GetSystem().Def().Id.c_str()); }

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
		PhaseStart = LastTime;
		Player->GetPlayerState<ANaeonPlayerState>()->Context.CargoSnapshot = {FNaeonCargoItem{TEXT("ore_basic"), 12}};
		Player->SetMap(ANaeonPlayerController::EMap::System);
		return false;
	}

	void Shoot(const TCHAR* Name)
	{
		if (FApp::CanEverRender())
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Slice") / Name) + TEXT(".png");
			FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
			Watch.MarkScreenshot();
		}
	}

	bool Step()
	{
		ANaeonShip* Ship = Cast<ANaeonShip>(Player->GetPawn());
		if (!Ship)
		{
			Test.AddError(TEXT("The pilot left the ship during the jump"));
			return true;
		}
		if (Phase == 0 && !bMapsShown)
		{
			// The screenshot is written at the end of the frame that asked for it.
			if (!bSystemShot)
			{
				Shoot(TEXT("7-system-map"));
				bSystemShot = true;
				return false;
			}
			if (Player->GetMap() == ANaeonPlayerController::EMap::System)
			{
				Player->SetMap(ANaeonPlayerController::EMap::Galaxy);
				return false;
			}
			if (!bGalaxyShot)
			{
				Shoot(TEXT("8-galaxy-map"));
				bGalaxyShot = true;
				return false;
			}
			Player->SetMap(ANaeonPlayerController::EMap::None);
			Player->RequestJump(TEXT("Helios Reach"));
			bMapsShown = true;
			PhaseStart = LastTime;
			return false;
		}
		if (Phase == 0)
		{
			if (Ship->GetJumpLeftS() > 0.0)
			{
				bSawTunnel = true;
			}
			if (SystemId() == TEXT("Helios Reach"))
			{
				Test.TestTrue(TEXT("The tunnel was visible"), bSawTunnel);
				Test.TestTrue(TEXT("Cargo is kept"), Player->GetPlayerState<ANaeonPlayerState>()->Context.CargoSnapshot.Num() == 1);
				Test.AddInfo(Player->GetUniverse().DescribeLoad());
				Watch.Finish(Test, TEXT("Jump to Helios Reach"), LastTime - PhaseStart, Frames);
				PhaseStart = LastTime;
				Frames = 0;
				Player->RequestJump(TEXT("ARK"));
				Phase = 1;
				return false;
			}
			return !Test.TestTrue(TEXT("The jump to Helios Reach finishes"), LastTime - PhaseStart < 20.0);
		}
		if (SystemId() == TEXT("ARK"))
		{
			Test.TestTrue(TEXT("Cargo is kept on the way back"), Player->GetPlayerState<ANaeonPlayerState>()->Context.CargoSnapshot.Num() == 1);
			Test.AddInfo(Player->GetUniverse().DescribeLoad());
			Watch.Finish(Test, TEXT("Jump back to ARK"), LastTime - PhaseStart, Frames);
			return true;
		}
		return !Test.TestTrue(TEXT("The jump back to ARK finishes"), LastTime - PhaseStart < 20.0);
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
	bool bSawTunnel = false;
	bool bMapsShown = false;
	bool bSystemShot = false;
	bool bGalaxyShot = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNaeonJumpTest, "Naeon.Jump.ArkToHeliosAndBack", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FNaeonJumpTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FJumpSystems(*this));
	return true;
}

#endif
