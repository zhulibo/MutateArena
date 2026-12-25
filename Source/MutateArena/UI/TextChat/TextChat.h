#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "MutateArena/System/TextChat/ChatTypes.h"
#include "TextChat.generated.h"

class UCommonHierarchicalScrollBox;
class UCommonTextBlock;
class UEditableTextBox;
class UMsgLine;
class UChatInputModal;
class UTextChatSubsystem;
class UUISubsystem;

/**
 * 聊天 UI 控件（View 层）
 *
 * 数据收发与历史缓冲委托给 UTextChatSubsystem，单行渲染委托给 UMsgLine。
 * 宿主（UCommonHUD / ULobby）须在 NativeConstruct 前调用 SetChatContext() 注入场景；
 * 局内输入态通过向 CommonUI MenuStack 压入 UChatInputModal 接管聚焦与输入模式。
 */
UCLASS()
class MUTATEARENA_API UTextChat : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	// 显式指定上下文（必须在 NativeConstruct 之前由宿主调用）
	void SetChatContext(EChatContext InContext);

	// 供 UChatInputModal 回调的输入会话协作接口
	UWidget* GetInputFocusTarget() const;
	void ToggleChatChannel();
	void HandleInputSessionClosed();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	UCommonHierarchicalScrollBox* MsgContainer;
	UPROPERTY(meta = (BindWidget))
	UEditableTextBox* MsgEditableTextBox;
	UPROPERTY(meta = (BindWidget))
	UCommonTextBlock* ChannelText;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UMsgLine> MsgLineClass;

	void ApplyContextVisualState();
	void BindExternalDelegates();
	void UnbindExternalDelegates();
	void RebuildFromHistory();

	void OpenTextChatInput();
	void CloseTextChatInput();

	void OnChatMessageAdded(EChatContext InContext, const FChatMessage& Message);
	void OnChatCleared(EChatContext InContext);
	void OnChatRefreshRequested(EChatContext InContext);

	UTextChatSubsystem* GetTextChatSubsystem() const;
	UUISubsystem* GetUISubsystem() const;

	void UpdateChannelDisplay();
	void FocusEditableTextBoxNextTick();
	void ScheduleScrollToEnd();

	UFUNCTION()
	void OnMsgTextChanged(const FText& Text);
	UFUNCTION()
	void OnMsgCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	// 消息列表复用与刷新
	void AppendMsgLine(const FChatMessage& Message, bool bTriggerEffects);
	void RefreshAllMsgLines();

	// 局内自动淡出
	void ScheduleFadeOut();
	void ClearFadeTimers();
	void StartFadeOutStep();
	void TickFadeOut();

	EChatContext ChatContext = EChatContext::InGame;
	bool bHasExplicitContext = false;
	bool bIsChatInputOpen = false;
	TWeakObjectPtr<UChatInputModal> ActiveInputModal;
	EChatChannel CurrentChannel = EChatChannel::All;
	bool bIsClampingText = false; // 防止超长截断 SetText 触发 OnMsgTextChanged 递归

	FTimerHandle FadeOutDelayTimerHandle;
	FTimerHandle FadeOutTickTimerHandle;
	float CurrentFadeAlpha = 1.f;
};
