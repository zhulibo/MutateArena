#pragma once

#include "CoreMinimal.h"
#include "MutateArena/Abilities/GameplayAbilityBase.h"
#include "GA_Death.generated.h"

/**
 * 角色死亡技能：由服务端事件 Event.Death 触发，负责打断并发技能、持有 State.Dead 封锁后续动作并清理临时 GE
 */
UCLASS()
class MUTATEARENA_API UGA_Death : public UGameplayAbilityBase
{
	GENERATED_BODY()

public:
	UGA_Death();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
