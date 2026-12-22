#include "EEC_AcidPoolDamage.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/GameModes/BaseMode.h"
#include "MutateArena/System/GameplayTags.h"

struct AcidPoolStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(MaxHealth);
	DECLARE_ATTRIBUTE_CAPTUREDEF(DamageReceivedMul);

	AcidPoolStatics()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UAttributeSetBase, MaxHealth, Target, false);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UAttributeSetBase, DamageReceivedMul, Target, false);
	}
};

static const AcidPoolStatics& GetAcidPoolStatics()
{
	static AcidPoolStatics Statics;
	return Statics;
}

UEEC_AcidPoolDamage::UEEC_AcidPoolDamage()
{
	RelevantAttributesToCapture.Add(GetAcidPoolStatics().MaxHealthDef);
	RelevantAttributesToCapture.Add(GetAcidPoolStatics().DamageReceivedMulDef);
}

void UEEC_AcidPoolDamage::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
                                                 FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	AActor* TargetActor = TargetASC ? TargetASC->GetAvatarActor() : nullptr;

	if (!TargetActor || !TargetASC) return;

	// 抗毒 DNA 免疫酸液池伤害（仍保留 GE_InWater 的减速与 Wet 状态）
	if (TargetASC->HasMatchingGameplayTag(TAG_STATE_DNA_ToxicityImmunity))
	{
		return;
	}

	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	FAggregatorEvaluateParameters EvaluationParameters;
	EvaluationParameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvaluationParameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	float MaxHealth = 0.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetAcidPoolStatics().MaxHealthDef, EvaluationParameters, MaxHealth);

	float DamageReceivedMul = 1.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetAcidPoolStatics().DamageReceivedMulDef, EvaluationParameters, DamageReceivedMul);

	float DamageAmount = MaxHealth * 0.03f * DamageReceivedMul;

	FGameplayTagContainer DamageTags;
	Spec.GetAllAssetTags(DamageTags);
	if (ABaseMode* BaseMode = TargetActor->GetWorld()->GetAuthGameMode<ABaseMode>())
	{
		DamageAmount = BaseMode->ModifyDamage(TargetActor, DamageAmount, DamageTags);
	}

	DamageAmount = FMath::RoundToFloat(DamageAmount);
	if (DamageAmount <= 0.f) return;

	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UAttributeSetBase::GetDamageAttribute(), EGameplayModOp::Additive, DamageAmount));
}
