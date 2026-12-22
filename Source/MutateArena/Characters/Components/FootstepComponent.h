#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FootstepComponent.generated.h"

// 脚步声、落地声、水花与嗅觉增强脚印（由动画通知 AN_Foot / AN_FootLand 驱动，各端本地执行）
UCLASS()
class MUTATEARENA_API UFootstepComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFootstepComponent();

	void PlayFootSound();
	void PlayFootLandSound();
	void PlayOuchSound();

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	class ABaseCharacter* BaseChar;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	// 从胶囊体中心向下检测地面（返回物理材质）
	void TraceGround(FHitResult& OutHit);
	// 在地面落点上方沿 ECC::Chemistry 通道检测水体，避免池边误判与水上木桥误判
	class AWaterPool* TraceWaterPool(const FVector& Start, const FVector& End) const;
	// 本地玩家拥有听觉增强且脚步来自敌人时，放大音量并使用增强衰减
	void GetFootstepAudioSettings(float& OutVolumeMultiplier, class USoundAttenuation*& OutAttenuation);
	// 本地玩家拥有嗅觉增强且脚步来自敌人时显示脚印
	bool ShouldShowFootprint();
	void SpawnFootprint(const FHitResult& HitResult);

};
