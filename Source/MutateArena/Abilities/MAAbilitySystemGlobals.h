#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemGlobals.h"
#include "MAAbilitySystemGlobals.generated.h"

/**
 * 全局 GAS 配置类：覆盖分配项目自定义的 FMAGameplayEffectContext
 */
UCLASS()
class MUTATEARENA_API UMAAbilitySystemGlobals : public UAbilitySystemGlobals
{
	GENERATED_BODY()

public:
	virtual FGameplayEffectContext* AllocGameplayEffectContext() const override;
};
