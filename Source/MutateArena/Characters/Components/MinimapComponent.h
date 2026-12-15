#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MinimapComponent.generated.h"

class USpringArmComponent;
class USceneCaptureComponent2D;

namespace MinimapConstants
{
	// 相机俯仰角（-90 为垂直俯视，-60 为倾斜 30 度）
	inline constexpr float Pitch = -70.f;
	// 相机臂长（透视投影下决定视野覆盖范围）
	inline constexpr float ArmLength = 3000.f;
	// 透视视野角（方形 RenderTarget 下水平与垂直 FOV 一致）
	inline constexpr float FOV = 60.f;
	// UI 边长（同步驱动尺寸框大小与图标投影边界）
	inline constexpr float UISize = 240.f;
	// 同层高度差判定阈值（超过此值视为楼上/楼下）
	inline constexpr float SameFloorHeightDiff = 300.f;
	// 玩家/队友图标尺寸
	inline constexpr float IconSize = 32.f;
	// 队友图标最大显示距离倍率（基于中心到小地图最远角的水平距离；需 >= 1.0，否则最远角内也会隐藏，超框但在范围内停靠边缘）
	inline constexpr float EdgeClampRadiusScale = 1.1f;
	
	// 捕获间隔（20 FPS）
	inline constexpr float CaptureInterval = 0.05f;
	// 帧耗时过长时最多顺延帧数
	inline constexpr int32 MaxDeferFrames = 3;
	// 低于 10ms（>100 FPS）不顺延，避免高刷下微小抖动误触发
	inline constexpr double MinDeferFrameTime = 0.01;
	// 上一帧耗时超过滑动均值的尖峰倍率
	inline constexpr double FrameSpikeRatio = 1.3;
	// 本帧已耗时超过滑动均值的预算比例
	inline constexpr double FrameElapsedRatio = 0.6;
}

// 小地图俯视捕获（仅本地主控角色定时捕获）
// MinimapBoom / MinimapCapture 仍由角色创建（保持子对象名称，避免蓝图中已有的覆盖数据丢失），此组件负责配置与运行逻辑
UCLASS()
class MUTATEARENA_API UMinimapComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMinimapComponent();

	// 在角色构造函数中调用，配置吊臂和捕获组件的默认值
	static void SetupCaptureComponents(USpringArmComponent* MinimapBoom, USceneCaptureComponent2D* MinimapCapture);

	void StartCapture();
	void StopCapture();

protected:
	virtual void OnRegister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY()
	class ABaseCharacter* BaseChar;

	FTimerHandle MinimapUpdateTimer;
	FTimerHandle MinimapDeferTimer;
	int32 DeferredFrames = 0;
	double AvgFrameTime = 0.0;

	void ScheduleNextCapture();
	void UpdateMinimapCapture();

};
