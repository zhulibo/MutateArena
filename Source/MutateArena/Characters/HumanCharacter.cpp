#include "HumanCharacter.h"

#include "CommonInputTypeEnum.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "TimerManager.h"
#include "Components/AutoHostComponent.h"
#include "MutateArena/Equipments/Data/EquipmentType.h"
#include "Components/CombatComponent.h"
#include "Components/LoadoutComponent.h"
#include "MutateArena/Equipments/Weapon.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/DevSetting.h"
#include "Components/CapsuleComponent.h"
#include "Components/CrosshairComponent.h"
#include "Components/RecoilComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/CharacterAsset.h"
#include "Data/CharacterType.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Data/InputAsset.h"
#include "Engine/GameInstance.h"
#include "MutateArena/Abilities/AttributeSetBase.h"
#include "MutateArena/Abilities/Humans/GE_HumanImmune.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/GameplayTags.h"
#include "Net/UnrealNetwork.h"
#include "MutateArena/Abilities/GameplayAbilityBase.h"
#include "MutateArena/Equipments/Data/EquipmentAsset.h"
#include "GroomComponent.h"
#include "MutateArena/Equipments/Equipment.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"

#define LOCTEXT_NAMESPACE "AHumanCharacter"

AHumanCharacter::AHumanCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	Tags.Add(ActorTags::HumanCharacter);

	BloodColor = Colors::Red;
	HurtDamageRange = FVector2D(40.f, 100.f);
	MeleeHurtDamageRange = FVector2D(40.f, 400.f);

	CombatComp = CreateDefaultSubobject<UCombatComponent>(TEXT("CombatComponent"));
	LoadoutComp = CreateDefaultSubobject<ULoadoutComponent>(TEXT("LoadoutComponent"));
	RecoilComp = CreateDefaultSubobject<URecoilComponent>(TEXT("RecoilComponent"));
	CrosshairComp = CreateDefaultSubobject<UCrosshairComponent>(TEXT("CrosshairComponent"));
}

void AHumanCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ThisClass, HumanName, COND_InitialOnly);
}

void AHumanCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 组件是直接从 MetaHuman 中复制过来的，未在构造函数中创建，通过名字查找到对应组件
	TArray<USkeletalMeshComponent*> SkeletalMeshes;
	GetComponents<USkeletalMeshComponent>(SkeletalMeshes);
	for (USkeletalMeshComponent* SkelMesh : SkeletalMeshes)
	{
		if (SkelMesh->GetName().Equals(TEXT("Body")))
		{
			BodyMesh = SkelMesh;
		}
		else if (SkelMesh->GetName().Equals(TEXT("Face")))
		{
			FaceMesh = SkelMesh;
		}
	}

	TArray<UGroomComponent*> AllGrooms;
	GetComponents<UGroomComponent>(AllGrooms);
	for (UGroomComponent* Groom : AllGrooms)
	{
		Groom->bCastHiddenShadow = true;
		Groom->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);

		const FString GroomName = Groom->GetName();
		if (GroomName.Equals(TEXT("Beard")))
		{
			BeardComp = Groom;
		}
		else if (GroomName.Equals(TEXT("Eyebrows")))
		{
			EyebrowsComp = Groom;
		}
		else if (GroomName.Equals(TEXT("Eyelashes")))
		{
			EyelashesComp = Groom;
		}
		else if (GroomName.Equals(TEXT("Fuzz")))
		{
			FuzzComp = Groom;
		}
		else if (GroomName.Equals(TEXT("Hair")))
		{
			HairComp = Groom;
		}
		else if (GroomName.Equals(TEXT("Mustache")))
		{
			MustacheComp = Groom;
		}
	}
}

void AHumanCharacter::BeginPlay()
{
	check(BodyMesh); check(FaceMesh); check(BeardComp); check(EyebrowsComp); check(EyelashesComp); check(FuzzComp); check(HairComp); check(MustacheComp);

	// BodyMesh 的物理资产已包含头部，FaceMesh 不用设置碰撞
	FaceMesh->bCastHiddenShadow = true;

	Super::BeginPlay();

	GetHumanAsset();
}

const UHumanAsset* AHumanCharacter::GetHumanAsset()
{
	if (HumanAsset == nullptr)
	{
		if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
		check(AssetSubsystem);
		HumanAsset = AssetSubsystem->GetHumanAssetByName(HumanName);
		check(HumanAsset);
	}
	return HumanAsset;
}

const UCharacterAsset* AHumanCharacter::GetCharacterAsset()
{
	return GetHumanAsset();
}

bool AHumanCharacter::IsAimingDownSights() const
{
	return CombatComp && CombatComp->bIsAiming;
}

void AHumanCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr) return;
	
	UInputAsset* InputAsset = AssetSubsystem->InputAsset;
	if (!InputAsset) return;
	
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(InputAsset->HumanMappingContext, 200);
		}
	}

	if (UEnhancedInputComponent* EIC = CastChecked<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(InputAsset->MoveAction, ETriggerEvent::Triggered, AutoHostComp, &UAutoHostComponent::UpdateActiveTime);
		EIC->BindAction(InputAsset->LookMouseAction, ETriggerEvent::Triggered, AutoHostComp, &UAutoHostComponent::UpdateActiveTime);
		EIC->BindAction(InputAsset->LookStickAction, ETriggerEvent::Triggered, AutoHostComp, &UAutoHostComponent::UpdateActiveTime);
		EIC->BindAction(InputAsset->FireAction, ETriggerEvent::Started, AutoHostComp, &UAutoHostComponent::UpdateActiveTime);

		EIC->BindAction(InputAsset->AimAction, ETriggerEvent::Started, this, &ThisClass::AimButtonPressed);
		EIC->BindAction(InputAsset->AimAction, ETriggerEvent::Completed, this, &ThisClass::AimButtonReleased);
		EIC->BindAction(InputAsset->FireAction, ETriggerEvent::Started, this, &ThisClass::FireButtonPressed);
		EIC->BindAction(InputAsset->FireAction, ETriggerEvent::Completed, this, &ThisClass::FireButtonReleased);
		EIC->BindAction(InputAsset->ReloadAction, ETriggerEvent::Triggered, this, &ThisClass::ReloadButtonPressed);
		EIC->BindAction(InputAsset->DropAction, ETriggerEvent::Triggered, this, &ThisClass::DropButtonPressed);

		EIC->BindAction(InputAsset->SwapSlot1EquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SendSwapEquipmentEvent, EEquipmentSlot::Slot1);
		EIC->BindAction(InputAsset->SwapSlot2EquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SendSwapEquipmentEvent, EEquipmentSlot::Slot2);
		EIC->BindAction(InputAsset->SwapSlot3EquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SendSwapEquipmentEvent, EEquipmentSlot::Slot3);
		EIC->BindAction(InputAsset->SwapSlot4EquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SendSwapEquipmentEvent, EEquipmentSlot::Slot4);
		EIC->BindAction(InputAsset->SwapLastSlotEquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SwapLastSlotEquipmentButtonPressed);
		EIC->BindAction(InputAsset->SwapBetweenSlot1Slot2EquipmentAction, ETriggerEvent::Triggered, this, &ThisClass::SwapBetweenSlot1Slot2EquipmentButtonPressed);
	}
}

void AHumanCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
}

void AHumanCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem && AssetSubsystem->CharacterCommonAsset && ASC)
	{
		for (TSubclassOf<UGameplayAbility> AbilityClass : AssetSubsystem->CharacterCommonAsset->HumanDefaultAbilities)
		{
			FGameplayAbilitySpec AbilitySpec(AbilityClass, 1, INDEX_NONE, this);
			ASC->GiveAbility(AbilitySpec);
		}
	}
}

void AHumanCharacter::SetFirstPersonViewMode(bool bFirstPerson)
{
	Super::SetFirstPersonViewMode(bFirstPerson);

	// 切换 MetaHuman 面部与毛发组件显隐（BodyMesh 已由基类通过 GetMesh3P() 处理）
	FaceMesh->SetVisibility(!bFirstPerson);
	BeardComp->SetVisibility(!bFirstPerson);
	EyebrowsComp->SetVisibility(!bFirstPerson);
	EyelashesComp->SetVisibility(!bFirstPerson);
	FuzzComp->SetVisibility(!bFirstPerson);
	HairComp->SetVisibility(!bFirstPerson);
	MustacheComp->SetVisibility(!bFirstPerson);

	// 自动刷新当前角色身上挂载的所有武器（AEquipment）的 1P/3P 显隐与阴影状态
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	for (AActor* Actor : AttachedActors)
	{
		if (AEquipment* Equipment = Cast<AEquipment>(Actor))
		{
			Equipment->UpdateViewMode();
		}
	}

	if (!bFirstPerson && CombatComp)
	{
		CombatComp->OnEndFirstPersonView();
	}
}

void AHumanCharacter::OnLookInput(float YawInput, float PitchInput)
{
	if (RecoilComp)
	{
		RecoilComp->OnControllerLookInput(YawInput, PitchInput);
	}
}

void AHumanCharacter::InitAbilityActorInfo()
{
	Super::InitAbilityActorInfo();

	// GAS 的 InitAbilityActorInfo 默认会绑定 ACharacter::GetMesh()，而人类第三人称 MetaHuman 身体网格体和动画蓝图挂在子组件 BodyMesh 上，
	// 因此需要手动将 AbilityActorInfo 的骨骼网格体与动画实例重定向到 BodyMesh，确保 PlayMontageAndWait 等任务能找到正确的 AnimInstance。
	if (ASC && BodyMesh && ASC->AbilityActorInfo.IsValid())
	{
		ASC->AbilityActorInfo->SkeletalMeshComponent = BodyMesh;
		ASC->AbilityActorInfo->AnimInstance = BodyMesh->GetAnimInstance();
	}
}

void AHumanCharacter::OnASCInit()
{
	Super::OnASCInit();

	if (ASC && AttributeSetBase)
	{
		ASC->RegisterGameplayTagEvent(TAG_STATE_COMBAT_SWAPPING, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::OnCombatStateTagChanged);
		ASC->RegisterGameplayTagEvent(TAG_STATE_COMBAT_RELOADING, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::OnCombatStateTagChanged);
		// 瞄准移速与镜头 FOV 已由 UGA_Equipment_Aim 在 ActivateAbility/EndAbility 中直接驱动，
		// 不监听 TAG_STATE_COMBAT_AIMING，防止服务端延迟同步的 MinimalReplicatedTags 覆盖客户端本地取消瞄准状态。

		auto& ImmuneDelegate = ASC->RegisterGameplayTagEvent(TAG_STATE_HUMAN_IMMUNE, EGameplayTagEventType::NewOrRemoved);
		if (!ImmuneDelegate.IsBoundToObject(this))
		{
			ImmuneDelegate.AddUObject(this, &ThisClass::OnImmuneTagChanged);
		}
		if (IsImmune())
		{
			OnImmuneTagChanged(TAG_STATE_HUMAN_IMMUNE, 1);
		}
	}
}

void AHumanCharacter::OnCombatStateTagChanged(FGameplayTag GameplayTag, int32 NewCount)
{
	UpdateMaxWalkSpeed();

	// 换弹或切枪动作结束时，若本地玩家仍按住瞄准键且手持主副武器，自动激活瞄准（支持预瞄与切枪持续按住右键开镜）
	if (NewCount == 0 && IsLocallyControlled() && bIsAimButtonDown && !bIsDead && CombatComp && CombatComp->GetCurWeapon() && !CombatComp->bIsAiming && ASC)
	{
		if (!ASC->HasMatchingGameplayTag(TAG_STATE_COMBAT_SWAPPING) && !ASC->HasMatchingGameplayTag(TAG_STATE_COMBAT_RELOADING))
		{
			FScopedPredictionWindow PredictionWindow(ASC, !HasAuthority());
			ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(TAG_ABILITY_EQUIPMENT_AIM));
		}
	}
}

void AHumanCharacter::UpdateMaxWalkSpeed()
{
	Super::UpdateMaxWalkSpeed();

	if (AEquipment* CurEquipment = CombatComp ? CombatComp->GetCurEquipment() : nullptr)
	{
		const UEquipmentAsset* EquipAsset = CurEquipment->GetEquipmentAsset();
		const bool bAimingSlow = CombatComp->IsAimingMoveSlowActive();
		const float Mul = bAimingSlow ? EquipAsset->GetAimingWalkSpeedMul() : EquipAsset->GetWalkSpeedMul();
		GetCharacterMovement()->MaxWalkSpeed *= Mul;
		GetCharacterMovement()->MaxWalkSpeedCrouched *= Mul;
	}
}

void AHumanCharacter::OnLocallyControllerReady()
{
	Super::OnLocallyControllerReady();

	LoadoutComp->ApplyLoadout();
}

void AHumanCharacter::AimButtonPressed(const FInputActionValue& Value)
{
	if (CombatComp == nullptr || !ASC) return;

	bIsAimButtonDown = true;

	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());

	if (CombatComp->GetCurWeapon())
	{
		ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(TAG_ABILITY_EQUIPMENT_AIM));
	}
	else if (CombatComp->CurEquipmentSlot == EEquipmentSlot::Slot3)
	{
		// 需传参用 HandleGameplayEvent， GA 中需配置 AbilityTriggers Tag
		FGameplayEventData Payload;
		Payload.EventMagnitude = 2.f; // 重击
		if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
		if (BasePlayerState && BasePlayerState->InputType == ECommonInputType::Gamepad)
		{
			Payload.EventMagnitude = 1.f; // 手柄瞄准键绑的是轻击
		}
		ASC->HandleGameplayEvent(TAG_EVENT_MELEE_ATTACK, &Payload);
	}
}

void AHumanCharacter::AimButtonReleased(const FInputActionValue& Value)
{
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::PIE)
	{
		if (GetDefault<UDevSetting>()->bIsAdjustEquipmentSocketTransform) return;
	}
#endif

	bIsAimButtonDown = false;

	if (!CombatComp || !ASC) return;

	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());

	// 无条件取消瞄准 GA，防止按住右键期间切刀/切雷/丢枪再松键导致 UGA_Equipment_Aim 悬空残留
	FGameplayTagContainer CancelTags(TAG_ABILITY_EQUIPMENT_AIM);
	ASC->CancelAbilities(&CancelTags);

	if (CombatComp->GetCurMelee())
	{
		FGameplayEventData Payload;
		ASC->HandleGameplayEvent(TAG_EVENT_MELEE_RELEASED, &Payload);
	}
}

void AHumanCharacter::FireButtonPressed(const FInputActionValue& Value)
{
	if (!ASC) return;

	LoadoutComp->bCanSwitchLoadout = false;

	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());

	switch (CombatComp->CurEquipmentSlot)
	{
	case EEquipmentSlot::Slot1:
	case EEquipmentSlot::Slot2:
		ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(TAG_ABILITY_WEAPON_FIRE));
		break;
	case EEquipmentSlot::Slot3:
		{
			// 需传参用 HandleGameplayEvent， GA 中需配置 AbilityTriggers Tag
			FGameplayEventData Payload;
			Payload.EventMagnitude = 1.f; // 轻击
			if (BasePlayerState == nullptr) BasePlayerState = GetPlayerState<ABasePlayerState>();
			if (BasePlayerState && BasePlayerState->InputType == ECommonInputType::Gamepad)
			{
				Payload.EventMagnitude = 2.f; // 手柄开火键绑的是轻击
			}
			ASC->HandleGameplayEvent(TAG_EVENT_MELEE_ATTACK, &Payload);
		}
		break;
	case EEquipmentSlot::Slot4:
		ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(TAG_ABILITY_THROWABLE_THROW));
		break;
	}
}

void AHumanCharacter::FireButtonReleased(const FInputActionValue& Value)
{
	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());

	switch (CombatComp->CurEquipmentSlot)
	{
	case EEquipmentSlot::Slot1:
	case EEquipmentSlot::Slot2:
		{
			FGameplayTagContainer AbilityTags;
			AbilityTags.AddTag(TAG_ABILITY_WEAPON_FIRE);
			ASC->CancelAbilities(&AbilityTags);
		}
		break;
	case EEquipmentSlot::Slot3:
		{
			FGameplayEventData Payload;
			ASC->HandleGameplayEvent(TAG_EVENT_MELEE_RELEASED, &Payload);
		}
		break;
	}
}

void AHumanCharacter::ReloadButtonPressed(const FInputActionValue& Value)
{
	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());
	ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(TAG_ABILITY_WEAPON_RELOAD));
}

void AHumanCharacter::DropButtonPressed(const FInputActionValue& Value)
{
	if (!CombatComp || !CombatComp->GetCurWeapon()) return; // 只有主副武器可以丢弃

	FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());
	FGameplayEventData Payload;
	Payload.EventMagnitude = static_cast<float>(CombatComp->CurEquipmentSlot);
	ASC->HandleGameplayEvent(TAG_EVENT_EQUIPMENT_DROP, &Payload);

	LoadoutComp->bCanSwitchLoadout = false;
}

void AHumanCharacter::SwapLastSlotEquipmentButtonPressed(const FInputActionValue& Value)
{
	if (!CombatComp) return;
	
	SendSwapEquipmentEvent(CombatComp->LastEquipmentSlot);
}

void AHumanCharacter::SwapBetweenSlot1Slot2EquipmentButtonPressed(const FInputActionValue& Value)
{
	if (!CombatComp) return;

	AWeapon* Slot1Weapon = Cast<AWeapon>(CombatComp->GetEquipmentBySlot(EEquipmentSlot::Slot1));
	EEquipmentSlot TargetSlot = EEquipmentSlot::Slot1;

	if (CombatComp->CurEquipmentSlot == EEquipmentSlot::Slot1 || !Slot1Weapon || Slot1Weapon->IsEmpty())
	{
		TargetSlot = EEquipmentSlot::Slot2;
	}

	SendSwapEquipmentEvent(TargetSlot);
}

void AHumanCharacter::SendSwapEquipmentEvent(EEquipmentSlot TargetEquipmentSlot)
{
	if (!CombatComp) return;
	if (TargetEquipmentSlot == EEquipmentSlot::None || CombatComp->CurEquipmentSlot == TargetEquipmentSlot) return;
	if (!CombatComp->HasEquipmentInSlot(TargetEquipmentSlot)) return;

	if (ASC)
	{
		FScopedPredictionWindow PredictionWindow(ASC, IsLocallyControlled() && !HasAuthority());
		FGameplayEventData Payload;
		Payload.EventMagnitude = static_cast<float>(TargetEquipmentSlot);
		ASC->HandleGameplayEvent(TAG_EVENT_EQUIPMENT_SWAP, &Payload);
	}
}

void AHumanCharacter::OnDead()
{
	Super::OnDead();

	bIsAimButtonDown = false;
	if (RecoilComp)
	{
		RecoilComp->ResetRecoil();
	}

	if (CombatComp)
	{
		// 所有端立即收起隐藏非主武器，防止客户端在等待销毁网络包到达前调用 SetFirstPersonViewMode(false) 导致手枪/刀在尸体手上闪现穿帮
		for (EEquipmentSlot Slot : { EEquipmentSlot::Slot2, EEquipmentSlot::Slot3, EEquipmentSlot::Slot4 })
		{
			if (AEquipment* Equip = CombatComp->GetEquipmentBySlot(Slot))
			{
				Equip->SetState(EEquipmentState::Holstered);
			}
		}
		
		// 直接在服务端丢弃主武器不走GA
		if (HasAuthority())
		{
			if (AEquipment* Slot1Equip = CombatComp->GetEquipmentBySlot(EEquipmentSlot::Slot1))
			{
				Slot1Equip->ClearAbilities(ASC);
				Slot1Equip->Drop();
				CombatComp->Slot1Equipment = nullptr; // 置空主武器槽位指针，断开与地面掉落武器的关联
			}
			
			CombatComp->ServerDestroyEquipments_Implementation(false);
		}
	}

	BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyMesh->SetSimulatePhysics(true);
	BodyMesh->SetEnableGravity(true);
	// MetaHuman 物理资产默认开启了关节角度与速度阻尼马达，切到 Ragdoll 配置并关闭速度阻尼以彻底释放手腕与四肢
	BodyMesh->SetConstraintProfileForAll(TEXT("Ragdoll"));
	BodyMesh->SetAllMotorsAngularVelocityDrive(false, false);
	ApplyDeathImpulse();
	
	SetFirstPersonViewMode(false);
}

bool AHumanCharacter::IsImmune() const
{
	return ASC && ASC->HasMatchingGameplayTag(TAG_STATE_HUMAN_IMMUNE);
}

void AHumanCharacter::BecomeImmune()
{
	if (!HasAuthority() || !ASC || IsImmune()) return;

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(this);
	FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(UGE_HumanImmune::StaticClass(), 1.f, Context);
	if (SpecHandle.IsValid())
	{
		ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}
}

void AHumanCharacter::OnImmuneTagChanged(const FGameplayTag GameplayTag, int32 NewCount)
{
	if (NewCount > 0 && !bIsDead && IsLocallyControlled())
	{
		if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
		if (BaseController)
		{
			if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(BaseController->GetLocalPlayer()))
			{
				UISubsystem->OnBeImmune.Broadcast();
			}
		}
	}

	if (APlayerController* LocalPC = GetWorld()->GetFirstPlayerController())
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(LocalPC->GetLocalPlayer()))
		{
			UISubsystem->OnOverheadWidgetNeedUpdate.Broadcast();
		}
	}
}

#undef LOCTEXT_NAMESPACE
