#include "SpectatorCharacter.h"

#include "BaseCharacter.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Camera/PlayerCameraManager.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "Data/InputAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"
#include "MutateArena/GameStates/BaseGameState.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/Storage/SaveGameSetting.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"

ASpectatorCharacter::ASpectatorCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 禁用 ADefaultPawn 旧版默认轴绑定，统一由 Enhanced Input 接管移动与视角
	bAddDefaultMovementBindings = false;
}

void ASpectatorCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BaseController)
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(BaseController->GetLocalPlayer()))
		{
			UISubsystem->OnViewTargetChange.RemoveAll(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ASpectatorCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BaseController)
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(BaseController->GetLocalPlayer()))
		{
			UISubsystem->OnViewTargetChange.RemoveAll(this);
			UISubsystem->OnViewTargetChange.AddUObject(this, &ThisClass::OnViewTargetChange);
		}
	}

	if (AssetSubsystem == nullptr) AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr) return;
	
	UInputAsset* InputAsset = AssetSubsystem->InputAsset;
	if (!InputAsset) return;
	
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			// 被刀死切观战时前序角色未销毁不会触发 OnUnPossess，在此统一清理残余映射
			Subsystem->RemoveMappingContext(InputAsset->BaseMappingContext);
			Subsystem->RemoveMappingContext(InputAsset->HumanMappingContext);
			Subsystem->RemoveMappingContext(InputAsset->MutantMappingContext);
			Subsystem->RemoveMappingContext(InputAsset->RadialMenuMappingContext);

			Subsystem->AddMappingContext(InputAsset->BaseMappingContext, 10);
			Subsystem->AddMappingContext(InputAsset->SpectatorMappingContext, 20);
		}
	}

	if (UEnhancedInputComponent* EIC = CastChecked<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(InputAsset->MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Move);
		EIC->BindAction(InputAsset->JumpAction, ETriggerEvent::Triggered, this, &ThisClass::MoveUp);
		EIC->BindAction(InputAsset->CrouchAction, ETriggerEvent::Triggered, this, &ThisClass::MoveDown);
		EIC->BindAction(InputAsset->LookMouseAction, ETriggerEvent::Triggered, this, &ThisClass::LookMouse);
		EIC->BindAction(InputAsset->LookStickAction, ETriggerEvent::Triggered, this, &ThisClass::LookStick);
		
		EIC->BindAction(InputAsset->SwitchPerspectiveAction, ETriggerEvent::Triggered, this, &ThisClass::SwitchPerspective);
		EIC->BindAction(InputAsset->ViewNextAction, ETriggerEvent::Triggered, this, &ThisClass::ViewNextPlayer);
		EIC->BindAction(InputAsset->ViewPrevAction, ETriggerEvent::Triggered, this, &ThisClass::ViewPrevPlayer);
	}
}

void ASpectatorCharacter::SwitchPerspective(const FInputActionValue& Value)
{
	// 游戏未开始无法切到玩家视角
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState && BaseGameState->GetMatchState() == MatchState::WaitingToStart)
	{
		return;
	}

	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (!BaseController) return;

	ABaseCharacter* TargetChar = Cast<ABaseCharacter>(BaseController->GetViewTarget());

	// 循环顺序：第一人称 -> 第三人称 -> 自由视角 -> 第一人称
	if (!TargetChar)
	{
		DesiredPlayerPerspective = EPerspectiveType::FirstPerson;
		BaseController->ServerViewNextPlayer();
	}
	else if (PerspectiveType == EPerspectiveType::FirstPerson)
	{
		PerspectiveType = EPerspectiveType::ThirdPerson;
		DesiredPlayerPerspective = EPerspectiveType::ThirdPerson;
		AlignThirdPersonRotation(TargetChar);
		TargetChar->RefreshFirstPersonViewMode();
	}
	else
	{
		// 切回自由视角时不在本地提前改写 PerspectiveType，交由 OnViewTargetChange 在确认切换后统一同步位置与状态
		BaseController->ServerViewSelf();
	}
}

void ASpectatorCharacter::ViewPrevPlayer(const FInputActionValue& Value)
{
	// 游戏未开始无法切换玩家
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState && BaseGameState->GetMatchState() == MatchState::WaitingToStart)
	{
		return;
	}

	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BaseController)
	{
		// 第三人称观战下切换玩家保持第三人称；自由视角切玩家默认进入第一人称
		DesiredPlayerPerspective = (PerspectiveType == EPerspectiveType::ThirdPerson) ? EPerspectiveType::ThirdPerson : EPerspectiveType::FirstPerson;
		BaseController->ServerViewPrevPlayer();
	}
}

void ASpectatorCharacter::ViewNextPlayer(const FInputActionValue& Value)
{
	// 游戏未开始无法切换玩家
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState && BaseGameState->GetMatchState() == MatchState::WaitingToStart)
	{
		return;
	}

	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (BaseController)
	{
		// 第三人称观战下切换玩家保持第三人称；自由视角切玩家默认进入第一人称
		DesiredPlayerPerspective = (PerspectiveType == EPerspectiveType::ThirdPerson) ? EPerspectiveType::ThirdPerson : EPerspectiveType::FirstPerson;
		BaseController->ServerViewNextPlayer();
	}
}

void ASpectatorCharacter::OnViewTargetChange(AActor* NewViewTarget)
{
	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);

	if (NewViewTarget == nullptr || NewViewTarget == this || NewViewTarget == BaseController)
	{
		if (PerspectiveType != EPerspectiveType::Free && BaseController && BaseController->PlayerCameraManager)
		{
			SetActorLocation(BaseController->PlayerCameraManager->GetCameraLocation());
			BaseController->SetControlRotation(BaseController->PlayerCameraManager->GetCameraRotation());
		}

		PerspectiveType = EPerspectiveType::Free;
		return;
	}

	if (ABaseCharacter* TargetChar = Cast<ABaseCharacter>(NewViewTarget))
	{
		PerspectiveType = (DesiredPlayerPerspective == EPerspectiveType::ThirdPerson) ? EPerspectiveType::ThirdPerson : EPerspectiveType::FirstPerson;

		if (PerspectiveType == EPerspectiveType::ThirdPerson)
		{
			AlignThirdPersonRotation(TargetChar);
		}

		TargetChar->RefreshFirstPersonViewMode();
	}
}

void ASpectatorCharacter::AlignThirdPersonRotation(AActor* TargetActor)
{
	if (!TargetActor) return;
	if (BaseController == nullptr) BaseController = Cast<ABaseController>(Controller);
	if (!BaseController) return;

	FRotator TargetRot = TargetActor->GetActorRotation();
	TargetRot.Pitch = FMath::Clamp(ThirdPersonDefaultPitch, ThirdPersonMinPitch, ThirdPersonMaxPitch);
	TargetRot.Roll = 0.f;
	BaseController->SetControlRotation(TargetRot);
}

void ASpectatorCharacter::Move(const FInputActionValue& Value)
{
	if (PerspectiveType != EPerspectiveType::Free) return;

	const FVector2D AxisVector = Value.Get<FVector2D>();
	MoveForward(AxisVector.Y);
	MoveRight(AxisVector.X);
}

void ASpectatorCharacter::MoveUp(const FInputActionValue& Value)
{
	if (PerspectiveType != EPerspectiveType::Free) return;

	MoveUp_World(1.f);
}

void ASpectatorCharacter::MoveDown(const FInputActionValue& Value)
{
	if (PerspectiveType != EPerspectiveType::Free) return;

	MoveUp_World(-1.f);
}

void ASpectatorCharacter::LookMouse(const FInputActionValue& Value)
{
	if (PerspectiveType == EPerspectiveType::FirstPerson) return;

	FVector2D AxisVector = Value.Get<FVector2D>();
	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	AddControllerYawInput(AxisVector.X * StorageSubsystem->CacheSetting->MouseSensitivity);
	AddControllerPitchInput(AxisVector.Y * StorageSubsystem->CacheSetting->MouseSensitivity);
}

void ASpectatorCharacter::LookStick(const FInputActionValue& Value)
{
	if (PerspectiveType == EPerspectiveType::FirstPerson) return;

	FVector2D AxisVector = Value.Get<FVector2D>();
	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	AddControllerYawInput(AxisVector.X * StorageSubsystem->CacheSetting->ControllerSensitivity);
	AddControllerPitchInput(AxisVector.Y * StorageSubsystem->CacheSetting->ControllerSensitivity);
}
