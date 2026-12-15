#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "EEC_Damage.generated.h"

/**
 * 通用伤害公式计算器：读取 SetByCaller(Data.Damage)，结算受击倍率、Tag 抗性、模式修正与取整后写入 Damage 元属性
 */
UCLASS()
class MUTATEARENA_API UEEC_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UEEC_Damage();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	                                    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
