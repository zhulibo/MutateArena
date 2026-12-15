#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_HumanImmune.generated.h"

/**
 * 人类免疫感染状态 GameplayEffect：持续授予 State.Human.Immune 标签并由 GAS 自动同步到所有客户端
 */
UCLASS()
class MUTATEARENA_API UGE_HumanImmune : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_HumanImmune();
};
