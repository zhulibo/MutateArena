#include "TextChat.h"

#include "CommonHierarchicalScrollBox.h"
#include "CommonTextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "TimerManager.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/System/GameplayTags.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/System/TextChat/TextChatSubsystem.h"
#include "MutateArena/UI/TextChat/ChatInputModal.h"
#include "MutateArena/UI/TextChat/MsgLine.h"
#include "MutateArena/Utils/LibraryNotify.h"

#define LOCTEXT_NAMESPACE "UTextChat"

namespace
{
	constexpr float FadeOutDelaySeconds = 10.f;    // 新消息停留多久后开始淡出
	constexpr float FadeOutDurationSeconds = 0.5f; // 淡出过渡总时长
	constexpr float FadeOutTickInterval = 0.05f;   // 淡出透明度步进间隔
}

void UTextChat::SetChatContext(EChatContext InContext)
{
	checkf(!IsConstructed(), TEXT("UTextChat::SetChatContext must be called before NativeConstruct"));
	ChatContext = InContext;
	bHasExplicitContext = true;
}

UWidget* UTextChat::GetInputFocusTarget() const
{
	return MsgEditableTextBox;
}

void UTextChat::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 子控件委托只绑定一次；外部子系统委托在 NativeConstruct/NativeDestruct 中配对，兼容 CommonUI 控件池复用
	MsgEditableTextBox->OnTextChanged.AddUniqueDynamic(this, &ThisClass::OnMsgTextChanged);
	MsgEditableTextBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::OnMsgCommitted);
}

void UTextChat::NativeConstruct()
{
	Super::NativeConstruct();

	if (IsDesignTime())
	{
		return;
	}

	checkf(bHasExplicitContext, TEXT("UTextChat::SetChatContext must be called before NativeConstruct"));

	ApplyContextVisualState();
	BindExternalDelegates();
	RebuildFromHistory();
}

void UTextChat::NativeDestruct()
{
	CloseTextChatInput();
	ClearFadeTimers();
	UnbindExternalDelegates();

	Super::NativeDestruct();
}

void UTextChat::ApplyContextVisualState()
{
	if (ChatContext == EChatContext::InGame)
	{
		// 局内非输入态：隐藏输入区与滚动条，消息列表设为 HitTestInvisible 且全透明等待新消息
		bIsChatInputOpen = false;
		CurrentFadeAlpha = 0.f;
		MsgEditableTextBox->SetVisibility(ESlateVisibility::Hidden);
		ChannelText->SetVisibility(ESlateVisibility::Hidden);
		MsgContainer->SetScrollBarVisibility(ESlateVisibility::Hidden);
		MsgContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
		MsgContainer->SetRenderOpacity(0.f);
	}
	else
	{
		// 大厅态：消息列表与输入框常显，不显示局内频道标签
		ClearFadeTimers();
		bIsChatInputOpen = false;
		CurrentFadeAlpha = 1.f;
		CurrentChannel = EChatChannel::All;
		ChannelText->SetVisibility(ESlateVisibility::Collapsed);
		MsgEditableTextBox->SetVisibility(ESlateVisibility::Visible);
		MsgContainer->SetScrollBarVisibility(ESlateVisibility::Visible);
		MsgContainer->SetVisibility(ESlateVisibility::Visible);
		MsgContainer->SetRenderOpacity(1.f);
	}

	UpdateChannelDisplay();
}

void UTextChat::BindExternalDelegates()
{
	UnbindExternalDelegates();

	if (UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem())
	{
		TextChatSubsystem->OnMessageAdded.AddUObject(this, &ThisClass::OnChatMessageAdded);
		TextChatSubsystem->OnChatCleared.AddUObject(this, &ThisClass::OnChatCleared);
		TextChatSubsystem->OnRefreshRequested.AddUObject(this, &ThisClass::OnChatRefreshRequested);
	}

	// 只有局内聊天响应 Enter 快捷键呼出事件
	if (ChatContext == EChatContext::InGame)
	{
		if (UUISubsystem* UISubsystem = GetUISubsystem())
		{
			UISubsystem->ShowTextChat.AddUObject(this, &ThisClass::OpenTextChatInput);
		}
	}
}

void UTextChat::UnbindExternalDelegates()
{
	if (UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem())
	{
		TextChatSubsystem->OnMessageAdded.RemoveAll(this);
		TextChatSubsystem->OnChatCleared.RemoveAll(this);
		TextChatSubsystem->OnRefreshRequested.RemoveAll(this);
	}

	if (UUISubsystem* UISubsystem = GetUISubsystem())
	{
		UISubsystem->ShowTextChat.RemoveAll(this);
	}
}

void UTextChat::RebuildFromHistory()
{
	ClearFadeTimers();
	MsgContainer->ClearChildren();

	UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem();
	if (!TextChatSubsystem)
	{
		return;
	}

	// 回填子系统历史（不触发淡出与滚动），覆盖控件创建前到达的消息及重返大厅恢复
	const TArray<FChatMessage>& History = TextChatSubsystem->GetHistory(ChatContext);
	for (const FChatMessage& Message : History)
	{
		AppendMsgLine(Message, false);
	}

	if (ChatContext == EChatContext::Lobby && !History.IsEmpty())
	{
		ScheduleScrollToEnd();
	}
}

UTextChatSubsystem* UTextChat::GetTextChatSubsystem() const
{
	return ULocalPlayer::GetSubsystem<UTextChatSubsystem>(GetOwningLocalPlayer());
}

UUISubsystem* UTextChat::GetUISubsystem() const
{
	return ULocalPlayer::GetSubsystem<UUISubsystem>(GetOwningLocalPlayer());
}

void UTextChat::OnChatMessageAdded(EChatContext InContext, const FChatMessage& Message)
{
	if (InContext != ChatContext)
	{
		return;
	}

	AppendMsgLine(Message, true);
}

void UTextChat::OnChatCleared(EChatContext InContext)
{
	if (InContext != ChatContext)
	{
		return;
	}

	ClearFadeTimers();
	MsgContainer->ClearChildren();
	MsgEditableTextBox->SetText(FText::GetEmpty());
	CurrentChannel = EChatChannel::All;
	UpdateChannelDisplay();

	if (ChatContext == EChatContext::InGame && !bIsChatInputOpen)
	{
		CurrentFadeAlpha = 0.f;
		MsgContainer->SetRenderOpacity(0.f);
	}
}

void UTextChat::OnChatRefreshRequested(EChatContext InContext)
{
	if (InContext != ChatContext)
	{
		return;
	}

	RefreshAllMsgLines();
}

void UTextChat::OpenTextChatInput()
{
	if (ChatContext != EChatContext::InGame || bIsChatInputOpen)
	{
		return;
	}

	UUISubsystem* UISubsystem = GetUISubsystem();
	check(UISubsystem);

	UCommonActivatableWidgetStack* MenuStack = UISubsystem->GetLayerStack(TAG_UI_LAYER_MENU);
	check(MenuStack);

	// 必须先显示输入框再压入 UChatInputModal，确保 CommonUI 激活时输入框已可聚焦
	bIsChatInputOpen = true;

	ClearFadeTimers();
	CurrentFadeAlpha = 1.f;
	MsgContainer->SetVisibility(ESlateVisibility::Visible);
	MsgContainer->SetRenderOpacity(1.f);

	MsgEditableTextBox->SetVisibility(ESlateVisibility::Visible);
	ChannelText->SetVisibility(ESlateVisibility::Visible);
	MsgContainer->SetScrollBarVisibility(ESlateVisibility::Visible);
	UpdateChannelDisplay();

	// 压入输入代理到 MenuStack，由 CommonUI 接管输入模式、光标与聚焦
	ActiveInputModal = MenuStack->AddWidget<UChatInputModal>(UChatInputModal::StaticClass(), [this](UChatInputModal& Modal)
	{
		Modal.BindTextChat(this);
	});
	check(ActiveInputModal.IsValid());
}

void UTextChat::CloseTextChatInput()
{
	// 统一经由 UChatInputModal 出栈 -> NativeOnDeactivated -> HandleInputSessionClosed 收尾
	if (ActiveInputModal.IsValid())
	{
		ActiveInputModal->CloseSession();
	}
}

void UTextChat::HandleInputSessionClosed()
{
	if (!bIsChatInputOpen)
	{
		return;
	}

	ActiveInputModal.Reset();
	bIsChatInputOpen = false;

	MsgEditableTextBox->SetVisibility(ESlateVisibility::Hidden);
	ChannelText->SetVisibility(ESlateVisibility::Hidden);
	MsgContainer->SetScrollBarVisibility(ESlateVisibility::Hidden);
	MsgContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (ChatContext == EChatContext::InGame && MsgContainer->GetChildrenCount() > 0)
	{
		ScheduleFadeOut();
	}
}

void UTextChat::ToggleChatChannel()
{
	if (ChatContext != EChatContext::InGame)
	{
		return;
	}

	CurrentChannel = (CurrentChannel == EChatChannel::All) ? EChatChannel::Team : EChatChannel::All;
	UpdateChannelDisplay();
}

void UTextChat::UpdateChannelDisplay()
{
	if (ChatContext == EChatContext::InGame)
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
		if ((ChatContext == EChatContext::Lobby || bIsChatInputOpen) && MsgEditableTextBox)
		{
			MsgEditableTextBox->SetFocus();
		}
	}));
}

void UTextChat::ScheduleScrollToEnd()
{
	if (!GetWorld()) return;

	// 延后一帧等待 Slate 完成新行布局计算后再滚动到底部
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (MsgContainer)
		{
			MsgContainer->ForceLayoutPrepass();
			MsgContainer->ScrollToEnd();
		}
	}));
}

void UTextChat::OnMsgTextChanged(const FText& Text)
{
	if (bIsClampingText) return;

	const FString Str = Text.ToString();
	if (Str.Len() > ChatRules::MaxMsgLength)
	{
		bIsClampingText = true;
		MsgEditableTextBox->SetText(FText::FromString(Str.Left(ChatRules::MaxMsgLength)));
		bIsClampingText = false;

		NOTIFY(this, Colors::Yellow, FText::Format(LOCTEXT("WordsLimit", "Words limit {0}/{1}"), FText::AsNumber(Str.Len()), FText::AsNumber(ChatRules::MaxMsgLength)));
	}
}

void UTextChat::OnMsgCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (CommitMethod != ETextCommit::OnEnter)
	{
		return;
	}

	UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem();
	check(TextChatSubsystem);

	const EChatSendResult Result = TextChatSubsystem->SendMessage(ChatContext, CurrentChannel, MsgEditableTextBox->GetText().ToString());

	bool bShouldClose = false;
	switch (Result)
	{
	case EChatSendResult::Sent:
	case EChatSendResult::Empty:
		MsgEditableTextBox->SetText(FText::GetEmpty());
		bShouldClose = true;
		break;
	case EChatSendResult::TooFast:
		NOTIFY(this, Colors::Yellow, LOCTEXT("SendTooFast", "Sending too fast"));
		break;
	case EChatSendResult::MutedCooldown:
		NOTIFY(this, Colors::Yellow, LOCTEXT("ChatMutedCooldown", "Sending too fast, please wait"));
		break;
	case EChatSendResult::NoTeamForTeamChannel:
		NOTIFY(this, Colors::Yellow, LOCTEXT("NoTeamForTeamChat", "Join a team before using team chat"));
		break;
	case EChatSendResult::TransportUnavailable:
		NOTIFY(this, Colors::Red, LOCTEXT("ChatUnavailable", "Chat service unavailable"));
		break;
	}

	if (bShouldClose)
	{
		if (ChatContext == EChatContext::InGame && bIsChatInputOpen)
		{
			CloseTextChatInput();
		}
	}
	else
	{
		// 发送被拦截时保留已输入文本并重新聚焦，方便玩家重试
		FocusEditableTextBoxNextTick();
	}
}

void UTextChat::AppendMsgLine(const FChatMessage& Message, bool bTriggerEffects)
{
	if (!GetWorld() || GetWorld()->bIsTearingDown) return;

	check(MsgLineClass);

	// 达到上限时复用最旧行移至末尾，避免反复 CreateWidget
	UMsgLine* MsgLine = nullptr;
	if (MsgContainer->GetChildrenCount() >= ChatRules::MaxHistoryCount)
	{
		MsgLine = CastChecked<UMsgLine>(MsgContainer->GetChildAt(0));
		MsgContainer->RemoveChildAt(0);
	}
	else
	{
		MsgLine = CreateWidget<UMsgLine>(this, MsgLineClass);
		check(MsgLine);
		MsgLine->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	UScrollBoxSlot* LineSlot = CastChecked<UScrollBoxSlot>(MsgContainer->AddChild(MsgLine));
	LineSlot->SetPadding(FMargin(5.f));

	UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem();
	const ETeam LocalTeam = TextChatSubsystem ? TextChatSubsystem->GetLocalTeam(ChatContext) : ETeam::NoTeam;
	MsgLine->SetMessage(Message, LocalTeam);

	if (!bTriggerEffects)
	{
		return;
	}

	// 局内收到新消息时恢复显示并重置自动淡出计时
	if (ChatContext == EChatContext::InGame)
	{
		ClearFadeTimers();
		CurrentFadeAlpha = 1.f;
		MsgContainer->SetRenderOpacity(1.f);
		if (!bIsChatInputOpen)
		{
			ScheduleFadeOut();
		}
	}

	// 仅在光标处于可交互的消息列表区域（或有后代聚焦）时视为正在翻阅历史，否则自动滚到底部
	const bool bCanHoverHistory = (ChatContext == EChatContext::Lobby || bIsChatInputOpen);
	const bool bIsCursorOverHistory = bCanHoverHistory
		&& FSlateApplication::IsInitialized()
		&& MsgContainer->GetCachedGeometry().IsUnderLocation(FSlateApplication::Get().GetCursorPos());
	if (!bIsCursorOverHistory && !MsgContainer->HasFocusedDescendants())
	{
		ScheduleScrollToEnd();
	}
}

void UTextChat::RefreshAllMsgLines()
{
	UTextChatSubsystem* TextChatSubsystem = GetTextChatSubsystem();
	const ETeam LocalTeam = TextChatSubsystem ? TextChatSubsystem->GetLocalTeam(ChatContext) : ETeam::NoTeam;

	for (int32 i = 0; i < MsgContainer->GetChildrenCount(); ++i)
	{
		CastChecked<UMsgLine>(MsgContainer->GetChildAt(i))->RefreshContent(LocalTeam);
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
	if (!GetWorld() || bIsChatInputOpen) return;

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
	if (bIsChatInputOpen)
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
