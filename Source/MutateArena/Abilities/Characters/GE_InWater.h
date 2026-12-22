#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_InWater.generated.h"

/**
 * 涉水状态 GameplayEffect：持续授予 Chem.State.Wet 标签并将 MaxWalkSpeed 乘以 0.8（无 Period，移除后自动恢复）
 */
UCLASS()
class MUTATEARENA_API UGE_InWater : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_InWater();
};
