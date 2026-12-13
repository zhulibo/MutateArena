#include "GameplayAbilityBase.h"

#include "AbilitySystemComponent.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/System/GameplayTags.h"

UGameplayAbilityBase::UGameplayAbilityBase()
{
	// 对于每一个被赋予的技能Spec，只生成一个实例
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	ActivationBlockedTags.AddTag(TAG_STATE_DEAD);
}

bool UGameplayAbilityBase::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 蓝图子类序列化会覆盖 C++ 默认 ActivationBlockedTags，在此统一拦截死亡状态
	if (!GetAssetTags().HasTagExact(TAG_ABILITY_DEATH))
	{
		if (ActorInfo && ActorInfo->AbilitySystemComponent.IsValid() && ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(TAG_STATE_DEAD))
		{
			return false;
		}
		if (const ABaseCharacter* BaseChar = ActorInfo ? Cast<ABaseCharacter>(ActorInfo->AvatarActor.Get()) : nullptr)
		{
			if (BaseChar->bIsDead)
			{
				return false;
			}
		}
	}

	return true;
}
