#include "FrameBudgetSubsystem.h"

#include "Misc/App.h"

bool UFrameBudgetSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UFrameBudgetSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFrameBudgetSubsystem, STATGROUP_Tickables);
}

void UFrameBudgetSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const double LastFrameTime = FApp::GetDeltaTime();
	if (LastFrameTime <= 0.0)
	{
		return;
	}

	if (AvgFrameTime <= 0.0)
	{
		AvgFrameTime = LastFrameTime;
		return;
	}

	const double Alpha = 1.0 - FMath::Exp(-LastFrameTime / FrameBudgetConstants::AvgTimeWindow);
	AvgFrameTime = FMath::Lerp(AvgFrameTime, LastFrameTime, Alpha);
}

void UFrameBudgetSubsystem::SyncFrameCounter()
{
	if (LastTrackedFrameCounter != GFrameCounter)
	{
		LastTrackedFrameCounter = GFrameCounter;
		HeavyTasksExecutedThisFrame = 0;
	}
}

bool UFrameBudgetSubsystem::IsFrameBusy(double SpikeRatio, double ElapsedRatio, double MinDeferFrameTime) const
{
	const double LastFrameTime = FApp::GetDeltaTime();
	const double CurrentFrameElapsed = FPlatformTime::Seconds() - FApp::GetCurrentTime();
	const double EffectiveAvg = (AvgFrameTime > 0.0) ? AvgFrameTime : LastFrameTime;

	const bool bLastFrameSpiked = LastFrameTime > MinDeferFrameTime
		&& LastFrameTime > EffectiveAvg * SpikeRatio;
	const bool bCurrentFrameHeavy = CurrentFrameElapsed > MinDeferFrameTime
		&& CurrentFrameElapsed > EffectiveAvg * ElapsedRatio;
	return bLastFrameSpiked || bCurrentFrameHeavy;
}

bool UFrameBudgetSubsystem::TryAcquireHeavyTaskSlot(int32 MaxHeavyTasksPerFrame, double SpikeRatio, double ElapsedRatio, double MinDeferFrameTime)
{
	if (IsFrameBusy(SpikeRatio, ElapsedRatio, MinDeferFrameTime))
	{
		return false;
	}

	SyncFrameCounter();
	if (HeavyTasksExecutedThisFrame >= MaxHeavyTasksPerFrame)
	{
		return false;
	}

	++HeavyTasksExecutedThisFrame;
	return true;
}

void UFrameBudgetSubsystem::NotifyHeavyTaskExecuted()
{
	SyncFrameCounter();
	++HeavyTasksExecutedThisFrame;
}

int32 UFrameBudgetSubsystem::GetSmoothedFPS() const
{
	const double FrameTime = (AvgFrameTime > 0.0) ? AvgFrameTime : FApp::GetDeltaTime();
	return FrameTime > 0.0 ? FMath::RoundToInt(1.0 / FrameTime) : 0;
}
