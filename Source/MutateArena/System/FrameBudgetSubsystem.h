#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FrameBudgetSubsystem.generated.h"

namespace FrameBudgetConstants
{
	// 平滑帧耗时窗口（秒）
	inline constexpr double AvgTimeWindow = 0.5;
	// 低于 10ms（>100 FPS）不顺延，避免高刷下微小抖动误触发
	inline constexpr double MinDeferFrameTime = 0.01;
	// 上一帧耗时超过滑动均值的尖峰倍率
	inline constexpr double FrameSpikeRatio = 1.3;
	// 本帧已耗时超过滑动均值的预算比例
	inline constexpr double FrameElapsedRatio = 0.6;
}

/**
 * 帧预算监测子系统：维护时间归一化的全局平滑帧耗时，并提供帧忙碌判断与同帧重任务限流
 */
UCLASS()
class MUTATEARENA_API UFrameBudgetSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// 判断当前帧是否出现尖峰或主线程已耗时过重
	bool IsFrameBusy(
		double SpikeRatio = FrameBudgetConstants::FrameSpikeRatio,
		double ElapsedRatio = FrameBudgetConstants::FrameElapsedRatio,
		double MinDeferFrameTime = FrameBudgetConstants::MinDeferFrameTime) const;

	// 尝试申请本帧的重任务执行槽位（兼顾帧忙碌判断与同帧重任务错峰）
	bool TryAcquireHeavyTaskSlot(
		int32 MaxHeavyTasksPerFrame = 1,
		double SpikeRatio = FrameBudgetConstants::FrameSpikeRatio,
		double ElapsedRatio = FrameBudgetConstants::FrameElapsedRatio,
		double MinDeferFrameTime = FrameBudgetConstants::MinDeferFrameTime);

	// 达到最大顺延帧数强制执行重任务时登记占用，避免同帧其他重任务继续扎堆
	void NotifyHeavyTaskExecuted();

	double GetAverageFrameTime() const { return AvgFrameTime; }
	int32 GetSmoothedFPS() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void SyncFrameCounter();

	double AvgFrameTime = 0.0;
	uint64 LastTrackedFrameCounter = MAX_uint64;
	int32 HeavyTasksExecutedThisFrame = 0;
};
