#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "EEC_AcidPoolDamage.generated.h"

UCLASS()
class MUTATEARENA_API UEEC_AcidPoolDamage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UEEC_AcidPoolDamage();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	                                    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
