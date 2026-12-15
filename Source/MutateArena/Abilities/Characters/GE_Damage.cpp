#include "GE_Damage.h"

#include "EEC_Damage.h"

UGE_Damage::UGE_Damage()
{
	// 瞬时生效，执行完即销毁（不留在 ActiveEffects 列表里）
	DurationPolicy = EGameplayEffectDurationType::Instant;

	// 交由 UEEC_Damage 统一读取 SetByCaller(Data.Damage) 并完成倍率、抗性与取整计算
	FGameplayEffectExecutionDefinition DamageExecution;
	DamageExecution.CalculationClass = UEEC_Damage::StaticClass();
	Executions.Add(DamageExecution);
}
