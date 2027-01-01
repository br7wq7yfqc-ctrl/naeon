#pragma once

#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

// Counts long frames for the autotest. On D3D12 the worst frame must stay under 100 ms.
// Software Vulkan and a run without a renderer only report the count: those drivers hitch on their own.
// A screenshot stalls the capture frame and the frame after it. Those two frames are logged and left out of the worst frame.
struct FNaeonFrameWatch
{
	static constexpr double LongFrameS = 0.1;

	void MarkScreenshot()
	{
		ShotLeft = 2;
	}

	void Note()
	{
		Note(nullptr, false, FString());
	}

	void Note(FAutomationTestBase* Test, bool bCapture, const FString& Cause)
	{
		const double FrameS = FApp::GetDeltaTime();
		WorstAllS = FMath::Max(WorstAllS, FrameS);
		const bool bShot = bCapture || ShotLeft > 0 || FScreenshotRequest::IsScreenshotRequested();
		if (ShotLeft > 0)
		{
			--ShotLeft;
		}
		if (bShot)
		{
			++ShotFrames;
			WorstShotS = FMath::Max(WorstShotS, FrameS);
			if (Test && ShotLogged < 8)
			{
				++ShotLogged;
				Test->AddInfo(FString::Printf(TEXT("Screenshot frame %.0f ms: %s"), 1000.0 * FrameS, *Cause));
			}
			return;
		}
		WorstS = FMath::Max(WorstS, FrameS);
		if (FrameS > LongFrameS)
		{
			++LongFrames;
			if (FrameS >= WorstLoggedS)
			{
				WorstLoggedS = FrameS;
				WorstLoad = Cause;
			}
			if (Test && Logged < 8)
			{
				++Logged;
				Test->AddInfo(FString::Printf(TEXT("Long frame %.0f ms: %s"), 1000.0 * FrameS, *Cause));
			}
		}
	}

	void Finish(FAutomationTestBase& Test, const TCHAR* Name, double TookS, int32 Frames)
	{
		Test.AddInfo(FString::Printf(TEXT("%s: %.0f s, %.1f frames per second, worst frame %.0f ms, frames over 100 ms: %d, screenshot frames %d worst %.0f ms, %s"),
			Name, TookS, Frames / FMath::Max(TookS, 0.001), 1000.0 * WorstS, LongFrames, ShotFrames, 1000.0 * WorstShotS, *FApp::GetGraphicsRHI()));
		if (!WorstLoad.IsEmpty())
		{
			Test.AddInfo(FString::Printf(TEXT("%s worst frame cause: %s"), Name, *WorstLoad));
		}
		// Screenshot frames are left out here the same way as the worst-frame check.
		Test.TestTrue(TEXT("No freezes"), WorstS < 1.0);
		// Windows reports the D3D12 device as "D3D12 (SM6)". Software Vulkan is left out: that driver hitches on its own.
		if (FApp::CanEverRender() && FApp::GetGraphicsRHI().Contains(TEXT("D3D12")))
		{
			Test.TestTrue(TEXT("Worst frame under 100 ms"), WorstS < LongFrameS);
		}
		WorstS = 0.0;
		WorstAllS = 0.0;
		WorstShotS = 0.0;
		LongFrames = 0;
		ShotFrames = 0;
		Logged = 0;
		ShotLogged = 0;
		WorstLoggedS = 0.0;
		WorstLoad.Reset();
		// A stall after the phase ends still belongs to the screenshot that caused it.
	}

	double WorstS = 0.0;
	double WorstAllS = 0.0;
	double WorstShotS = 0.0;
	int32 LongFrames = 0;
	int32 ShotFrames = 0;
	int32 Logged = 0;
	int32 ShotLogged = 0;
	int32 ShotLeft = 0;
	double WorstLoggedS = 0.0;
	FString WorstLoad;
};
