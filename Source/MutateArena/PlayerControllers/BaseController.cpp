#include "BaseController.h"

#include "CommonInputSubsystem.h"
#include "CommonInputTypeEnum.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Input/CommonUIInputTypes.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/PlayerSubsystem.h"
#include "MutateArena/UI/GameLayout.h"
#include "MutateArena/UI/HUD/Mutation/MutationContainer.h"
#include "MutateArena/UI/HUD/Melee/MeleeContainer.h"
#include "MutateArena/UI/HUD/TeamDeadMatch/TeamDeadMatchContainer.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "GameFramework/PlayerState.h"
#include "MutateArena/Abilities/MAAbilitySystemComponent.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/Characters/Data/InputAsset.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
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

		AddGameLayout();
		
		LastActiveTime = GetWorld()->GetTimeSeconds();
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
			
			EIC->BindAction(AssetSubsystem->InputAsset->ScoreboardAction, ETriggerEvent::Triggered, this, &ThisClass::ScoreboardButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->ScoreboardAction, ETriggerEvent::Completed, this, &ThisClass::ScoreboardButtonReleased);
			
			EIC->BindAction(AssetSubsystem->InputAsset->PauseMenuAction, ETriggerEvent::Triggered, this, &ThisClass::PauseMenuButtonPressed);
#if !UE_BUILD_SHIPPING
			EIC->BindAction(AssetSubsystem->InputAsset->DebugMenuAction, ETriggerEvent::Triggered, this, &ThisClass::DebugMenuButtonPressed);
#endif

			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuAction, ETriggerEvent::Completed, this, &ThisClass::RadialMenuButtonReleased);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuSwitchAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuSwitchButtonPressed);
			EIC->BindAction(AssetSubsystem->InputAsset->RadialMenuSelectAction, ETriggerEvent::Triggered, this, &ThisClass::RadialMenuSelect);

			EIC->BindAction(AssetSubsystem->InputAsset->TextChatAction, ETriggerEvent::Triggered, this, &ThisClass::TextChat);
		}
	}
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

void ABaseController::TextChat(const FInputActionValue& Value)
{
	if (UCommonInputSubsystem* CommonInputSubsystem = UCommonInputSubsystem::Get(GetWorld()->GetFirstLocalPlayerFromController()))
	{
		if (CommonInputSubsystem->GetCurrentInputType() != ECommonInputType::MouseAndKeyboard)
		{
			return; // TODO 手柄
		}
	}

	FocusUI();

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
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

void ABaseController::FocusGame()
{
	if (UCommonUIActionRouterBase* ActionRouter = ULocalPlayer::GetSubsystem<UCommonUIActionRouterBase>(GetLocalPlayer()))
	{
		// 行内聊天等常驻非栈控件关闭时，通过 ActionRouter 恢复游戏输入并永久捕获鼠标，避免原生 SetInputMode 与 CommonUI 状态冲突
		ActionRouter->SetActiveUIInputConfig(FUIInputConfig(
			ECommonInputMode::Game,
			EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown,
			EMouseLockMode::LockOnCapture
		));
	}
}

void ABaseController::FocusUI()
{
	if (UCommonUIActionRouterBase* ActionRouter = ULocalPlayer::GetSubsystem<UCommonUIActionRouterBase>(GetLocalPlayer()))
	{
		// 行内聊天等常驻非栈控件激活时，通过 ActionRouter 临时切到菜单输入并释放鼠标捕获、显示光标
		ActionRouter->SetActiveUIInputConfig(FUIInputConfig(
			ECommonInputMode::Menu,
			EMouseCaptureMode::NoCapture,
			EMouseLockMode::DoNotLock,
			false
		));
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
		UISubsystem->OnViewTargetChange.Broadcast(NewViewTarget);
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

void ABaseController::ServerSendMsg_Implementation(EMsgType MsgType, ETeam Team, const FString& PlayerName, const FString& Msg)
{
	if (BaseGameState == nullptr) BaseGameState = GetWorld()->GetGameState<ABaseGameState>();
	if (BaseGameState)
	{
		BaseGameState->MulticastSendMsg(MsgType, Team, PlayerName, Msg);
	}
}

void ABaseController::GiveEquipment(FString EquipmentName)
{
	UE_LOG(LogTemp, Warning, TEXT("GiveEquipment %s"), *EquipmentName);
}

#undef LOCTEXT_NAMESPACE
