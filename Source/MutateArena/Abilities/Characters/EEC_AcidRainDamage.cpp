#include "EEC_AcidRainDamage.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/GameModes/BaseMode.h"

struct AcidRainStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(MaxHealth);
	DECLARE_ATTRIBUTE_CAPTUREDEF(DamageReceivedMul);

	AcidRainStatics()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UAttributeSetBase, MaxHealth, Target, false);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UAttributeSetBase, DamageReceivedMul, Target, false);
	}
};

static const AcidRainStatics& GetAcidRainStatics()
{
	static AcidRainStatics Statics;
	return Statics;
}

UEEC_AcidRainDamage::UEEC_AcidRainDamage()
{
	RelevantAttributesToCapture.Add(GetAcidRainStatics().MaxHealthDef);
	RelevantAttributesToCapture.Add(GetAcidRainStatics().DamageReceivedMulDef);
}

void UEEC_AcidRainDamage::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
                                                 FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	AActor* TargetActor = TargetASC ? TargetASC->GetAvatarActor() : nullptr;

	if (!TargetActor || !TargetASC) return;

	// 1. 室外判定 (向上打射线检测遮挡)
	FVector StartLoc = TargetActor->GetActorLocation();
	FVector EndLoc = StartLoc + FVector(0.0f, 0.0f, GameConstants::MapMaxHeight);

	FHitResult HitResult;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(TargetActor);

	bool bIsIndoors = TargetActor->GetWorld()->LineTraceSingleByChannel(
		HitResult,
		StartLoc,
		EndLoc,
		ECC_Visibility,
		QueryParams
	);
	
	// 2. 如果射线被阻挡，说明在室内，不造成伤害
	if (bIsIndoors)
	{
		return;
	}

	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	FAggregatorEvaluateParameters EvaluationParameters;
	EvaluationParameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvaluationParameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	float MaxHealth = 0.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetAcidRainStatics().MaxHealthDef, EvaluationParameters, MaxHealth);

	float DamageReceivedMul = 1.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetAcidRainStatics().DamageReceivedMulDef, EvaluationParameters, DamageReceivedMul);

	float DamageAmount = MaxHealth * 0.007f * DamageReceivedMul;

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
