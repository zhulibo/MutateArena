#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Components/ActorComponent.h"
#include "ScreenEffectComponent.generated.h"

// 本地屏幕后处理效果：受伤血迹/低血量褪色、闪光弹致盲、视觉增强
UCLASS()
class MUTATEARENA_API UScreenEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScreenEffectComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 服务端调用，转发到受击者的主控端播放受伤效果
	void NotifyHurt(float TakenDamage, const FVector& CauserLocation);
	void ApplyFlashbangEffect(float InRadius, float InMaxFlashTime, float InMaxCapTime, float InFlashTime, float InDistance, float InAngle);
	// EnhancedVision能看穿迷幕
	void OnEnhancedVisionTagChanged(FGameplayTag GameplayTag, int NewCount);

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	class ABaseCharacter* BaseChar;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	// 受伤
	UPROPERTY()
	UMaterialInstanceDynamic* MID_Hurt;
	UPROPERTY()
	float CurrentBloodIntensity = 0.f;
	UPROPERTY()
	float BloodRecoveryRate = 0.2f;
	UPROPERTY()
	float BloodRecoveryDelayTimer = 0.f;
	UFUNCTION(Client, Unreliable)
	void ClientNotifyHurt(float TakenDamage, FVector_NetQuantize CauserLocation);
	void ApplyHurtEffect(float TakenDamage, const FVector& CauserLocation);
	void UpdateHurtEffect(float DeltaSeconds);

	// 闪光弹
	UPROPERTY()
	UMaterialInstanceDynamic* MID_Flashbang;
	FTimerHandle TimerHandle_FlashbangEnd;
	// 记录当前闪光效果的绝对结束时间戳，用于防止较弱的闪光弹覆盖强闪光弹
	float FlashbangEndTime = 0.f;
	void ClearFlashbangEffect();

};
