#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Components/ActorComponent.h"
#include "ScreenEffectComponent.generated.h"

class ABaseCharacter;
class UAssetSubsystem;
class UMaterialInstanceDynamic;
class UTexture2D;

// 屏幕单颗程序化血滴数据（CPU状态池管理，变化时同步至 32x3 浮点参数缓冲供后处理 Shader 渲染）
struct FScreenBloodDrop
{
	FVector2D PosUV = FVector2D(0.5f, 0.5f);
	float Radius = 0.02f;
	float Seed = 1.f;

	FLinearColor LinearColor = FLinearColor::Red;
	float SpawnTime = 0.f;

	float Stretch = 1.f;
	float AngleRad = 0.f;
	float WarpAmp = 0.25f;
	float LifeDuration = 5.f;

	// 同批次标记（用于手雷片状血斑核心子块彼此液态融合而不互相排斥）
	uint32 BatchId = 0;
	bool bHighPriority = false;
};

// 本地屏幕后处理效果：受伤镜头血滴/低血量褪色、闪光弹致盲、视觉增强
UCLASS()
class MUTATEARENA_API UScreenEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScreenEffectComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 服务端调用，转发到受击者的主控端播放受伤效果
	void NotifyHurt(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag);
	void ApplyFlashbangEffect(float InRadius, float InMaxFlashTime, float InMaxCapTime, float InFlashTime, float InDistance, float InAngle);
	// EnhancedVision能看穿迷幕
	void OnEnhancedVisionTagChanged(FGameplayTag GameplayTag, int NewCount);

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	TObjectPtr<ABaseCharacter> BaseChar;
	UPROPERTY()
	TObjectPtr<UAssetSubsystem> AssetSubsystem;

	// 受伤镜头血滴
	static constexpr int32 MaxDropBufferSlots = 32;
	static constexpr int32 DropBufferRows = 3;

	UPROPERTY(EditAnywhere, Category = "Hurt")
	int32 MaxActiveDrops = 24;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID_Hurt;
	UPROPERTY()
	TObjectPtr<UTexture2D> DropDataTexture;

	TArray<FScreenBloodDrop> ActiveDrops;
	float HurtElapsedTime = 0.f;
	float CurrentAimSafeBoost = 0.f;
	uint32 NextDropBatchId = 1;

	// 霰弹枪/同帧多弹丸节流状态
	double LastWeaponHurtWorldTime = -1.0;
	int32 WeaponBurstHitCount = 0;

	UFUNCTION(Client, Unreliable)
	void ClientNotifyHurt(float TakenDamage, FVector_NetQuantize SourceLocation, FGameplayTag DamageTag);
	void ApplyHurtEffect(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag);
	void UpdateHurtEffect(float DeltaSeconds);

	bool EnsureHurtResources();
	void PurgeExpiredDrops();
	void UploadDropDataToGPU();
	FLinearColor GenerateRandomizedBloodColor() const;
	float GetViewportAspectRatio() const;
	void ComputeDirectionalPolar(const FVector& SourceLocation, float& OutAzimuthRad, float& OutRadialRatio) const;
	static FVector2D PolarToScreenUV(float AngleRad, float RadialRatio);
	bool TryCommitBloodDrop(FScreenBloodDrop& Candidate, float Aspect, bool bIgnoreOverlap, uint32 AllowMergeBatchId = 0);

	// 闪光弹
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID_Flashbang;
	FTimerHandle TimerHandle_FlashbangEnd;
	// 记录当前闪光效果的绝对结束时间戳，用于防止较弱的闪光弹覆盖强闪光弹
	float FlashbangEndTime = 0.f;
	void ClearFlashbangEffect();

};
