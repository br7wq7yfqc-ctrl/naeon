#pragma once

#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "IImageWrapper.h"
#include "ImageWriteQueue.h"
#include "ImageWriteTask.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

// UE 5.9 hands the captured pixels to UGameViewportClient::OnScreenshotCaptured.
// FScreenshotRequest::OnScreenshotCaptured is a different delegate and is never fired.
// While the viewport delegate is bound, the engine does not write the file itself.
namespace NaeonShot
{
constexpr double TimeoutS = 20.0;

inline TArray<FString>& PendingFiles()
{
	static TArray<FString> Files;
	return Files;
}

inline double& WaitStarted()
{
	static double Started = 0.0;
	return Started;
}

inline bool& TimedOut()
{
	static bool bTimedOut = false;
	return bTimedOut;
}

inline void NoteWait()
{
	if (WaitStarted() <= 0.0)
	{
		WaitStarted() = FPlatformTime::Seconds();
	}
}

inline void Bind()
{
	static bool bBound = false;
	if (bBound)
	{
		return;
	}
	bBound = true;
	UGameViewportClient::OnScreenshotCaptured().AddLambda([](int32 Width, int32 Height, const TArray<FColor>& Colors) {
		const FString File = PendingFiles().Num() > 0 ? PendingFiles()[0] : FScreenshotRequest::GetFilename();
		if (PendingFiles().Num() > 0)
		{
			PendingFiles().RemoveAt(0);
		}
		if (File.IsEmpty() || Width <= 0 || Height <= 0 || Colors.Num() < Width * Height)
		{
			return;
		}
		TArray64<FColor> Pixels;
		Pixels.Append(Colors);
		TUniquePtr<FImageWriteTask> Task = MakeUnique<FImageWriteTask>();
		Task->Filename = File;
		Task->Format = EImageFormat::PNG;
		Task->bOverwriteFile = true;
		Task->PixelData = MakeUnique<TImagePixelData<FColor>>(FIntPoint(Width, Height), MoveTemp(Pixels));
		Task->AddPreProcessorToSetAlphaOpaque();
		IImageWriteQueue& Queue = FModuleManager::LoadModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue();
		Queue.Enqueue(MoveTemp(Task), false);
	});
}

inline void Request(const FString& File)
{
	Bind();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	PendingFiles().Add(File);
	NoteWait();
	FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
}

inline void TakeFinishedFiles()
{
	// If the viewport wrote the file itself, the delegate did not run. The file on disk is enough.
	while (PendingFiles().Num() > 0 && IFileManager::Get().FileExists(*PendingFiles()[0]))
	{
		PendingFiles().RemoveAt(0);
	}
}

inline bool QueueBusy()
{
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("ImageWriteQueue")))
	{
		return false;
	}
	return FModuleManager::GetModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue().GetNumPendingTasks() > 0;
}

inline bool Busy(FAutomationTestBase& Test)
{
	TakeFinishedFiles();
	const bool bWaiting = FScreenshotRequest::IsScreenshotRequested() || PendingFiles().Num() > 0 || QueueBusy();
	if (!bWaiting)
	{
		WaitStarted() = 0.0;
		return false;
	}
	NoteWait();
	if (!TimedOut() && FPlatformTime::Seconds() - WaitStarted() > TimeoutS)
	{
		TimedOut() = true;
		const FString Waiting = PendingFiles().Num() > 0 ? PendingFiles()[0] : TEXT("the image queue");
		Test.AddError(FString::Printf(TEXT("Screenshot did not finish within %.0f s: %s"), TimeoutS, *Waiting));
		PendingFiles().Reset();
		WaitStarted() = 0.0;
		return false;
	}
	return !TimedOut();
}
}
