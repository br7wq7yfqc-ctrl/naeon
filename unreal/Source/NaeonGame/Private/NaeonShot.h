#pragma once

#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "ImageWriteQueue.h"
#include "ImageWriteTask.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

// Reads the viewport on the capture frame, then compresses and writes the PNG on the image queue.
// The game thread does not wait for the file.
namespace NaeonShot
{
inline TArray<FString>& PendingFiles()
{
	static TArray<FString> Files;
	return Files;
}

inline void Bind()
{
	static bool bBound = false;
	if (bBound)
	{
		return;
	}
	bBound = true;
	FScreenshotRequest::OnScreenshotCaptured().AddLambda([](int32 Width, int32 Height, const TArray<FColor>& Colors) {
		const FString File = PendingFiles().Num() > 0 ? PendingFiles()[0] : FScreenshotRequest::GetFilename();
		if (PendingFiles().Num() > 0)
		{
			PendingFiles().RemoveAt(0);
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
	FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
}

inline bool Busy()
{
	if (FScreenshotRequest::IsScreenshotRequested() || PendingFiles().Num() > 0)
	{
		return true;
	}
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("ImageWriteQueue")))
	{
		return false;
	}
	return FModuleManager::GetModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue().GetNumPendingTasks() > 0;
}
}
