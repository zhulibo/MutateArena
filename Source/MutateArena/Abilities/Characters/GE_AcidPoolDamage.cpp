#include "GE_AcidPoolDamage.h"

#include "EEC_AcidPoolDamage.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "MutateArena/System/GameplayTags.h"

UGE_AcidPoolDamage::UGE_AcidPoolDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = 1.0f;
	bExecutePeriodicEffectOnApplication = true;
	// UE 5.8 将 SetStackingType 限制在 WITH_EDITOR 内，运行时构造函数仍需直接写 StackingType
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = 1;
	StackPeriodResetPolicy = EGameplayEffectStackingPeriodPolicy::NeverReset;

	// 授予目标 Chem.State.InAcid 标签
	UTargetTagsGameplayEffectComponent* TargetTagsComp = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTagsComponent"));
	GEComponents.Add(TargetTagsComp);

	FInheritedTagContainer TargetTagChanges;
	TargetTagChanges.Added.AddTag(TAG_CHEM_STATE_INACID);
	TargetTagsComp->SetAndApplyTargetTagChanges(TargetTagChanges);

	// 标记伤害来源标签 Damage.AcidPool
	UAssetTagsGameplayEffectComponent* AssetTagsComp = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("AssetTagsComponent"));
	GEComponents.Add(AssetTagsComp);

	FInheritedTagContainer AssetTagChanges;
	AssetTagChanges.Added.AddTag(TAG_DAMAGE_ACIDPOOL);
	AssetTagsComp->SetAndApplyAssetTagChanges(AssetTagChanges);

	// 周期性执行酸液池伤害计算
	FGameplayEffectExecutionDefinition DamageExecution;
	DamageExecution.CalculationClass = UEEC_AcidPoolDamage::StaticClass();
	Executions.Add(DamageExecution);
}
