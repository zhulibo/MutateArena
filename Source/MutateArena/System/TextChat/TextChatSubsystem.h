#pragma once

#include "CoreMinimal.h"
#include "Online/Lobbies.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "MutateArena/System/TextChat/ChatTypes.h"
#include "TextChatSubsystem.generated.h"

class UEOSSubsystem;

// 聊天数据变更通知（按 EChatContext 区分，各视图只响应自身上下文）
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnChatMessageAdded, EChatContext /*Context*/, const FChatMessage& /*Message*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnChatCleared, EChatContext /*Context*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnChatRefreshRequested, EChatContext /*Context*/);

/**
 * 文本聊天应用层子系统（ULocalPlayerSubsystem）
 *
 * 1. 按 LocalPlayer 隔离状态，支持 PIE 多端同进程测试。
 * 2. 分上下文维护局内与大厅历史队列（上限 100 条）及发送频控。
 * 3. 统一双端收发：局内对接 ABaseController RPC，大厅直接订阅 UEOSSubsystem 事件（脱离 ULobby 生命周期）。
 * 4. 监听主播模式与阵营变更，通知视图即时重绘。
 */
UCLASS()
class MUTATEARENA_API UTextChatSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	FOnChatMessageAdded OnMessageAdded;
	FOnChatCleared OnChatCleared;
	FOnChatRefreshRequested OnRefreshRequested;

	// 校验并发送消息（局内走 Server RPC，大厅写 EOS 成员属性）
	EChatSendResult SendMessage(EChatContext Context, EChatChannel Channel, const FString& RawInput);

	// 填充本地时间戳、写入历史队列（超上限移除最早一条）并通知视图
	void PushMessage(EChatContext Context, FChatMessage Message);

	// 清空指定上下文的历史与频控状态
	void ResetContext(EChatContext Context);

	// 通知视图重绘现有消息（换队或切换主播模式时调用）
	void RequestRefresh(EChatContext Context);

	const TArray<FChatMessage>& GetHistory(EChatContext Context) const;

	// 获取本地玩家在指定场景下的当前队伍
	ETeam GetLocalTeam(EChatContext Context) const;

private:
	struct FChatContextState
	{
		TArray<FChatMessage> History;
		FChatRateLimiter RateLimiter;
	};

	FChatContextState& GetState(EChatContext Context);
	const FChatContextState& GetState(EChatContext Context) const;
	UEOSSubsystem* GetEOSSubsystem() const;

	void HandleStreamerModeChanged();
	void HandleLocalTeamChanged(ETeam NewTeam);

	// EOS 大厅事件接入（跨图保留同一大厅历史，仅离开大厅时清空）
	void ReceiveLobbyWireMessage(ETeam SenderTeam, const FString& SenderName, const FString& WireMsg);
	void PushLobbyEventMessage(EMsgType MsgType, TSharedPtr<const UE::Online::FLobbyMember> Member, const FString& RawMsg = FString());
	void HandleLobbyMemberJoined(const UE::Online::FLobbyMemberJoined& Event);
	void HandleLobbyMemberLeft(const UE::Online::FLobbyMemberLeft& Event);
	void HandleLobbyLeaderChanged(const UE::Online::FLobbyLeaderChanged& Event);
	void HandleLobbyAttrChanged(const UE::Online::FLobbyAttributesChanged& Event);
	void HandleLobbyMemberAttrChanged(const UE::Online::FLobbyMemberAttributesChanged& Event);
	void HandleLobbyLeft(const UE::Online::FLobbyLeft& Event);
	void HandleLeaveLobbyComplete(bool bWasSuccessful);

	FChatContextState InGameState;
	FChatContextState LobbyState;
	int32 LobbyMsgSeq = 0; // 会话期内单调递增，不随上下文重置归零，避免重返大厅时与 EOS 缓存旧值碰撞
};
