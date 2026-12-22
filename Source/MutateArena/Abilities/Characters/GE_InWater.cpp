#include "GE_InWater.h"

#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/System/GameplayTags.h"

UGE_InWater::UGE_InWater()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	// UE 5.8 将 SetStackingType 限制在 WITH_EDITOR 内，运行时构造函数仍需直接写 StackingType
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = 1;

	// 授予 Chem.State.Wet 标签（离开水池移除 GE Handle 时自动撤销）
	UTargetTagsGameplayEffectComponent* TargetTagsComp = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTagsComponent"));
	GEComponents.Add(TargetTagsComp);

	FInheritedTagContainer TagChanges;
	TagChanges.Added.AddTag(TAG_CHEM_STATE_WET);
	TargetTagsComp->SetAndApplyTargetTagChanges(TagChanges);

	// 涉水移速减速（无 Period，作为持续性 Modifier 在移除后自动恢复）
	FGameplayModifierInfo SpeedMod;
	SpeedMod.Attribute = UAttributeSetBase::GetMaxWalkSpeedAttribute();
	SpeedMod.ModifierOp = EGameplayModOp::MultiplyAdditive;
	SpeedMod.ModifierMagnitude = FScalableFloat(0.8f);
	Modifiers.Add(SpeedMod);
}
