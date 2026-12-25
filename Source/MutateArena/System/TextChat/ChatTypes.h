#pragma once

#include "CoreMinimal.h"
#include "MutateArena/PlayerStates/TeamType.h"
#include "ChatTypes.generated.h"

// 聊天领域类型、共享规则常量与 EOS 大厅消息编解码（零 UI 依赖，供网络/子系统/视图层共用）

// 聊天场景上下文（局内 / 大厅）
UENUM(BlueprintType)
enum class EChatContext : uint8
{
	InGame,
	Lobby,
};

// 局内发送频道（大厅固定使用 All）
UENUM(BlueprintType)
enum class EChatChannel : uint8
{
	All,
	Team,
};

// 聊天消息类别
UENUM(BlueprintType)
enum class EMsgType : uint8
{
	Msg,              // 玩家文字聊天
	Radio,            // 局内无线电（RawMsg 存索引，接收端查表本地化）
	// 成员与房间系统事件
	Join,
	Left,
	Kicked,
	Disconnected,
	Closed,
	Start,
	HostChange,
	ServerNameChange,
	ModeNameChange,   // RawMsg 存模式 Key，渲染时本地化
	MapNameChange,    // RawMsg 存地图 Key，渲染时本地化
	MatchRoundChange,
	MatchTimeChange,
};

// 单条聊天消息原始数据（配色、主播混淆与本地化均在渲染层动态计算）
USTRUCT()
struct MUTATEARENA_API FChatMessage
{
	GENERATED_BODY()

	UPROPERTY()
	EMsgType MsgType = EMsgType::Msg;

	UPROPERTY()
	ETeam SenderTeam = ETeam::NoTeam;

	UPROPERTY()
	EChatChannel Channel = EChatChannel::All;

	UPROPERTY()
	FString SenderName;

	UPROPERTY()
	FString RawMsg;

	// 接收端按本地时钟填充，不加 UPROPERTY 以避免网络序列化
	FString FormattedTime;
};

// 频控校验结果
enum class EChatRateLimitResult : uint8
{
	Allowed,       // 允许发送并已记录本次时间戳
	TooFast,       // 违反最小发送间隔
	MutedCooldown, // 滑窗内超限，进入冷却期
};

// 发送结果码，供 UI 决定关闭输入框或弹出提示
enum class EChatSendResult : uint8
{
	Sent,
	Empty,
	TooFast,
	MutedCooldown,
	NoTeamForTeamChannel,
	TransportUnavailable,
};

// 聊天与无线电共享规则常量（客户端与服务端共用）
namespace ChatRules
{
	constexpr int32 MaxMsgLength = 60;
	constexpr int32 MaxHistoryCount = 100;
	constexpr double MinSendIntervalSeconds = 0.4;
	constexpr double SpamWindowSeconds = 5.0;
	constexpr int32 MaxMsgsPerWindow = 4;
	constexpr double SpamMuteDurationSeconds = 3.0;
	constexpr double MinRadioIntervalSeconds = 1.0;
}

// 轻量防刷屏限流器：最小间隔 + 滑动窗口条数上限 + 触发后短期冷却
struct MUTATEARENA_API FChatRateLimiter
{
	TArray<double> RecentTimestamps;
	double MutedUntil = -100.0;

	// 需传入单调递增时钟（FPlatformTime::Seconds）
	EChatRateLimitResult CheckAndRecord(double NowSeconds)
	{
		if (NowSeconds < MutedUntil)
		{
			return EChatRateLimitResult::MutedCooldown;
		}

		RecentTimestamps.RemoveAll([NowSeconds](double Time)
		{
			return NowSeconds - Time > ChatRules::SpamWindowSeconds;
		});

		if (!RecentTimestamps.IsEmpty() && (NowSeconds - RecentTimestamps.Last()) < ChatRules::MinSendIntervalSeconds)
		{
			return EChatRateLimitResult::TooFast;
		}

		if (RecentTimestamps.Num() >= ChatRules::MaxMsgsPerWindow)
		{
			MutedUntil = NowSeconds + ChatRules::SpamMuteDurationSeconds;
			return EChatRateLimitResult::MutedCooldown;
		}

		RecentTimestamps.Add(NowSeconds);
		return EChatRateLimitResult::Allowed;
	}

	void Reset()
	{
		RecentTimestamps.Reset();
		MutedUntil = -100.0;
	}
};

// 大厅 EOS 成员属性（LobbyAttrs::MemberMsg）有线协议编解码
// 格式为 "<数字序号>:<正文>"，序号前缀用于保证连续发送相同文本也能触发属性变更
namespace ChatProtocol
{
	inline FString EncodeLobbyMsg(int32 Seq, const FString& Body)
	{
		return FString::Printf(TEXT("%d:%s"), Seq, *Body);
	}

	// 按首个冒号拆分并校验纯数字序号前缀，避免正文含冒号时误解析
	inline bool DecodeLobbyMsg(const FString& WireMsg, FString& OutBody)
	{
		FString SeqStr;
		if (!WireMsg.Split(TEXT(":"), &SeqStr, &OutBody))
		{
			return false;
		}
		if (SeqStr.IsEmpty() || !SeqStr.IsNumeric())
		{
			return false;
		}
		return true;
	}
}
