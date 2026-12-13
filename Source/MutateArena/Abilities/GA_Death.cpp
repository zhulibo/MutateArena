#include "GA_Death.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/Maps/Environment/EnvironmentManager.h"
#include "MutateArena/System/GameplayTags.h"

UGA_Death::UGA_Death()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;

	SetAssetTags(FGameplayTagContainer(TAG_ABILITY_DEATH));
	ActivationOwnedTags.AddTag(TAG_STATE_DEAD);

	FAbilityTriggerData TriggerData;
	TriggerData.TriggerTag = TAG_EVENT_DEATH;
	TriggerData.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(TriggerData);
}

void UGA_Death::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 打断除自身外所有正在运行的技能（如自动开火、开镜、换弹、突变体长按挥爪与回血）
	ASC->CancelAllAbilities(this);

	if (HasAuthority(&ActivationInfo))
	{
		if (UWorld* World = GetWorld())
		{
			if (ABaseGameState* GS = World->GetGameState<ABaseGameState>())
			{
				if (GS->EnvironmentManager)
				{
					GS->EnvironmentManager->ClearEnvironmentEffectsForASC(ASC);
				}
			}
		}

		// 移除持续性技能/减益 GE（如幽灵隐身、烟雾、流血、震撼等），防止尸体状态残留
		ASC->RemoveActiveEffects(FGameplayEffectQuery());
	}

	// 保持激活状态以持续持有 State.Dead 标签，直到重生或切观战时由 ClearAllAbilities 销毁
}
