#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GE_AcidPoolDamage.generated.h"

/**
 * 酸液池周期伤害 GameplayEffect：持续授予 Chem.State.InAcid 标签，并每秒执行一次 UEEC_AcidPoolDamage
 * 注意：与 UGE_InWater 分离，避免带 Period 的 Infinite GE 将移速 Modifier 作为 Instant 永久修改 BaseValue
 */
UCLASS()
class MUTATEARENA_API UGE_AcidPoolDamage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UGE_AcidPoolDamage();
};
