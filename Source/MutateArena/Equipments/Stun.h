#pragma once

#include "CoreMinimal.h"
#include "MutateArena/Equipments/Throwable.h"
#include "Stun.generated.h"

class UFragStun;
class UChemistryComponent;

UCLASS()
class MUTATEARENA_API AStun : public AThrowable
{
	GENERATED_BODY()

public:
	AStun();

	virtual void BeginPlay() override;
	virtual void ThrowOut() override;
	virtual void OnEnterWaterPool(AWaterPool* WaterPool) override;

	UPROPERTY(Transient)
	TObjectPtr<const UFragStun> FragStun = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UChemistryComponent> ChemistryComp;

protected:
	UPROPERTY()
	class UNiagaraComponent* ExplodeEffectComponent;

	UFUNCTION()
	void ServerExplode();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastExplodeEffects();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastWaterDudEffects();
	
};
