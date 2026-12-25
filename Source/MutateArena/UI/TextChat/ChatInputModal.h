#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "ChatInputModal.generated.h"

class UTextChat;
class FChatInputPreProcessor;

/**
 * 局内聊天输入代理控件（纯 C++，无需蓝图资产）
 *
 * UTextChat 常驻在 UCommonHUD（GameStack）中，按 Enter 时将本控件压入 TAG_UI_LAYER_MENU 栈，
 * 借助 CommonUI 统一仲裁 Menu 输入模式、光标显示、输入框聚焦以及与上层菜单/弹窗的互斥。
 */
UCLASS()
class MUTATEARENA_API UChatInputModal : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UChatInputModal(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

	void BindTextChat(UTextChat* InTextChat);
	void CloseSession();

	// 检查 ModalStack 上是否存在更高优先级弹窗，避免输入预处理器吞掉弹窗的点击/ESC
	bool HasActiveModalOverlay() const;

	UTextChat* GetTargetTextChat() const { return TargetTextChat.Get(); }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeDestruct() override;

	void RegisterInputPreProcessor();
	void UnregisterInputPreProcessor();
	void ScheduleRemoveFromStack();

	TWeakObjectPtr<UTextChat> TargetTextChat;
	TSharedPtr<FChatInputPreProcessor> InputPreProcessor;
	bool bIsClosing = false; // 区分主动关闭与被其他菜单压栈顶掉
};
