#include "TextChatSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "MutateArena/MutateArena.h"
#include "MutateArena/PlayerControllers/BaseController.h"
#include "MutateArena/PlayerStates/BasePlayerState.h"
#include "MutateArena/System/EOSSubsystem.h"
#include "MutateArena/System/UISubsystem.h"
#include "MutateArena/Utils/LibraryCommon.h"

void UTextChatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 确保 UUISubsystem 先于本子系统初始化
	Collection.InitializeDependency<UUISubsystem>();

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnStreamerModeChanged.AddUObject(this, &ThisClass::HandleStreamerModeChanged);
		UISubsystem->OnLocalTeamChange.AddUObject(this, &ThisClass::HandleLocalTeamChanged);
	}

	if (UEOSSubsystem* EOSSubsystem = GetEOSSubsystem())
	{
		EOSSubsystem->OnLobbyMemberJoined.AddUObject(this, &ThisClass::HandleLobbyMemberJoined);
		EOSSubsystem->OnLobbyMemberLeft.AddUObject(this, &ThisClass::HandleLobbyMemberLeft);
		EOSSubsystem->OnLobbyLeaderChanged.AddUObject(this, &ThisClass::HandleLobbyLeaderChanged);
		EOSSubsystem->OnLobbyAttrChanged.AddUObject(this, &ThisClass::HandleLobbyAttrChanged);
		EOSSubsystem->OnLobbyMemberAttrChanged.AddUObject(this, &ThisClass::HandleLobbyMemberAttrChanged);
		EOSSubsystem->OnLobbyLeft.AddUObject(this, &ThisClass::HandleLobbyLeft);
		EOSSubsystem->OnLeaveLobbyComplete.AddUObject(this, &ThisClass::HandleLeaveLobbyComplete);
	}
}

void UTextChatSubsystem::Deinitialize()
{
	if (UEOSSubsystem* EOSSubsystem = GetEOSSubsystem())
	{
		EOSSubsystem->OnLobbyMemberJoined.RemoveAll(this);
		EOSSubsystem->OnLobbyMemberLeft.RemoveAll(this);
		EOSSubsystem->OnLobbyLeaderChanged.RemoveAll(this);
		EOSSubsystem->OnLobbyAttrChanged.RemoveAll(this);
		EOSSubsystem->OnLobbyMemberAttrChanged.RemoveAll(this);
		EOSSubsystem->OnLobbyLeft.RemoveAll(this);
		EOSSubsystem->OnLeaveLobbyComplete.RemoveAll(this);
	}

	if (UUISubsystem* UISubsystem = ULocalPlayer::GetSubsystem<UUISubsystem>(GetLocalPlayer()))
	{
		UISubsystem->OnStreamerModeChanged.RemoveAll(this);
		UISubsystem->OnLocalTeamChange.RemoveAll(this);
	}

	Super::Deinitialize();
}

UTextChatSubsystem::FChatContextState& UTextChatSubsystem::GetState(EChatContext Context)
{
	return (Context == EChatContext::InGame) ? InGameState : LobbyState;
}

const UTextChatSubsystem::FChatContextState& UTextChatSubsystem::GetState(EChatContext Context) const
{
	return (Context == EChatContext::InGame) ? InGameState : LobbyState;
}

UEOSSubsystem* UTextChatSubsystem::GetEOSSubsystem() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UEOSSubsystem>() : nullptr;
}

void UTextChatSubsystem::HandleStreamerModeChanged()
{
	// 主播模式切换影响玩家名、服务器名和聊天正文，需同时重绘局内与大厅历史
	RequestRefresh(EChatContext::InGame);
	RequestRefresh(EChatContext::Lobby);
}

void UTextChatSubsystem::HandleLocalTeamChanged(ETeam NewTeam)
{
	// 局内中途换队（如人类被感染为突变体）后立即刷新敌友红蓝配色
	RequestRefresh(EChatContext::InGame);
}

EChatSendResult UTextChatSubsystem::SendMessage(EChatContext Context, EChatChannel Channel, const FString& RawInput)
{
	const FString Msg = RawInput.TrimStartAndEnd();
	if (Msg.IsEmpty())
	{
		return EChatSendResult::Empty;
	}

	FChatContextState& State = GetState(Context);

	// 局内：走服务端 RPC 权威校验并分发
	if (Context == EChatContext::InGame)
	{
		ULocalPlayer* LocalPlayer = GetLocalPlayer();
		UWorld* World = GetWorld();
		ABaseController* BaseController = (LocalPlayer && World)
			? Cast<ABaseController>(LocalPlayer->GetPlayerController(World))
			: nullptr;
		if (!BaseController)
		{
			return EChatSendResult::TransportUnavailable;
		}

		// 在扣减频控额度之前拦截未分队发队内消息，避免失败尝试白白触发冷却
		if (Channel == EChatChannel::Team && GetLocalTeam(EChatContext::InGame) == ETeam::NoTeam)
		{
			return EChatSendResult::NoTeamForTeamChannel;
		}

		const EChatRateLimitResult LimitResult = State.RateLimiter.CheckAndRecord(FPlatformTime::Seconds());
		if (LimitResult == EChatRateLimitResult::TooFast)
		{
			return EChatSendResult::TooFast;
		}
		if (LimitResult == EChatRateLimitResult::MutedCooldown)
		{
			return EChatSendResult::MutedCooldown;
		}

		BaseController->NotifyPlayerActive();
		BaseController->ServerSendChatMsg(Channel, Msg);
		return EChatSendResult::Sent;
	}

	// 大厅：写入 EOS 成员属性，由在线服务广播变更
	UEOSSubsystem* EOSSubsystem = GetEOSSubsystem();
	if (!EOSSubsystem)
	{
		return EChatSendResult::TransportUnavailable;
	}

	const EChatRateLimitResult LimitResult = State.RateLimiter.CheckAndRecord(FPlatformTime::Seconds());
	if (LimitResult == EChatRateLimitResult::TooFast)
	{
		return EChatSendResult::TooFast;
	}
	if (LimitResult == EChatRateLimitResult::MutedCooldown)
	{
		return EChatSendResult::MutedCooldown;
	}

	// 附带自增序号前缀，确保连续发送相同文本也能触发 EOS 属性变更
	const FString WireMsg = ChatProtocol::EncodeLobbyMsg(++LobbyMsgSeq, Msg);
	EOSSubsystem->ModifyLobbyMemberAttr(TMap<UE::Online::FSchemaAttributeId, UE::Online::FSchemaVariant>{
		{ LobbyAttrs::MemberMsg, WireMsg }
	});

	return EChatSendResult::Sent;
}

void UTextChatSubsystem::PushMessage(EChatContext Context, FChatMessage Message)
{
	Message.FormattedTime = ULibraryCommon::GetNowFormatTime();

	FChatContextState& State = GetState(Context);
	if (State.History.Num() >= ChatRules::MaxHistoryCount)
	{
		State.History.RemoveAt(0);
	}
	State.History.Add(MoveTemp(Message));

	OnMessageAdded.Broadcast(Context, State.History.Last());
}

void UTextChatSubsystem::ReceiveLobbyWireMessage(ETeam SenderTeam, const FString& SenderName, const FString& WireMsg)
{
	// 刚加入大厅时成员属性初始化为空字符串，直接忽略
	if (WireMsg.IsEmpty())
	{
		return;
	}

	FString Body;
	if (!ChatProtocol::DecodeLobbyMsg(WireMsg, Body))
	{
		UE_LOG(LogTemp, Error, TEXT("UTextChatSubsystem::ReceiveLobbyWireMessage: Invalid lobby wire message format: '%s' from '%s'"), *WireMsg, *SenderName);
		return;
	}

	Body.TrimStartAndEndInline();
	if (Body.IsEmpty() || Body.Len() > ChatRules::MaxMsgLength)
	{
		return;
	}

	FChatMessage Message;
	Message.MsgType = EMsgType::Msg;
	Message.SenderTeam = SenderTeam;
	Message.Channel = EChatChannel::All;
	Message.SenderName = SenderName;
	Message.RawMsg = MoveTemp(Body);

	PushMessage(EChatContext::Lobby, MoveTemp(Message));
}

void UTextChatSubsystem::PushLobbyEventMessage(EMsgType MsgType, TSharedPtr<const UE::Online::FLobbyMember> Member, const FString& RawMsg)
{
	UEOSSubsystem* EOSSubsystem = GetEOSSubsystem();
	if (!EOSSubsystem)
	{
		return;
	}

	FChatMessage Message;
	Message.MsgType = MsgType;
	Message.SenderTeam = EOSSubsystem->GetMemberTeam(Member);
	Message.Channel = EChatChannel::All;
	Message.SenderName = EOSSubsystem->GetMemberName(Member);
	Message.RawMsg = RawMsg;

	PushMessage(EChatContext::Lobby, MoveTemp(Message));
}

void UTextChatSubsystem::HandleLobbyMemberJoined(const UE::Online::FLobbyMemberJoined& Event)
{
	PushLobbyEventMessage(EMsgType::Join, Event.Member);
}

void UTextChatSubsystem::HandleLobbyMemberLeft(const UE::Online::FLobbyMemberLeft& Event)
{
	EMsgType MsgType = EMsgType::Left;
	switch (Event.Reason)
	{
	case UE::Online::ELobbyMemberLeaveReason::Left:
		MsgType = EMsgType::Left;
		break;
	case UE::Online::ELobbyMemberLeaveReason::Kicked:
		MsgType = EMsgType::Kicked;
		break;
	case UE::Online::ELobbyMemberLeaveReason::Disconnected:
		MsgType = EMsgType::Disconnected;
		break;
	case UE::Online::ELobbyMemberLeaveReason::Closed:
		MsgType = EMsgType::Closed;
		break;
	}
	PushLobbyEventMessage(MsgType, Event.Member);
}

void UTextChatSubsystem::HandleLobbyLeaderChanged(const UE::Online::FLobbyLeaderChanged& Event)
{
	PushLobbyEventMessage(EMsgType::HostChange, Event.Leader);
}

void UTextChatSubsystem::HandleLobbyAttrChanged(const UE::Online::FLobbyAttributesChanged& Event)
{
	UEOSSubsystem* EOSSubsystem = GetEOSSubsystem();
	if (!EOSSubsystem)
	{
		return;
	}

	const TSharedPtr<const UE::Online::FLobbyMember> HostMember = EOSSubsystem->GetLobbyHost();

	for (const auto& ChangedAttribute : Event.ChangedAttributes)
	{
		if (ChangedAttribute.Key == LobbyAttrs::ServerName)
		{
			PushLobbyEventMessage(EMsgType::ServerNameChange, HostMember, ChangedAttribute.Value.Value.GetString());
		}
		else if (ChangedAttribute.Key == LobbyAttrs::ModeName)
		{
			PushLobbyEventMessage(EMsgType::ModeNameChange, HostMember, ChangedAttribute.Value.Value.GetString());
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MapName)
		{
			PushLobbyEventMessage(EMsgType::MapNameChange, HostMember, ChangedAttribute.Value.Value.GetString());
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MatchRound)
		{
			PushLobbyEventMessage(EMsgType::MatchRoundChange, HostMember, FString::FromInt(ChangedAttribute.Value.Value.GetInt64()));
		}
		else if (ChangedAttribute.Key == LobbyAttrs::MatchTime)
		{
			PushLobbyEventMessage(EMsgType::MatchTimeChange, HostMember, FString::FromInt(ChangedAttribute.Value.Value.GetInt64()));
		}
		else if (ChangedAttribute.Key == LobbyAttrs::Status)
		{
			// Status: 0=大厅等待，1=房主开局，>=2=对局中的回合/分钟数；仅切到 1 时推送开局消息
			if (ChangedAttribute.Value.Value.GetInt64() == 1)
			{
				PushLobbyEventMessage(EMsgType::Start, HostMember);
			}
		}
	}
}

void UTextChatSubsystem::HandleLobbyMemberAttrChanged(const UE::Online::FLobbyMemberAttributesChanged& Event)
{
	UEOSSubsystem* EOSSubsystem = GetEOSSubsystem();
	if (!EOSSubsystem)
	{
		return;
	}

	if (const auto* ChangedMsg = Event.ChangedAttributes.Find(LobbyAttrs::MemberMsg))
	{
		ReceiveLobbyWireMessage(
			EOSSubsystem->GetMemberTeam(Event.Member),
			EOSSubsystem->GetMemberName(Event.Member),
			ChangedMsg->Value.GetString()
		);
	}

	// 本地玩家在大厅换队后刷新历史消息红蓝配色
	if (Event.ChangedAttributes.Contains(LobbyAttrs::MemberTeam) && EOSSubsystem->IsLocalMember(Event.Member))
	{
		RequestRefresh(EChatContext::Lobby);
	}
}

void UTextChatSubsystem::HandleLobbyLeft(const UE::Online::FLobbyLeft& Event)
{
	ResetContext(EChatContext::Lobby);
}

void UTextChatSubsystem::HandleLeaveLobbyComplete(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
		ResetContext(EChatContext::Lobby);
	}
}

void UTextChatSubsystem::ResetContext(EChatContext Context)
{
	FChatContextState& State = GetState(Context);
	State.History.Reset();
	State.RateLimiter.Reset();

	OnChatCleared.Broadcast(Context);
}

void UTextChatSubsystem::RequestRefresh(EChatContext Context)
{
	OnRefreshRequested.Broadcast(Context);
}

const TArray<FChatMessage>& UTextChatSubsystem::GetHistory(EChatContext Context) const
{
	return GetState(Context).History;
}

ETeam UTextChatSubsystem::GetLocalTeam(EChatContext Context) const
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return ETeam::NoTeam;
	}

	if (Context == EChatContext::InGame)
	{
		if (APlayerController* PC = LocalPlayer->GetPlayerController(GetWorld()))
		{
			if (const ABasePlayerState* PS = PC->GetPlayerState<ABasePlayerState>())
			{
				return PS->Team;
			}
		}
		return ETeam::NoTeam;
	}

	if (UEOSSubsystem* EOSSubsystem = GetEOSSubsystem())
	{
		return EOSSubsystem->GetMemberTeam(EOSSubsystem->GetLocalMember());
	}

	return ETeam::NoTeam;
}
