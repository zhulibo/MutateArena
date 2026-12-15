#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_Damage.generated.h"

/**
 * 通用瞬时伤害 GameplayEffect，通过 UEEC_Damage 结算伤害公式后写入元属性 Damage
 */
UCLASS()
class MUTATEARENA_API UGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_Damage();
};
