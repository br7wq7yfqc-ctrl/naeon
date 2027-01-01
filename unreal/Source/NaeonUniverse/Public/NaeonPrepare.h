#pragma once

#include "NaeonCore/PlanetLod.h"
#include "NaeonCore/StarSystem.h"
#include "Tasks/Task.h"

// Destination built on a worker while the tunnel or the gate spool is still running.
struct FNaeonPrepare
{
	struct FGeometry
	{
		FVector CenterCm = FVector::ZeroVector;
		TArray<FVector> Positions;
		TArray<FVector> Normals;
	};

	struct FRoot
	{
		int32 Body = 0;
		Naeon::PatchId Patch;
		UE::Tasks::TTask<FGeometry> Build;
	};

	FString Id;
	UE::Tasks::TTask<TSharedPtr<Naeon::StarSystem, ESPMode::ThreadSafe>> Task;
	TSharedPtr<Naeon::StarSystem, ESPMode::ThreadSafe> System;
	TArray<FRoot> Roots;
	bool bRootsStarted = false;
	bool bMeshWarmed = false;
};
