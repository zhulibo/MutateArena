#include "BaseController.h"

#include "CommonInputSubsystem.h"
#include "CommonInputTypeEnum.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "HAL/PlatformTime.h"
#include "Input/CommonUIInputTypes.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/PlayerSubsystem.h"
#include "MutateArena/UI/GameLayout.h"
#include "MutateArena/UI/HUD/Mutation/MutationContainer.h"
#include "MutateArena/UI/HUD/Melee/MeleeContainer.h"
#include "MutateArena/UI/HUD/TeamDeadMatch/TeamDeadMatchContainer.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Components/AutoHostComponent.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/Characters/Data/InputAsset.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/GameModes/BaseMode.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/Storage/SaveGameSetting.h"
#include "MutateArena/System/Storage/StorageSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/TextChat/TextChatSubsystem.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

#define LOCTEXT_NAMESPACE "ABaseController"

void ABaseController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		HandleServerClientDeltaTime();
	
		if (UPlayerSubsystem* PlayerSubsystem = ULocalPlayer::GetSubsystem<UPlayerSubsystem>(GetLocalPlayer()))
		{
			PlayerSubsystem->AddNotifyLayout();
		}

		if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetLocalPlayer()))
		{
			CommonInputSubsystem->OnInputMethodChangedNative.AddUObject(this, &ThisClass::OnInputMethodChanged);
		}
		SyncLocalPlayerInfoToState();

		AddGameLayout();
		
		LastActiveTime = GetWorld()->GetTimeSeconds();
	}
}

void ABaseController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsLocalController())
	{
		if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetLocalPlayer()))
		{
			CommonInputSubsystem->OnInputMethodChangedNative.RemoveAll(this);
		}
		if (UTextChatSubsystem* TextChatSubsystem = ULocalPlayer::GetSubsystem<UTextChatSubsystem>(GetLocalPlayer()))
		{
			TextChatSubsystem->ResetContext(EChatContext::InGame);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ABaseController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (IsLocalController())
	{
		SyncLocalPlayerInfoToState();
	}
}

void ABaseController::SyncLocalPlayerInfoToState()
{
	ABasePlayerState* PS = GetPlayerState<ABasePlayerState>();
	if (PS == nullptr) return;

	const FString LocalPlatform = UGameplayStatics::GetPlatformName();
	PS->PlatformName = LocalPlatform;
	PS->ServerSetPlatformName(LocalPlatform);

	if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetLocalPlayer()))
	{
		const ECommonInputType CurrentInputType = CommonInputSubsystem->GetCurrentInputType();
		PS->InputType = CurrentInputType;
		PS->ServerSetInputType(CurrentInputType);
	}
}

void ABaseController::OnInputMethodChanged(ECommonInputType NewInputType)
{
	if (ABasePlayerState* PS = GetPlayerState<ABasePlayerState>())
	{
		PS->InputType = NewInputType;
		PS->ServerSetInputType(NewInputType);
	}
}

void ABaseController::SetupInputComponent()
{
	Super::SetupInputComponent();
	
	if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
	{
		if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
		{
			if (!AssetSubsystem->InputAsset) return;
			
			EIC->BindAction(AssetSubsystem->InputAsset->ScoreboardAction, ETriggerEvent::Started, this, &ThisClass::ScoreboardButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->ScoreboardAction, ETriggerEvent::Completed, this, &ThisClass::ScoreboardButtonReleased);
			EIC->BindAction(AssetSubsystem->InputAsset->ScoreboardAction, ETriggerEvent::Canceled, this, &ThisClass::ScoreboardButtonReleased);
			
			EIC->BindAction(AssetSubsystem->InputAsset->PauseMenuAction, ETriggerEvent::Triggered, this, &ThisClass::PauseMenuButtonPressed);
#if !UE_BUILD_SHIPPING
			EIC->BindAction(AssetSubsystem->InputAsset->DebugMenuAction, ETriggerEvent::Triggered, this, &ThisClass::DebugMenuButtonPressed);
#endif

			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuAction, ETriggerEvent::Completed, this, &ThisClass::RadialMenuButtonReleased);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuSwitchAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuSwitchButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuSelectAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuSelect);

			EIC->BindAction(AssetSubsystem->InputAsset->TextChatAction, ETriggerEvent::Triggered, this, &ThisClass::TextChat);
			EIC->BindAction(AssetSubsystem->InputAsset->LookMouseAction, ETriggerEvent::Triggered, this, &ThisClass::LookMouseWhenDead);
			EIC->BindAction(AssetSubsystem->InputAsset->LookStickAction, ETriggerEvent::Triggered, this, &ThisClass::LookStickWhenDead);
		}
	}
}

void ABaseController::LookMouseWhenDead(const FInputActionValue& Value)
{
	ABaseCharacter* DeadChar = Cast<ABaseCharacter>(GetPawn());
	if (!DeadChar || !DeadChar->CanManuallyOrbitDeathCamera()) return;

	const FVector2D AxisVector = Value.Get<FVector2D>();
	if (AxisVector.IsNearlyZero()) return;

	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	if (!StorageSubsystem || !StorageSubsystem->CacheSetting) return;

	DeadChar->NotifyDeathCameraManualControl();
	AddYawInput(AxisVector.X * StorageSubsystem->CacheSetting->MouseSensitivity);
	AddPitchInput(AxisVector.Y * StorageSubsystem->CacheSetting->MouseSensitivity);
}

void ABaseController::LookStickWhenDead(const FInputActionValue& Value)
{
	ABaseCharacter* DeadChar = Cast<ABaseCharacter>(GetPawn());
	if (!DeadChar || !DeadChar->CanManuallyOrbitDeathCamera()) return;

	const FVector2D AxisVector = Value.Get<FVector2D>();
	if (AxisVector.IsNearlyZero()) return;

	if (StorageSubsystem == nullptr) StorageSubsystem = GetGameInstance()->GetSubsystem<UStorageSubsystem>();
	if (!StorageSubsystem || !StorageSubsystem->CacheSetting) return;

	DeadChar->NotifyDeathCameraManualControl();
	AddYawInput(AxisVector.X * StorageSubsystem->CacheSetting->ControllerSensitivity);
	AddPitchInput(AxisVector.Y * StorageSubsystem->CacheSetting->ControllerSensitivity);
}

void ABaseController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsLocalController())
	{
		SetHUDTime();
	}
}

void ABaseController::OnUnPossess()
{
	UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr || AssetSubsystem->InputAsset == nullptr || AssetSubsystem->InputAsset == nullptr) return;

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->RemoveMappingContext(AssetSubsystem->InputAsset->BaseMappingContext);
		Subsystem->RemoveMappingContext(AssetSubsystem->InputAsset->SpectatorMappingContext);
		Subsystem->RemoveMappingContext(AssetSubsystem->InputAsset->HumanMappingContext);
		Subsystem->RemoveMappingContext(AssetSubsystem->InputAsset->MutantMappingContext);
		Subsystem->RemoveMappingContext(AssetSubsystem->InputAsset->RadialMenuMappingContext);
	}

	Super::OnUnPossess();
}
void ABaseController::ScoreboardButtonPressed(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowScoreboard.Broadcast(true);
	}
}

void ABaseController::ScoreboardButtonReleased(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowScoreboard.Broadcast(false);
	}
}

void ABaseController::PauseMenuButtonPressed(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowPauseMenu.Broadcast();
	}
}

void ABaseController::DebugMenuButtonPressed(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowDebugMenu.Broadcast();
	}
}

void ABaseController::RadialMenuButtonPressed(const FInputActionValue& Value)
{
	if (IsInState(NAME_Spectating)) return;

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowRadialMenu.Broadcast(true);
	}
}

void ABaseController::RadialMenuButtonReleased(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->ShowRadialMenu.Broadcast(false);
	}
}

void ABaseController::RadialMenuSwitchButtonPressed(const FInputActionValue& Value)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->SwitchRadialMenu.Broadcast();
	}
}

void ABaseController::RadialMenuSelect(const FInputActionValue& Value)
{
	FVector2D AxisVector = Value.Get<FVector2D>();
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->SelectRadialMenu.Broadcast(AxisVector.X, AxisVector.Y);
	}
}

// 呼出局内聊天输入（仅键鼠；有菜单或模态弹窗激活时拦截）
void ABaseController::TextChat(const FInputActionValue& Value)
{
	if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetLocalPlayer()))
	{
		if (CommonInputSubsystem->GetCurrentInputType() != ECommonInputType::MouseAndKeyboard)
		{
			return; // TODO 手柄
		}
	}

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		if (UCommonActivatableWidgetStack* MenuStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MENU))
		{
			if (MenuStack->GetActiveWidget() != nullptr)
			{
				return;
			}
		}
		if (UCommonActivatableWidgetStack* ModalStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MODAL))
		{
			if (ModalStack->GetActiveWidget() != nullptr)
			{
				return;
			}
		}

		UISubsystem->ShowRadialMenu.Broadcast(false);
		UISubsystem->ShowTextChat.Broadcast();
	}
}

void ABaseController::HandleServerClientDeltaTime()
{
	// 周期性获取ServerClientDeltaTime
	FTimerHandle TimerHandle;
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindWeakLambda(this, [this]() {
		RequestServerTime(GetWorld()->GetTimeSeconds());
	});
	GetWorldTimerManager().SetTimer(TimerHandle, TimerDelegate, 5.f, true, 0.f);
}

void ABaseController::RequestServerTime_Implementation(float ClientTime)
{
	ReturnServerTime(ClientTime, GetWorld()->GetTimeSeconds());
}

void ABaseController::ReturnServerTime_Implementation(float ClientTime, float ServerTime)
{
	float RoundTripNetworkDelay = GetWorld()->GetTimeSeconds() - ClientTime; // 往返网络延迟
	ServerClientDeltaTime = ServerTime - ClientTime - RoundTripNetworkDelay * 0.5f;

	bServerClientDeltaTimeHasInit = true;
}

float ABaseController::GetServerTime()
{
	if (HasAuthority())
	{
		return GetWorld()->GetTimeSeconds();
	}
	return GetWorld()->GetTimeSeconds() + ServerClientDeltaTime;
}

void ABaseController::AddGameLayout()
{
	if (UGameLayout* GameLayout = CreateWidget<UGameLayout>(this, GameLayoutClass))
	{
		GameLayout->AddToViewport();
		GameLayout->ActivateWidget();

		// 压入的 HUD 容器继承自 UActivatableWidgetBase（InputConfig = Game），激活后由 CommonUI 自动聚焦游戏输入，无需再手动调用 FocusGame()
		if (GetWorld()->GetGameState()->ActorHasTag(ActorTags::GameStateMutation))
		{
			GameLayout->GameStack->AddWidget(GameLayout->MutationContainerClass);
		}
		else if (GetWorld()->GetGameState()->ActorHasTag(ActorTags::GameStateMelee))
		{
			GameLayout->GameStack->AddWidget(GameLayout->MeleeContainerClass);
		}
		else if (GetWorld()->GetGameState()->ActorHasTag(ActorTags::GameStateTDM))
		{
			GameLayout->GameStack->AddWidget(GameLayout->TeamDeadMatchContainerClass);
		}
	}
}

void ABaseController::SetPlayerSpectate()
{
	if (HasAuthority())
	{
		if (ABasePlayerState* PS = GetPlayerState<ABasePlayerState>())
		{
			if (UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent())
			{
				ASC->ClearAllAbilities();
				ASC->RemoveActiveEffects(FGameplayEffectQuery());
			}
		}

		PlayerState->SetIsSpectator(true);
		ChangeState(NAME_Spectating);
		bPlayerIsWaiting = true;

		ClientGotoState(NAME_Spectating);
		ClientHUDStateChanged(EHUDState::Spectating);
	}
}

void ABaseController::SetPlayerPlay()
{
	if (HasAuthority())
	{
		PlayerState->SetIsSpectator(false);
		ChangeState(NAME_Playing);
		bPlayerIsWaiting = false;

		ClientGotoState(NAME_Playing);
		ClientHUDStateChanged(EHUDState::Playing);
	}
}

void ABaseController::SetPawn(APawn* InPawn)
{
	Super::SetPawn(InPawn);

	// if (IsInState(NAME_Spectating))
	// {
	// 	// TODO 服务端实现自动切到玩家视角不成功
	// 	ServerViewNextPlayer();
	// }
}

void ABaseController::OnRep_Pawn()
{
	Super::OnRep_Pawn();
	
	// if (IsInState(NAME_Spectating))
	// {
	// 	ServerViewNextPlayer();
	// }
}

void ABaseController::SetViewTarget(class AActor* NewViewTarget, FViewTargetTransitionParams TransitionParams)
{
	Super::SetViewTarget(NewViewTarget, TransitionParams);
	
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnViewTargetChange.Broadcast(GetViewTarget());
	}
}

void ABaseController::ClientHUDStateChanged_Implementation(EHUDState HUDState)
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnHUDStateChange.Broadcast(HUDState);
	}
}

void ABaseController::SetHUDWarmupCountdown(int32 CountdownTime)
{
	FString String = ULibraryCommon::GetFormatTime(CountdownTime);
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnAnnouncementChange.Broadcast(FText::Format(LOCTEXT("GameStart", "Game starts in {0}"), FText::FromString(String)), 2.f);
	}
}

void ABaseController::HandleMatchHasStarted()
{
}

void ABaseController::HandleMatchHasEnded()
{
	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnMatchEnd.Broadcast();
		
		UISubsystem->OnAnnouncementChange.Broadcast(LOCTEXT("GameOver", "Game over"), 10.f);
	}
}

void ABaseController::HandleLeavingMap()
{
	if (IsLocalController() && !HasAuthority())
	{
		UE_LOG(LogTemp, Warning, TEXT("HandleLeavingMap ------------------------------------------"));
		ClientTravel(MapPaths::Menu, ETravelType::TRAVEL_Absolute);
	}
}

// 同步刷新控制器活跃时间与角色 AFK 托管计时（兼容死亡/观战无 Pawn 状态）
void ABaseController::NotifyPlayerActive()
{
	if (UWorld* World = GetWorld())
	{
		LastActiveTime = World->GetTimeSeconds();
	}

	if (ABaseCharacter* BaseChar = Cast<ABaseCharacter>(GetPawn()))
	{
		if (BaseChar->AutoHostComp)
		{
			BaseChar->AutoHostComp->UpdateActiveTime();
		}
	}
}

// 局内文字聊天服务端入口：校验长度、频控与队内权限后交由 ABaseMode 分发
void ABaseController::ServerSendChatMsg_Implementation(EChatChannel Channel, const FString& Msg)
{
	const FString TrimmedMsg = Msg.TrimStartAndEnd();
	if (TrimmedMsg.IsEmpty() || TrimmedMsg.Len() > ChatRules::MaxMsgLength) return;

	if (ServerChatRateLimiter.CheckAndRecord(FPlatformTime::Seconds()) != EChatRateLimitResult::Allowed) return;

	ABasePlayerState* SenderPS = GetPlayerState<ABasePlayerState>();
	if (!SenderPS) return;

	if (Channel == EChatChannel::Team && SenderPS->Team == ETeam::NoTeam)
	{
		UE_LOG(LogTemp, Warning, TEXT("ServerSendChatMsg rejected: player '%s' attempted Team channel with NoTeam"), *SenderPS->GetPlayerName());
		return;
	}

	if (ABaseMode* AuthMode = GetWorld()->GetAuthGameMode<ABaseMode>())
	{
		AuthMode->BroadcastChatMessage(EMsgType::Msg, SenderPS, Channel, TrimmedMsg);
	}
}

// 局内无线电服务端入口：校验索引与冷却，有队发队内否则发全场
void ABaseController::ServerSendRadioMsg_Implementation(int32 RadioIndex)
{
	UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>();
	if (AssetSubsystem == nullptr || AssetSubsystem->CommonAsset == nullptr || !AssetSubsystem->CommonAsset->RadioTexts.IsValidIndex(RadioIndex))
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now - LastServerRadioTime < ChatRules::MinRadioIntervalSeconds) return;
	LastServerRadioTime = Now;

	ABasePlayerState* SenderPS = GetPlayerState<ABasePlayerState>();
	if (!SenderPS) return;

	const EChatChannel Channel = (SenderPS->Team != ETeam::NoTeam) ? EChatChannel::Team : EChatChannel::All;

	if (ABaseMode* AuthMode = GetWorld()->GetAuthGameMode<ABaseMode>())
	{
		AuthMode->BroadcastChatMessage(EMsgType::Radio, SenderPS, Channel, FString::FromInt(RadioIndex));
	}
}

// 局内消息统一客户端接收口
void ABaseController::ClientReceiveMsg_Implementation(const FChatMessage& Message)
{
	if (UTextChatSubsystem* TextChatSubsystem = ULocalPlayer::GetSubsystem<UTextChatSubsystem>(GetLocalPlayer()))
	{
		TextChatSubsystem->PushMessage(EChatContext::InGame, Message);
	}
}

void ABaseController::GiveEquipment(FString EquipmentName)
{
	UE_LOG(LogTemp, Warning, TEXT("GiveEquipment %s"), *EquipmentName);
}

#undef LOCTEXT_NAMESPACE
