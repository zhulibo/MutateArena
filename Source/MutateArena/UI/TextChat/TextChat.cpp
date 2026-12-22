#include "TextChat.h"

#include "ChatInputCapture.h"
#include "CommonHierarchicalScrollBox.h"
#include "CommonTextBlock.h"
#include "TimerManager.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/Assets/Data/CommonAsset.h"
#include "MutateArena/Characters/BaseCharacter.h"
#include "MutateArena/Characters/Components/AutoHostComponent.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "MutateArena/System/AssetSubsystem.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/UI/TextChat/MsgLineButton.h"
#include "MutateArena/Utils/LibraryCommon.h"
#include "MutateArena/Utils/LibraryNotify.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

#define LOCTEXT_NAMESPACE "UTextChat"

namespace
{
	constexpr int32 MaxMsgLength = 60;
	constexpr int32 MaxMsgCount = 50;
	constexpr double MinSendIntervalSeconds = 0.4;
	constexpr double SpamWindowSeconds = 5.0;
	constexpr int32 MaxMsgsPerWindow = 4;
	constexpr double SpamMuteDurationSeconds = 3.0;
	constexpr float FadeOutDelaySeconds = 10.f;
	constexpr float FadeOutDurationSeconds = 0.5f;
	constexpr float FadeOutTickInterval = 0.05f;
	int32 GLobbyMsgSeq = 0;
}

void UTextChat::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	EOSSubsystem = GetGameInstance()->GetSubsystem<UEOSSubsystem>();

	MsgEditableTextBox->OnTextChanged.AddUniqueDynamic(this, &ThisClass::OnMsgTextChanged);
	MsgEditableTextBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::OnMsgCommitted);

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowTextChat.AddUObject(this, &ThisClass::ShowTextChat);
		UISubsystem->OnReceiveMsg.AddUObject(this, &ThisClass::ShowMsg);
		UISubsystem->OnObfuscateSettingChanged.AddUObject(this, &ThisClass::RefreshAllMsgLines);
	}

	if (!IsInGameChat())
	{
		ChannelText->SetVisibility(ESlateVisibility::Collapsed);
	}
	UpdateChannelDisplay();
}

void UTextChat::NativeDestruct()
{
	ClearFadeTimers();

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		UISubsystem->ShowTextChat.RemoveAll(this);
		UISubsystem->OnReceiveMsg.RemoveAll(this);
		UISubsystem->OnObfuscateSettingChanged.RemoveAll(this);
	}

	Super::NativeDestruct();
}

bool UTextChat::IsInGameChat()
{
	if (BaseController == nullptr)
	{
		BaseController = Cast<ABaseController>(GetOwningPlayer());
	}
	return BaseController != nullptr;
}

ETeam UTextChat::GetLocalTeam()
{
	if (IsInGameChat())
	{
		if (BasePlayerState == nullptr)
		{
			BasePlayerState = Cast<ABasePlayerState>(GetOwningPlayerState());
		}
		return BasePlayerState ? BasePlayerState->Team : ETeam::NoTeam;
	}

	if (EOSSubsystem)
	{
		return EOSSubsystem->GetMemberTeam(EOSSubsystem->GetLocalMember());
	}

	return ETeam::NoTeam;
}

FString UTextChat::GetLocalPlayerName()
{
	if (IsInGameChat())
	{
		if (BasePlayerState == nullptr)
		{
			BasePlayerState = Cast<ABasePlayerState>(GetOwningPlayerState());
		}
		return BasePlayerState ? BasePlayerState->GetPlayerName() : FString();
	}

	return EOSSubsystem ? EOSSubsystem->GetPlayerName() : FString();
}

void UTextChat::ShowTextChat()
{
	if (!IsInGameChat()) return;

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		if (UCommonActivatableWidgetStack* MenuStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MENU))
		{
			MenuStack->AddWidget<UChatInputCapture>(
				UChatInputCapture::StaticClass(),
				[this](UChatInputCapture& Capture)
				{
					Capture.InitCapture(this);
				}
			);
		}
	}
}

void UTextChat::InitInGameChat()
{
	MsgEditableTextBox->SetVisibility(ESlateVisibility::Hidden);
	ChannelText->SetVisibility(ESlateVisibility::Hidden);
	MsgContainer->SetScrollBarVisibility(ESlateVisibility::Hidden);
	MsgContainer->SetRenderOpacity(0.f);
}

void UTextChat::NotifyPlayerActive()
{
	if (ABaseCharacter* BaseChar = Cast<ABaseCharacter>(GetOwningPlayerPawn()))
	{
		if (BaseChar->AutoHostComp)
		{
			BaseChar->AutoHostComp->UpdateActiveTime();
		}
	}
}

void UTextChat::OpenTextChatInput(UChatInputCapture* InCapture)
{
	ActiveInputCapture = InCapture;
	NotifyPlayerActive();

	ClearFadeTimers();
	CurrentFadeAlpha = 1.f;
	MsgContainer->SetRenderOpacity(1.f);

	MsgEditableTextBox->SetVisibility(ESlateVisibility::Visible);
	ChannelText->SetVisibility(ESlateVisibility::Visible);
	MsgContainer->SetScrollBarVisibility(ESlateVisibility::Visible);
	UpdateChannelDisplay();
}

void UTextChat::CloseTextChatInput()
{
	ActiveInputCapture.Reset();

	MsgEditableTextBox->SetVisibility(ESlateVisibility::Hidden);
	ChannelText->SetVisibility(ESlateVisibility::Hidden);
	MsgContainer->SetScrollBarVisibility(ESlateVisibility::Hidden);

	if (IsInGameChat() && MsgContainer->GetChildrenCount() > 0)
	{
		ScheduleFadeOut();
	}
}

void UTextChat::ToggleChatChannel()
{
	CurrentChannel = (CurrentChannel == EChatChannel::All) ? EChatChannel::Team : EChatChannel::All;
	UpdateChannelDisplay();
}

void UTextChat::UpdateChannelDisplay()
{
	if (IsInGameChat())
	{
		MsgEditableTextBox->SetHintText(LOCTEXT("ChatHint", "Tab to switch channel"));
	}

	const bool bIsTeam = (CurrentChannel == EChatChannel::Team);
	ChannelText->SetText(bIsTeam
		? LOCTEXT("ChannelLabelTeam", "[Team]")
		: LOCTEXT("ChannelLabelAll", "[All]"));
	ChannelText->SetColorAndOpacity(bIsTeam ? Colors::Blue : Colors::White);
}

void UTextChat::FocusEditableTextBoxNextTick()
{
	if (!GetWorld()) return;

	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (ActiveInputCapture.IsValid() && MsgEditableTextBox)
		{
			MsgEditableTextBox->SetFocus();
		}
	}));
}

void UTextChat::ResetChat()
{
	ClearFadeTimers();
	MsgContainer->ClearChildren();
	MsgEditableTextBox->SetText(FText::GetEmpty());
	CurrentChannel = EChatChannel::All;
	if (!IsInGameChat())
	{
		ChannelText->SetVisibility(ESlateVisibility::Collapsed);
	}
	UpdateChannelDisplay();
}

void UTextChat::OnMsgTextChanged(const FText& Text)
{
	if (bIsClampingText) return;

	const FString Str = Text.ToString();
	if (Str.Len() > MaxMsgLength)
	{
		bIsClampingText = true;
		MsgEditableTextBox->SetText(FText::FromString(Str.Left(MaxMsgLength)));
		bIsClampingText = false;

		NOTIFY(this, Colors::Yellow, FText::Format(LOCTEXT("WordsLimit", "Words limit {0}/60"), FText::AsNumber(Str.Len())));
	}
}

void UTextChat::OnMsgCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (CommitMethod != ETextCommit::OnEnter)
	{
		return;
	}

	const bool bShouldClose = SendMsg();

	if (IsInGameChat() && ActiveInputCapture.IsValid())
	{
		if (bShouldClose)
		{
			ActiveInputCapture->DeactivateWidget();
		}
		else
		{
			// 触发冷却等原因未发出时保持输入框开启，避免玩家丢失输入内容
			FocusEditableTextBoxNextTick();
		}
	}
}

bool UTextChat::SendMsg()
{
	FString Msg = MsgEditableTextBox->GetText().ToString().TrimStartAndEnd();
	if (Msg.IsEmpty())
	{
		MsgEditableTextBox->SetText(FText::GetEmpty());
		return true;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now < SendMutedUntil)
	{
		NOTIFY(this, Colors::Yellow, LOCTEXT("ChatMutedCooldown", "Sending too fast, please wait"));
		return false;
	}

	RecentSendTimestamps.RemoveAll([Now](double Time) { return Now - Time > SpamWindowSeconds; });

	if (!RecentSendTimestamps.IsEmpty() && (Now - RecentSendTimestamps.Last()) < MinSendIntervalSeconds)
	{
		NOTIFY(this, Colors::Yellow, LOCTEXT("SendTooFast", "Sending too fast"));
		return false;
	}

	if (RecentSendTimestamps.Num() >= MaxMsgsPerWindow)
	{
		SendMutedUntil = Now + SpamMuteDurationSeconds;
		NOTIFY(this, Colors::Yellow, LOCTEXT("ChatMutedCooldown", "Sending too fast, please wait"));
		return false;
	}

	// 游戏内聊天
	if (IsInGameChat())
	{
		RecentSendTimestamps.Add(Now);
		NotifyPlayerActive();
		BaseController->ServerSendChatMsg(CurrentChannel, Msg);
		MsgEditableTextBox->SetText(FText::GetEmpty());
		return true;
	}

	// 菜单大厅聊天
	if (EOSSubsystem == nullptr) return false;

	RecentSendTimestamps.Add(Now);
	// 自增序号前缀解决连续发送相同消息时不触发 OnLobbyMemberAttrChanged 的问题
	const FString WireMsg = FString::Printf(TEXT("%d:%s"), ++GLobbyMsgSeq, *Msg);
	EOSSubsystem->ModifyLobbyMemberAttr(TMap<UE::Online::FSchemaAttributeId, UE::Online::FSchemaVariant>{
		{ LobbyAttrs::MemberMsg, WireMsg }
	});

	MsgEditableTextBox->SetText(FText::GetEmpty());
	return true;
}

void UTextChat::ShowMsg(const EMsgType MsgType, const ETeam Team, const FString& PlayerName, const FString& Msg, const EChatChannel Channel)
{
	if (!GetWorld() || GetWorld()->bIsTearingDown) return;

	if (MsgType == EMsgType::Msg || MsgType == EMsgType::Radio)
	{
		if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
		{
			if (UISubsystem->MutedChatPlayers.Contains(PlayerName))
			{
				return;
			}
		}
	}

	UMsgLineButton* MsgLineButton = nullptr;
	if (MsgContainer->GetChildrenCount() >= MaxMsgCount)
	{
		MsgLineButton = Cast<UMsgLineButton>(MsgContainer->GetChildAt(0));
		if (MsgLineButton)
		{
			MsgContainer->RemoveChildAt(0);
			if (UScrollBoxSlot* ReusedSlot = Cast<UScrollBoxSlot>(MsgContainer->AddChild(MsgLineButton)))
			{
				ReusedSlot->SetPadding(FMargin(5, 5, 5, 5));
			}
		}
	}
	else
	{
		MsgLineButton = CreateWidget<UMsgLineButton>(this, MsgLineButtonClass);
		if (MsgLineButton)
		{
			MsgLineButton->SetIsFocusable(false);
			MsgLineButton->OnClicked().AddUObject(this, &ThisClass::OnMsgLineClicked, MsgLineButton);
			if (UScrollBoxSlot* NewSlot = Cast<UScrollBoxSlot>(MsgContainer->AddChild(MsgLineButton)))
			{
				NewSlot->SetPadding(FMargin(5, 5, 5, 5));
			}
		}
	}

	if (MsgLineButton == nullptr) return;

	MsgLineButton->MsgType = MsgType;
	MsgLineButton->SenderTeam = Team;
	MsgLineButton->Channel = Channel;
	MsgLineButton->RawPlayerName = PlayerName;
	MsgLineButton->RawMsg = Msg;
	MsgLineButton->MsgTime->SetText(FText::FromString(ULibraryCommon::GetNowFormatTime()));

	ApplyMsgLineContent(MsgLineButton);

	// 局内收到新消息时恢复显示并重置自动淡出
	if (IsInGameChat())
	{
		ClearFadeTimers();
		CurrentFadeAlpha = 1.f;
		MsgContainer->SetRenderOpacity(1.f);
		if (!ActiveInputCapture.IsValid())
		{
			ScheduleFadeOut();
		}
	}

	// 未查看历史聊天时，下一帧布局完成后滑到底部
	if (!MsgContainerHoverButton->IsHovered() && !MsgContainer->HasFocusedDescendants())
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (MsgContainer)
			{
				MsgContainer->ForceLayoutPrepass();
				MsgContainer->ScrollToEnd();
			}
		}));
	}
}

void UTextChat::ApplyMsgLineContent(UMsgLineButton* MsgLineButton)
{
	if (!MsgLineButton) return;

	const ETeam LocalTeam = GetLocalTeam();
	const ETeam Team = MsgLineButton->SenderTeam;

	FLinearColor HeaderColor = Colors::White;
	if (LocalTeam != ETeam::NoTeam && Team != ETeam::NoTeam)
	{
		HeaderColor = (LocalTeam == Team) ? Colors::Blue : Colors::Red;
	}

	FText DisplayName = FText::FromString(ULibraryCommon::ObfuscateName(MsgLineButton->RawPlayerName, this));
	if (MsgLineButton->MsgType == EMsgType::Msg && MsgLineButton->Channel == EChatChannel::Team)
	{
		DisplayName = FText::Format(LOCTEXT("TeamPrefix", "[Team] {0}"), DisplayName);
	}

	MsgLineButton->PlayerName->SetText(DisplayName);
	MsgLineButton->PlayerName->SetColorAndOpacity(HeaderColor);
	MsgLineButton->MsgTime->SetColorAndOpacity(HeaderColor);

	switch (MsgLineButton->MsgType)
	{
	case EMsgType::Msg:
		MsgLineButton->Msg->SetText(FText::FromString(ULibraryCommon::ObfuscateTextChat(MsgLineButton->RawMsg, this)));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::White);
		break;
	case EMsgType::Radio:
	{
		FText RadioText = FText::FromString(MsgLineButton->RawMsg);
		if (MsgLineButton->RawMsg.IsNumeric())
		{
			const int32 RadioIndex = FCString::Atoi(*MsgLineButton->RawMsg);
			if (UAssetSubsystem* AssetSubsystem = GetGameInstance()->GetSubsystem<UAssetSubsystem>())
			{
				if (AssetSubsystem->CommonAsset && AssetSubsystem->CommonAsset->RadioTexts.IsValidIndex(RadioIndex))
				{
					RadioText = ULibraryCommon::GetLocalizedCommonText(this, AssetSubsystem->CommonAsset->RadioTexts[RadioIndex]);
				}
			}
		}
		MsgLineButton->Msg->SetText(RadioText);
		MsgLineButton->Msg->SetColorAndOpacity(HeaderColor);
		break;
	}
	case EMsgType::Join:
		MsgLineButton->Msg->SetText(LOCTEXT("Joined", "Joined"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Left:
		MsgLineButton->Msg->SetText(LOCTEXT("Left", "Left"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Kicked:
		MsgLineButton->Msg->SetText(LOCTEXT("Kicked", "Kicked"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Disconnected:
		MsgLineButton->Msg->SetText(LOCTEXT("Disconnected", "Disconnected"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Closed:
		MsgLineButton->Msg->SetText(LOCTEXT("Closed", "Closed"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Grey);
		break;
	case EMsgType::Start:
		MsgLineButton->Msg->SetText(LOCTEXT("GameStart", "Game starts"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::HostChange:
		MsgLineButton->Msg->SetText(LOCTEXT("BecomeHost", "Becomes the host"));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::ServerNameChange:
		MsgLineButton->Msg->SetText(FText::Format(LOCTEXT("ServerNameChange", "Server name change to {0}"), FText::FromString(ULibraryCommon::ObfuscateServerName(MsgLineButton->RawMsg, this))));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::ModeNameChange:
		MsgLineButton->Msg->SetText(FText::Format(LOCTEXT("ModeChange", "Mode change to {0}"), FText::FromString(MsgLineButton->RawMsg)));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MapNameChange:
		MsgLineButton->Msg->SetText(FText::Format(LOCTEXT("MapChange", "Map change to {0}"), FText::FromString(MsgLineButton->RawMsg)));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MatchRoundChange:
		MsgLineButton->Msg->SetText(FText::Format(LOCTEXT("MatchRoundChange", "Match round change to {0}"), FText::FromString(MsgLineButton->RawMsg)));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	case EMsgType::MatchTimeChange:
		MsgLineButton->Msg->SetText(FText::Format(LOCTEXT("MatchTimeChange", "Match time change to {0}"), FText::FromString(MsgLineButton->RawMsg)));
		MsgLineButton->Msg->SetColorAndOpacity(Colors::Yellow);
		break;
	}
}

void UTextChat::RefreshAllMsgLines()
{
	if (!MsgContainer) return;

	for (int32 i = 0; i < MsgContainer->GetChildrenCount(); ++i)
	{
		if (UMsgLineButton* Line = Cast<UMsgLineButton>(MsgContainer->GetChildAt(i)))
		{
			ApplyMsgLineContent(Line);
		}
	}
}

void UTextChat::OnMsgLineClicked(UMsgLineButton* ClickedLine)
{
	if (!ClickedLine) return;
	if (ClickedLine->MsgType != EMsgType::Msg && ClickedLine->MsgType != EMsgType::Radio) return;
	if (ClickedLine->RawPlayerName.IsEmpty() || ClickedLine->RawPlayerName == GetLocalPlayerName()) return;

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer()))
	{
		const FText DisplayName = FText::FromString(ULibraryCommon::ObfuscateName(ClickedLine->RawPlayerName, this));
		if (UISubsystem->MutedChatPlayers.Contains(ClickedLine->RawPlayerName))
		{
			UISubsystem->MutedChatPlayers.Remove(ClickedLine->RawPlayerName);
			NOTIFY(this, Colors::White, FText::Format(LOCTEXT("PlayerUnmuted", "Unmuted {0}"), DisplayName));
		}
		else
		{
			UISubsystem->MutedChatPlayers.Add(ClickedLine->RawPlayerName);
			NOTIFY(this, Colors::Yellow, FText::Format(LOCTEXT("PlayerMuted", "Muted {0}"), DisplayName));
		}
	}

	if (ActiveInputCapture.IsValid())
	{
		FocusEditableTextBoxNextTick();
	}
}

void UTextChat::ScheduleFadeOut()
{
	if (!GetWorld()) return;

	ClearFadeTimers();
	GetWorld()->GetTimerManager().SetTimer(
		FadeOutDelayTimerHandle,
		this,
		&ThisClass::StartFadeOutStep,
		FadeOutDelaySeconds,
		false
	);
}

void UTextChat::StartFadeOutStep()
{
	if (!GetWorld() || ActiveInputCapture.IsValid()) return;

	GetWorld()->GetTimerManager().SetTimer(
		FadeOutTickTimerHandle,
		this,
		&ThisClass::TickFadeOut,
		FadeOutTickInterval,
		true
	);
}

void UTextChat::TickFadeOut()
{
	if (ActiveInputCapture.IsValid())
	{
		ClearFadeTimers();
		CurrentFadeAlpha = 1.f;
		MsgContainer->SetRenderOpacity(1.f);
		return;
	}

	CurrentFadeAlpha = FMath::Max(0.f, CurrentFadeAlpha - (FadeOutTickInterval / FadeOutDurationSeconds));
	MsgContainer->SetRenderOpacity(CurrentFadeAlpha);

	if (CurrentFadeAlpha <= 0.f)
	{
		GetWorld()->GetTimerManager().ClearTimer(FadeOutTickTimerHandle);
	}
}

void UTextChat::ClearFadeTimers()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(FadeOutDelayTimerHandle);
		GetWorld()->GetTimerManager().ClearTimer(FadeOutTickTimerHandle);
	}
}

#undef LOCTEXT_NAMESPACE
