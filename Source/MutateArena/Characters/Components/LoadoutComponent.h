#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LoadoutComponent.generated.h"

enum class EEquipmentName : uint8;
class AEquipment;
class APickupEquipment;

// 人类配装生成、局内换配装与地面/补给箱装备拾取
UCLASS()
class MUTATEARENA_API ULoadoutComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULoadoutComponent();

	// 标记初始背包是否已生成完毕，防止出生点有掉落武器时在 FinishSpawning 阶段误捡并锁死 bCanSwitchLoadout
	bool bHasInitLoadout = false;
	UPROPERTY()
	bool bCanSwitchLoadout = true;

	void ApplyLoadout();
	void TrySwitchLoadout();
	void GiveOverlappingEquipment(AEquipment* Equipment);
	void GivePickupEquipment(APickupEquipment* PickupEquipment);

protected:
	virtual void OnRegister() override;

	UPROPERTY()
	class AHumanCharacter* HumanChar;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;
	UPROPERTY()
	class UStorageSubsystem* StorageSubsystem;

	UFUNCTION(Server, Reliable)
	void ServerSpawnEquipments(EEquipmentName Slot1Name, EEquipmentName Slot2Name, EEquipmentName Slot3Name, EEquipmentName Slot4Name);

};
