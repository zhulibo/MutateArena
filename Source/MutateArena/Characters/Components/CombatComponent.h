#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MutateArena/Equipments/Data/EquipmentType.h"
#include "CombatComponent.generated.h"

enum class EEquipmentSlot : uint8;

UCLASS()
class MUTATEARENA_API UCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatComponent();

	friend class AHumanCharacter;
	friend class ULoadoutComponent;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	UPROPERTY()
	AHumanCharacter* HumanChar;
	UPROPERTY()
	class ABaseController* BaseController;
	UPROPERTY()
	class UAnimInstHuman* AnimInstHuman;
	UPROPERTY()
	class UAssetSubsystem* AssetSubsystem;

public:
	float DefaultFOV = 0.f;
	// 瞄准进度 (0 = 腰射, 1 = 完全瞄准 | 仅在本地主控或第一人称观战目标上实时更新，驱动镜头 FOV 与弹道后坐力衰减；远端 3P 代理在动画工作线程按可见性惰性计算 AimAlpha)
	float AimingProgress = 0.f;
	// 当前是否应生效瞄准减速（持枪瞄准中，且未处于换弹/切枪动作期间）
	bool IsAimingMoveSlowActive() const;
	// 退出第一人称视角（如观战切走或死亡）时复位镜头 FOV 与准星显隐
	void OnEndFirstPersonView();
protected:
	float CachedAimFOVMul = 1.f;
	float CachedADSTime = 0.2f;
	bool bPrevEffectiveAiming = false;
	void UpdateLocalAiming(float DeltaSeconds);
public:

	class AEquipment* GetCurEquipment() const;
	AEquipment* GetLastEquipment() const;
	// 如果正在使用主副武器，返回主副武器，否则返空。
	class AWeapon* GetCurWeapon() const;
	// 如果正在使用近战武器，返回近战武器，否则返空。
	class AMelee* GetCurMelee() const;
	AEquipment* GetEquipmentBySlot(EEquipmentSlot EquipmentSlot) const;
protected:
	bool HasEquipmentInSlot(EEquipmentSlot EquipmentSlot) const;
public:
	UPROPERTY(ReplicatedUsing = OnRep_Slot1Equipment)
	class AWeapon* Slot1Equipment;
	UPROPERTY(ReplicatedUsing = OnRep_Slot2Equipment)
	AWeapon* Slot2Equipment;
	UPROPERTY(ReplicatedUsing = OnRep_Slot3Equipment)
	class AMelee* Slot3Equipment;
	UPROPERTY(ReplicatedUsing = OnRep_Slot4Equipment)
	class AThrowable* Slot4Equipment;
	UPROPERTY(ReplicatedUsing = OnRep_CurEquipmentSlot)
	EEquipmentSlot CurEquipmentSlot = EEquipmentSlot::None;
	UPROPERTY(Replicated)
	EEquipmentSlot LastEquipmentSlot = EEquipmentSlot::None;
protected:
	UFUNCTION()
	void OnRep_Slot1Equipment(AWeapon* OldEquipment);
	UFUNCTION()
	void OnRep_Slot2Equipment(AWeapon* OldEquipment);
	UFUNCTION()
	void OnRep_Slot3Equipment(AMelee* OldEquipment);
	UFUNCTION()
	void OnRep_Slot4Equipment(AThrowable* OldEquipment);
	UFUNCTION()
	void OnRep_CurEquipmentSlot(EEquipmentSlot OldEquipmentSlot);

	// 给予
public:
	void GiveEquipment(AEquipment* NewEquipment);
	void HolsterEquipment(AEquipment* Equipment);
	void AttachToHand(AEquipment* Equipment, FName SocketNameSuffix);
	void RefreshCurEquipmentState();
	UFUNCTION(Client, Unreliable)
	void ClientPlayEquipSound();

	// 切换
	void InstantSwap(EEquipmentSlot TargetType);
	// 服务端开局发枪或切换配装时向非房主主控客机下发初始激活槽位（因 CurEquipmentSlot 改为 COND_SkipOwner 防止快速连切回弹）
	UFUNCTION(Client, Reliable)
	void ClientInitEquipmentSlot(EEquipmentSlot TargetSlot, AEquipment* TargetEquipment, EEquipmentSlot InLastSlot);

	// 瞄准（服务端通过 COND_SkipOwner 仅同步给远端模拟代理，主控端与服务端由 GA_Equipment_Aim 本地直接维护以防止延迟回弹）
	UPROPERTY(Replicated)
	bool bIsAiming = false;

	// 射击
	int32 CurShotCount = 1;
	// 每次本地开火生成不同种子，再通过开火数据同步到服务器和观察端（FGameplayCueParameters::AbilityLevel 网络序列化上限为 31）。
	int32 LastSpreadSeed = 0;
	int32 GenerateSpreadSeed()
	{
		LastSpreadSeed = (LastSpreadSeed % 31) + 1;
		return LastSpreadSeed;
	}

	// 销毁（仅服务端权威调用，断线/非死亡销毁角色时由 EndPlay 自动触发）
	void DestroyEquipments(bool bIsDestroySlot1 = true);

	// 近战
	void SetAttackCollisionEnabled(bool bIsEnabled);
	
};
