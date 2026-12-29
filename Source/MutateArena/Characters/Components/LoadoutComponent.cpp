#include "LoadoutComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "CombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Characters/HumanCharacter.h"
#include "MutateArena/Equipments/Equipment.h"
#include "MutateArena/Equipments/Melee.h"
#include "MutateArena/Equipments/Throwable.h"
#include "MutateArena/Equipments/Weapon.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "MutateArena/Equipments/Data/EquipmentType.h"
#include "MutateArena/Equipments/Pickups/PickupEquipment.h"
#include "MutateArena/GameStates/MeleeGameState.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/DataAssetManager.h"
#include "MutateArena/System/DevSetting.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Storage/ConfigType.h"
#include "MutateArena/System/Storage/SaveGameLoadout.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"
#include "MutateArena/Utils/LibraryNotify.h"

#define LOCTEXT_NAMESPACE "AHumanCharacter"

ULoadoutComponent::ULoadoutComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// ServerSpawnEquipments RPC 需要组件复制
	SetIsReplicatedByDefault(true);
}

void ULoadoutComponent::OnRegister()
{
	Super::OnRegister();

	HumanChar = Cast<AHumanCharacter>(GetOwner());
}

void ULoadoutComponent::ApplyLoadout()
{
	if (StorageSubsystem == nullptr) StorageSubsystem = GetWorld()->GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	if (StorageSubsystem == nullptr) return;

	EEquipmentName Slot1Name = EEquipmentName::None;
	EEquipmentName Slot2Name = EEquipmentName::None;
	EEquipmentName Slot3Name = EEquipmentName::None;
	EEquipmentName Slot4Name = EEquipmentName::None;

	if (StorageSubsystem->CacheLoadout && StorageSubsystem->CacheSetting)
	{
		int32 LoadoutIndex = 0;
		const int32 TempLoadoutIndex = StorageSubsystem->CacheLoadout->LoadoutIndex;
		if (StorageSubsystem->CacheLoadout->Loadouts.IsValidIndex(TempLoadoutIndex))
		{
			LoadoutIndex = TempLoadoutIndex;
		}

		if (StorageSubsystem->CacheLoadout->Loadouts.IsValidIndex(LoadoutIndex))
		{
			const auto& SelectedLoadout = StorageSubsystem->CacheLoadout->Loadouts[LoadoutIndex];
			Slot1Name = SelectedLoadout.Slot1EquipmentName;
			Slot2Name = SelectedLoadout.Slot2EquipmentName;
			Slot3Name = SelectedLoadout.Slot3EquipmentName;
			Slot4Name = SelectedLoadout.Slot4EquipmentName;
		}
	}

	ServerSpawnEquipments(Slot1Name, Slot2Name, Slot3Name, Slot4Name);
}

void ULoadoutComponent::ServerSpawnEquipments_Implementation(EEquipmentName Slot1Name, EEquipmentName Slot2Name, EEquipmentName Slot3Name, EEquipmentName Slot4Name)
{
	UCombatComponent* CombatComp = HumanChar->CombatComp;
	if (HumanChar->bIsDead || !bCanSwitchLoadout || CombatComp == nullptr) return;

	// 若角色身上已有旧装备（如开局阶段切换 Loadout），先在服务端统一销毁清理
	CombatComp->DestroyEquipments(true);

	UWorld* World = GetWorld();
	if (!World) return;

#if WITH_EDITOR
	if (World->WorldType == EWorldType::PIE)
	{
		if (const UDevSetting* DevSetting = GetDefault<UDevSetting>())
		{
			if (DevSetting->bIsUseCustomEquipment)
			{
				Slot1Name = DevSetting->Slot1EquipmentName;
				Slot2Name = DevSetting->Slot2EquipmentName;
				Slot3Name = DevSetting->Slot3EquipmentName;
				Slot4Name = DevSetting->Slot4EquipmentName;
			}
		}
	}
#endif

	if (!AssetSubsystem) AssetSubsystem = World->GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (!AssetSubsystem) return;

	// 封装装备生成辅助 Lambda（仅负责生成并入库收起）
	auto SpawnEquipment = [this, World, CombatComp]<typename EquipActorType>(EEquipmentName EquipmentName) -> bool
	{
		if (EquipmentName == EEquipmentName::None) return false;

		UEquipmentAsset* Asset = AssetSubsystem->GetEquipmentAssetByName(EquipmentName);
		if (!Asset) return false;

		TSubclassOf<AEquipment> EquipClass = UDataAssetManager::Get().GetSubclass(Asset->GetEquipmentClass());
		if (!EquipClass || !EquipClass->IsChildOf<EquipActorType>()) return false;

		EquipActorType* SpawnedActor = World->SpawnActorDeferred<EquipActorType>(
			EquipClass,
			FTransform::Identity,
			HumanChar,
			HumanChar,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn
		);

		if (SpawnedActor)
		{
			SpawnedActor->EquipmentName = EquipmentName;
			SpawnedActor->FinishSpawning(FTransform::Identity);
			UE_LOG(LogTemp, Warning, TEXT("EquipmentName: %s"), *UEnum::GetDisplayValueAsText(EquipmentName).ToString());

			CombatComp->GiveEquipment(SpawnedActor);
			return true;
		}

		return false;
	};

	// 1. 所有武器统一入库（此时 CurEquipmentSlot 为 None，全部自动进入已入库隐藏状态）
	const bool bHasSlot1 = SpawnEquipment.template operator()<AWeapon>(Slot1Name);
	const bool bHasSlot2 = SpawnEquipment.template operator()<AWeapon>(Slot2Name);
	const bool bHasSlot3 = SpawnEquipment.template operator()<AMelee>(Slot3Name);
	SpawnEquipment.template operator()<AThrowable>(Slot4Name);

	// 2. 决定初始激活槽位
	const bool bIsMeleeMode = World->GetGameState<AMeleeGameState>() != nullptr;
	EEquipmentSlot InitialActiveSlot = EEquipmentSlot::None;

	if (bIsMeleeMode && bHasSlot3)
	{
		InitialActiveSlot = EEquipmentSlot::Slot3;
	}
	else if (bHasSlot1)
	{
		InitialActiveSlot = EEquipmentSlot::Slot1;
	}
	else if (bHasSlot2)
	{
		InitialActiveSlot = EEquipmentSlot::Slot2;
	}
	else if (bHasSlot3)
	{
		InitialActiveSlot = EEquipmentSlot::Slot3;
	}

	// 3. 显式计算并写入 LastEquipmentSlot（优先副武器，其次近战武器）
	EEquipmentSlot InitialLastSlot = EEquipmentSlot::None;
	if (bHasSlot2 && InitialActiveSlot != EEquipmentSlot::Slot2)
	{
		InitialLastSlot = EEquipmentSlot::Slot2;
	}
	else if (bHasSlot3 && InitialActiveSlot != EEquipmentSlot::Slot3)
	{
		InitialLastSlot = EEquipmentSlot::Slot3;
	}

	// 4. 单独激活目标武器并写入 LastEquipmentSlot
	if (InitialActiveSlot != EEquipmentSlot::None)
	{
		CombatComp->InstantSwap(InitialActiveSlot);
	}
	CombatComp->LastEquipmentSlot = InitialLastSlot;
	bHasInitLoadout = true;

	if (!HumanChar->IsLocallyControlled())
	{
		CombatComp->ClientInitEquipmentSlot(InitialActiveSlot, CombatComp->GetEquipmentBySlot(InitialActiveSlot), InitialLastSlot);
	}
}

// 给予检测到的重叠装备
void ULoadoutComponent::GiveOverlappingEquipment(AEquipment* Equipment)
{
	UCombatComponent* CombatComp = HumanChar->CombatComp;
	if (!bHasInitLoadout || HumanChar->bIsDead || Equipment == nullptr || Equipment->GetOwner() || CombatComp == nullptr) return;
	if (CombatComp->HasEquipmentInSlot(Equipment->GetEquipmentAsset()->GetEquipmentSlot())) return;

	bCanSwitchLoadout = false;
	CombatComp->GiveEquipment(Equipment);
	CombatComp->ClientPlayEquipSound();
}

// 给予补给箱装备（服务端权威调用）
void ULoadoutComponent::GivePickupEquipment(APickupEquipment* PickupEquipment)
{
	UCombatComponent* CombatComp = HumanChar->CombatComp;
	UAbilitySystemComponent* ASC = HumanChar->GetAbilitySystemComponent();
	if (!HumanChar->HasAuthority() || !bHasInitLoadout || HumanChar->bIsDead || CombatComp == nullptr || !IsValid(PickupEquipment) || !ASC) return;

	AEquipment* NewEquipment = PickupEquipment->Equipment;
	if (NewEquipment == nullptr) return;

	const EEquipmentSlot TargetSlot = NewEquipment->GetEquipmentAsset()->GetEquipmentSlot();
	if (TargetSlot != EEquipmentSlot::Slot1 && TargetSlot != EEquipmentSlot::Slot2)
	{
		UE_LOG(LogTemp, Error, TEXT("PickupEquipment EquipmentSlot is not Slot1 or Slot2"));
		return;
	}

	bCanSwitchLoadout = false;

	// 立即置空补给箱内的武器指针并销毁补给箱，防止同帧多次触发
	PickupEquipment->Equipment = nullptr;
	PickupEquipment->Destroy();

	const bool bIsReplacingCurrent = (CombatComp->CurEquipmentSlot == TargetSlot);

	// 1. 若目标槽位已有旧武器，在服务端直接执行丢弃与清理
	if (AEquipment* OldEquipment = CombatComp->GetEquipmentBySlot(TargetSlot))
	{
		OldEquipment->OnStartSwapOut();
		OldEquipment->ClearAbilities(ASC);
		OldEquipment->Drop();

		FGameplayCueParameters CueParams;
		CueParams.Instigator = HumanChar;
		CueParams.SourceObject = OldEquipment;
		ASC->ExecuteGameplayCue(TAG_GC_EQUIPMENT_DROP, CueParams);
	}

	// 2. 若替换的是当前手持槽位，打断当前武器动作，并临时将 CurEquipmentSlot 置为 None
	// 这样后续 GiveEquipment 会先将其作为 Holstered 入库，紧接着触发 GA_Equipment_Swap 即可走通完整的切枪状态与动画！
	if (bIsReplacingCurrent)
	{
		FGameplayTagContainer CancelTags;
		CancelTags.AddTag(TAG_ABILITY_WEAPON_FIRE);
		CancelTags.AddTag(TAG_ABILITY_EQUIPMENT_AIM);
		CancelTags.AddTag(TAG_ABILITY_WEAPON_RELOAD);
		ASC->CancelAbilities(&CancelTags);

		// 若为监听服务器房主（Host），直接停止本地旧 1P 动画
		if (HumanChar->IsLocallyControlled())
		{
			if (UAnimInstance* AnimInst1P = HumanChar->Mesh1P ? HumanChar->Mesh1P->GetAnimInstance() : nullptr)
			{
				AnimInst1P->Montage_Stop(0.f);
			}
		}

		CombatComp->CurEquipmentSlot = EEquipmentSlot::None;
	}

	// 3. 给予新装备入库
	CombatComp->GiveEquipment(NewEquipment);

	// 4. 若替换的是当前手持槽位，触发切枪 GA；否则仅通知客户端播放拾取音效
	if (bIsReplacingCurrent)
	{
		FGameplayEventData SwapPayload;
		SwapPayload.EventMagnitude = static_cast<float>(TargetSlot);
		ASC->HandleGameplayEvent(TAG_EVENT_EQUIPMENT_SWAP, &SwapPayload);
	}
	else
	{
		CombatComp->ClientPlayEquipSound();
	}
}

void ULoadoutComponent::TrySwitchLoadout()
{
	if (HumanChar->CombatComp == nullptr) return;

	if (bCanSwitchLoadout)
	{
		ApplyLoadout();
	}
	else
	{
		NOTIFY(HumanChar, Colors::White, LOCTEXT("LoadoutApplyTip", "Loadout will apply in the next respawn"));
	}
}

#undef LOCTEXT_NAMESPACE
