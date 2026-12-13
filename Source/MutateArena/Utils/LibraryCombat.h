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
	static void ApplyDamage(
		AActor* TargetActor,
		float BaseDamage,
		AController* EventInstigator,
		AActor* DamageCauser,
		FGameplayTag DamageTag,
		UObject* SourceObject = nullptr
	);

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
