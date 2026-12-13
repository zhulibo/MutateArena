#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_Damage.generated.h"

/**
 * 通用瞬时伤害 GameplayEffect，通过 SetByCaller(Data.Damage) 写入元属性 Damage
 */
UCLASS()
class MUTATEARENA_API UGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_Damage();
};
