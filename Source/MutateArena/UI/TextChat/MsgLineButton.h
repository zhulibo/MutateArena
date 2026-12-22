#pragma once

#include "CoreMinimal.h"
#include "CommonButtonBase.h"
#include "MsgLineButton.generated.h"

enum class EMsgType : uint8;
enum class ETeam : uint8;
enum class EChatChannel : uint8;

UCLASS()
class MUTATEARENA_API UMsgLineButton : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	class UCommonTextBlock* PlayerName;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Msg;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* MsgTime;

	// 保存原始消息元数据，用于设置变更即时刷新与点击屏蔽玩家
	EMsgType MsgType;
	ETeam SenderTeam;
	EChatChannel Channel;
	FString RawPlayerName;
	FString RawMsg;

};
