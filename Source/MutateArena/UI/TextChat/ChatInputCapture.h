#pragma once

#include "CoreMinimal.h"
#include "MutateArena/UI/Common/ActivatableWidgetBase.h"
#include "ChatInputCapture.generated.h"

class UTextChat;
class FChatInputPreProcessor;

/**
 * 纯 C++ 透明输入捕获层：压入 MenuStack 托管局内聊天时的 Menu 输入模式与鼠标/键盘路由，
 * 避免手动调用 FocusUI/FocusGame 与 CommonUI 状态冲突或点击外部导致输入死锁。
 */
UCLASS()
class MUTATEARENA_API UChatInputCapture : public UActivatableWidgetBase
{
	GENERATED_BODY()

public:
	UChatInputCapture(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void InitCapture(UTextChat* InTextChat);
	bool IsScreenLocationInsideChat(const FVector2D& ScreenPos) const;
	void ToggleChatChannel();
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeDestruct() override;
	virtual bool NativeOnHandleBackAction() override;

private:
	void RegisterInputPreProcessor();
	void UnregisterInputPreProcessor();

	TWeakObjectPtr<UTextChat> TargetTextChat;
	TSharedPtr<FChatInputPreProcessor> InputPreProcessor;
};
