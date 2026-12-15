#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LibraryCombat.generated.h"

/**
 * 统一伤害入口：目标持有 ASC 时通过 UGE_Damage 进入 GAS 结算，无 ASC 时（如场景可破坏物）回退原生 TakeDamage
 */
UCLASS()
class MUTATEARENA_API ULibraryCombat : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 普通无方向伤害（如燃烧瓶、跌落等）
	static void ApplyDamage(
		AActor* TargetActor,
		float BaseDamage,
		AController* EventInstigator,
		AActor* DamageCauser,
		FGameplayTag DamageTag,
		UObject* SourceObject = nullptr
	);

	// 带命中点与方向的点伤害（如子弹、近战、突变体攻击，用于布娃娃冲量与木板定向破碎）
	static void ApplyPointDamage(
		AActor* TargetActor,
		float BaseDamage,
		const FVector& HitFromDirection,
		const FHitResult& HitInfo,
		AController* EventInstigator,
		AActor* DamageCauser,
		FGameplayTag DamageTag,
		UObject* SourceObject = nullptr
	);

	// 带视线遮挡检测与距离衰减的范围爆炸伤害（如手雷）
	static bool ApplyRadialDamageWithFalloff(
		const UObject* WorldContextObject,
		float BaseDamage,
		float MinimumDamage,
		const FVector& Origin,
		float DamageInnerRadius,
		float DamageOuterRadius,
		float DamageFalloff,
		FGameplayTag DamageTag,
		const TArray<AActor*>& IgnoreActors,
		AActor* DamageCauser,
		AController* InstigatedByController,
		UObject* SourceObject = nullptr,
		ECollisionChannel DamagePreventionChannel = ECC_Visibility
	);
};
