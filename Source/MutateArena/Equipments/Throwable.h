#pragma once

#include "CoreMinimal.h"
#include "MutateArena/Equipments/Equipment.h"
#include "Throwable.generated.h"

class UFragThrowable;

UCLASS()
class MUTATEARENA_API AThrowable : public AEquipment
{
	GENERATED_BODY()

public:
	AThrowable();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PostNetReceiveLocationAndRotation() override;

	UPROPERTY(VisibleAnywhere)
	class UProjectileMovementComponent* ProjectileMovement;

	UPROPERTY(Transient)
	TObjectPtr<const UFragThrowable> FragThrowable = nullptr;

	virtual void ThrowOut();

	virtual void OnRep_EquipmentState(EEquipmentState OldState) override;

protected:
	// 缓存投掷瞬间的控制器，避免投掷物引爆或持续燃烧期间玩家死亡/换角色导致归属丢失
	TWeakObjectPtr<AController> InstigatorController;
	bool bHasThrownOut = false;
	bool bHasBounced = false;
	UFUNCTION()
	virtual void OnProjectileBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity);
	
};
