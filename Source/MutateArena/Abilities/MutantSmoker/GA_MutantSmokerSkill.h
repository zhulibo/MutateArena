#pragma once

#include "CoreMinimal.h"
#include "MutateArena/Abilities/GameplayAbilityBase.h"
#include "GA_MutantSmokerSkill.generated.h"

class UMaterialInterface;

UCLASS(Abstract)
class MUTATEARENA_API UGA_MutantSmokerSkill : public UGameplayAbilityBase
{
	GENERATED_BODY()

public:
	UGA_MutantSmokerSkill();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UGameplayEffect> SkillEffectClass;

	// 指定生成的体素烟雾蓝图子类（如 BP_VoxelSmoke_Smoker）；材质、颜色、半径、密度等参数统一在该蓝图中配置
	UPROPERTY(EditAnywhere)
	TSubclassOf<class AVoxelSmokeVolume> VoxelSmokeClass;
	
	FActiveGameplayEffectHandle ActiveEffectHandle;
	
};
