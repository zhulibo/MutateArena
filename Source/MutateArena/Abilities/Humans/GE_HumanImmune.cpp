#include "GE_HumanImmune.h"

#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "MutateArena/System/GameplayTags.h"

UGE_HumanImmune::UGE_HumanImmune()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;

	// 使用 UE5.3+ 组件机制向目标授予 State.Human.Immune 标签（死亡/重生清理 ActiveEffects 时会自动移除）
	UTargetTagsGameplayEffectComponent* TargetTagsComp = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTagsComponent"));
	GEComponents.Add(TargetTagsComp);

	FInheritedTagContainer TagChanges;
	TagChanges.Added.AddTag(TAG_STATE_HUMAN_IMMUNE);
	TargetTagsComp->SetAndApplyTargetTagChanges(TagChanges);
}
