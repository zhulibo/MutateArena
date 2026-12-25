#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "MutateArena/System/TextChat/ChatTypes.h"
#include "MsgLine.generated.h"

class UCommonTextBlock;

/**
 * 单条聊天消息展示控件（HitTestInvisible）
 * 负责单行阵营配色、主播混淆与本地化渲染，在 UTextChat 中达到上限后会被循环复用。
 */
UCLASS()
class MUTATEARENA_API UMsgLine : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	void SetMessage(const FChatMessage& InMessage, ETeam LocalTeam);
	void RefreshContent(ETeam LocalTeam);

protected:
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* PlayerName;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* Msg;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* MsgTime;

	// 保存原始消息元数据，用于主播模式切换与换队时即时重绘
	FChatMessage MessageData;
};
