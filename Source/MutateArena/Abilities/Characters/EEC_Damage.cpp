#include "EEC_Damage.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/GameModes/BaseMode.h"
#include "MutateArena/System/GameplayTags.h"

struct FDamageCaptureStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(DamageReceivedMul);

	FDamageCaptureStatics()
	{
		// 实时捕获受击方的 DamageReceivedMul 属性（无需快照，取当前生效的易伤/减伤 Buff）
		DEFINE_ATTRIBUTE_CAPTUREDEF(UAttributeSetBase, DamageReceivedMul, Target, false);
	}
};

static const FDamageCaptureStatics& GetDamageCaptureStatics()
{
	static FDamageCaptureStatics Statics;
	return Statics;
}

UEEC_Damage::UEEC_Damage()
{
	RelevantAttributesToCapture.Add(GetDamageCaptureStatics().DamageReceivedMulDef);

#if WITH_EDITORONLY_DATA
	// 允许蓝图 GE 在 Execution 的 Calculation Modifiers 中选择 Data.Damage 传入基础伤害
	ValidTransientAggregatorIdentifiers.AddTag(TAG_DATA_DAMAGE);
#endif
}

void UEEC_Damage::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
                                         FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();

	FAggregatorEvaluateParameters EvaluationParameters;
	EvaluationParameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvaluationParameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	// 优先读 C++ SetByCaller(Data.Damage)，未传时再读蓝图 Calculation Modifiers 里的 Transient Data.Damage
	float BaseDamage = Spec.GetSetByCallerMagnitude(TAG_DATA_DAMAGE, false, 0.f);
	if (BaseDamage <= 0.f)
	{
		ExecutionParams.AttemptCalculateTransientAggregatorMagnitude(TAG_DATA_DAMAGE, EvaluationParameters, BaseDamage);
	}
	if (BaseDamage <= 0.f) return;

	float DamageReceivedMul = 1.f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetDamageCaptureStatics().DamageReceivedMulDef, EvaluationParameters, DamageReceivedMul);

	FGameplayTagContainer DamageTags;
	Spec.GetAllAssetTags(DamageTags);

	float FinalDamage = BaseDamage * DamageReceivedMul;

	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	if (DamageTags.HasTag(TAG_DAMAGE_FALL) && TargetASC && TargetASC->HasMatchingGameplayTag(TAG_STATE_DNA_HighBoneDensity))
	{
		FinalDamage *= 0.4f;
	}

	AActor* TargetActor = TargetASC ? TargetASC->GetAvatarActor() : nullptr;
	if (TargetActor)
	{
		if (ABaseMode* BaseMode = TargetActor->GetWorld()->GetAuthGameMode<ABaseMode>())
		{
			FinalDamage = BaseMode->ModifyDamage(TargetActor, FinalDamage, DamageTags);
		}
	}

	FinalDamage = FMath::RoundToFloat(FinalDamage);
	if (FinalDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UAttributeSetBase::GetDamageAttribute(), EGameplayModOp::Additive, FinalDamage));
	}
}
