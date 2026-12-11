#pragma once

#include "CoreMinimal.h"
#include "BaseCharacter.h"
#include "MutantCharacter.h"
#include "Data/CharacterType.h"
#include "HumanCharacter.generated.h"

class UGroomComponent;
class UHumanAsset;
enum class EEquipmentName : uint8;
enum class EEquipmentSlot : uint8;

UCLASS(Abstract)
class MUTATEARENA_API AHumanCharacter : public ABaseCharacter, public IInteractable
{
	GENERATED_BODY()

public:
	AHumanCharacter(const FObjectInitializer& ObjectInitializer);

	// MetaHuman 组件（在人类角色蓝图中从 MetaHuman 复制而来，在 PostInitializeComponents 中按名称绑定）
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> BodyMesh;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> FaceMesh;
	UPROPERTY()
	TObjectPtr<UGroomComponent> BeardComp;
	UPROPERTY()
	TObjectPtr<UGroomComponent> EyebrowsComp;
	UPROPERTY()
	TObjectPtr<UGroomComponent> EyelashesComp;
	UPROPERTY()
	TObjectPtr<UGroomComponent> FuzzComp;
	UPROPERTY()
	TObjectPtr<UGroomComponent> HairComp;
	UPROPERTY()
	TObjectPtr<UGroomComponent> MustacheComp;

	virtual USkeletalMeshComponent* GetMesh3P() const override { return BodyMesh; }
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;

	UPROPERTY(VisibleAnywhere)
	class UCombatComponent* CombatComp;
	UPROPERTY(VisibleAnywhere)
	class URecoilComponent* RecoilComp;
	UPROPERTY(VisibleAnywhere)
	class UCrosshairComponent* CrosshairComp;
	
	// 值由 ABaseMode::SpawnHumanCharacter 延迟生成时传入
	UPROPERTY(Replicated)
	EHumanName HumanName;
	const UHumanAsset* GetHumanAsset();
	virtual const UCharacterAsset* GetCharacterAsset() override;

protected:
	UPROPERTY(Transient)
	TObjectPtr<const UHumanAsset> HumanAsset = nullptr;
	virtual void SetFirstPersonViewMode(bool bFirstPerson) override;
	virtual void OnLookInput(float YawInput, float PitchInput) override;
	virtual void InitAbilityActorInfo() override;
	virtual void OnASCInit() override;
public:
	void OnCombatStateTagChanged(FGameplayTag GameplayTag, int32 NewCount);
	virtual void UpdateMaxWalkSpeed() override;
	
protected:
	// 记录玩家物理按住瞄准键的输入意图，支持换弹/切枪期间预按右键并在动作结束时自动开镜
	bool bIsAimButtonDown = false;
	void AimButtonPressed(const FInputActionValue& Value);
	void AimButtonReleased(const FInputActionValue& Value);
public:
	void FireButtonPressed(const FInputActionValue& Value);
	void FireButtonReleased(const FInputActionValue& Value);
	void ReloadButtonPressed(const FInputActionValue& Value);
protected:
	void DropButtonPressed(const FInputActionValue& Value);
	void SwapLastSlotEquipmentButtonPressed(const FInputActionValue& Value);
	void SwapBetweenSlot1Slot2EquipmentButtonPressed(const FInputActionValue& Value);
public:
	void SendSwapEquipmentEvent(EEquipmentSlot TargetEquipmentSlot);
	
	void GiveOverlappingEquipment(class AEquipment* Equipment);
	void GivePickupEquipment(class APickupEquipment* PickupEquipment);

	// 标记初始背包是否已生成完毕，防止出生点有掉落武器时在 FinishSpawning 阶段误捡并锁死 bCanSwitchLoadout
	bool bHasInitLoadout = false;
	UPROPERTY()
	bool bCanSwitchLoadout = true;
	void TrySwitchLoadout();

protected:
	virtual void OnLocallyControllerReady() override;

	void ApplyLoadout();
	UFUNCTION(Server, Reliable)
	void ServerSpawnEquipments(EEquipmentName Slot1, EEquipmentName Slot2, EEquipmentName Slot3, EEquipmentName Slot4);

	UFUNCTION()
	void HumanReceiveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* AttackerController, AActor* DamageCauser);
public:
	virtual void OnRep_bIsDead() override;
	void MutationDead(bool bNeedSpawn, ESpawnMutantReason SpawnMutantReason = ESpawnMutantReason::Fall);
	void MeleeDead();
	void TeamDeadMatchDead();
	virtual void OnDead() override;

	UPROPERTY(ReplicatedUsing = OnRep_bIsImmune)
	bool bIsImmune = false;
	UFUNCTION()
	void BecomeImmune();
	UFUNCTION()
	void OnRep_bIsImmune();
	
};
