#pragma once

#include "Misc/App.h"
#include "Misc/AutomationTest.h"

// Counts long frames for the autotest. On D3D12 the worst frame must stay under 100 ms.
// Software Vulkan and a run without a renderer only report the count: those drivers hitch on their own.
struct FNaeonFrameWatch
{
	static constexpr double LongFrameS = 0.1;

	void Note()
	{
		const double FrameS = FApp::GetDeltaTime();
		WorstS = FMath::Max(WorstS, FrameS);
		if (FrameS > LongFrameS)
		{
			++LongFrames;
		}
	}

	void Finish(FAutomationTestBase& Test, const TCHAR* Name, double TookS, int32 Frames)
	{
		Test.AddInfo(FString::Printf(TEXT("%s: %.0f s, %.1f frames per second, worst frame %.0f ms, frames over 100 ms: %d, %s"),
			Name, TookS, Frames / FMath::Max(TookS, 0.001), 1000.0 * WorstS, LongFrames, *FApp::GetGraphicsRHI()));
		Test.TestTrue(TEXT("No freezes"), WorstS < 1.0);
		// Windows reports the D3D12 device as "D3D12 (SM6)". Software Vulkan is left out: that driver hitches on its own.
		if (FApp::CanEverRender() && FApp::GetGraphicsRHI().Contains(TEXT("D3D12")))
		{
			Test.TestTrue(TEXT("Worst frame under 100 ms"), WorstS < LongFrameS);
		}
		WorstS = 0.0;
		LongFrames = 0;
	}

	double WorstS = 0.0;
	int32 LongFrames = 0;
};
