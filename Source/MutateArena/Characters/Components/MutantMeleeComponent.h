#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MutantMeleeComponent.generated.h"

// 突变体左右手近战扫掠检测、墙面刀痕/音效与出血粒子（仅攻击窗口内开启 Tick）
UCLASS()
class MUTATEARENA_API UMutantMeleeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMutantMeleeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void RightHandAttackBegin();
	void RightHandAttackEnd();
	void LeftHandAttackBegin();
	void LeftHandAttackEnd();
	void ClearHitEnemies();

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	class AMutantCharacter* MutantChar;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

	UPROPERTY()
	TArray<AActor*> RightHandHitEnemies;
	UPROPERTY()
	TArray<AActor*> LeftHandHitEnemies;

	bool bIsRightHandAttacking = false;
	bool bIsLeftHandAttacking = false;
	// 记录单次挥击中是否已经击中过墙壁，避免重复生成刀痕与音效
	bool bRightHandHasHitWall = false;
	bool bLeftHandHasHitWall = false;

	TMap<FName, FVector> RightHandPreviousSocketLocations;
	TMap<FName, FVector> LeftHandPreviousSocketLocations;
	FCollisionObjectQueryParams MutantObjectQueryParams;

	void SetMutantTraceObjectTypes();
	void PerformHandTrace(const TArray<FName>& TraceSockets, TMap<FName, FVector>& PreviousSocketLocations, bool bIsRightHand);
	void ProcessMutantHit(const FHitResult& HitResult, const FVector& TraceDirection, bool bIsRightHand);
	void SpawnHitWallEffects(const FHitResult& HitResult, const FVector& TraceDirection);
	void DropBlood(AActor* OtherActor, float Damage, const FHitResult& TraceHitResult);

};
