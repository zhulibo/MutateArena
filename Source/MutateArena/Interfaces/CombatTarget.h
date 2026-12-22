#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Interface.h"
#include "CombatTarget.generated.h"

UINTERFACE(MinimalAPI)
class UCombatTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * 可受击战斗目标接口：用于解耦 AttributeSet 与具体 Character 类
 */
class MUTATEARENA_API ICombatTarget
{
	GENERATED_BODY()

public:
	virtual bool IsCombatTargetDead() const = 0;
	virtual void NotifyCombatHurt(float TakenDamage, const FVector& SourceLocation, FGameplayTag DamageTag) = 0;
	virtual void HandleCombatDeath(const FVector& HitLocation, const FVector& HitDirection, AActor* KillerActor = nullptr, const FVector& SourceLocation = FVector::ZeroVector) = 0;
};
